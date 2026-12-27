// Nemotron-Labs-Image, Labs: the autoregressive image generator of NVIDIA's
// Pixel-as-Code framework, inside PRISM (docs/NEMOTRON-LABS.md).
//
// Part 1 (this file's generate()): the AR runtime. PS5LM's llama.cpp is linked
// into the title with lcx_ symbols (llama_lcx.h); the GGUF is the padded
// Nemotron-Labs-Image-30B-A3B quant (the model writes a 1024x1024 image as
// 64 rows x 64 visual tokens). Protocol, from the Stage 0 probe:
//   <|img_start|> height=H width=W <|vis_row|> <64 codes> <|vis_row|> ... <|img_end|>
// Sampled at temperature 0.9, top-p 1, no top-k, seed; the model writes the
// framing itself (no logit bias, no grammar).
//
// Part 2 (l24sq_decoder.cpp): the codes -> pixels decoder, the ggml graph of
// tools/nemotron-stage0/l24sq_ggml (weights: the decoder half of NVIDIA's
// Nemotron-Labs-Image-Tokenizer/model.safetensors).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace nemotron {

// One line to /data/PS5SD/nemotron.log (the Labs job's progress trail; the app
// has no other console for the AR thread).
void nlog(const char * fmt, ...) __attribute__((format(printf, 1, 2)));

// The Vulkan heap as the driver reports it, one nlog line. The AR engine and
// the CPU decoder take and release memory; a run that leaves memory behind is
// what fills the pool after a few jobs (2026-12-27).
void log_free_mem(const char * tag);

struct TokenResult {
    bool ok = false;
    std::string error;
    double seconds = 0;
    std::vector<int32_t> tokens;   // generated after the prompt
    int gh = 0, gw = 0;            // grid (64x64 for 1024x1024)
    std::vector<int32_t> codes;    // gh*gw codebook indices (id - 131075)
};

// Runs the AR model on the prompt; frees the model before returning (the
// caller then has the pool for the decoder).
TokenResult generate(const std::string &gguf, const std::string &prompt, uint32_t seed);

// Frees the AR model kept between jobs. The switch loop calls it before a
// diffusion model takes the pool; a job in flight defers the free to its end.
void release_model();

// Decodes the grid with the L24SQ decoder and writes a PNG. Returns false and
// sets err on failure (missing weights/tensors, wrong grid, ...).
bool decode_png(const std::string &safetensors, const std::vector<int32_t> &codes, int gh, int gw,
                const std::string &out_png, std::string &err);

}  // namespace nemotron
