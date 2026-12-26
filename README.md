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
> detector (`face_yolov8n.safetensors` in `/data/PS5SD/adetailer`) redraws every face it
> finds at 512 px with the prompt; the Create tab's "Fix faces" group turns that pass off.
> Title ID: `PPSA99377`.

stable-diffusion.cpp on the PS5 GPU — a native title running ggml-vulkan on RADV, with an
OpenAI/A1111-compatible image API, a browser UI and a TV dashboard.

> **Status: 2.1.0.** The title runs the server, the web UI, the model downloader and the TV
> dashboard on the console, with features from LoRAs to inpainting, ControlNet, video and
> reference-image editing. The measurements are in [docs/CONSOLE.md](docs/CONSOLE.md).
>
> Install: unpack the release's `PPSA99377.zip` into `/data/homebrew/` on the console (the zip holds
> the `PPSA99377` folder) and let ShadowMountPlus scan, or install it from the homebrew store.
>
> Roadmap: [ROADMAP.md](ROADMAP.md).

## Milestone: the first image made on a PS5

<img src="docs/images/first-image.png" alt="An astronaut riding a horse above the Earth, generated on a PS5" width="384">

2026-10-19, FW 13.00: `a photograph of an astronaut riding a horse`, SDXS (Q8_0), 512x512, one step,
seed 42, on the console's GPU through ggml-vulkan and RADV, in 2.6 s. Measurements in
[docs/CONSOLE.md](docs/CONSOLE.md).

## The web UI

Open the address the TV shows (or scan its QR code) on a phone or a PC on the same network. **Create**
picks the model, the mode (Image, Edit, Guide, Video) and the settings in groups, with the result next to
them; the count next to **Generate** sends that many images, with new seeds, and more can be queued while
it runs. **Gallery** keeps every image and video, **Models** installs, switches and removes models, LoRAs
and upscalers, **Settings** holds the console's temperature, power, fan and load (also in the header and on the TV), the
done signal, the TV and the API key, and **Help** explains the rest.

<img src="docs/images/webui-pc-create.jpg" alt="The Create tab on a PC: the settings on the left, a finished image on the right" width="720">

<img src="docs/images/webui-phone-create.jpg" alt="The Create tab on a phone" width="236"> <img src="docs/images/webui-phone-get-more.jpg" alt="The Models tab on a phone: the catalog under Get more" width="236"> <img src="docs/images/webui-phone-gallery.jpg" alt="The gallery on a phone, filtered by images and videos" width="236">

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
`/data/PS5SD/hf-token.txt`, a Civitai model that asks for a login one in
`/data/PS5SD/civitai-token.txt` (one line each).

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

- [PS5SD](https://github.com/Darkatek7/PS5SD) by Darkatek7 and its contributors (GPL-3.0) — the base PRISM began from.
- [PS5LM](https://github.com/cobanov/PS5LM) by cobanov.
- [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) by leejet, and
  [ggml](https://github.com/ggml-org/ggml).
- [PS5_Vulkan](https://github.com/mihawk-99/PS5_Vulkan) and
  [PS5_Mesa](https://github.com/mihawk-99/PS5_Mesa) by mihawk-99 — the Vulkan driver stack.
- [Machete PS5SD](https://github.com/VenezuelanBiggie24/Machete-PS5SD-IMG-and-VID) by VenezuelanBiggie24 — the
  console address and QR code on the TV come from its version.
- [QR Code generator library](https://github.com/nayuki/QR-Code-generator) by Project Nayuki (MIT),
  `ps5/app/qrcodegen.{hpp,cpp}`, unchanged from commit 3c6d0b3.
- [libwebp](https://chromium.googlesource.com/webm/libwebp) and
  [libwebm](https://chromium.googlesource.com/webm/libwebm) by Google (BSD-3-Clause), through
  stable-diffusion.cpp's submodules: the WebM videos. Their licences are in the title's `licenses` folder.
- [ps5-exporter](https://github.com/Marice/ps5-exporter) by Marice (GPL-3.0), the release 0.2.0 ELF
  unchanged, in the title as `payloads/ps5-exporter.elf`: the temperature, power and fan readings.
- ps5-homebrew-ui by blackbearreloaded (GPL-3.0). The original repository is gone; the submodule uses the copy at [Phononenom/ps5-homebrew-ui](https://github.com/Phononenom/ps5-homebrew-ui), pinned at the same commit.

## License

PRISM is licensed under the GNU General Public License v3.0 or later (GPL-3.0-or-later);
see [LICENSE](LICENSE). Third-party parts keep their own licences.
