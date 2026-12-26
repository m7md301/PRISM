# Embedding PS5LM's llama.cpp inside PRISM: symbol prefixing

PRISM (sdcpp) and llama.cpp both carry ggml (~the same API, different pins). To link
both into one title, every defined symbol of llama.cpp's static libraries is renamed
with an `lcx_` prefix (objcopy --redefine-syms). Repacked archives keep working
internally because the rename is consistent across all four archives.

Checked on the host 2026-12-26 (x86-64, gcc):

- llama.cpp = PS5LM's patched tree (commit d2bceda3 + patches), static build
- ggml = the commit stable-diffusion.cpp pins (d803c238), static build
- `ar_rename.py` unpacks an archive duplicate-safe (ggml-cpu.a has two `quants.c.o`
  and two `repack.cpp.o` members), ob'copies every ELF member, repacks with `ar rcs`.
- test program calls `ggml_init` (sdcpp copy) and `lcx_llama_backend_init` (llama):
  links and runs: `sdcpp ggml_init ctx=...` then `llama backend init OK (renamed)`.

Build flags that mattered: the llama side was built with OpenMP (link with -fopenmp);
sdcpp ggml objects need `-no-pie` against a PIE-default gcc.

Next for PRISM's PS5 build: build llama.cpp with GGML_OPENMP=OFF (the SDK has none),
PS5 Vulkan/RADV flags as PS5LM's build-llama.sh does, apply the same rename to the
resulting archives, and link. The AR driver (llama_model/llama_context + sampler
chain) and the image protocol live in the new nemotron module; the L24SQ decoder is
already in ggml (M1).
