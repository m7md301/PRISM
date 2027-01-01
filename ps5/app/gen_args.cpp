// SPDX-License-Identifier: GPL-3.0-or-later
#include "gen_args.hpp"
#include "data_root.hpp"

#include <cerrno>
#include <cstdlib>

namespace ps5sd {

namespace {

// sd.cpp's sample methods and schedulers (src/core/option_types.cpp in stable-diffusion.cpp;
// the public header no longer names them, the options take the strings).
const char * const k_sample_methods[] = {
    "euler",        "euler_a",      "heun",         "dpm2",       "dpm++2s_a",    "dpm++2m",   "dpm++2mv2",
    "ipndm",        "ipndm_v",      "lcm",          "ddim_trailing", "tcd",       "res_multistep", "res_2s",
    "er_sde",       "euler_cfg_pp", "euler_a_cfg_pp", "euler_ge", "dpm++2m_sde", "dpm++2m_sde_bt", "lms", nullptr,
};
const char * const k_schedulers[] = {
    "discrete", "karras", "exponential", "ays",    "gits",    "sgm_uniform", "simple", "smoothstep",
    "kl_optimal", "lcm",  "bong_tangent", "ltx2",  "logit_normal", "flux2", "flux",  "beta", "llada_image", nullptr,
};

bool known_name(const char * const * names, const std::string & v) {
    for (const char * const * n = names; *n != nullptr; ++n) {
        if (v == *n) {
            return true;
        }
    }
    return false;
}

const char * or_null(const std::string & s) {
    return s.empty() ? nullptr : s.c_str();
}

bool to_int(const std::string & s, long long lo, long long hi, long long & out) {
    if (s.empty()) {
        return false;
    }
    char * end = nullptr;
    errno = 0;
    const long long v = std::strtoll(s.c_str(), &end, 10);
    if (errno != 0 || *end != '\0' || v < lo || v > hi) {
        return false;
    }
    out = v;
    return true;
}

bool to_float(const std::string & s, float lo, float hi, float & out) {
    if (s.empty()) {
        return false;
    }
    char * end = nullptr;
    errno = 0;
    const float v = std::strtof(s.c_str(), &end);
    if (errno != 0 || *end != '\0' || !(v >= lo && v <= hi)) {
        return false;
    }
    out = v;
    return true;
}

}  // namespace

bool set_str(sd_opt_t * opt, const char * key, const std::string & v) {
    return sd_opt_set_string(opt, key, v.c_str()) == SD_STATUS_OK;
}

bool set_str_if(sd_opt_t * opt, const char * key, const std::string & v) {
    return v.empty() || set_str(opt, key, v);
}

sd_ctx_opt_t * GenOptions::make_ctx_opt() const {
    sd_ctx_opt_t * opt = sd_ctx_opt_create();
    if (opt == nullptr) {
        return nullptr;
    }
    const bool ok = set_str_if(opt, "model_path", model) && set_str_if(opt, "diffusion_model_path", diffusion_model) &&
                    set_str_if(opt, "vae_path", vae) && set_str_if(opt, "taesd_path", taesd) &&
                    set_str_if(opt, "clip_l_path", clip_l) && set_str_if(opt, "t5xxl_path", t5xxl) &&
                    set_str_if(opt, "llm_path", llm) && set_str_if(opt, "backend", backend) &&
                    set_str_if(opt, "flash_attn_mode", flash_attn) &&
                    // The plan is the one backend asked for: auto-fit would size the weights by
                    // the "free RAM" a title does not have in the usual sense (patches/sdcpp/0001
                    // reports direct memory, which the GPU heap is cut from too).
                    sd_opt_set_bool(opt, "auto_fit", false) == SD_STATUS_OK &&
                    // A title cannot map large files (PS5SX2: mmap in the app sandbox fails);
                    // sd.cpp's default, kept explicit.
                    sd_opt_set_bool(opt, "enable_mmap", false) == SD_STATUS_OK &&
                    (threads <= 0 || sd_opt_set_int(opt, "n_threads", threads) == SD_STATUS_OK);
    if (!ok) {
        sd_opt_free(opt);
        return nullptr;
    }
    return opt;
}

sd_img_gen_opt_t * GenOptions::make_gen_opt() const {
    sd_img_gen_opt_t * opt = sd_img_gen_opt_create();
    if (opt == nullptr) {
        return nullptr;
    }
    const bool ok = set_str(opt, "prompt", prompt) && set_str_if(opt, "negative_prompt", negative_prompt) &&
                    sd_opt_set_int(opt, "width", width) == SD_STATUS_OK &&
                    sd_opt_set_int(opt, "height", height) == SD_STATUS_OK &&
                    sd_opt_set_int(opt, "seed", seed) == SD_STATUS_OK &&
                    sd_opt_set_int(opt, "sample.steps", steps) == SD_STATUS_OK &&
                    sd_opt_set_float(opt, "sample.guidance.txt_cfg", cfg_scale) == SD_STATUS_OK &&
                    set_str(opt, "sample.method", sample_method) &&
                    (scheduler.empty() || set_str(opt, "sample.scheduler", scheduler)) &&
                    sd_opt_set_bool(opt, "vae_tiling.enabled", vae_tiling) == SD_STATUS_OK;
    if (!ok) {
        sd_opt_free(opt);
        return nullptr;
    }
    return opt;
}

bool parse_gen_args(const std::vector<std::string> & args, GenOptions & o, std::string & error) {
    struct Path {
        const char *  long_name;
        const char *  short_name;
        std::string * value;
    };
    const Path paths[] = {
        { "--model", "-m", &o.model },
        { "--diffusion-model", nullptr, &o.diffusion_model },
        { "--vae", nullptr, &o.vae },
        { "--taesd", nullptr, &o.taesd },
        { "--clip_l", nullptr, &o.clip_l },
        { "--t5xxl", nullptr, &o.t5xxl },
        { "--llm", nullptr, &o.llm },
        { "--prompt", "-p", &o.prompt },
        { "--negative-prompt", "-n", &o.negative_prompt },
        { "--flash-attn", nullptr, &o.flash_attn },
        { "--backend", nullptr, &o.backend },
    };
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string & a = args[i];
        if (a == "--vae-tiling") {
            o.vae_tiling = true;
            continue;
        }
        if (i + 1 >= args.size()) {
            error = a + ": no value (each argument goes on a line of its own)";
            return false;
        }
        const std::string & v = args[++i];
        bool known = false;
        for (const auto & p : paths) {
            if (a == p.long_name || (p.short_name && a == p.short_name)) {
                *p.value = v;
                known = true;
            }
        }
        if (known) {
            continue;
        }
        long long n = 0;
        if (a == "-W" || a == "--width" || a == "-H" || a == "--height") {
            // sd.cpp works in multiples of 8 pixels (the VAE's factor); 64 fits every model.
            if (!to_int(v, 64, 4096, n) || n % 8 != 0) {
                error = a + ": " + v + " is not a multiple of 8 from 64 to 4096";
                return false;
            }
            (a == "-W" || a == "--width" ? o.width : o.height) = (int) n;
        } else if (a == "--steps") {
            if (!to_int(v, 1, 1000, n)) {
                error = "--steps: " + v + " is not 1 to 1000";
                return false;
            }
            o.steps = (int) n;
        } else if (a == "-t" || a == "--threads") {
            if (!to_int(v, 1, 64, n)) {
                error = a + ": " + v + " is not 1 to 64";
                return false;
            }
            o.threads = (int) n;
        } else if (a == "-s" || a == "--seed") {
            if (!to_int(v, -1, INT64_MAX, n)) {
                error = a + ": " + v + " is not -1 or a seed";
                return false;
            }
            o.seed = n;
        } else if (a == "--cfg-scale") {
            if (!to_float(v, 0.0f, 100.0f, o.cfg_scale)) {
                error = "--cfg-scale: " + v + " is not 0 to 100";
                return false;
            }
        } else if (a == "--sampling-method") {
            if (!known_name(k_sample_methods, v)) {
                error = "--sampling-method: unknown method " + v;
                return false;
            }
            o.sample_method = v;
        } else if (a == "--scheduler") {
            if (v != "normal" && !known_name(k_schedulers, v)) {
                error = "--scheduler: unknown scheduler " + v;
                return false;
            }
            o.scheduler = v;
        } else {
            error = "unknown option " + a;
            return false;
        }
    }
    if (o.model.empty() && o.diffusion_model.empty()) {
        error = "no model: put its path in " + data_root() + "/model.txt or --model in app-args.txt";
        return false;
    }
    return true;
}

}  // namespace ps5sd
