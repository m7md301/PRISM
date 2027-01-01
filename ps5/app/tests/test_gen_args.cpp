// Host test for gen_args.cpp: the app-args.txt parser and the parameter
// structs it fills.
//
// SPDX-License-Identifier: GPL-3.0-or-later
#include "gen_args.hpp"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char * what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++failures;
    }
}

bool parse(const std::vector<std::string> & args, ps5sd::GenOptions & o, std::string & error) {
    o = ps5sd::GenOptions{};
    error.clear();
    return ps5sd::parse_gen_args(args, o, error);
}

}  // namespace

int main() {
    ps5sd::GenOptions o;
    std::string       error;

    // The SD-Turbo defaults with only a model.
    check(parse({ "--model", "/data/PS5SD/models/sd_turbo.safetensors" }, o, error), "model only parses");
    check(o.model == "/data/PS5SD/models/sd_turbo.safetensors", "model path");
    check(o.vae.empty() && o.taesd.empty(), "unset paths are empty");
    check(o.backend == "Vulkan", "Vulkan backend by default");
    check(o.flash_attn.empty(), "flash attention left to sd.cpp");
    check(o.threads == 0, "default thread count kept");
    check(o.width == 512 && o.height == 512, "512x512");
    check(o.steps == 1, "one step");
    check(o.cfg_scale == 1.0f, "cfg 1");
    check(o.sample_method == "euler_a", "euler_a");
    check(o.scheduler.empty(), "model's scheduler");
    check(o.seed == 42, "seed 42");
    check(!o.vae_tiling, "no vae tiling");
    {
        sd_ctx_opt_t *     ctx = o.make_ctx_opt();
        sd_img_gen_opt_t * gen = o.make_gen_opt();
        check(ctx != nullptr && gen != nullptr, "the options are made");
        sd_opt_free(ctx);
        sd_opt_free(gen);
    }

    // Every option, one argument a line, as app-args.txt has them.
    check(parse({ "--diffusion-model", "d.gguf", "--vae", "v.safetensors", "--taesd", "t.safetensors", "--clip_l",
                  "c.safetensors", "--t5xxl", "t5.gguf", "--llm", "l.gguf", "-p", "a red fox in the snow", "-n",
                  "blurry", "-W", "768", "-H", "512", "--steps", "4", "--cfg-scale", "2.5", "--sampling-method",
                  "euler", "--scheduler", "karras", "--seed", "-1", "--vae-tiling", "--flash-attn", "on",
                  "--backend", "CPU", "-t", "3" },
                o, error),
          "all options parse");
    check(o.model.empty() && o.diffusion_model == "d.gguf", "diffusion model");
    check(o.llm == "l.gguf" && o.t5xxl == "t5.gguf", "encoders");
    check(o.prompt == "a red fox in the snow", "prompt with spaces");
    check(o.negative_prompt == "blurry", "negative prompt");
    check(o.width == 768 && o.height == 512, "size");
    check(o.steps == 4 && o.cfg_scale == 2.5f, "steps and cfg");
    check(o.sample_method == "euler", "euler");
    check(o.scheduler == "karras", "karras");
    check(o.seed == -1, "random seed");
    check(o.vae_tiling, "vae tiling");
    check(o.flash_attn == "on", "flash attention on");
    check(o.backend == "CPU" && o.threads == 3, "backend and threads");
    {
        sd_ctx_opt_t *     ctx = o.make_ctx_opt();
        sd_img_gen_opt_t * gen = o.make_gen_opt();
        check(ctx != nullptr && gen != nullptr, "the options are made with every value");
        sd_opt_free(ctx);
        sd_opt_free(gen);
    }

    // Errors.
    check(!parse({}, o, error) && error.find("no model") != std::string::npos, "no model is an error");
    check(!parse({ "-m", "x", "--steps" }, o, error), "missing value");
    check(!parse({ "-m", "x", "--bogus", "1" }, o, error), "unknown option");
    check(!parse({ "-m", "x", "-W", "500" }, o, error), "width not a multiple of 8");
    check(!parse({ "-m", "x", "--steps", "0" }, o, error), "zero steps");
    check(!parse({ "-m", "x", "--sampling-method", "nope" }, o, error), "unknown sampler");
    check(!parse({ "-m", "x", "--scheduler", "nope" }, o, error), "unknown scheduler");
    check(!parse({ "-m", "x", "--cfg-scale", "abc" }, o, error), "cfg not a number");

    std::printf("%s (%d failure%s)\n", failures == 0 ? "ok" : "FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
