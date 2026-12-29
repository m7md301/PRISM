# Driver patches

Patches to PS5_Mesa's RADV, applied on top of the pinned Mesa revision (`25771336`, 2026-12-19; see
`scripts/setup-deps.sh`). On the older `1ba9874` pin two more were carried from
[PS5CEMU-HAR](https://github.com/premohq/PS5CEMU-HAR) (GPL-3.0) and one of PS5SD's own:

- `0007` (a destroyed buffer's memory waits until the GPU is done with it) is upstream now:
  `f5610fe2` "a freed buffer keeps its memory until the GPU has run what was submitted before".
- `0010` (a buffer no free block holds is made of several, the heap budget is the sum of the free
  blocks, the driver's bytes counted once) is upstream now: `53cc83ff`, `5f77400d`, `28dd4221`,
  `75238ae4`, `c8ad1b10` (2026-11-17).

The two left:

- `0008`: submissions handed to a thread of the driver's own (`RADV_PS5_SUBMIT_THREAD=1`).
- `0009`: how long a wait for the GPU spins and sleeps (`RADV_PS5_WAIT_SPIN_US`,
  `RADV_PS5_WAIT_SLEEP_US`).

0008 and 0009 change nothing unless asked. On the console neither made generation faster
(2026-10-16, Qwen3.5 0.8B and 9B), so the app does not ask. Put the switches in
`/data/PS5LM/env.txt` to try them. To build RADV with the patches:

```sh
cd .deps/src/PS5_Mesa && git am ../../../patches/mesa/*.patch
(cd ../PS5_Vulkan && PS5_MESA_REVISION=$(git -C ../PS5_Mesa rev-parse HEAD) tools/build-radv.sh release)
```
