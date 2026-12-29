# Nemotron-Labs-Image inside PRISM (Labs)

Status: shipped in 2.2.0, 2026-12-26. Design notes written after the Stage 0 probe (see
`projects/prism-nemotron-spike/REPORT.md` and `PLAN.md` in the workspace); the last
section has what the console run proved and the three fixes it needed.

Goal: one title. PRISM generates images with diffusion models today; this adds a
second kind of generator, NVIDIA's `Nemotron-Labs-Image-30B-A3B` (autoregressive,
"pixels as tokens"), behind a **Labs** card in Create. No second app, no host box.

## What the probe already proved (numbers on the console, 2026-12-26)

| Step | Where | Result |
|---|---|---|
| Model load (GGUF, mmap) | PS5, llama.cpp Vulkan fork, `--moe-stream --moe-cache-mib 6000` | 9.2 s (IQ2_XXS) / 11.9 s (IQ4_NL) |
| AR: 1024×1024 = 4,176 tokens | same | 86–127 s, 33–50 tok/s (IQ2_XXS) |
| L24SQ decode: 4,096 codes | VPS CPU, fp32 | 50–75 s |
| AR with IQ4_NL (19.6 GB) | same settings | 3.15 tok/s → ~22 min per image: not usable |
| Frame quality (IQ2_XXS, 6 prompts) | — | photoreal/portrait/product/watercolour strong; small text glitches (2 of 6) |

Protocol (works out of the box with the padded GGUF, no grammar, no logit bias):
`<|img_start|>` 131072 → `height=H width=W` → `<|vis_row|>` 131074 before every row
of W/16 codes (ids 131075..327634, code = id−131075) → `<|img_end|>` 131073.
The model rewrites the size header to its own choice (a 512² request came back as
`height=1024 width=1024`, 64 columns) — always read the grid from the tokens.
Sampling: temp 0.9, top-p 1.0, top-k off, no CFG. Prompt: Nemotron-3 chat template,
thinking off, system prompt = the upstream one, user line
`Generate a WxH image.\n\n<prompt>`.

Decoder: `Nemotron-Labs-Image-Tokenizer/` (nvidia/Nemotron-Labs-Image-30B-A3B) holds
`decoder.*` (24 ViT blocks, width 1024, 16 heads, 2-D split-half RoPE, SwiGLU,
tanh ffn 1024→3072, conv_out 3072→768), `post_quant_embed` (24→1024) and the
codebook `quantize.embedding.weight` (196,560×24). 309 M params, 1.33 GB fp32 →
0.62 GB bf16. Input per token = L2-normalised codebook row. Output is a
`[3,H,W]` tensor in [−1,1]; patch layout `(hh ww) (c sh sw)` → pixel shuffle.
The encoder half (1.2 GB) is never needed for generation.

## Pieces to build in PRISM

### 1. NemotronH runtime (AR) — the big one

sdcpp's `src/model/te/llm.hpp` already has a GGUF LLM builder with several
architectures (Qwen 2.5-VL, Qwen 3/3.5, Gemma 3/4, GPT-OSS-20B, LLADA2-MoE,
Bailing-MoE) and patches 0092+ add `llm_generate.cpp` (sampling loop, untied
heads). NemotronH is a new `LLMArch::NEMOTRON_H_MOE` there:

- 52 layers, hybrid pattern `M E M E M * …` = 23 Mamba-2, 23 MoE, 6 attention.
- attention: 32 heads / 2 KV heads, head_dim 128, NoPE (no RoPE to apply).
- Mamba-2: 64 heads × 64 (inner 4096), d_state 128, groups 8, conv k=4, dt rank 64,
  gated group RMSNorm; ggml already has `ggml_ssm_conv` and `ggml_ssm_scan`
  (checked in the pinned ggml d803c238) — same ops llama.cpp's `nemotron-h.cpp`
  uses. Needs per-layer conv state + SSM state kept across tokens (K/V-cache
  analogue) — llm_generate must carry it.
- MoE: 128 experts, top-6, sigmoid router + `e_score_correction_bias`, weights
  normalised then ×2.5, expert width 1,856, ReLU², one shared expert.
- vocab 327,680 rows = 131,072 text + 3 framing + 196,560 vision + 45 pad.
  Sampling for image mode is restricted to 131,075..327,634 with a forced
  `<|vis_row|>` every row (see protocol above). The chat template is the
  Nemotron-3-Nano one; PRISM's tokenizer already loads BPE + added tokens.
- GGUF tensor names follow llama.cpp's `nemotron_h_moe` conversion
  (`blk.N.ssm_*`, `blk.N.ffn_*_exps`, `blk.N.attn_*`, `…shexp`), so the loader can be
  written against a known name table.

### 2. Expert streaming

The AR model (11.3–19.6 GB) does not fit the 11.4 GiB pool: dense part (Q4_K/Q8_0)
+ embed/head stay resident, routed experts stream from the GGUF per token
(llama.cpp fork: `--moe-stream`, 6 GB LRU cache → 33–50 tok/s). PRISM needs the
same: an expert LRU in the loader, `ggml_mul_mat` on a gathered expert row per
top-6 index, and the `model_manager_prefetch`/`device_residency_manager` hooks
already present in sdcpp for diffusion MoE. The probe says Q4 (19.6 GB) drops to
3.15 tok/s at 6 GB cache — so support IQ2_XXS first, and only expose bigger quants
as "quality (slow)" if the cache policy can be improved.

### 3. L24SQ decoder

A small ggml graph, independent of the LLM:

```
codes[N] → codebook rows → L2 norm → post_quant_embed(24→1024)
for each of 24 blocks:
  x += attn(rmsnorm(x))      # 16 heads × 64, full attention (non-causal), 2-D RoPE
  x += mlp(rmsnorm(x))       # SwiGLU 1024→2752
x = rmsnorm(x) → Linear(1024→3072) → tanh → Linear(3072→768)
pixel-shuffle (hh ww) (c 16 16) → [3, H, W] → clamp [−1,1] → (x+1)/2 → PNG
```

The 2-D split-half RoPE is the only non-standard piece: `cos/sin` come from
`h_pos`/`w_pos` and `rotate_half_2d` rotates each 32-wide half by 16. Both can be
precomputed per grid as `[N, 64]` tensors; the rotation is a signed permutation of
the 64 head columns, so `q' = q·cos + (q·P)·sin` with a fixed 64×64 P matrix —
two `ggml_mul_mat` per q/k per block, negligible cost.
Weights: decoder is bf16 0.62 GB. Runs on the same backend as the graph (Vulkan on
the console, or CPU while the AR weights still own the pool). Target: ≤ 15 s on
Vulkan, ≤ 90 s on CPU. Host prototype first, checked against the torch reference
(max abs diff on the probe grid).

### 4. UI / server

- Create tab: a "Nemotron 30B — Labs" card (prompt, seed; size is the model's
  own — 1024×1024 today). Progress: AR token count, then "decoding".
- Job events over the existing `/ps5sd/v1/events` stream; the result is a normal
  gallery PNG (stored like diffusion output, same presets/download flow).
- API parity: `POST /ps5sd/v1/txt_gen` is for text; the new endpoint can be
  `POST /ps5sd/v1/nemotron` (prompt, seed) and a `job` kind.
- Licence: NVIDIA OneWay, non-commercial → Labs only, keep the notice in the
  model card and README.

## Milestones

- **M0 — done** (probe): protocol + torch decode, numbers above.
- **M1 — L24SQ decoder in ggml (host)**: matches torch on the probe grid; 600–900 LOC.
- **M2 — NemotronH forward in sdcpp** (`LLMArch::NEMOTRON_H_MOE`): logits match
  llama.cpp at the same tokens (compare top-1 + logits on a text prompt).
- **M3 — streaming + image protocol**: 1024² end to end on the console,
  ≤ 2 min AR + ≤ 20 s decode; four prompts checked.
- **M4 — server/UI, release 2.2.0 "Nemotron Labs"**.

Order of work: M1 first (self-contained, testable on the host against the saved
grid in `stage0/eval_iq2xxs/01_cat.json`), then M2 (the largest), M3, M4.


## Status (2026-12-26 night)

- **In 2.2.0 "Nemotron Labs"**: one title. PRISM embeds llama.cpp (PS5LM's tree: upstream
  d2bceda3 + its PS5/APR/moe-stream patches, built for PS5 Vulkan) as a second ggml; every
  defined symbol of its archives is renamed `lcx_` (tools/nemotron-stage0/llama-embed) so it
  links beside sdcpp's ggml. The driver is ps5/app/nemotron.cpp; the L24SQ decoder
  (ps5/app/l24sq_decoder.cpp) runs on the CPU backend of the app's own ggml.
  API: `POST /ps5sd/v1/app/nemotron {"prompt","seed"}` (GET polls), a "Nemotron 30B — Labs"
  block in Create; the result is an ordinary gallery PNG in /data/PS5SD/outputs.

- **Console numbers, IQ2_XXS, 1024×1024 (4,096 codes)**: model load ~10 s; AR 112 s for
  4,175 tokens (≈37 tok/s); L24SQ decode ~50 s on the CPU; **162 s per image** end to end
  (three runs: 162.2 s, 155.6 s, 164.4 s). A second job in the same process works without a
  reload (no restart between images). Six seeds/prompts were checked in Stage 0 (all valid).

- **Three fixes the console needed** (all in 2.2.0):
  1. `llama_model_params` has no `--cpu-moe`: `--moe-stream` on the CLI adds the
     `llm_ffn_exps_cpu_override` ("\.ffn_(up|down|gate|gate_up)_(ch|)exps" → the CPU buffer
     type) itself. Without it the load aborts: *found no routed expert tensor in host memory*.
  2. The llama log at DEBUG (one line per control token, unbuffered write to the console's
     disk) made the model load look like a stall (~2 s a line for 20 minutes). The driver now
     routes llama's log through llama_log_set into /data/PS5SD/nemotron.log and drops DEBUG.
  3. The size header is prefilled — `<|img_start|>height=1024 width=1024<|vis_row|>` after the
     assistant tag — exactly as NVIDIA's infer.py does ("to prevent size-header errors");
     its ids are appended by hand (131072, the text `height=1024 width=1024`, 131074)
     because the GGUF's framing rows are not CONTROL tokens, so `llama_tokenize` spells
     `<|img_start|>` out as characters. Without the prefill the model sometimes wrote a
     ragged grid (one run) or no `<|img_end|>` in 4,352 tokens (another); with the header
     spelled as text it answered `<|im_start|>` instead of a visual token.

- **Limits**: text-to-image only, no image editing. The NVIDIA OneWay **non-commercial**
  licence keeps this a Labs feature. IQ4_NL (19.6 GB) ran at 3.15 tok/s at a 6 GB expert
  cache in the probe (≈22 min an image) — not exposed.


## 2.2.1 — the engine as a model in the list (2026-12-27)

- **One family in the picker.** Every `*.gguf` in `/data/PS5SD/models/nemotron/` comes out of
  `GET /ps5sd/v1/app/models` as an engine entry (`"kind": "engine"`, `"engine": "nemotron"`,
  `"quant"`): the first file is the model `Nemotron-Labs-Image 30B-A3B` (`nemotron-labs-image-30b`),
  the others are its variants with `"base"` set and the quant in the name (`…, IQ2_XXS`). The
  model is picked by quant: **IQ3_XXS_S** is the plain-name default (its owner's pick), else
  IQ2_XXS, else the first file.
- **`POST /ps5sd/v1/app/models/active` with an engine id** switches with no sd.cpp load: the
  engine is reported active and loaded, and the diffusion model is unloaded (standby) so one
  model is in the pool at a time. Picking a diffusion model again switches back.
- **The expert cache is 7000 MiB** (was 6000). With the diffusion model unloaded and the
  IQ3_XXS_S file (15.5 GB): AR 4096 tokens in **165.6 s (24.7 tok/s)**, decode ~50 s,
  **215.7 s (3.6 min) per image** — against 211.7 s / 261.9 s at 6000 MiB with moss loaded.
  The same seed gives the same PNG (checked: seed 42, apple, same sha256).
- The Create tab shows the Labs form only while the engine is the loaded model
  (`body.nemo-mode`); Ctrl+Enter runs the Labs job there.


## 2.2.2 — decoder threads (2026-12-27)

- L24SQ decoder: `ggml_backend_cpu_set_n_threads(..., 8)` (the console reports 16
  logical CPUs; 16 threads starved the HTTP API, 8 is the cap). Decoder stage
  **50.1 s → 38.9 s** (weights load 14.7 s + compute 24.2 s, was ~35 s);
  IQ3_XXS_S end to end **215.7 s → 207.5 s** (3.46 min). Same seed, same PNG
  (identical sha256).
- Tried and reverted: F16 weights for the 2-D tensors (the CPU decode never
  finished — 5+ min after "graph compute start"); llama context n_threads 4 → 16
  (no AR gain: 165.6 → 168.4 s).

## 2.2.3 — the AR model stays loaded; HTTP 0 is not a failed job (2026-12-27)

- **Memory**: every `generate()` loaded and freed the 30B GGUF again, and the
  Vulkan pool lost ~80–100 MiB per run (`mem after model` 8059 → `after
  model_free` 10902 of 11001 MiB free): the 2nd–3rd image failed with
  `llama_init_from_model failed`. The model (and its tokenizer) now stays
  cached across jobs; only the context is created and freed per image (on the
  second run the pool came back to its post-load value: `after model` 7953 →
  `after llama_free` 7953 MiB free). Measured on console: start 10887 → after
  model 7953 → after context 190 → after llama_free 7953 MiB free; the next
  job's context still fits.
  The switch loop drops the cached model before a diffusion model loads, and a
  model switch while a Labs job is running is refused with 409.
- **UI**: `HTTP 0` is an XHR that died on the wire (sleeping tab, dropped
  socket). The Labs poll now retries up to 20 times (2 s apart) before showing
  an error, and a lost POST reply is checked with a GET (and retried once)
  instead of declaring the job failed while the server is still generating.
- `nemotron.log` gets `mem <tag>: N MiB free of 11712 MiB` around the job's
  stages. Console numbers for this build: seed 42 apple, IQ3_XXS_S: AR 165.2 s
  + decode 39.4 s = 204.6 s (3.4 min).

## 2.2.4 — the decoder gives its memory back (2026-12-28)

- The remaining ~40 MiB/job was the decoder's two `std::vector<float>` cos/sin
  tables: 64 x 16 x 4096 floats = 16 MiB each, freed through the libc, which
  kept the 32 MiB. They are now written straight into the graph's `t_cos` /
  `t_sin` tensors (the same values, same order — the PNG is bit-identical),
  so no heap allocation of that size exists to keep. `nemotron.log` now logs
  `mem after decode free` (after the graph's weights, 1.35 GB, are freed too).
- Result: the free pool after a job matches the pool before it
  (`after llama_free` = `after decode free` within a few MiB), so a Labs session
  no longer walks down the ~170 MiB of headroom that 2.2.3 had.

## 2.2.5 — one Create tab for every model (2026-12-28)

- The separate Labs form (`<details id="nemotron-box">`, its prompt, seed and
  Generate button) is gone. When the loaded model's engine is `nemotron`,
  `body.nemo-mode` hides only the diffusion controls and keeps the normal
  prompt, seed group and Generate; `generate()` posts `/app/nemotron` with the
  prompt and seed, then follows the same status/progress line and result panel
  (the PNG is a normal gallery file). Only 1024×1024, prompt + seed; no negative
  prompt, steps, CFG, LoRA or ControlNet.
- A small ⓘ by the model's tags ("Nemotron Labs") opens a new Help section
  `help-labs` (experimental, 1024×1024, ~3–4 min, NVIDIA OneWay licence,
  Enhance not available).
- `/app/nemotron` reports `seed` too, so Use seed and the result subtitle show
  the seed the server actually used (random when the page sent one).
- The footer's job-share reading is labelled GPU again (2.2.4 had said GPU busy).

## 2.2.6 — top_k sampler (2026-12-28)

- `nemotron.cpp`: the sampler chain gains `llama_sampler_init_top_k(250)` before
  `top_p(1.0)` / `temp(0.9)` (audit item 3 — `top_p 1.0` never trimmed the 327k
  vocabulary, so every token was drawn over all of it).
- Console A/B, IQ3_XXS_S, 4096 tokens: with top_k, AR 237.6 s at a 96.44% expert
  cache hit (154.8 s of that is expert reads) + 39.7 s decode = 277.6 s; the
  previous run without it: 175.2 s AR at 98.04% (85.8 s reads) + 39.4 s decode.
  Subtracting the reads, the non-I/O AR time is 82.8 s vs 89.4 s — the sampler
  adds no measurable cost, and the wall time stays dominated by cache misses.

## 2.2.7 — the catalog entry (2026-12-29)

- **Get more → Catalog** has two Nemotron entries: `nemotron-labs-30b`
  (IQ3_XXS_S, featured) and `nemotron-labs-30b-iq2` (IQ2_XXS); each pulls
  `Nemotron-Labs-Image-Tokenizer/model.safetensors` from nvidia's repo (2.57 GB)
  and one GGUF from `shefowl/Nemotron-Labs-Image-30B-A3B-GGUF`.
- The decoder's catalog place is `models/nemotron/Nemotron-Labs-Image-Tokenizer/`;
  an older `/data/PS5SD/nemotron/...` copy counts as installed (`alt_path`) and is
  read when the models one is missing. Same bytes, nothing has to move.
- `CatalogEntry.preset == nullptr`: the model list finds the files itself (the
  engine family), `installed` is the files alone and no `presets/<id>.txt` is
  written; `write_preset_if_complete` skips such entries.
- Licence: NVIDIA OneWay — non-commercial research or evaluation only.
