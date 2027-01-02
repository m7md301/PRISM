# sd.cpp upgrade 2027-01 — work-in-progress handoff

Goal: move `third_party/stable-diffusion.cpp` from `32d516c` (2026-11-11) to `400a530`
(2026-12-27): 264 commits.

## STATE — 2027-01-01 ~22:50 — rebase LANDED on 400a530 (commit bb9f65a)

The rebase is finished: `upg/sdcpp-2027-01` = 400a530 + one commit `bb9f65a` ("stack: all
sdcpp patches on 32d516c") = our stack re-founded on the new upstream. Work continues in the
same worktree `/home/admin/.openclaw/workspace/projects/_wt/sdcpp-upg`.

### What was resolved in the end (all in bb9f65a)

- took upstream (dropped old code): `src/model/diffusion/model.hpp` (no more `RefImageParams`
  presets — upstream configures ref images through DGL options now),
  `src/model/diffusion/ideogram4.hpp` + `src/model/integrations/ideogram4.cpp` (upstream has
  its own Ideogram 4.6, incl. `split_qkv` / `has_reference_projection` / `ideogram4_6_edit`
  edit_prompt in `src/api/generation_image.cpp`; vision now auto-enabled when
  `text_encoders.llm.visual.*` tensors load from `--llm_vision` — see
  `src/conditioning/llm_conditioner.cpp` ~line 100, so patches 0100/0110/0111 are absorbed),
  `examples/server/*` (upstream rewrote the server: routes_sdcpp has capabilities/img_gen/
  vid_gen/jobs, auth has api_keys; WE STILL HAVE TO PORT our extras — gallery/events/zip/
  hooks/uploads/txt_gen/... — our old files are in the tree as added files: auth.cpp,
  events.cpp, gallery.cpp, zip_stream.*, server_hooks.*, api_error.*, server_activity.h, but
  upstream CMakeLists does not compile them yet and they are still the OLD code).
- deleted because upstream deleted: `src/pipeline/diffusion_engine.cpp`, `src/pipeline/image.cpp`,
  `src/stable-diffusion.cpp` (their content now lives in src/api/*, src/dgl/*, src/runtime/*).
  Note: our hires control-image resize (0082) and ideogram4.6 prompt wrapper (0094) are
  covered upstream (generation_hires.cpp / generation_image.cpp:272 `ideogram4_6_edit`).
- `include/stable-diffusion.h`: upstream's new API + our LLM block appended after
  `sd_version(void)` (images now `const sd_tensor_t* const*` U8 [C,H,W] tensors; NO
  `sd_image_t` exists in the new API at all — 0099/0111 need rework).
- `src/conditioning/llm_conditioner.cpp`: upstream file + our `raw` branch in the ideogram4
  branch (line ~1184) + ideogram4.6 max_length 2048 is upstream already.
- core PS5 bits kept: execution_engine/ggml_runner retry-segments, util.cpp affinity,
  model_loader.cpp single-reader loader, model_loader_files.cpp stamp fallback,
  name_conversion.cpp unordered_set, weights/memory_budget.cpp PS5 RAM, tokenizers/*,
  model/te/llm.hpp (logits + kv-cache additions), llm_generate.cpp/h (STILL OLD ENGINE —
  does not compile: uses StableDiffusionGGML, sd->cond_stage_model, ExecutionScope...).
- `examples/common/common.cpp`: image URLs (0095) kept.

### PROGRESS 2027-01-01 23:02 — LIBRARY COMPILES (Debug)

- `libstable-diffusion.a` built OK at `-DCMAKE_BUILD_TYPE=Debug -j3` in `/tmp/sdbuild-dbg`
  (300 objects, ~25 min at -j3; -j4+ gets killed by the RAM budget).
- Fixes made to get there:
  - `include/stable-diffusion.h`: LLM block `images` is now `const sd_tensor_t* const*`
    (no `sd_image_t` exists in the new API).
  - `src/name_conversion.cpp` ~2033: the auto-merged if-chain had lost
    `|| sd_version_is_minimax_h3(version)) {` (syntax error) — restored.
  - `src/llm_generate.cpp` RENAMED to `src/llm_generate.cpp.disabled` (it does not compile:
    old engine) so the rest of the build could proceed; `src/llm_generate.h` is still there.
- NEXT: build `examples/server` (upstream's new server) — running now in /tmp/sdbuild-dbg;
  then port our server extras (sd_server entry, gallery, events, ...) and then rewrite
  llm_generate.cpp on the new engine.

### PROGRESS 2027-01-01 23:25 (automation run)

Commits on `upg/sdcpp-2027-01` (worktree /home/admin/.openclaw/workspace/projects/_wt/sdcpp-upg):
`90039a0` lib+examples compile (Debug); `e991941` sd_server()/sd_server_terminate() +
SD_SERVER_LIBRARY + SD_SERVER_EMBED_INDEX; `59132c2` server extras (zip_stream, api_error,
events, server_hooks, auth compile on the new server; generation_metadata.[hc]pp restored from
the old stack; gallery.cpp restored but NOT in the build).

Build dir `/tmp/sdbuild-dbg`: cmake now has `-DSD_SERVER_LIBRARY=ON`, target `sd-server-lib`
links OK (examples/server/libsd-server-lib.a). Always -j2/-j3 only.

State of the server-extras port (files in examples/server/):
- COMPILES: zip_stream.cpp/.h, api_error.cpp/.h, events.cpp/.h (job_summary/job_end adapted:
  `job_prompt()` local helper; repeat fields removed for now), server_hooks.cpp/.h +
  server_activity.h (width/height via get_requested_width()>0?:512, steps via
  sample_steps.value_or(0)), auth.cpp/.h.
- NOT IN BUILD YET: gallery.cpp/.h. Compile errors to fix (gallery.cpp needs from us):
  1. `PromptTemplate` struct + `preset_name_now()` + `cancel_generation(rt)` were in our old
     runtime.h — re-add to the new runtime.h (see `git show ad0da08:examples/server/runtime.h`).
  2. `sd_image_t` → the new type is `SDImage` (examples/common/resource_owners.hpp: width,
     height, channel, data, storage). `images[i]` returns SDImage&; use `const SDImage&`.
  3. `async_job_prompt(job)` — our old async_jobs helper; either add `static` helper in
     gallery.cpp (like events.cpp's job_prompt) or re-add to async_jobs.
  4. check `images.generation_info(i)` schema vs `generation_info_to_image_metadata` (old keys
     sampling/sample_steps...) — may need adapting to the new generation info JSON.
- Still fully TO PORT (old stack files are not in the new tree yet):
  * routing: `register_ps5sd_endpoints` (gallery.cpp) and `register_event_endpoints`
    (events.cpp) are NOT called from the new main.cpp yet (new main.cpp registers only
    index/media/openai/sdapi/sdcpp/dgl/models; `register_ps5sd_endpoints` is declared in old
    routes.h — add decls there).
  * `auth.cpp`: `install_request_guard` is not called from the new main.cpp either (new server
    has its own api_keys in server_access.cpp; PRISM's web UI needs the cookie login
    /ps5sd/v1/auth/login etc. — port the guard hooks: old main.cpp line ~270
    `svr.set_pre_request_handler(...)` and `set_post_routing_handler`).
  * runtime.h/.cpp additions: PromptTemplate, preset_name_now, request_is_temporary,
    parse_prompt_template, apply_preset_extras, request_defaults, sd_server_set_request_defaults,
    sd_server_set_preset_extras, cancel_generation, sd_server_set_model_state (events),
    sd_server_jobs_pending, model state/status (ServerModels.status etc. — the new ServerModels
    is different: see model_catalog.h).
  * main.cpp: our sd_server extras beyond what was done: `--standby`, `sd_server_load()`,
    ModelSlot, activity hooks calls in generation paths, `register_ps5sd_endpoints` +
    `register_event_endpoints` calls, `sd_server_set_api_key`.
  * routes_sdcpp.cpp: our +279 lines (txt_gen route, upscale? ours had /sdcpp/v1/upscale,
    pending count, etc.) — compare `git show ad0da08:examples/server/routes_sdcpp.cpp`.
  * routes_sdapi.cpp (+57), routes_openai.cpp (+53): small changes to port.
  * async_jobs.cpp/.h: our +469 lines (TxtGen kind, repeat fields, job prompt, pending count,
    etc.) — merge into the new async_jobs (has new Dgl/DglDownload kinds + model selection).
  * model_catalog.h/.cpp (+5/+20): our changes.
  * ps5/app: not started (gen_args.cpp/main.cpp to the new sd_opt API; expects sd_server_load,
    sd_server_set_*, sd_activity_* etc.).
  * llm_generate rewrite (biggest single item, still `src/llm_generate.cpp.disabled`).

### PROGRESS 2027-01-01 23:30 (automation run 2) — commit db50116

- `gallery.cpp` now COMPILES on the new server (in the build): `const SDImage&` instead of
  `sd_image_t`, local `job_prompt()` helper (twice: events.cpp + gallery.cpp), jobs list uses it.
- `runtime.h/.cpp` PS5SD additions ported to the new optional/string SDGenerationParams:
  `PromptTemplate`, `cancel_generation(rt)` (just sd_cancel_generation on rt.sd_ctx),
  `sd_server_set_request_defaults`/`request_defaults` (sample_params.sample_steps/
  guidance.txt_cfg/sample_method/scheduler strings, width/height, clip_skip),
  `sd_server_set_preset_extras`/`apply_preset_extras`/`preset_name_now`,
  `request_is_temporary`, `parse_prompt_template`; ImgGenJobRequest/VidGenJobRequest got
  `temporary` + `prompt_template`.
- `main.cpp`: `install_request_guard(svr)` called before routes; `register_ps5sd_endpoints` +
  `register_event_endpoints` added after register_model_endpoints (auth.h/events.h included).
- `generation_metadata.cpp` re-added to SD_SERVER_SOURCES (old helper is self-contained);
  CMake also has ../common/generation_metadata.cpp.
- `sd-server-lib` links (examples/server/libsd-server-lib.a).

### NEXT (server, in order)

1. The new routes never call `request_defaults()`/`apply_preset_extras()`/`parse_prompt_template`
   /`temporary` yet — wire them where the old server did (old: routes_sdcpp.cpp,
   routes_sdapi.cpp, routes_openai.cpp, async_jobs.cpp — diff old stack files vs the new ones).
2. `main.cpp` extras still missing: `--standby` + `sd_server_load()` + ModelSlot (old patch
   0078), activity hooks calls (`sd_activity_job_begin/...`), `sd_server_set_api_key`,
   `sd_server_jobs_pending`, `sd_server_set_model_state`, model state events
   (`sd_events_*` calls: progress/notify/stop).
3. `routes_sdcpp.cpp` +279 old lines (txt_gen route needs LLM API; upscale route; jobs
   listing w/ prompt; repeat), `routes_sdapi.cpp` +57, `routes_openai.cpp` +53.
4. `async_jobs.cpp/.h`: merge our TxtGen kind/repeat/pending-count/prompt into the new
   Dgl/DglDownload/ServerModelSelection job model.
5. `api_error.cpp/h`: `install_error_shape(svr)` — decide if still needed with new routes.
6. `model_catalog.*` our +5/+20 lines.
7. Note: the new server has its own api-key auth in server_access.cpp (Authorization Bearer /
   X-Api-Key, --api-key-file); our auth.cpp guard adds the ps5sd cookie login + CORS + body
   limit. Check for double-auth conflicts on host test.

### PROGRESS 2027-01-01 23:35 — LLM text generation REWRITTEN (commit 0ec1998)

- `src/llm_generate.cpp` is back in the build, rewritten on the new engine:
  `api::GenerationRun` instead of StableDiffusionGGML, text encoder obtained as the
  `dgl::models::TextEncoder` resource (loaded by a tiny DGL program
  `fn main() { load_text_encoder(<literal>, <options>) }` if not loaded yet, same args as
  component_bindings), `llm_text_parts(Conditioner*, void**, void**)` added in
  llm_conditioner.h/.cpp to reach LLMEmbedder's llm+tokenizer, Anima/LTXAV/LLaDA via
  dynamic_cast; `own_output_head()/tied_output_head()/kv_cache_*` as before; cancellation via
  `engine.cancellation`; progress via `engine.execution.callbacks.progress`
  (stage "writing", unit "tokens").
- **images (Qwen3-VL vision path) NOT ported yet** — `sd_llm_generate` with image_count > 0
  returns SD_LLM_UNSUPPORTED ("images are not supported by this engine port yet"); the old
  code used sd::ops::interpolate which is now ops::interpolate_tensor(sd_tensor_t, ...).
- `src/llm_generate.cpp.disabled` (old file) still in the tree for reference — delete later.
- `sd_llm_generate_params_t.images` is now `const sd_tensor_t* const*` (U8 [C,W,H]).
- api.cpp has sd_llm_generate_params_init/sd_llm_status_name/sd_llm_generate_supported/
  sd_llm_generate/sd_llm_result_free.
- `sd-server-lib` and `stable-diffusion` rebuild clean with it.

### NEXT

1. Server: async_jobs TxtGen kind + `POST /sdcpp/v1/txt_gen` route (old routes_sdcpp.cpp diff),
   txt_gen limits in capabilities, jobs list prompt (async_job_prompt is now local job_prompt
   in events.cpp/gallery.cpp), repeat for img_gen.
2. Server: main.cpp extras — sd_server_load/standby/ModelSlot, activity hooks
   (sd_activity_job_begin etc. from server_hooks.h), sd_server_set_api_key,
   sd_server_jobs_pending, sd_server_set_model_state, sd_events_progress/notify/stop calls,
   wire request_defaults()/apply_preset_extras()/parse_prompt_template()/temporary into the
   new routes (sdcpp/sdapi/openai/async_jobs).
3. routes_sdapi.cpp +57 / routes_openai.cpp +53 old additions.
4. ps5/app: migrate gen_args.cpp/main.cpp to sd_opt API (sd_ctx_opt_create etc.), link the
   server-lib hooks (sd_server_* symbols from old main.cpp).
5. Host smoke test of sd-server (Debug build /tmp/sdbuild-dbg/bin/sd-server), then release build.

### PROGRESS 2027-01-01 23:45 — txt_gen job + route (commit 020f15c)

- `examples/server/async_jobs.h/.cpp`: `AsyncJobKind::TxtGen` (+"txt_gen"), `TxtGenImage`/
  `TxtGenJobRequest`/`k_txt_gen_max_*`, job fields `txt_gen` + result_text/result_tokens/
  result_prompt_tokens/result_ms/result_finish_reason, `execute_txt_gen_job(rt, job, code,
  message)` (uses JobProgressGuard + JobCancellationMonitor + sd_llm_generate; no activity/
  event hooks yet), worker branch + Completed result JSON `result: {text, tokens, prompt_tokens,
  ms, finish_reason}` (same shape as before).
- `examples/server/routes_sdcpp.cpp`: `parse_txt_gen_request()` (image field refused for now),
  route `POST /sdcpp/v1/txt_gen` (422 llm_unavailable via sd_llm_generate_supported + instruct),
  capabilities `text_generation` block (computed per call from sd_llm_generate_supported).
- `api_error.h` included in routes_sdcpp.cpp for send_api_error.
- builds: sd-server-lib OK (Debug, /tmp/sdbuild-dbg).

### NEXT (server)

1. main.cpp extras: sd_server_load()/--standby/ModelSlot (old patch 0078), activity hooks calls
   (sd_activity_job_begin/end/progress/preview in img/vid/txt paths + sd_server_* setters),
   sd_server_set_api_key, sd_server_jobs_pending, sd_server_set_model_state, sd_events_* calls
   (progress/notify/stop from async_jobs / routes), install_error_shape(svr).
2. Wire request_defaults()/apply_preset_extras()/parse_prompt_template()/request_is_temporary()
   into the new routes (sdcpp/sdapi/openai/async_jobs) — currently defined but unused.
3. routes_sdapi.cpp +57 / routes_openai.cpp +53 old additions; repeat for img_gen (repeat_total
   etc., removed from events.cpp/gallery.cpp for now).
4. ps5/app migration: gen_args.cpp (to_params), main.cpp 875-898 → sd_opt API; sd_server_load,
   sd_server_set_request_defaults, sd_server_set_preset_extras, sd_server_set_model_state,
   sd_server_set_api_key, sd_server_jobs_pending, sd_server_failure_log_* (server_hooks.h).
5. Vision (Qwen3-VL image-to-text): port the old image branch of llm_generate (interpolate_tensor).

### PROGRESS 2027-01-01 23:58 (commits 99b3bbe, 6bd2620)

- `main.cpp`: `sd_server_load()` (parse args -> SDContextParams/SDGenerationParams -> build
  ServerModelSelection per mode -> `set_current_model(IMG_GEN, else VID_GEN)`), `--standby`
  NOT supported yet (warns + returns 1: no unload path found on the new engine),
  `sd_server_jobs_pending()` via `g_serving_runtime` + `count_pending_jobs`.
- `request_defaults(runtime)` replaces `*runtime.default_gen_params` in routes_sdapi (1),
  routes_openai (2), routes_sdcpp parse_img/parse_vid (2); `apply_preset_extras(runtime,
  request.gen_params)` added before every `resolve_and_validate` in those 5 paths;
  `parse_prompt_template(body, request.prompt_template)` + `request_is_temporary(body)` in
  parse_img_gen_request/parse_vid_gen_request.
- builds OK (Debug sd-server-lib).
- Still missing (server): activity hooks (sd_activity_job_* calls in img/vid/txt paths +
  server_hooks ActivityJob use), sd_events_progress/notify/stop calls, install_error_shape,
  repeat for img_gen, routes_sdapi/routes_openai old extras (+57/+53 — sdapi 444 area may have
  other old bits like adetailer, default sizes, openapi), model_catalog old bits,
  auth `install_request_guard` interplay with new api keys.

### PROGRESS 2027-01-02 00:05 (commit 7fead25)

- `async_jobs.cpp`: ActivityJob("img_gen"/"vid_gen") around the generation (begin() inside the
  sd_ctx lock after prepare_native_job, finish() with saved paths / failure reason), images and
  videos are saved to `--output-dir` again via gallery.cpp `save_output_images` /
  `save_output_video` (the new upstream server never saved to output_dir — PRISM's gallery
  needs it), `sd_activity_job_begin("txt_gen", ...)` + `sd_activity_job_end(...)`,
  `sd_events_notify()` at start and after each job completes; `async_jobs.cpp` now includes
  common/generation_metadata.h, gallery.h, server_activity.h, events.h.
- `routes_sdcpp.cpp`: sd_events_notify() after queue push (submit + txt_gen), includes events.h.
- `main.cpp`: install_error_shape(svr) after install_request_guard, includes api_error.h.
- Both targets build: `sd-server-lib` and the plain `sd-server` exe (Debug, /tmp/sdbuild-dbg).

### NEXT

1. ps5/app migration to the new sd_opt C API (`gen_args.cpp` to_params / `main.cpp` 875-898 /
   tests): this is the big remaining piece before a PS5 build. See what the app actually calls:
   `sd_ctx_params_t`, `sd_img_gen_params_t`, `generate_image`, `sd_img_gen_params_to_str`,
   `sd_ctx_params_to_str` — all gone; map to sd_ctx_opt_create/sd_opt_set_*/sd_generate_image +
   sd_ctx_set_progress_callback etc. (grep ps5/app for sd_* calls to get the list).
2. Then: PS5 build (scripts/build-app.sh), host smoke test of sd-server (Debug exe can run:
   `bin/sd-server --model <gguf/safetensors> --listen-port 7860`), and Release rebuild.
3. Then: cleanup (delete src/llm_generate.cpp.disabled), regenerate patches/sdcpp/* or note
   the new stack, docs/api.md updates.
4. Optional leftovers: repeat for img_gen, sdapi/openai old extras, standby/unload, LLM vision
   images, events/activity coverage of synchronous sdapi/openai paths (ActivityJob calls in
   routes_sdapi 612 / routes_openai 231 old).

### PROGRESS 2027-01-02 00:20 — ps5/app migrated + first host smoke test GREEN

- ps5/app (branch `upg/sdcpp-2027-01` in the app repo too, commit c19863b):
  `GenOptions` now keeps `sample_method`/`scheduler` as strings (sd.cpp names; the enums left
  the public header), new `make_ctx_opt()`/`make_gen_opt()` build sd_ctx_opt/sd_img_gen_opt via
  sd_opt_set_* (keys: model_path, diffusion_model_path, vae_path, taesd_path, clip_l_path,
  t5xxl_path, llm_path, backend, flash_attn_mode, auto_fit=false, enable_mmap=false, n_threads,
  prompt, negative_prompt, width, height, seed, sample.steps, sample.guidance.txt_cfg,
  sample.method, sample.scheduler, vae_tiling.enabled); `generate_once()` uses sd_ctx_create +
  sd_generate_image + sd_result_get_image (tensor U8 [C,W,H]) + sd_result_free; the global
  sd_set_progress_callback is gone -> `sd_ctx_set_progress_callback(ctx, on_generation_progress)`
  with an adapter from sd_generation_progress_t(stage "sampling") to on_progress.
  tests/test_gen_args.cpp rewritten to check GenOptions fields + opts created.
- server (worktree commit 92dd79c): job_progress_callback bridges sampling steps to
  sd_activity_progress + sd_events_progress; update_job_preview calls sd_activity_preview
  (frame.channel==3); sd_log_cb calls sd_server_failure_log_add.
- **host test**: test_gen_args built by hand against /tmp/sdbuild-dbg lib -> "ok (0 failures)".
- **host smoke test of the rebuilt sd-server (Debug, no model)**: `--version`/`--help` work;
  listening on 127.0.0.1:18368 served: GET /sdcpp/v1/capabilities (full JSON incl.
  text_generation with limits/defaults and reason "model_path or diffusion_model_path is
  required"), GET /ps5sd/v1/jobs {"jobs":[]}, GET /ps5sd/v1/gallery [], GET /ps5sd/v1/auth
  {"authenticated":true,"required":false}, GET / text, POST /sdcpp/v1/txt_gen ->
  {"error":{"code":"llm_unavailable","message":"no model is loaded"}} (error shape OK).
- Next: real model test on host is not possible (no weights on the VPS, 8 GB RAM) — next is
  the PS5 title build (CI build.yml) with the submodule pointed at the upg branch, then console
  test when the user is home. Also: push the branches (worktree branch is in the submodule
  checkout; needs a fork remote/commit there to be pushed), docs/api.md, cleanup.

### PROGRESS 2027-01-02 00:35 — pushed, CI running; ggml patches re-based

- ps5/app repo branch `upg/sdcpp-2027-01` pushed to origin (m7md301/PRISM repo):
  * commit c19863b: app sd_opt migration
  * commit fe4d8ef: submodule gitlink -> 400a530; patches/sdcpp is now ONE patch
    `0001-ps5-2027-01-stack.patch` (git diff 400a530..worktree HEAD, 6592 lines, applied clean in a
    scratch worktree); docs/PORTING.md pin line updated.
  * commit (next): ggml patches adapted to new ggml 1b15aef —
    0001-ps5-no-fork-backtrace.patch: context line `#endif // defined(_MSC_VER) && !defined(__clang__)`;
    0003-ps5-vulkan-large-matmul-tiles.patch: adapted to new create_mm_pipelines signature
    (+create_aligned_k_tail param; loop over `configs`) and the new AMD gate
    `ggml_vk_amd_large_tile_supported(...)` wrapped in `#if defined(__PROSPERO__) ... = true`.
    0002-ps5-thread-affinity-and-priority.patch unchanged (still applies).
- CI run 53200594585 failed at host job "Apply the patches" (ggml 0001 didn't apply) -> fixed above.
- CI run 53201121193 in progress for the fixed push (title + host).
- local worktree HEAD: 92dd79c (after cleanup commit dropping llm_generate.cpp.disabled).

### STATE 2027-01-02 01:50 — TITLE BUILDS in CI; console run found `--standby` (fixed, CI run 5)

Sequence of CI runs on branch `upg/sdcpp-2027-01` (push -> GitHub Actions, group cancels in-flight
runs of the same ref, so do not push while a title build is in flight unless needed):
- 53200594585: host failed (ggml 0001 context) — fixed ggml patch 0001 + 0003 for ggml 1b15aef.
- 53201121193: host failed openapi check — added 15 new upstream routes to ps5/app/openapi.json,
  dropped /sdcpp/v1/upscale. title failed link: vkCreateInstance & co. undefined on PS5 (new
  src/core/vulkan/bf16.cpp calls Vulkan entry points directly; RADV is an ICD) — patched bf16.cpp
  (#if __PROSPERO__ vkGetInstanceProcAddr lookups).
- 53202805850: title failed: TLS init symbol _ZTHN12SDHttpServer21close_after_response_E —
  SDHttpServer::close_after_response made out-of-line (server_access.h/.cpp).
- 53207285591: **title SUCCESS** (artifact ps5sd-title downloaded to /tmp/title-art, 26 files,
  188 MiB). host failed at Tests: tests/test_sd_plan.cpp used removed enums — fixed (string
  sampler/scheduler), committed later.
- **Deployed to console** at ~01:35 over WFM 8888 (backup /data/ps5deploy-backups/<stamp>; uploaded
  the extracted 26 files one by one to /data/homebrew/PPSA99377 — the user advised: use WFM 8888,
  not 9021, and unzip before upload since WFM extract often fails; upload ~0.5 MiB/s, eboot 169 MiB
  took 6 min). Launched via WFM /api/launch-elf with /data/ps5tools/launch-PPSA99377.elf.
  Result: app started (screen, GPU, UI) then: `error: unknown argument: --standby` from sd_server
  parse_args -> `ps5sd: sd_server_load returned 1` -> "sakura-turbo-uncensored-kit did not load".
- Fixed: new SDSvrParams.standby + `--standby` bool option (runtime.h/.cpp) + main.cpp: after
  parse_args, standby clears ctx_params.model_path/diffusion_model_path (context created without a
  model; has_current_model false; sd_server_load(selection) brings one). Tested locally:
  `sd-server --standby --listen-port 18369` serves capabilities. Worktree commit (see git log),
  stack patch regenerated + pushed (commit "sdcpp stack patch: --standby flag" and "tests:
  test_sd_plan ...").
- **CI run 53211547137 in progress (started 01:46)** — includes --standby + test fix.
  When it succeeds: `gh run download 53211547137 -R m7md301/PRISM -n ps5sd-title -D /tmp/title-art2`
  then on the console replace ONLY the changed files (eboot.bin + docs/openapi.json at least;
  diff until changed), quit the app by uploading "1" to /data/PRISM/quit (WFM upload file), wait
  for 7860 to go down, launch /data/ps5tools/launch-PPSA99377.elf via WFM /api/launch-elf, then
  check http://100.67.205.82:7860/ps5sd/v1/app/info and /data/PRISM/app.log.
- Helper: /tmp/wfm_deploy_title.py shows the WFM upload flow (imports projects/ps5deploy/ps5deploy.py).
- The user is asleep; console is ON and handed over ("الجهة صارت عليك"). Launches/switches are
  allowed now. Do not touch the console if it goes offline (then wait for the user).

### STATE 2027-01-02 02:40 — v3.0.0: full port done, CI run 7 building

- Version decided by the user: **3.0.0** (`version.hpp`, `contentVersion 04.000.000`, README).
- CI run 6 (53212274037): title SUCCESS (v3.0.0), host failed at tests/llm_text — the
  think-block string in chat_prompt was mangled (missing `<`/`>` around think/response; the
  literal had gone through a sanitizer). Fixed in src/llm_generate.cpp (commit 5b81708) and
  checked equal to the test's literal.
- Ported the rest (worktree commit 5b81708; what CI run 7 tests):
  * llm_generate Qwen3-VL image path (sd_tensor_t U8 [C,W,H] via api::image_view ->
    sd_image_to_tensor -> ops::interpolate -> encode_image_outputs -> compute_logits_cached
    with embeds/grids); txt_gen `image` decoded again in routes_sdcpp; async_jobs builds
    image tensors (image_tensor()).
  * POST /sdcpp/v1/upscale on the new API (sd_upscaler_opt_create/sd_upscaler_create/
    sd_upscale/sd_result_get_image; saves to --output-dir; UpscaleActivity hooks);
    capabilities: upscalers[].image_upscale + top-level upscale (UpscalerEntry.image_upscale
    from sd_upscaler_probe_scale), limits.max_repeat, features.adetailer; parse_img_gen_request
    reads `adetailer`.
  * repeat for img_gen (routes_sdcpp submit + async_jobs loop/seeds/saved list + job JSON
    `repeat` + events repeat fields); OOM one-more-try (run_once_more_after) on img/vid jobs.
  * routes_sdapi + routes_openai: ActivityJob, save_output_images, sd_activity_preview,
    api_error shapes, app_compat_route hooks (sd-models / options / models).
  * sd_server_load --standby implemented: sd_dgl_ctx_unload_models + clear_current_model
    (model_catalog.h/.cpp) so the routes answer 503 standby; the app calls it for "no model".
  * openapi.json: /sdcpp/v1/upscale restored (111-line path block from 3b002ad).
  * patches/sdcpp/0001-ps5-2027-01-stack.patch regenerated (7651 lines) — applies clean on
    400a530 (git apply --check OK).
- Host smoke test (Debug /tmp/sdbuild-dbg, --standby --listen-port 18370): capabilities has
  limits.max_repeat=100000, upscale=false (no models), POST /sdcpp/v1/upscale -> 400
  invalid_request "image is required".
- Pushed 47a9586 -> **CI run 53217744740 (queued 02:40)**. When title succeeds: fetch artifact
  `gh run download 53217744740 -R m7md301/PRISM -n ps5sd-title -D /tmp/title-art7`, then
  deploy ONLY the changed files to /data/homebrew/PPSA99377 (same flow as before: WFM 8888),
  restart the title, check :7860 /ps5sd/v1/app/info (3.0.0) and /data/PRISM/app.log.
- Still open after that: check `sd_server_load --standby` + model switch on the console (the
  app's switch flow), ADetailer/upscale button smoke on console, then README/handoff cleanup,
  remove automation ea0af65e once verified on console.

### STATE 2027-01-02 03:30 — CI run 7 GREEN; console 1st v3.0.0 boot found `--ad-model`

- CI run 53217744740 (47a9586): **title + host success**.
- Deployed 47a9586's title to the console at 03:15-03:19: WFM upload of eboot.bin (177029164 B)
  failed first with "target file is not writable" (the old title was running), so: uploaded
  /data/PRISM/quit ("1"), waited ~20 s for the app to exit, uploaded eboot.bin (168.8 MiB,
  227 s) + docs/openapi.json, deleted nothing (quit file was consumed by the app), then
  WFM /api/launch-elf /data/ps5tools/launch-PPSA99377.elf -> {'ok': True}.
- **New WFM capability: read console files** via `GET http://100.67.205.82:8888/api/text?path=...`
  (returns the text). Used to read /data/PRISM/app.log without FTP.
- Console boot (version 3.0.0, sd.cpp 400a530): screen, GPU, app ok; then
  `error: unknown argument: --ad-model --- common.cpp:349` -> sd_server_load returned 1 ->
  `sd_server returned 1` -> "sakura-turbo-uncensored-kit did not load". So the app's load
  args include `--ad-model` (ADetailer detector), an option upstream 400a530 dropped from
  SDGenerationParams::get_options though the fields and server code are still there.
- Fixed (worktree commit 0543e9b): restored the four ADetailer CLI options in
  examples/common/common.cpp (--ad-model, --ad-prompt, --ad-negative-prompt, --extra-ad-args).
  On host the new sd-server parses the app's exact arg list (standby run and a load run that
  reaches model inspection). Patch regenerated; **CI run 53222780605 queued 03:26**.
- Next when run 8's title succeeds: quit app (upload /data/PRISM/quit), upload new eboot.bin
  (and any other changed files — compare /tmp/title-art7 with the new artifact; only eboot
  expected), relaunch, then read /data/PRISM/app.log via WFM /api/text and wait for 7860.
- App facts learned from log: logging app args; on failed model load it falls back to the
  previous good model then standby; the standby load now works (sd_server_load --standby).

### STATE 2027-01-02 04:05 — run 8 GREEN; console next landmine: fs::canonical EPERM

- CI run 53222780605 (0543e9b, ADetailer CLI options): **title + host success**.
- Deployed run 8's eboot (only file changed vs run 7) at 03:51-03:57 (quit file, upload
  168.8 MiB in 4 min, launch). Console boot: 3.0.0, model args parsed, then
  `[E] Context setup failed: filesystem error: in canonical: Operation not permitted
  ["/data/PRISM/outputs"] --- main.cpp:345` -> sd_server returned 1.
- Cause: the new upstream server calls fs::weakly_canonical/fs::canonical (throwing
  overloads) in configure_server_file_access, DGL file policy, model catalog scan, LoRA
  caches — the PS5's realpath fails (EPERM). Old stack had model_canonical() workarounds in
  refresh_lora_cache/get_lora_full_path only; the port lost those and upstream added more.
- Fix (worktree): model_catalog.h/.cpp: model_weakly_canonical() + canonical_or_normal();
  converted every canonical/weakly_canonical call in examples/server (model_catalog.cpp,
  runtime.cpp, async_jobs.cpp: has_resolved_model_parent, allowed_dgl_path,
  configure_server_file_access; routes_sdcpp.cpp media_output relative path).
- Local build OK; committed 896a42b, patch regenerated, pushed -> **CI run 53227294035 (04:07)**.
  When its title succeeds: quit app (WFM upload /data/PRISM/quit), wait ~15s, upload the new
  eboot.bin to /data/homebrew/PPSA99377, relaunch via WFM launch_elf
  /data/ps5tools/launch-PPSA99377.elf, then read /data/PRISM/app.log via
  `curl --compressed "http://100.67.205.82:8888/api/text?path=/data/PRISM/app.log"` and poll
  http://100.67.205.82:7860/ps5sd/v1/app/info.

### STATE 2027-01-02 04:50 — run 9 GREEN; console 3rd landmine: fs::current_path()

- CI run 53227294035 (896a42b, PS5-safe canonical): **title + host success**.
- Deployed run 9 eboot (only file changed) at 04:38-04:43 (quit file -> upload 168.8 MiB ->
  launch 04:43:31). Console log: `[E] Context setup failed: filesystem error: in current_path:
  call to pathconf failed: Invalid argument --- main.cpp:345` -> sd_server returned 1.
- Cause: DGLModelSources' ctor (examples/common/dgl_model_sources.cpp) calls
  fs::current_path()/fs::canonical; the PS5's current_path() throws (pathconf). Also
  async_jobs/routes_sdcpp call fs::current_path().
- Fix (worktree, uncommitted at time of writing):
  model_catalog: model_current_path() (fs::current_path(ec), then getcwd(), then "/");
  dgl_model_sources.cpp: current_dir()/absolute_non_throwing()/canonical_or_normal() for
  cwd_, canonical_download_root(), download_target() weak canonical; async_jobs + routes_sdcpp
  use model_current_path().
- Next: finish local build, commit 896a42b+new, regenerate stack patch, push (CI run 10),
  deploy eboot, read app.log.

### STATE 2027-01-02 05:05 — run 10 queued (current_path + absolute paths)

- After the current_path fix compiled locally (sd-server build OK; standby smoke ok), also added
  model_absolute() and converted the server's fs::absolute call sites; dgl_model_sources has
  current_dir/absolute_non_throwing/canonical_or_normal.
- Worktree commit 1a38633; stack patch regenerated (applies clean on 400a530) -> **CI run
  53232340318**.

### Console learnings so far (v3.0.0 boots, each boot hits one filesystem landmine; PS5 libc++):
1. `fs::canonical` / `fs::weakly_canonical` throw EPERM (realpath) — use model_canonical /
   model_weakly_canonical (lexically_normal + exists fallback).
2. `fs::current_path()` throws (pathconf EINVAL) — use model_current_path (ec overload,
   getcwd, "/"). DGLModelSources ctor is called at startup (configure_server_file_access).
3. `fs::absolute(relative)` calls current_path — use model_absolute.
- Upstream option gaps hit earlier: `--ad-model` family restored.
- Console WFM: read any file with `GET :8888/api/text?path=...` (curl --compressed); quit the
  app by uploading a file named `quit` to /data/PRISM; a running title locks its eboot.bin
  ("target file is not writable") until it quits; upload eboot.bin 168.8 MiB at ~0.6 MiB/s.

### STATE 2027-01-02 05:45 — run 10 deployed: no crash, but startup stalls after "Loading the model"

- CI run 53232340318 (1a38633): **title + host success**.
- Deployed run 10 eboot (only changed file) at 05:26-05:33; launched 05:33:05.
- app.log: version 3.0.0; "load --diffusion-model ... --ad-model ..." line; "[I] standby: no model";
  "status: PRISM: Loading the model: ... Q4_K_M, then the API on port 7860" — then NOTHING more
  (log 8075 bytes; stdout is line-buffered `setvbuf _IOLBF`, so it's real). 7860: TCP connects
  then resets (tailscale forward to nothing) => sd_server never reached bind/listen.
- No error line at all: either sd_server hangs between "standby: no model" and bind (stages:
  to_context_opt, create_sd_context, configure_server_file_access, initialize_server_models,
  thread starts, HTTP server, routes, bind), or sd_server_load hangs before logging.
- Suspicion: in standby sd_server() cleared only model_path/diffusion_model_path, while
  ctx_params still had --llm/--llm_vision/--vae/--ad-model (the app passes the model's args) ->
  create_sd_context() may do heavy model probing. Also complete lack of any error suggests hang.
- Fix/diagnostic (worktree, building): clear ALL model slots in standby (clear_model_paths
  made public); LOG_INFO breadcrumbs in sd_server() (context options made / context created /
  file access configured / models initialized / http server object / routes registered /
  binding / bound) and in sd_server_load() (start, args parsed, ctx locked, set_current_model
  mode + result, done).
- Next: build OK -> commit -> patch -> push (CI run 11) -> deploy eboot -> read app.log.

### STATE 2027-01-02 06:15 — run 11 breadcrumbs: the stop is inside configure_server_file_access

- Run 11 (53237333767) title: deployed 06:04-06:05 (eboot 177031916). app.log with breadcrumbs:
  "standby: no model" -> "ps5sd: server: context options made" -> "ps5sd: server: context created"
  -> nothing else (no 'Context setup failed', no exception). So sd_server dies/hangs INSIDE
  configure_server_file_access(models, svr_params, ctx_params) — before 'file access configured'.
- Not a caught exception; likely a segfault (process gone) or a blocking call.
- Worktree c51365b: LOG_INFO "ps5sd: fa: ..." after every step in configure_server_file_access
  (begin, output root, model roots count, lora/upscaler roots, embeddings, startup sources,
  dgl sources, callback set) + model_current_path logs what current_path/getcwd returned.
  Patch regenerated; **CI run 53239929241 GREEN (title+host, 06:32)**; deploying its eboot now
  (quit 06:33, upload ~4 min, launch, read the fa: lines).
- Suspects if breadcrumb lands on one of these: get_model_roots("models" relative ->
  model_absolute -> model_current_path), make_model_root weakly_canonical, DGLModelSources
  emplace (current_dir/getcwd), sd_ctx_set_file_access_callback.

### STATE 2027-01-02 06:50 — run 12 breadcrumbs: the stop is in get_model_roots -> make_model_root

- CI run 53239929241 (c51365b) GREEN. Deployed run 12 eboot 06:33-06:37.
- First launch (06:37) was aborted: the quit file from the 06:33 quit was still on disk (the
  run-11 app was hung and never consumed it) -> the new app saw it and logged "ps5sd: quit
  requested". **Lesson: after quitting, delete/verify /data/PRISM/quit before relaunching**
  (WFM delete worked).
- Relaunched 06:38:11. app.log: ... "fa: begin" -> "fa: output root /data/PRISM/outputs" ->
  stop (last bytes a partial " s"). No "fa: model roots", no exception, no current_path log.
  So the stop is inside get_model_roots(params) or the policy assignment right after:
  get_model_roots -> make_model_root("models") -> model_absolute -> model_current_path
  (fs::current_path(ec) then getcwd) -> weakly_canonical.
- Worktree 69ca485: logs inside model_current_path (before/after fs::current_path(ec), ec,
  path) and make_model_root (path, absolute, weakly_canonical ec+result). Patch regenerated;
  **CI run 53243403826 (06:47)**.
- NOTE: host run of the same binary logs through all of these fine (fa: model roots 1 ...).

### STATE 2027-01-02 07:20 — run 13 breadcrumbs: getcwd() hung inside model_current_path

- CI run 53243403826 (69ca485) GREEN title; ran 13 deployed 07:06-07:12 (quit + WFM delete of
  leftover quit; upload ok; launch 07:12:26).
- app.log breadcrumbs: "mmr: path 'models'" -> "cp: fs::current_path(ec)" ->
  "cp: ec=22 path=''" -> stop. So fs::current_path(ec) returns EINVAL + empty (fine), then
  getcwd(buffer, PATH_MAX) never returned -> **getcwd hangs on the PS5** (not canonical!).
- Fix (worktree 0770076 + log tweak): model_current_path() and dgl_model_sources current_dir()
  no longer call getcwd: if fs::current_path(ec) fails -> "/" (all the console's paths are
  absolute). Log only ec.value() (no error_code::message()).
- Pushed; final CI run 53246770540 (07:20). Next: deploy eboot -> app.log should get past
  get_model_roots: expect 'fa: model roots 1' ... 'fa: callback set' -> 'file access configured'
  -> models initialized -> routes -> binding -> listening; then sd_server_load breadcrumbs.

### STATE 2027-01-02 07:50 — RUN 15: THE SERVER IS UP on 7860 (v3.0.0); model load failed on a race

- CI run 53246770540 (0770076, no getcwd) title GREEN; deployed 07:36-07:42 (quit -> delete
  leftover quit -> upload -> launch 07:42:04).
- app.log: fa: begin/output root/model roots 1 -> lora/upscaler roots 3 -> embeddings 0 ->
  startup sources 0 -> dgl sources -> callback set -> file access configured -> models
  initialized -> http server object -> routes registered -> binding 0.0.0.0:7860 -> bound=1
  -> **listening on: http://0.0.0.0:7860**. getcwd fix worked (current_path ec=22 -> "/").
- First sd_server_load (the model) returned 1 with "sd_server_load: the server is not running":
  the app starts the server thread and calls sd_server_load immediately; new main.cpp only
  checked g_serving_runtime once (old code waited on a condvar). The app then fell back to
  standby: sd_server_load --standby -> 0; "PRISM: No model loaded: Web UI on port 7860".
- Verified from the VPS: GET /ps5sd/v1/app/info with X-API-Key (key read via WFM text of
  /data/PRISM/api-key.txt) -> {"name":"PRISM","sd_cpp":{"commit":"400a5305"},"version":"3.0.0"};
  /sdcpp/v1/capabilities OK (current_mode "", supported_modes [], text_generation false).
- Fix (worktree 57d26d6): g_serving_cv condition variable; sd_server() notifies after
  publishing g_serving_runtime; ServingEndGuard sets g_serving_ended + notify on any return;
  sd_server_load waits for (g_serving_runtime != nullptr || g_serving_ended).
  Patch regenerated; **CI run 53249848796 (07:50)**.
- Next: deploy run 16 eboot -> expect sd_server_load to wait then parse + set_current_model
  breadcrumbs ('sd_server_load: start', 'args parsed', 'ctx locked', 'set_current_model mode=..').

### STATE 2027-01-02 08:30 — run 16: model load reaches set_current_model; file-access policy denies the model

- CI run 53249848796 (57d26d6) GREEN; run 16 eboot deployed 08:17-08:22:26; launch 08:22:45.
- app.log: server up on 7860; sd_server_load: start (argc 31, standby 0) -> args parsed ->
  ctx locked -> set_current_model mode=0 -> **-> 0 'file model read denied for
  /data/PRISM/models/Sakura-Image-2.1-Turbo-Q4_K_M-3.77GiB.gguf'** (also mode=1) -> done ok=0.
  App falls back to standby (sd_server_load --standby -> 0), UI on 7860 without a model.
- Cause: the file-access policy (allowed_dgl_path) was built at startup in standby (no model, and
  model roots = "/models" because 'models' relative + cwd unknown). SD_DGL_FILE_READ_MODEL is
  checked against configured_files/model roots -> denied. Upstream adds a command-line model at
  startup via add_startup_model_sources() in configure_server_file_access(), but a standby
  server's later sd_server_load never did.
- Fix (worktree 8a22d75): sd_server_load calls add_startup_model_sources(runtime->models->file_access,
  ctx_params) after parse_args; logs 'model files allowed (N)'. Patch regenerated.
  **CI run 53253909281 (08:29)**.

### STATE 2027-01-02 09:20 — run 17: MODEL LOADS; text_generation hit empty weakly_canonical; ADetailer gate

- CI run 53253909281 (8a22d75) GREEN; run 17 deployed 08:50-08:53 (quit clean), launched 08:53:28.
- app.log: listener on 7860; sd_server_load: start(31, standby 0) -> args parsed -> ctx locked ->
  model files allowed (4) -> set_current_model mode=0 -> **-> 1** -> done ok=1 -> "model loaded"
  -> app: "PRISM: Ready: API and web UI on port 7860". Verified from VPS (X-API-Key read from
  /data/PRISM/api-key.txt via WFM text): app/info -> version 3.0.0, sd_cpp 400a5305; capabilities
  -> current_mode img_gen, model Sakura..., limits.max_repeat 100000, upscale true (10 upscalers),
  features.adetailer true (now false, see below), text_generation unavailable with reason
  "line 2, column 5: file model read denied for ''".
- text_generation root cause: on the console fs::weakly_canonical(path, ec) returns an EMPTY path
  with NO error; sd::dgl::file_key() returned that "" as the model path (prepared.key), so
  ModelLoader::add_file("") -> read_file_stamp("") -> require_file_access("") denied.
  Host DGL probe (/tmp/dgl_test.cpp, g++ against libstable-diffusion.a) confirmed the path is
  passed right on Linux (access READ_MODEL for the literal path). Fix (97a7f1c): file_key,
  family_probe_key (component_sources.cpp) and prompt.cpp embedding path keep the path when
  weakly_canonical is empty/errors.
- Also: POST /sdcpp/v1/img_gen -> 400 "ADetailer requires a DGL script": our validate was refusing
  every image request while default_gen_params.ad_model_path is set (the app passes --ad-model).
  The new engine has ADetailer only as DGL scripts (docs/models/adetailer.md). b586572: accept
  the request (no auto pass) + capabilities features.adetailer = false (web UI hides Fix faces).
  NOTE: the automatic ADetailer pass is a pending feature (DGL port), like upstream only-DGL.
- Pushed b586572 (includes 97a7f1c): **CI run 53257934537 (09:18)** (18 was cancelled).
- Next: deploy run 19 eboot -> POST /sdcpp/v1/img_gen (512x512, 4 steps) -> poll
  /sdcpp/v1/jobs/{id} (there is no GET /sdcpp/v1/jobs; use /ps5sd/v1/jobs or the id route).

### STATE 2027-01-02 09:52 — run 19 deployed: model loads, txt_gen OK, img_gen blocked by runner leak

- CI 53257934537 GREEN (39f18fa: weakly_canonical empty + no ADetailer gate). Artifact
  /tmp/title-art19; only eboot.bin (177033836 B) uploaded; quit 09:39:14 (consumed 5 s),
  upload 247.5 s, launch 09:43:30.
- app.log: load OK (Detected model family: Qwen Image 2.1; sd_server_load: model loaded; Ready).
- /sdcpp/v1/capabilities: text_generation.available TRUE — llm {arch qwen3vl, name Src_Heretic,
  8.2B, vision true}; features.adetailer FALSE (as set); upscale true.
- POST /sdcpp/v1/txt_gen "Say hello in one short sentence." -> completed in 4.49 s, text "Hello!"
  (prompt 15 tok, 2 new). Conditioner weights 5503 MiB; pool free 5.80 after.
- POST /sdcpp/v1/img_gen 512x512 4 steps -> failed in 14 ms:
  "line 39, column 18: cannot load component from 'Sakura-Image-2.1-Turbo-Q4_K_M-3.77GiB.gguf'";
  app.log: "cannot update model sources during execution (model_manager_files.cpp:55)".
  Cause: LLMRunner::compute_logits_cached uses GGMLRunner::compute(auto_runner_end=false);
  the conditioning DGL ops are wrapped in Model::ExecutionScope (ends runners), our text loop
  is not -> the text encoder's session stays started (residency.executing() true) and
  ModelManager::set_loader refuses to add model files for the next image.
- Fix 49efd31: RunnerEndOnExit guard in generate_checked calls cond->runner_end() when the
  text request ends (or fails). Host debug rebuild OK. Pushed: CI **53262182184** (run 20).
- Next: wait run 20 -> download ps5sd-title -> upload eboot.bin only -> quit/launch ->
  img_gen again (after a txt_gen) -> verify outputs; then text_generation image (vision) test,
  upscale, standby.

### STATE 2027-01-02 10:24 — run 20: txt_gen then img_gen WORKS (20.5 s), app died saving metadata

- CI 53262182184 GREEN (49efd31: end text encoder runners after txt_gen). Artifact /tmp/title-art20
  (eboot 177033900 B). quit 10:19:54, upload 274.8 s, launch 10:24:34; load OK, Ready.
- txt_gen OK (4.25 s: "Hello!"). img_gen 512x512 4 steps (requested 4 -> app logged 8?): sample 17.44 s,
  VAE decode 2.66 s, DGL executed 20.53 s, output generated — then **std::terminate**:
  "[json.exception.parse_error.101] parse error at line 1, column 1 ... invalid literal; last read: '#'"
  and "ending on an uncaught exception" (on_terminate). No PNG written (gallery not saved).
- Cause: new engine's generation info IS the DGL program source (starts "# version: 0.0.0");
  PS5SD's legacy generation_info_to_image_metadata -> generation_info_to_webui did json::parse on it
  (examples/common/generation_metadata.cpp) inside save_output_images after the run.
- Upstream guide docs/guides/generation_metadata.md: sd_get_generation_metadata(source) returns params
  + infotext JSON. Fix 1c3b3e4: legacy JSON path unchanged; DGL source -> infotext from the new API,
  and append a synthesized sdcpp.generation/v1 JSON (prompt, seed as string, size, sample_params,
  loras path/multiplier, models basename) after ", SDCPP: " for the PRISM gallery/web UI.
  routes_sdcpp upscale: keep generation_info as string when not JSON. Host rebuild OK.
- Pushed (run 21 = 53266727309). Next: deploy run 21 eboot -> txt_gen -> img_gen -> check
  /ps5sd/v1/gallery/info/<new.png> (prompt + sdcpp) and PNG saved; then more features:
  /sdcpp/v1/upscale (generation info string), vision txt_gen (image), standby, sample counts.
- NOTE: metadata differences to check on console: web UI 'Use all' needs sdcpp fields; hires/enabled
  and templates not in new metadata (template comes from ps5sd ps5sd.template via with_preset);
  video: sd_get_generation_metadata returns {} (no infotext) -> save_output_video writes DGL text.

### STATE 2027-01-02 11:02 — capabilities features were all false (no @command-line recipe) → fix pushed (run 22)

- After run 20 capabilities inspection: generation_features all false (lora, img2img/init_image,
  mask_image, ref_images, preview, cache, vae_tiling, controlnet...), features_by_mode too
  (only hires true: static default). Cause: sd_server_load's set_current_model(selection.recipe
  == null) left runtime.models->current_recipe null; model_generation_features() then returns
  all-false (new catalog expects a recipe). Old server called initialize_server_models() after
  each load -> @command-line recipe (all features). Fix: command_line_recipe() helper (the
  recipe initialize_server_models built), set in set_current_model when selection.recipe is
  null. Host rebuild OK. Commit on top of 1c3b3e4 (metadata); regenerated patch; pushed ->
  run 22 (cancels run 21, which was still in Tests).
- STILL TO VERIFY after deploy: capabilities features true; metadata fix (img_gen saves PNG,
  gallery/info has prompt+sdcpp, no terminate); then upscale, vision txt_gen, standby, LoRA,
  img2img/edit, hires, repeat, sdapi/openai routes.
- KNOWN GAPS vs 2.2.14 so far: automatic ADetailer pass (new engine DGL-only; features.adetailer
  false), video metadata/infotext (sd_get_generation_metadata returns {} for video; video saves
  DGL source as parameters), hires metadata fields absent from the synthesized legacy JSON.

### STATE 2027-01-02 13:46 — full v3.0.0 verification sweep on console: ALL PASS (video/standby untested)

- Build fc92be8 (with ADetailer RGBA fix) deployed on console as v3.0.0 (eboot 177081884 B).
- Full sweep on that build, all jobs completed, no errors in app.log, no uncaught exceptions:
  txt_gen 4.7s ("Hello!"); vision caption 2.9s; img_gen 256/4 9.4s; img2img 9.7s;
  inpaint 7.5s; ref_images edit 11.9s; LoRA 11.6s; repeat=2 11.4s (2 images);
  hires 256->384 13.9s; upscale 3.4s; sdapi txt2img 8.4s; OpenAI images 8.7s;
  control_image on z-image-turbo-controlnet 24.9s; ADetailer on/off already verified (31.7s vs 18.3s).
- Gallery: 11 new images, each with sdcpp metadata; hires block present; upscale sdcpp null (expected).
- Model switch: sakura -> z-image-turbo (gen OK, gallery model z_image_turbo) -> sakura (gen OK).
  ControlNet preset switch worked; back on sakura-turbo-uncensored-kit and idle.
- capabilities: features all true (lora, init_image, mask_image, ref_images, hires, preview, cache,
  vae_tiling, control_image, adetailer), text_generation available.
- Still untested: video generation + video metadata (needs wan22-ti2v-5b switch, heavy),
  standby (low value). Loop automation stopped here; main session asked the user about video.
### STATE 2027-01-02 14:05 — Enhance tested OK (text + vision) and a model-switch bug found+fixed (stale DGL text encoder; CI 53287721325)

- Restarted PRISM (13:55 quit->launch): capabilities text_generation available=true llm {arch qwen3vl, size 8.2B,
  vision true}; after my wan22->sakura switch it had been false with reason "Qwen Image 2.1 encodes its prompts
  with CLIP or T5..." (see below).
- Enhance tests (same requests as webui 09i-enhance.js):
  * Image mode (text only; ENH_SYSTEM + 'a lighthouse at dusk', max_tokens 140): #1 106 tok in 8.54s (111 prompt
    tok); #2 94 tok in 4.07s -> KV/prefix cache faster. Output = detailed English prompt (good).
  * Edit mode (vision; enhEditAsk('make the apple blue') + image, max_tokens 110): 378 prompt tokens (image
    included) -> 31-39 tok in ~2.0s; text references the picture correctly ("highlights and shadows on the
    apple's surface, change its red color to blue, keeping the wooden background, stem...").
    NOTE: the answers start with a leading fragment (" highlights and shadows...") - the uncensored Qwen3-VL
    write style/other; the webui enhClean strips/keeps as is. Same for Caption earlier ("7. A single red apple...").
- BUG found: after a model switch (wan22-ti2v-5b -> sakura-turbo-uncensored-kit) text_generation.available was
  FALSE (reason "Qwen Image 2.1 encodes its prompts with CLIP or T5"): engine.execution.resources still held the
  was-encoded wan T5 TextEncoder; llm_generate.cpp loaded_text_encoder() picks the first TextEncoder resource.
  Restart fixes it => Enhance works only until the first switch. FIX sdcpp 6da0052 (src/api/api.cpp
  set_model_options): call sd_dgl_ctx_unload_models(&engine.execution) after validation, before GenerationRun
  marks the DGL context generating; old components are dropped on every model change (also frees their memory).
  Main patch 8adfc93; CI run 53287721325 (title job 165024896912, watcher sharp-seaslug).
- Next: title green -> download -> deploy (/tmp/deploy_ad4.py adapted) -> test: switch sakura->z-image->sakura
  => capabilities text_generation still true, Enhance text + vision still OK; img_gen OK after switch.

- 14:15: CI 53287721325 (8adfc93, unload-on-switch fix) title SUCCESS (host running); artifact downloaded to
  /tmp/title-art27/PPSA99377/eboot.bin (177082012B); deploy script /tmp/deploy_ad6.py ready. HOLD console:
  user said he is playing (~1h, will tell when done) -> deploy + switch-cycle test then.
### STATE 2027-01-02 13:50 — VIDEO verified: Wan 2.2 TI2V 5B vid_gen OK + video metadata OK

- Switched app model wan22-ti2v-5b (loaded ~4s), caps modes ['vid_gen'], output formats webm/webp/avi.
- vid_gen from init_image (apple 512 png), width 512 height 288, video_frames 9, fps 16, seed 7, output webm:
  completed 55.9s wall (DGL 53.82s), saved sd_20270102_141432_018.webm 590361B (ffprobe: vp8 512x288 16fps).
  NOTE: top-level "steps":6 was ignored; vid_gen takes sample_params.sample_steps (nested, per api.md) -> ran
  20 steps (default). Request also honours width/height/video_frames/fps at top level.
- gallery/info of the webm: type video/webm; parameters "CFG scale: 5.0, Eta: 0.0, Seed: 7, Steps: 20, Sampler:
  Euler, Size: 512x288, Frames: 9, FPS: 16, Model: Wan2.2-TI2V-5B-Q8_0.gguf..." + sdcpp {"kind":"video",
  "frames":9,"fps":16,...,"sample_params":{...}} -> VIDEO METADATA FIXED & VERIFIED.
- Switched back to sakura-turbo-uncensored-kit; caps modes ['img_gen'].
- Remaining untested: standby only.
### STATE 2027-01-02 13:45 — DONE: v3.0.0 (fc92be8 stack) verified on console; CI 53283106139 title+host SUCCESS

- Final build: stack patch fc92be8 (sdcpp ba8530a), CI run 53283106139 fully green (title + host tests).
  Console runs that build (eboot 177081884B, uploaded 13:33); capabilities adetailer=true; model sakura.
- The 10-min loop verification sweep (user's loop automation) ran a full re-check: text 4.7s, caption 2.9s,
  img_gen 9.4s?, img2img 9.7, inpaint 7.5, edit ref 11.9, LoRA 11.6, repeat x2 11.4, hires 13.9, upscale 3.4,
  sdapi 8.4, OpenAI 8.7, control_image 24.9s; model switches sakura<->z-image and controlnet OK; back on sakura.
  It stopped its own loop automation when done.
- Still untested: video generation + its metadata (needs wan22-ti2v-5b switch), standby.
- Next (user decision): create the v3.0.0 GitHub release (tag + ps5sd-title zip from CI artifact) and catalog PR;
  cleanup: delete remote branch exp/upstream7 (rejected), maybe docs pass (README/api.md already say 3.0.0).

### STATE 2027-01-02 13:36 — ADetailer WORKS on console (fc92be8 build); parity restored except video untested

- Deployed fc92be8 build 13:33 (caps adetailer=true). ADetailer img_gen face prompt 512/8/seed7:
  completed 31.67s wall (DGL 28.81s) vs adetailer=false 18.30s (DGL 15.50s) => +13.3s for one face.
  Log: loaded 126 tensors face_yolov8n.safetensors; "ADetailer detected 1 object(s)"; "detection 1:
  object=face, confidence=0.834, bbox=[136.7,50.9,361.0,368.0]".
  Pixel diff on/off same seed: AE 80173, mean face-region 7.27/255 vs corner 0.56 => face redrawn.
  SDAPI alwayson_scripts ADetailer path also works: txt2img 256 4 steps + face -> 11.7s, log shows
  "ADetailer detected 1 object(s)" + DGL 11.02s.
- Hires metadata verified again on this build (Hires resize/steps/denoise/upscaler + sdcpp hires/sample).
- Still untested parity: video generation + video metadata (need wan22-ti2v-5b switch), control image,
  standby. Then cleanup + release/docs.
### STATE 2027-01-02 13:14 — ADetailer now reaches the refine pass; RGBA VAE shape mismatch fixed (CI 53283106139); hires metadata OK

- Deployed 6c14bec build (dup-binding fix) 13:11. capabilities adetailer=true.
- Tests (run with ad_model active):
  * adetailer=false img 512/8: completed 18.58s OK.
  * hires test (256, scale 1.5, steps 4, denoise 0.5): OK 11.8s; gallery/info parameters now include
    "Hires resize: 384x384, Hires steps: 4, Denoising strength: 0.5, Hires upscaler: latent" and SDCPP JSON
    has hires {denoising_strength 0.5, enabled true, steps 4, target 384x384, upscaler latent} + sample_params
    (sample_steps 8, euler, flux) -> metadata parity FIXED.
  * adetailer=on face image (512, 8 steps): ran 31.2s then DGL error:
    "line 153, col 23: line 115, col 15: line 94, col 15: Tensor shapes are not broadcastable:
     lhs_shape=[3, 386, 386], rhs_shape=[4, 386, 386]" -> Qwen-Image 2.1's VAE decodes RGBA (4 ch); the crop
    is RGB [3,...] and the refined patch [4,...]; lerp in paste_region failed. Fix ba8530a: patch_rgb =
    tensor::index_select(patch, axis=0, indices=[0,1,2]) before paste_region (alpha still taken from canvas).
- Stack patch fc92be8 pushed; CI run 53283106139 (title job 165010135935, watcher vivid-nudibranch).
- Next: title green -> download artifact -> deploy (script /tmp/deploy_ad4.py; change art25 path) -> /tmp/ad_test.py.
  Check: face image adetailer on completes, image differs from off, log for detector/refine timings.
### STATE 2027-01-02 12:56 — speed experiment: NO GAIN (rejected); ADetailer build deployed, DGL dup-binding fixed (CI 53280605894)

- Speed bench (same prompt/seed/8 steps/512, alternated builds on the console):
  baseline 400a530: first DGL 19.27s/wall 20.9s, steady 15.44-15.46s.
  exp 46b35a9+ggml 029222dd: first 19.29s/wall 20.7s, steady 15.34-15.42s. => no gain (<1%). Decision: stay on
  400a530; abandon exp/upstream7 branch (fixes only, not speed). Console back on v3.0.0 after bench.
- ADetailer build (CI 53277220226 title success, eboot 177081340B) deployed 12:47. capabilities.features.adetailer
  = true (detector /data/PRISM/adetailer/face_yolov8n.safetensors found by app).
- First img_gen with adetailer -> failed 0.49s: DGL compile error "line 153, column 13: duplicate binding 'image'".
  Cause: template did `image = fold(...)` rebinding the image var (DGL binds a name once). Fix 143a9a8:
  include binds adetailer_image = fold(...); entries return {image = adetailer_image} under {% if flags.adetailer %}
  (else return {image = image}); detector var renamed ad_detector. Stack patch 6c14bec -> CI 53280605894
  (title job 165002332934, started ~12:53).
- Validated the adetailer DGL helpers + call sequence via POST /sdcpp/v1/dgl/jobs sd_dgl_check (HTTP 202 = syntax
  OK; job then failed only on the fake model path, as expected).
- NOTE: console currently runs the pre-fix ADetailer build 5a963e3: any img_gen with adetailer on fails at compile;
  requests with "adetailer": false work. Deploy 6c14bec build as soon as its title job is green, then test:
  faces prompt with adetailer (compare to false), timing, gallery metadata (hires test image fields).
### STATE 2027-01-02 12:13 — ADetailer + video/hires metadata WRITTEN; CI run 53276851988 building (patch f98c3be)

sdcpp worktree commit 809c4db (branch upg/sdcpp-2027-01), stack patch f98c3be (8828 lines) pushed, CI run
53276851988 (title job 164990204538, host job 164990204178), watcher session swift-shell. Files changed:
- src/config.h: ADetailerConfig + ImageConfig::adetailer; src/api/options.cpp: adetailer.* image options.
- examples/common/common.h: SDGenerationParams::adetailer (bool, default true); common.cpp to_image_opt():
  sets adetailer.* from ad_model_path/ad_prompt/ad_negative_prompt/extra_ad_args (parse confidence,
  denoising_strength, inpaint_width/height, inpaint_padding, mask_blur, steps, cfg_scale, mask_k_largest;
  [PROMPT] substitution; empty ad_prompt/negative inherit the main ones); runtime.h ImgGenJobRequest::to_image_opt:
  gen_params.adetailer = adetailer_enabled (+ first SDAPI pass prompt/size/strength prepended to extra_ad_args).
- src/api/generation_program.cpp: flags["adetailer"] always set (false default); for entry image/image_edit/
  image_inpaint and enabled+model_path: values ad_model_path, ad_prompt, ad_negative_prompt, ad_width, ad_height,
  ad_strength, ad_steps (0->main steps), ad_cfg (<0->main cfg), ad_clip_skip, ad_padding, ad_mask_blur,
  ad_confidence, ad_top_k.
- templates: src/api/templates/image_adetailer.dgl (load_detector/detect/filter/box_masks+dilate/plan_mask_crops/
  fold adetailer_refine_region); helper fns appended to image_helpers.dgl under {% if flags.adetailer %}
  (adetailer_dilate/latent_mask/slice_sigmas/inpaint_patch/paste_region/refine_region; predictor prediction="auto",
  cfg via {{guidance_function}}{{guidance_options}}, make_sigmas(guided,... scheduler{{schedule_options}}), sample
  base+denoise_mask); include added in image.dgl/image_edit.dgl/image_inpaint.dgl before return.
- server: routes_sdcpp capabilities features.adetailer = !defaults.ad_model_path.empty(); video mode gets
  high_noise_sample_params again. main.cpp: ad_model_path added to file_access.configured_files at startup and
  in sd_server_load (load_detector needs it).
- metadata: src/api/generation_metadata.cpp: removed the video early-return (latent_shape frames), added frames/fps
  keys, sample method/eta from first sample call, steps select only with single make_sigmas, hires extraction
  (bindings hires_*), infotext adds Frames/FPS + Hires resize/steps/Denoising strength/Hires upscaler;
  generation_hires.cpp adds values hires_denoising_strength + hires_upscaler; examples/common/generation_metadata.cpp
  shim: legacy JSON kind video + frames/fps + hires block, webui fields Frames/FPS/Size etc.
- NOT yet compile-tested (CI). After green: deploy eboot (ask user OK for quit/relaunch) → test: capabilities
  adetailer true + Fix faces visible, img_gen with a face image (ad-models dir has face_yolov8n?), adetailer:false
  skips, hires gallery info has Hires fields + steps, timing.
Also: exp/upstream7 CI run 53274411210 title job SUCCESS (artifact may exist; host still in progress).

- 12:16: fixes folded in after self-review: adetailer.cfg_scale range -1 (inherit; sd_opt_set_float validated!
  values outside range fail the option -> generation fails), width/height min 16, main.cpp std::filesystem::u8path
  (no fs alias there), hires metadata block without pair deduction. sdcpp 9ec8a4a; main patch 5a963e3;
  CI run 53277220226 (cancelled 53276851988); watcher marine-bison. Exp run 53274411210 title SUCCESS.

### PARITY v2.2.14 -> v3.0.0 (user demand 2027-01-02 ~12:00): restore ALL old features before calling it an upgrade

Audit: app OpenAPI paths — all 89 v2.2.14 paths still exist (+13 new DGL/media routes). UI/settings/gallery/model
installer/uploader unchanged (app-side). Gaps found (must fix):
1. **ADetailer (Fix faces) missing**: new engine dropped the automatic server pass (DGL script only);
   capabilities.features.adetailer forced false -> web UI hides the Fix faces group. Need to port.
2. **Video metadata**: src/api/generation_metadata.cpp returns {} for video programs (early return when
   latent_shape has frames) -> gallery params for video = raw DGL, no infotext.
3. **Hires fields in extracted JSON**: legacy_generation_info() emits no "hires" block (infotext has them).
4. Small: new capabilities recipe_features drops `high_noise_sample_params` for video mode (old had it).

ADetailer port plan (template-level, reuses loaded model in the generation program):
- src/config.h: ADetailerConfig {enabled, model_path, prompt, negative_prompt, width=512, height=512,
  strength=0.4, steps=0, cfg=-1, padding=32, mask_blur=4, confidence=0.3, top_k=0, dilate=4} + ImageConfig::adetailer.
- src/api/options.cpp: ParamGroup img "adetailer.*" specs (enabled, model_path, prompt, negative_prompt, width,
  height, strength, steps, cfg_scale, padding, mask_blur, confidence, top_k, dilate).
- examples/common/common.h: SDGenerationParams add `bool adetailer = true;`.
- examples/common/common.cpp to_image_opt(): set adetailer.* keys from ad_model_path/ad_prompt/ad_negative_prompt/
  extra_ad_args (parse key=value: confidence, inpaint_padding, mask_blur, inpaint_width, inpaint_height,
  denoising_strength, steps, cfg_scale, mask_k_largest, dilate_erode); prompts: empty inherits main; [PROMPT].
  ImgGenJobRequest::to_image_opt(): gen_params.adetailer = adetailer_enabled.
- src/api/generation_program.cpp: if (image.adetailer.enabled && model_path set) set flags["adetailer"]=true +
  values: ad_model_path, ad_prompt, ad_negative_prompt, ad_width, ad_height, ad_strength, ad_steps, ad_cfg,
  ad_clip_skip, ad_padding, ad_mask_blur, ad_confidence, ad_top_k. Skip layered (list output).
- templates: image_helpers.dgl add adetailer_* fns under {% if flags.adetailer %}: dilate (max_pool 4x4 pad
  2/1), latent_mask (interpolate to latent+nearest, broadcast [w,h,1,batch]), slice (min(floor(steps*strength)+1,
  steps)), inpaint_patch (vae_encode crop -> base; predictor(model, cond, prediction="auto"); cfg scale;
  make_sigmas(...scheduler{{schedule_options}}, steps=ad_steps); add_noise; denoise_mask=max_pool(latent_mask,3x3);
  sample(..., base=base, denoise_mask=..., method, rng, eta); vae_decode), paste_region (feather lerp),
  refine_region (crop rgb, mask; resize to ad_w/h; seed+region.index; patch; gaussian_blur feather; blend; keep alpha).
  New image_adetailer.dgl (body inside main): load_detector(ad_model_path); detections::detect(image, confidence=
  ad_confidence); detections::filter(top_k=ad_top_k); box_masks map dilate; regions::plan_mask_crops(aspect=
  [ad_width,ad_height], padding=ad_padding); fold(regions, image, process=adetailer_refine_region, ...).
  Include `{% if flags.adetailer %}{% include "image_adetailer" %}{% endif %}` before `return {image = image...`
  in image.dgl, image_edit.dgl, image_inpaint.dgl, image_pixel.dgl, image_sefi.dgl, image_h3.dgl.
- server: routes_sdcpp capabilities features.adetailer = !defaults.ad_model_path.empty(); restore
  high_noise_sample_params for video (old recipe_features).
- file access: allow ad_model_path in policy.configured_files at startup (main.cpp after
  configure_server_file_access using default_gen_params.ad_model_path) and in sd_server_load (gen_params).
- metadata: generation_metadata: support video (no early return; add frames/fps keys); hires extraction (from
  var bindings hires_* -> meta["hires"]); legacy_generation_info: emit hires + video kind; legacy webui adds
  Frames/FPS.
- test on console afterwards: Fix faces UI shows + request adetailer true changes faces; adetailer=false skips;
  video metadata/gallery; hires JSON.
- (Perf experiment, separate branch exp/upstream7 = upstream 46b35a9 + ggml 029222dd, commit 4c9614f, CI run
  53274411210; wait until parity work is done before deploying/benchmarking it.)

### STATE 2027-01-02 11:34 — run 22 deployed: txt→img→save→gallery INFO OK; capabilities features TRUE; caption/upscale/sdapi/img2img/hires/repeat OK

- CI run 53269562654 (de46721 + 1c3b3e4): title SUCCESS (job done 11:22); host Tests still running (started 11:25;
  Build CPU took 18 min 11:07→11:25). Artifact /tmp/title-art22 (eboot 177044476 B). Uploaded 173s (1 MB/s),
  launched 11:26:53. Log: load OK, Ready.
- /sdcpp/v1/capabilities: supported_modes [img_gen]; features: cache/control_image/hires/init_image/lora/mask_image/
  preview/ref_images/vae_tiling TRUE, adetailer false; text_generation available true (qwen3vl 8.2B vision).
  generation_features all true except ip_adapter/slg/shifted_timestep (as command-line recipe).
- Tests passed on console (all returned ok, no crashes; app log has no uncaught):
  * txt_gen "Say hello" -> "Hello!" 4.14s; then img_gen 512x512 8 plots -> 22.2s, saved sd_20270102_115355_000.png;
    gallery/info: prompt + sdcpp {schema sdcpp.generation/v1, prompt, seed "1", width/height 512, sample_params
    {steps 8, euler, flux, txt_cfg 1.0, eta 0}, models diffusion_model+vae basename, ps5sd preset+seconds 19.2};
    parameters = A1111 text + ", SDCPP: {...}".
  * vision caption: txt_gen with image=base64 PNG -> "7. A single red apple on a wooden surface." 2.06s (278 prompt tok).
  * upscale: POST /sdcpp/v1/upscale image=128x128 PNG, upscaler RealESRGAN_x4plus -> 3.9s, 512x512, saved
    sd_20270102_115705_001.png; generation_info is the DGL source string (as upstream). Gallery info for it:
    parameters = DGL source, sdcpp null (expected: new engine has no infotext for upscales).
  * sdapi: POST /sdapi/v1/txt2img 256x256 steps 4 -> 8.6s, info JSON (all_prompts/seeds/generation_info DGL string),
    saved sd_20270102_115746_002.png; gallery info fine.
  * img2img: img_gen init_image=base64 (the 512 apple), strength 0.45 -> completed, saved ..._115805_003.png;
    gallery prompt has "Denoising strength" in params (sdcpp sample_params has strength? check).
  * hires: 256x256 + hires {enabled, scale 1.5, steps 4, denoising 0.5} -> 17.7s, saved ..._115844_004.png.
  * repeat=2: 128x128 -> both saved ..._115901_005.png and ..._115907_006.png; job result keeps last (repeat.done 2
    in job JSON per code).
- CI run 53269562654: title SUCCESS + host SUCCESS (Tests step 11:25→~11:50) — both jobs green at 11:53.
- More tests passed after (all ok, no crash):
  * LoRA: lora [{"path":"cndamiph_Candid_Amateur_iPhone_Qwen21_v1.safetensors","multiplier":0.8}] 256px 8.20s;
    log "LoRA apply mode: forward", "320 / 384 LoRA tensors have been applied".
  * mask (inpaint): init_image 512 apple + mask_image (white 200px square) strength 0.85 -> 20.9s, saved
    ..._120731_008.png. Visual: center square repainted to a teal cup form, outside unchanged (soft edge) — works.
  * ref_images (edit): ref_images [b64 apple], prompt "make the apple bright blue, watercolor painting" -> 27.4s,
    saved ..._120803_009.png. Visual: blue watercolor apple on same table — works.
  * OpenAI POST /v1/images/generations {prompt,size 256x256,steps 4} -> 8.6s, data[0].b64_json 182KB — works.
  * Model switch via app API: GET /ps5sd/v1/app/models (~10s scan; active sakura-turbo-uncensored-kit);
    POST /ps5sd/v1/app/models/active {"id":"z-image-turbo"} -> switching true -> loaded z-image-turbo in ~11s;
    img_gen 384x256 4 steps on z-image = 13.6s ok (model name shows z_image_turbo-Q4_K.gguf, txtgen available);
    POST active sakura-turbo-uncensored-kit -> back loaded in ~5s. Both directions OK.
  * sdapi/img2img covered above; /sdapi/v1/loras exists; note: /sdcpp/v1/model-files only lists loras -> server-side
    "model" selection (recipes) not active because app launches via command-line recipe (expected).
- Left untested: standby (needs app restart in standby; low value), video (no video model), control_image (needs
  ControlNet preset), sdapi img2img (native img2img covers the engine path).
- Next: upstream perf experiment branch (7 commits after 400a530 + ggml 029222dd) then cleanup and final report.
- Also found upstream (after 400a530, 7 commits to master today): ec7ae4c1 perf Vulkan/CUDA/HIP, a3c8aa49 AVX2/VNNI
  CPU kernels, ggml 029222dd. Decision: after v3 verified, test-merge on a branch & benchmark 512 before/after.

### Build (host, /tmp/sdbuild)

```sh
cd /home/admin/.openclaw/workspace/projects/_wt/sdcpp-upg
cmake -S . -B /tmp/sdbuild -G Ninja -DCMAKE_BUILD_TYPE=Release -DSD_BUILD_EXAMPLES=ON \
      -DSD_SERVER_BUILD_FRONTEND=OFF -DSD_WEBM=OFF -DSD_WEBP=OFF
cd /tmp/sdbuild && cmake --build . --target stable-diffusion -j 1
```
**-j1 only**: the host memory cap kills any -j2+ build (RAM budget ~4 GB; the VPS has 8 GB but
the exec sandbox kills at ~4 GB used). ccache helps on repeat compiles.
- worktree submodules needed: `git submodule update --init --depth 1 ggml thirdparty/libwebp thirdparty/libwebm` (done).

### Next steps (in order)

1. Make the **library** compile at -j1 (errors so far: `sd_image_t` in the LLM block — patched
   to `sd_tensor_t`; more expected from llm_generate.cpp / llm.hpp / model_loader.cpp).
2. `src/llm_generate.cpp` must be REWRITTEN on the new engine (DGL): old code used
   StableDiffusionGGML::ExecutionScope, sd->cond_stage_model (Conditioner), sd->n_threads,
   sd->get_cancel_flag(), sd->generation_progress.report, and LLMRunner::compute_logits...
   The new engine: `sd::api::GenerationContext` (src/api/generation.h) holds
   `GenerationModel model` (sd_opt options, GenerationContext) + `sd_dgl_ctx_t execution` +
   mutex/executing/cancellation; text encoders are `sd::dgl::models::TextEncoder`
   (src/dgl/models/text_encoder.h, `cond_stage_model` is public!) built by
   `component_builders::build_family_runners(context, runners, tokenizer)`.
   `LLMRunner` (src/model/te/llm.hpp:2218) has our added compute_logits/compute_logits_cached/
   kv_cache_begin/end (from the old patch, applied to the new file — check it compiles).
3. Server: keep upstream's new server, then port our PRISM extras from the old files (they are
   in the tree but stale): gallery / events / zip / server_hooks / api_error / server_activity /
   uploads / sd_server() library entry + embedded index (0050/0052) + `sd_activity_*` hooks
   that ps5/app/main.cpp implements (ps5/app expects `sd_server()`, `sd_server_terminate()`,
   `sd_activity_job_begin/progress/preview`, `sd_image_url_fetch` — grep ps5/app/main.cpp for
   the exact signatures).
4. ps5/app: 11 old-API sites (`gen_args.cpp:46 to_params()`, `main.cpp:875-898`,
   tests/test_gen_args.cpp) must move to `sd_ctx_opt_create`/`sd_opt_set_*`/`sd_generate_image`.
5. patch export: regenerate `patches/sdcpp/*.patch` from the new stack (or a new series name).

## Why it is big

Three structural upstream refactors (all after our pinned commit):

| commit | what |
|---|---|
| 532d2c1 | refactor(api): opaque options, tensors and results (#2365) |
| 6cd0ef1 | DGL — Diffusion Graph Language (#2396): `src/stable-diffusion.cpp`, `src/pipeline/*` deleted; new `src/api/*`, `src/dgl/*`, `src/conditioning/*` |
| 5b80e1f | refactor(server): one context with on-demand model loading (#2404) — `examples/server/main.cpp` split into `runtime.cpp` / `routes_*.cpp` |

1060 files changed, +113,591 / −37,619 lines. Our 60-patch stack (12,790 lines) mostly does
not apply: 55 of 60 fail on 400a530, the rebase produces 31 conflicted files (~70 hunks) plus
3 files that upstream deleted and that we had patched.

## Where the work is

- Worktree: `/home/admin/.openclaw/workspace/projects/_wt/sdcpp-upg`
  (git worktree of `third_party/stable-diffusion.cpp`, branch `upg/sdcpp-2027-01`).
- A `git rebase` of the squashed old stack (`ad0da08`) onto `400a530` is **in progress**
  (do not `git rebase --abort` — that drops the resolutions below).
- State: 16 conflicted files (`UU`) + 3 modify/delete (`DU`).

### Resolved so far (staged)

| file | what |
|---|---|
| `src/core/backend_fit.cpp` | upstream gutted the file; took upstream; PS5 RAM query moved to `src/weights/memory_budget.cpp` (`available_host_memory()` — new `#elif defined(__PROSPERO__)` branch, `HostMemory{avail}`) |
| `src/core/util.cpp` | kept PS5 `scePthreadGetaffinity` branch; header includes trimmed (upstream deleted `sys/ioctl.h` block) |
| `src/model_loader_files.cpp` | kept PS5 file-stamp fallback on top of the new `stamp.exists` code |
| `src/core/execution_engine.*` | 0067 retry-in-segments adapted to the new `AllocStatus` flow: `ComputeTask.force_segmented`, `ComputeResult.retry_segmented`, `fail_before_run` for pre-run failures |
| `src/core/ggml_runner.*` | retry block re-added in `compute()` (new try/catch flow); kv-cache fields kept next to new `sage_mask_cache` |
| `src/model_loader.cpp` | took upstream: it now contains the Ming-Image 0.2 check (`x_pad_token`) and `text_encoders.connector…` fallback; our Ideogram4.6 detection and PS5 single-reader loader auto-merged |
| `src/model.h` | took upstream (it already lists RelayVSR/SeedVR2/Kandinsky ImageSR/Nucleus) + our `VERSION_IDEOGRAM4_6` stays |
| `src/name_conversion.cpp` | kept `std::unordered_set` (libc++); merged the new version list + `|| version == VERSION_IDEOGRAM4_6` |

### Conflicted — still to do

- `src/conditioning/conditioner.hpp` (2 big blocks: `SDCondition` and `LLMEmbedder` moved by
  upstream to `conditioning/conditioner.h` and `conditioning/llm_conditioner.cpp`).
  Need to carry our two changes (from 0092/0094 era):
  - `ConditionerParams.raw_prompt` (already auto-merged in .hpp line ~148 and used at ~3065 —
    check if the new `llm_conditioner.cpp` needs it too),
  - `if (version == VERSION_IDEOGRAM4_6) max_length = 2048;` and the raw-prompt branch —
    port into `src/conditioning/llm_conditioner.cpp` (new file, 1723 lines).
- `src/model/diffusion/ideogram4.hpp` (2 hunks: fused qkv path — upstream has a newer
  view-based path; ours was a PS5-safe reshape/chunk; check whether the new path needs the
  PS5 workaround at all).
- `src/model/diffusion/model.hpp` (1 hunk: `RefImageParams` presets — upstream has them too;
  check whether our preset fields are now there).
- `src/model/integrations/ideogram4.cpp` (2 hunks: `make_llm_conditioner` + `enable_vision`
  (`sd_ctx_params->llm_vision_path`) — upstream's new builder takes different args).
- `src/runtime/denoiser.hpp` (1 hunk).
- `include/stable-diffusion.h` (2 hunks — our LLM API additions).
- `examples/common/common.cpp` (1 hunk — 0095 image URLs).
- Server: `examples/server/{CMakeLists.txt, api.md, async_jobs.cpp/.h, main.cpp, model_catalog.h,
  routes_openai.cpp, routes_sdapi.cpp, routes_sdcpp.cpp, runtime.cpp/.h}` (the bulk; new
  one-context server).
- Deleted-by-upstream files we patched (need re-homing):
  - `src/stable-diffusion.cpp` (+49 lines: `sd_get_ref_image_preset`, `sd_llm_*` API) → the new
    C API lives in `src/api/api.cpp`; `src/llm_generate.cpp/.h` (our files) still exist as
    new files but call `sd_ctx->sd` which no longer exists — they need the new `sd_ctx_t`
    (`src/api/api.h`: `struct sd_ctx_t { … std::unique_ptr<…> engine … }`).
  - `src/pipeline/image.cpp` (+15) and `src/pipeline/diffusion_engine.cpp` (+10) → content now
    in `src/api/generation*.cpp` / `src/runtime/`.
- Added-by-us server files that upstream restructured under: `gallery.cpp`, `auth.cpp`,
  `events.cpp`, `server_hooks.*`, `api_error.*`, `zip_stream.*`, `server_activity.h` are still
  in the tree but the new server has `routes_*.cpp`/`runtime.*` — expect rework.

## Check commands

```sh
cd /home/admin/.openclaw/workspace/projects/_wt/sdcpp-upg
git status --short | grep -E '^UU|^DU'           # unresolved
git diff --name-only --diff-filter=U
# after resolving everything:
git add -A && git rebase --continue
# then (main repo) the patches need to be regenerated from the new stack:
#   patches/sdcpp/*.patch are the old series; a new export has to be produced from this branch
```

The host CI job (`host` in .github/workflows/build.yml) is the quick check once the port
compiles: `cmake ... -DSD_BUILD_EXAMPLES=ON -DSD_SERVER_BUILD_FRONTEND=OFF` then
`sd-cli sd-server`.

## Notes

- Upstream now has its own `text_encoders.connector…` and Ming-Image 0.2 detection → 0113 can
  be dropped.
- Upstream server now has A1111 metadata endpoints, idle TTLs, one-context model loading —
  some of our server patches (e.g. 0078 load-another-model, 0068 gallery metadata) may no
  longer be needed; check before porting.
- Effort estimate: multi-day port (same as the earlier 2–5 day estimate).
