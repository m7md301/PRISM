// Nemotron-Labs-Image AR half: llama.cpp's NemotronH (Mamba-2 + MoE, moe-stream)
// with the lcx_ symbol names (llama_lcx.h). See nemotron.hpp.
#include "nemotron.hpp"
#include "data_root.hpp"

#include "nemotron_lcx.h"

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <thread>

// ggml-vulkan's device heap numbers (the symbol is lcx_ like the rest of the
// embedded llama.cpp, see nemotron_lcx.h). get_device_count initializes the
// instance, so the query is safe as soon as the backend is loaded.
extern "C" int  lcx_ggml_backend_vk_get_device_count(void);
extern "C" void lcx_ggml_backend_vk_get_device_memory(int device, size_t * free, size_t * total);

namespace nemotron {

namespace {

std::chrono::steady_clock::time_point g_born = std::chrono::steady_clock::now();

// The trail file stays open: one fopen per line was fine on the VPS, but this
// runs on the console next to sdcpp's log flood. One line, flushed, is cheap.
FILE * log_file() {
    static FILE * f = []() {
        FILE * p = fopen((ps5sd::data_root() + "/nemotron.log").c_str(), "a");
        if (p != nullptr) setvbuf(p, nullptr, _IOLBF, 0);
        return p;
    }();
    return f;
}

double since_born() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - g_born).count();
}

// llama.cpp's own log, minus the debug floods (the token-attribute pass prints
// hundreds of lines per model and each one is a write to the console's disk).
void llama_log_bridge(ggml_log_level level, const char * text, void * /*ud*/) {
    if (level == GGML_LOG_LEVEL_DEBUG) return;
    FILE * f = log_file();
    if (f == nullptr) return;
    fprintf(f, "[%8.2f] llama: %s", since_born(), text);
}

}  // namespace

void nlog(const char * fmt, ...) {
    FILE * f = log_file();
    if (f == nullptr) return;
    fprintf(f, "[%8.2f] ", since_born());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
}

void log_free_mem(const char * tag) {
    if (lcx_ggml_backend_vk_get_device_count() <= 0) return;
    size_t free = 0, total = 0;
    lcx_ggml_backend_vk_get_device_memory(0, &free, &total);
    nlog("mem %-16s: %6zu MiB free of %zu MiB", tag, free >> 20, total >> 20);
}

namespace {
// The AR model is kept across jobs (2026-12-27): loading and freeing it every
// time left ~80-100 MiB of the Vulkan pool behind per run, so the second or
// third job failed to init (llama_init_from_model failed). A job takes it from
// here; the switch loop drops it before a diffusion model takes the pool.
std::mutex    g_model_mu;
llama_model * g_model = nullptr;
std::string   g_model_path;
bool          g_model_busy = false;
bool          g_model_drop = false;

void finish_job() {
    std::lock_guard<std::mutex> lock(g_model_mu);
    g_model_busy = false;
    if (g_model_drop) {
        g_model_drop = false;
        if (g_model != nullptr) {
            llama_model_free(g_model);
            g_model = nullptr;
            g_model_path.clear();
        }
    }
}
}  // namespace

void release_model() {
    std::lock_guard<std::mutex> lock(g_model_mu);
    if (g_model_busy) {
        g_model_drop = true;
        return;
    }
    if (g_model != nullptr) {
        llama_model_free(g_model);
        g_model = nullptr;
        g_model_path.clear();
    }
}

namespace {

constexpr int32_t k_img_start = 131072;
constexpr int32_t k_img_end   = 131073;
constexpr int32_t k_vis_row   = 131074;
constexpr int32_t k_vis0      = 131075;  // visual token ids: k_vis0 .. k_vis1-1
constexpr int32_t k_vis1      = 327635;

constexpr int k_ctx     = 8192;
constexpr int k_batch   = 2048;
constexpr int k_ubatch  = 512;
constexpr int k_max_new = 4352;  // 1024x1024 = 64*(64+1) = 4160 codes+markers + headroom
constexpr size_t k_moe_cache = (size_t)7000 * 1024 * 1024;  // raised from 6000 (2026-12-27): the pool has ~10.7 GiB free with moss loaded

const char *k_system =
    "Generate an image matching the requested resolution by detailing the color, "
    "quantity, text, shape, size, texture, spatial relationships of the objects and background.";

}  // namespace


static void dump_tokens(const std::vector<llama_token> & tk) {
    FILE * f = fopen((ps5sd::data_root() + "/nemotron-tokens.txt").c_str(), "w");
    if (f == nullptr) return;
    for (size_t i = 0; i < tk.size(); i++) fprintf(f, "%d\n", (int)tk[i]);
    fclose(f);
}

TokenResult generate(const std::string &gguf, const std::string &prompt, uint32_t seed) {
    TokenResult r;
    const auto t0 = std::chrono::steady_clock::now();
    nlog("generate: start %s (prompt %zu chars, seed %u)", gguf.c_str(), prompt.size(), seed);
    llama_log_set(llama_log_bridge, nullptr);
    llama_backend_init();
    nlog("generate: llama_backend_init done");
    log_free_mem("after backend");

    llama_model_params mp = llama_model_default_params();
    mp.n_gpu_layers = 999;
    mp.moe_stream   = true;  // routed experts stay on disk; the cache (below) reads them
    // The llama-server CLI adds this override for --moe-stream (common/arg.cpp:
    // llm_ffn_exps_cpu_override): routed experts belong to the CPU, so the CPU
    // MoE cache can keep them on disk. A raw llama_model_params has no such
    // switch, and without it the load fails with "found no routed expert tensor
    // in host memory".
    static const llama_model_tensor_buft_override k_exps_override[2] = {
        { "\\.ffn_(up|down|gate|gate_up)_(ch|)exps", ggml_backend_cpu_buffer_type() },
        { nullptr, nullptr },
    };
    mp.tensor_buft_overrides = k_exps_override;

    llama_model * model = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_model_mu);
        g_model_busy = true;
        if (g_model != nullptr && g_model_path != gguf) {
            llama_model_free(g_model);
            g_model = nullptr;
            g_model_path.clear();
        }
        if (g_model == nullptr) {
            g_model = llama_model_load_from_file(gguf.c_str(), mp);
            if (g_model != nullptr) g_model_path = gguf;
        }
        model = g_model;
    }
    nlog("generate: llama_model_load_from_file -> %p", (const void *)model);
    if (model != nullptr) log_free_mem("after model");
    if (model == nullptr) {
        r.error = "cannot load " + gguf;
        finish_job();
        return r;
    }
    struct JobEnd {
        ~JobEnd() {
            finish_job();
            log_free_mem("after job");
        }
    } job_end;

    llama_context_params cp = llama_context_default_params();
    cp.n_ctx = k_ctx;
    cp.n_batch = k_batch;
    cp.n_ubatch = k_ubatch;
    cp.flash_attn_type = LLAMA_FLASH_ATTN_TYPE_AUTO;
    cp.type_k = GGML_TYPE_Q8_0;
    cp.type_v = GGML_TYPE_Q8_0;
    cp.moe_cache_size = k_moe_cache;

    llama_context * ctx = llama_init_from_model(model, cp);
    nlog("generate: llama_init_from_model -> %p", (const void *)ctx);
    if (ctx != nullptr) log_free_mem("after context");
    if (ctx == nullptr) {
        r.error = "llama_init_from_model failed (context of " + std::to_string(k_ctx) + ", cache of " +
                  std::to_string(k_moe_cache >> 20) + " MiB)";
        {
            std::lock_guard<std::mutex> lock(g_model_mu);
            g_model_drop = true;
        }
        return r;
    }

    const llama_vocab * vocab = llama_model_get_vocab(model);

    // Same prompt as the Stage 0 probe (gen.py): the model's chat template with
    // thinking off, then the size line; the model writes the tokens itself.
    std::string text;
    text.reserve(256 + prompt.size());
    text += "<|im_start|>system\n";
    text += k_system;
    text += "<|im_end|>\n<|im_start|>user\nGenerate a 1024x1024 image.\n\n";
    text += prompt;
    text += "<|im_end|>\n<|im_start|>assistant\n<think></think>";
    // NVIDIA's infer.py prefills the image header ("to prevent size-header
    // errors"): <|img_start|>height=H width=W<|vis_row|>, so the model's first
    // token is already the first visual code of row 0. The header ids go in by
    // hand below: in the GGUF the framing tokens are ordinary vocab rows, not
    // CONTROL tokens, so llama_tokenize(parse_special=true) spells
    // "<|img_start|>" out as characters instead of the single token 131072.

    std::vector<llama_token> ids(text.size() + 32);
    int n = llama_tokenize(vocab, text.c_str(), (int32_t)text.size(), ids.data(), (int32_t)ids.size(), false, true);
    if (n < 0) {
        ids.resize((size_t)-n);
        n = llama_tokenize(vocab, text.c_str(), (int32_t)text.size(), ids.data(), (int32_t)ids.size(), false, true);
    }
    if (n <= 0) {
        r.error = "tokenize failed";
        llama_free(ctx);
        return r;
    }
    ids.resize((size_t)n);

    {
        const std::string hdr = "height=1024 width=1024";
        std::vector<llama_token> hids(64);
        const int hn = llama_tokenize(vocab, hdr.c_str(), (int32_t)hdr.size(), hids.data(), (int32_t)hids.size(), false, true);
        if (hn <= 0) {
            r.error = "tokenize size header failed";
            llama_free(ctx);
            return r;
        }
        ids.push_back(k_img_start);
        ids.insert(ids.end(), hids.begin(), hids.begin() + hn);
        ids.push_back(k_vis_row);
        n = (int)ids.size();
        nlog("generate: tokenized prompt n=%d (image header ids %d, %d text, %d)", n, (int)k_img_start, hn, (int)k_vis_row);
    }

    bool failed = false;
    llama_batch batch = llama_batch_init(k_batch, 0, 1);
    for (int off = 0; off < n && !failed;) {
        const int k = std::min(k_batch, n - off);
        batch.n_tokens = k;
        for (int i = 0; i < k; i++) {
            batch.token[i] = ids[off + i];
            batch.pos[i] = off + i;
            batch.n_seq_id[i] = 1;
            batch.seq_id[i][0] = 0;
            batch.logits[i] = (off + i == n - 1) ? 1 : 0;
        }
        if (llama_decode(ctx, batch) != 0) {
            r.error = "llama_decode (prompt) failed";
            failed = true;
        }
        off += k;
    }
    nlog("generate: prompt decode %s", failed ? "FAILED" : "ok");
    log_free_mem("after prompt");

    if (!failed) {
        llama_sampler * smpl = llama_sampler_chain_init(llama_sampler_chain_default_params());
        // top_k 250 trims the 327k vocabulary before sampling (issue #1, item 3): top_p 1.0
        // never cuts the tail, so every token was drawn over the whole vocabulary.
        llama_sampler_chain_add(smpl, llama_sampler_init_top_k(250));
        llama_sampler_chain_add(smpl, llama_sampler_init_top_p(1.0f, 1));
        llama_sampler_chain_add(smpl, llama_sampler_init_temp(0.9f));
        llama_sampler_chain_add(smpl, llama_sampler_init_dist(seed));

        llama_batch one = llama_batch_init(1, 0, 1);
        int pos = n;
        for (int i = 0; i < k_max_new; i++) {
            const llama_token tok = llama_sampler_sample(smpl, ctx, -1);
            r.tokens.push_back(tok);
            if ((i & 63) == 0 || i < 8) nlog("generate: token %d (%d)", i, (int)tok);
            if (tok == k_img_end) {
                break;
            }
            if (pos >= k_ctx) {
                r.error = "context full before <|img_end|>";
                failed = true;
                break;
            }
            one.n_tokens = 1;
            one.token[0] = tok;
            one.pos[0] = pos++;
            one.n_seq_id[0] = 1;
            one.seq_id[0][0] = 0;
            one.logits[0] = 1;
            if (llama_decode(ctx, one) != 0) {
                r.error = "llama_decode (token) failed at " + std::to_string(i);
                failed = true;
                break;
            }
        }
        llama_batch_free(one);
        llama_sampler_free(smpl);
    }

    llama_batch_free(batch);
    log_free_mem("before free");
    llama_free(ctx);
    log_free_mem("after llama_free");

    const auto t1 = std::chrono::steady_clock::now();
    r.seconds = std::chrono::duration<double>(t1 - t0).count();
    nlog("generate: loop done %zu tokens in %.1f s%s%s", r.tokens.size(), r.seconds,
         r.error.empty() ? "" : ", error: ", r.error.c_str());
    if (failed) {
        return r;
    }

    // Grid from the tokens. The header is the prefilled one (see above); the
    // model starts at row 0 and ends with <|img_end|>. A model that re-writes
    // its own header anyway is tolerated: skip to its <|vis_row|>.
    const auto &tk = r.tokens;
    std::vector<int> widths;
    int  cur      = 0;
    bool closed   = false;
    bool skipping = false;  // seen <|img_start|> again, skipping its header
    for (size_t i = 0; i < tk.size(); i++) {
        const int32_t t = tk[i];
        if (t == k_img_start) {
            skipping = true;
            continue;
        }
        if (skipping) {
            if (t == k_vis_row) {
                skipping = false;  // this marker opens row 0; nothing to close yet
                cur = 0;
            }
            continue;
        }
        if (t == k_img_end) {
            closed = true;
            break;
        }
        if (t == k_vis_row) {
            widths.push_back(cur);
            cur = 0;
            continue;
        }
        if (t >= k_vis0 && t < k_vis1) {
            r.codes.push_back(t - k_vis0);
            cur++;
            continue;
        }
        if (r.codes.empty() && widths.empty()) {
            continue;  // leading noise before the first row (a newline, a stray token)
        }
        r.error = "non-visual token " + std::to_string(t) + " inside the grid at " + std::to_string(i);
        r.codes.clear();
        nlog("parse: %s", r.error.c_str());
        dump_tokens(tk);
        return r;
    }
    if (!closed || skipping) {
        r.error = "no <|img_end|> in " + std::to_string(tk.size()) + " tokens";
        nlog("parse: %s", r.error.c_str());
        dump_tokens(tk);
        return r;
    }
    widths.push_back(cur);
    if (widths.empty()) {
        r.error = "no rows in the image block";
        return r;
    }
    r.gh = (int)widths.size();
    r.gw = widths[0];
    for (int w : widths) {
        if (w != r.gw || w <= 0) {
            std::string ws;
            for (int x : widths) ws += std::to_string(x) + " ";
            nlog("parse: ragged grid rows: %s", ws.c_str());
            r.error = "ragged grid rows";
            r.codes.clear();
            dump_tokens(tk);
            return r;
        }
    }
    if ((int)r.codes.size() != r.gh * r.gw) {
        r.error = "grid size mismatch";
        return r;
    }
    r.ok = true;
    return r;
}

}  // namespace nemotron
