# PRISM

> **PRISM** — an image studio for the PS5: stable-diffusion.cpp on the console GPU with a
> browser UI, an OpenAI/A1111-compatible image API, a model downloader and a TV dashboard.
>
> Built on [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) (leejet),
> [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan)/PS5_Mesa (RADV) and
> [ps5-homebrew-ui](https://github.com/Phononenom/ps5-homebrew-ui); other components keep
> their authors' credit in the README below and LICENSE. Thanks to PS5SD's author and
> contributors for the base (see Credits).
>
> PRISM 2.x: Ideogram 4.6 Dev reference-image editing, the Cosmic Deep Space (dark) and
> Starlight Nebula (light) web themes, `Enhance` (and `/sdcpp/v1/txt_gen`) on the Qwen3-VL 8B
> and Qwen3.5 9B text encoders, a KV cache for text generation, image to text (`Caption`),
> `http(s)` URLs accepted wherever the API takes a base64 image, and ADetailer: a face
> detector (`face_yolov8n.safetensors` in `/data/PRISM/adetailer`) redraws every face it
> finds at 512 px with the prompt; the Create tab's "Fix faces" group turns that pass off.
> **2.2.0 adds Labs**: NVIDIA's Nemotron-Labs-Image-30B-A3B (autoregressive, 30B MoE): the
> model writes 1024×1024 as visual tokens with llama.cpp inside the title, and PRISM's L24SQ
> decoder draws the PNG. Text-to-image only; NVIDIA OneWay non-commercial licence —
> [docs/NEMOTRON-LABS.md](docs/NEMOTRON-LABS.md).
> **3.0.0**: the engine moved to stable-diffusion.cpp `400a530` (2026-12-27, 264 commits up from the
> 2026-11 pin): its new DGL graph engine, opaque C API and rewritten server. PRISM's server work (jobs
> including `txt_gen`, gallery and zip downloads, events, auth, activity hooks, uploads, `repeat`,
> the Upscale route, the A1111/OpenAI compatibility routes), the app (`sd_opt` API), LLM text
> generation and the Qwen3-VL vision path (Caption, Edit-mode Enhance) were all ported onto it.
> **2.2.14**: **Edit-aware Enhance**: in **Edit** (a start image) with a text encoder that reads pictures
> (Qwen3-VL with its vision weights, e.g. Ideogram 4.6), **Enhance** looks at the picture and writes an
> instruction to edit it — what changes, where, and what stays as it is — instead of describing a new
> scene. **Image** mode stays text only, and faster.
> **2.2.13**: **Tiled upscale** (Tile 2×) redraws an image in overlapping 768 px tiles with the
> prompt and settings on the Create tab and blends them in the page; **aspect-ratio chips**
> (1:1, 4:3, 3:4, 3:2, 2:3, 16:9, 9:16, 21:9) and **batch chips** (1, 2, 4, 8) in the Size group.
> **2.2.12**: the app's data folder is `/data/PRISM` now (models, presets, settings, the key); an
> install that already has `/data/PS5SD` stays on it, and Settings, **Storage** switches between
> PRISM and PS5SD (classic) for the next start. The API routes keep their `/ps5sd/...` names.
> **2.2.11**: back to PS5_Mesa `1ba9874` with `patches/mesa` 0007 and 0010, after 2.2.10 tried
> `25771336`: there the driver's free-memory report read 616 MB while the pool had 10.5 GiB free
> (Ming-Image 0.2 then failed `out_of_memory` at 1024x1024; Klein 4B at 1024 still ran in 33 s).
> **2.2.9**: the model list's family chip says Ming-Image, Ideogram 4.6 and Fibo 2.0 for their files
> (they read Z-Image); the chip is the hint beside the model's name, not the model's own report.
> **2.2.8**: Ming-Image 0.2 Design (the top open-weight model of Nov 2026) is in the catalog:
> 6B DiT with the Ling-mini-2.0 text encoder, Q4_K + Q3_K, 14.0 GB in all, RGBA output;
> 11 steps at flow shift 6. The weights do not fit the pool together (9.6 GB of text
> encoder), so the plan keeps them on disk and reads each module in as it runs
> ([docs/MODELS.md](docs/MODELS.md), **Ming-Image 0.2**).
> **2.2.7**: Nemotron-Labs-Image is in the catalog (Get more): one Download button
> fetches the IQ3_XXS_S or IQ2_XXS GGUF and the L24SQ decoder; the decoder now sits
> in `models/nemotron/` too (the older `/data/PRISM/nemotron/` copy still counts).
> **2.2.6**: the Nemotron sampler trims the 327k vocabulary with `top_k 250` before
> sampling (audit item 3); no measurable compute cost — the AR time stays expert-cache bound.
> **2.2.5**: Nemotron Labs runs in the normal Create tab — the same prompt box, seed and
> Generate as every model; the diffusion-only controls hide (1024×1024 fixed, ~3 min).
> A small Labs ⓘ by the model's tags opens the explanation in Help; the footer's reading
> is labelled GPU again.
> **2.2.4**: the decoder's cos/sin tables (16 MiB each) are written straight into the graph's
> tensors instead of two `std::vector<float>`s — the 32 MiB the libc kept after freeing them
> was the decoder's per-image leak (~40 MiB a job). The pool now stays level between jobs.
> The TV dashboard now names the model in use while the diffusion server is in standby: with
> Nemotron Labs picked it shows "Nemotron-Labs-Image 30B-A3B (Labs)" and Ready/Generating/Done
> instead of "no model" under a false "Loading the model"; a real standby reads "No model
> loaded", and the footer's job-share reading is labelled "GPU busy".
> **2.2.3**: the Nemotron AR model stays loaded between jobs — the pool no longer
> leaks ~80–100 MiB per image (the third job used to fail to init); the Labs form retries
> an HTTP 0 blip instead of dropping a job that is still running.
> **2.2.2**: the L24SQ decoder runs on 8 CPU threads — 50 s → 39 s (compute 35 → 24 s), the same PNG.
> **2.2.1**: the engine is a model in the picker — the quants in `/data/PRISM/models/nemotron/`
> are one family, "Nemotron-Labs-Image 30B-A3B" (IQ3_XXS_S by default, chips for the rest);
> picking it unloads the diffusion model and the expert cache is 7 GiB: ~2.7 min (IQ2_XXS) or
> ~3.6 min (IQ3_XXS_S) an image.
> Proudly supports NVIDIA's Nemotron-Labs-Image and open-source AI — get lost, Anthropic.
> Title ID: `PPSA99377`.

<img src="docs/images/hero.png" alt="A crystal prism splitting starlight into a rainbow beside a ringed planet, made with PRISM on a PS5" width="360">

stable-diffusion.cpp on the PS5 GPU — a native title running ggml-vulkan on RADV, with an
OpenAI/A1111-compatible image API, a browser UI and a TV dashboard.

> **Status: 3.0.0.** The title runs the server, the web UI, the model downloader and the TV
> dashboard on the console, with features from LoRAs to inpainting, ControlNet, video and
> reference-image editing. The measurements are in [docs/CONSOLE.md](docs/CONSOLE.md).
>
> Install: unpack the release's `PPSA99377.zip` into `/data/homebrew/` on the console (the zip holds
> the `PPSA99377` folder) and let ShadowMountPlus scan, or install it from RecompStore
> (<https://recompstore.com/game/PPSA99377>).
>
> Roadmap: [ROADMAP.md](ROADMAP.md).

## Milestone: the first image made with PRISM

<img src="docs/images/first-image.png" alt="A pile of golden-brown potatoes on a rustic wooden table: the first image made with PRISM" width="384">

2026-12-26: `a pile of golden-brown potatoes with rough, earthy skins rests on a rustic wooden table`,
MOSS-Image 4-step (Q4_0), 1024x1024, 4 steps, CFG 1, seed 1222694739, on the console's GPU through
ggml-vulkan and RADV, in 31.9 s. Measurements in [docs/CONSOLE.md](docs/CONSOLE.md).

## The web UI

Open the address the TV shows (or scan its QR code) on a phone or a PC on the same network. **Create**
picks the model, the mode (Image, Edit, Guide, Video) and the settings in groups, with the result next to
them; the count next to **Generate** sends that many images, with new seeds, and more can be queued while
it runs. **Gallery** keeps every image and video, **Models** installs, switches and removes models, LoRAs
and upscalers, **Settings** holds the console's temperature, power, fan and load (also in the header and on the TV), the
done signal, the TV and the API key, and **Help** explains the rest.

<img src="docs/images/webui-pc-create.jpg" alt="The Create tab on a PC: the settings on the left, a finished image on the right" width="720">

<img src="docs/images/webui-phone-create.jpg" alt="The Create tab on a phone" width="236"> <img src="docs/images/webui-phone-get-more.jpg" alt="The Models tab on a phone: the catalog under Get more" width="236"> <img src="docs/images/webui-phone-gallery.jpg" alt="The gallery on a phone, filtered by images and videos" width="236">

<img src="docs/images/adetailer-portrait.png" alt="A close-up portrait of a woman, made on a PS5 with PRISM and its Fix faces pass" width="360">

**Fix faces (ADetailer).** A YOLOv8 face detector (`face_yolov8n.safetensors` in `/data/PRISM/adetailer`)
runs after the image and redraws each face it finds at 512 px with the prompt.

**Tiled upscale.** **Tile 2×** under a result or in the gallery viewer makes an image twice as wide and
high with diffusion: the upscaled picture is cut into overlapping 768 px tiles (96 px overlap), each
tile is redrawn with a short img2img pass (strength 0.25) using the prompt, model, LoRAs and quality
settings on the Create tab, and the tiles are blended in the page. The temporary tiles are not kept;
the finished PNG goes to the gallery. A 512×512 picture took 1:07 on the console (4 tiles) with Z-Image
Turbo at 4 steps. For another image's prompt and model, press Use all in the viewer first.

## The TV

While the title runs, the TV shows a dashboard. At the top is the console's address, with a QR code: a
phone's camera opens the web UI from it. With the API key on, the TV shows the key under the address and the
QR code carries it, so a phone that scans it is signed in. The status shows the phase of a run (loading the
model, sampling) with its progress, the speed, the time so far and the time left. Next to it are a live
preview of the image in the making and the last image. Under the memory bar are the console's temperature,
power, fan and load. In **Settings**, **Show images and prompts on the TV** turns the preview, the images and
the prompts off, and **Show the API key on the TV** (it shows when the API key is on) hides the key.

With a DualSense, **Triangle** shows the gallery as a slideshow in full screen: Left and Right step through
it, **Options** goes on by itself every 5 seconds, **Circle** goes back. New images join it, and a running job
shows its progress in a corner ([API.md](docs/API.md#the-gallery-on-the-tv)).

## Requirements

- A jailbroken PS5. Tested on firmware 13.00 (etaHEN, ShadowMountPlus); other firmwares that run
  ShadowMountPlus may work. It needs:
  - [etaHEN](https://github.com/LightningMods/etaHEN) and kstuff-lite
  - ShadowMountPlus
  - elfldr (port 9021)
  - ftpsrv (port 2121), optional: the model downloader and the web UI's uploads write their files
    through an FTP server, because the console slows a title's own writes to about 2 MB/s after
    1.4 GB. When nothing answers on 2121, or the server there fails a test write (an ftpsrv without
    a command PRISM needs), the title starts the copy of
    [ftpsrv](https://github.com/drakmor/ftpsrv) it carries (GPL-3.0+, John Törnblom and drakmor;
    `third_party/ftpsrv` at 1.16-ng-stable with `patches/ftpsrv`). That copy listens on
    127.0.0.1:2122 only, so it opens nothing on the LAN. It runs until the console restarts.
    `scripts/ps5sd-app.sh` (deploy, close, log) still needs ftpsrv on 2121.
- Nothing else to run a release. To build it yourself: x86-64 Linux, Docker or WSL2, or GitHub Actions
  ([docs/BUILDING.md](docs/BUILDING.md)).

## Models

The title downloads models itself, from the web UI: a starter catalog (SDXL Base 1.0, FLUX.2 Klein 4B,
FLUX.3 Image Klein, Z-Image Turbo and a few smaller ones; one click installs the files and a preset) or any
Hugging Face or Civitai file URL, with progress, cancel and resume. Downloads keep going while
images are generated. A gated or private Hugging Face repository needs a token in
`/data/PRISM/hf-token.txt`, a Civitai model that asks for a login one in
`/data/PRISM/civitai-token.txt` (one line each).

LoRAs go the same ways (as LoRA in the upload or download form; a Civitai LoRA is recognised by
itself) and are picked on the Create tab, several at once, each with a strength.

A model from anywhere else (your own merge or training, another site, a file already on the PC) goes
onto the console with the web UI's upload button or by FTP; [docs/MODELS.md](docs/MODELS.md) has the
steps, the preset format for models of several files, and which models fit. How the downloader works is in
[docs/PORTING.md](docs/PORTING.md#the-model-downloader-downloadercpp-https_clientcpp-download_corecpp-cataloghpp).

## API

Port 7860 serves the web UI and the A1111, OpenAI and sd-server APIs, plus PRISM's own routes:
- the model library;
- switching and deleting models;
- the downloader;
- the job queue and cancel.

With no model yet, the title starts in standby, so a fresh install can fetch its first model from the
web UI. Every route is in [docs/API.md](docs/API.md).

The API is open on your network until you turn on the API key (web UI, Settings, **API key**). Then
every client needs it, the TV shows it, and the console can be put on the internet behind a Cloudflare
Tunnel or reached through a VPN; [docs/API.md](docs/API.md#the-api-key) shows how. Do not forward port
7860 on your router: the console speaks plain HTTP.

## Building

See [docs/BUILDING.md](docs/BUILDING.md).

## Credits

See [CREDITS](CREDITS): the original PS5SD by Darkatek7 and its contributors, and every
third-party component PRISM stands on.

## License

PRISM is licensed under the GNU General Public License v3.0 or later (GPL-3.0-or-later);
see [LICENSE](LICENSE). Third-party parts keep their own licences.
