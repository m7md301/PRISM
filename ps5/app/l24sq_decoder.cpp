// L24SQ pixel decoder (Labs): the ggml graph validated in
// tools/nemotron-stage0/l24sq_ggml (matches the torch reference on the probe
// grid), fed from NVIDIA's Nemotron-Labs-Image-Tokenizer/model.safetensors.
//
//   codes[N] -> codebook rows -> L2 norm -> post_quant_embed (24->1024)
//   24 x [ rmsnorm -> full attention (16 heads x 64, 2D split-half RoPE) -> out ]
//        [ rmsnorm -> SwiGLU (1024->2752->1024) ]
//   rmsnorm -> Linear(1024->3072) -> tanh -> conv_out Linear(3072->768)
//   (hh ww) (c sh sw) -> c (hh sh) (ww sw), clamp [-1,1] -> uint8 -> PNG
#include "nemotron.hpp"

#include "ggml.h"
#include "ggml-alloc.h"
#include "ggml-backend.h"
#include "ggml-cpu.h"
#include "json.hpp"
#include "stb_image_write.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

namespace nemotron {

namespace {

constexpr int64_t HD = 64, HEADS = 16;  // 1024 = 16 * 64

struct WTensor {
    size_t off;     // data offset inside the safetensors file
    int64_t ne0, ne1;
};

struct Weights {
    FILE * f = nullptr;
    size_t data0 = 0;
    std::map<std::string, WTensor> m;
    size_t total = 0;
    int count = 0;
    ~Weights() {
        if (f) fclose(f);
    }
};

bool read_weights_header(const std::string & path, Weights & w, std::string & err) {
    w.f = fopen(path.c_str(), "rb");
    if (!w.f) {
        err = "cannot open " + path;
        return false;
    }
    uint64_t hlen = 0;
    if (fread(&hlen, 8, 1, w.f) != 1 || hlen == 0 || hlen > (16u << 20)) {
        err = "bad safetensors header length";
        return false;
    }
    std::string hdr(hlen, '\0');
    if (fread(&hdr[0], 1, hlen, w.f) != hlen) {
        err = "short safetensors header";
        return false;
    }
    try {
        auto j = nlohmann::json::parse(hdr);
        for (auto it = j.begin(); it != j.end(); ++it) {
            const std::string & k = it.key();
            if (k == "__metadata__") continue;
            const bool want = k.compare(0, 8, "decoder.") == 0 || k.compare(0, 17, "post_quant_embed.") == 0 ||
                              k == "quantize.embedding.weight";
            if (!want) continue;
            const auto & e = it.value();
            if (e["dtype"] != "F32") {
                err = "tensor " + k + " is not F32";
                return false;
            }
            const auto & shp = e["shape"];
            WTensor t;
            if (shp.size() == 1) {
                t.ne0 = shp[0].get<int64_t>();
                t.ne1 = 1;
            } else if (shp.size() == 2) {
                t.ne0 = shp[1].get<int64_t>();  // torch [out, in] -> ggml [in, out]
                t.ne1 = shp[0].get<int64_t>();
            } else {
                err = "unexpected shape for " + k;
                return false;
            }
            t.off = e["data_offsets"][0].get<size_t>();
            const size_t nbytes = e["data_offsets"][1].get<size_t>() - t.off;
            if (nbytes != (size_t)(t.ne0 * t.ne1 * 4)) {
                err = "size mismatch for " + k;
                return false;
            }
            w.m[k] = t;
            w.total += nbytes;
            w.count++;
        }
        w.data0 = 8 + (size_t)hlen;
    } catch (const std::exception & ex) {
        err = std::string("safetensors header: ") + ex.what();
        return false;
    }
    if (w.count < 220) {
        err = "not the L24SQ tokenizer safetensors (" + std::to_string(w.count) + " decoder tensors)";
        return false;
    }
    return true;
}

struct Graph {
    ggml_context * wctx = nullptr;
    ggml_context * gctx = nullptr;
    ggml_backend_t backend = nullptr;
    ggml_gallocr_t galloc = nullptr;
    ~Graph() {
        if (galloc) ggml_gallocr_free(galloc);
        if (backend) ggml_backend_free(backend);
        if (gctx) ggml_free(gctx);
        if (wctx) ggml_free(wctx);
    }
};

}  // namespace

bool decode_png(const std::string & safetensors, const std::vector<int32_t> & codes, int gh, int gw,
                const std::string & out_png, std::string & err) {
    if (gh <= 0 || gw <= 0 || (int)codes.size() != gh * gw) {
        err = "bad grid";
        return false;
    }
    const int64_t N = (int64_t)gh * gw;
    const int64_t D = 1024, MLP = 2752, FFN = 3072;

    Weights w;
    nlog("decode: open %s", safetensors.c_str());
    if (!read_weights_header(safetensors, w, err)) return false;
    nlog("decode: header ok, %d tensors %.1f MB", w.count, w.total / 1e6);

    Graph g;
    // ---- weights ----
    const size_t wsize = w.total + (size_t)w.count * ggml_tensor_overhead() + (1u << 20);
    ggml_init_params wp = {wsize, nullptr, false};
    g.wctx = ggml_init(wp);
    if (!g.wctx) {
        err = "no memory for the decoder weights";
        return false;
    }
    std::map<std::string, ggml_tensor *> T;
    {
        std::vector<char> buf(1 << 20);
        for (auto & kv : w.m) {
            const size_t n = (size_t)kv.second.ne0 * (size_t)kv.second.ne1;
            // The big 2-D weights go to F16: half the bytes the CPU reads per matmul
            // (1.33 GB -> 0.67 GB). The codebook stays F32 (get_rows) and so do 1-D tensors.
            const bool    f16 = kv.second.ne1 > 1 && n >= 65536 && kv.first.rfind("quantize.embedding", 0) != 0;
            const ggml_type ty = kv.second.ne1 == 1 ? GGML_TYPE_F32 : (f16 ? GGML_TYPE_F16 : GGML_TYPE_F32);
            ggml_tensor * t = kv.second.ne1 == 1 ? ggml_new_tensor_1d(g.wctx, ty, kv.second.ne0)
                                                 : ggml_new_tensor_2d(g.wctx, ty, kv.second.ne0, kv.second.ne1);
            if (!t) {
                err = "no memory for a decoder tensor";
                return false;
            }
            if (fseeko(w.f, (off_t)(w.data0 + kv.second.off), SEEK_SET) != 0) {
                err = "seek failed for " + kv.first;
                return false;
            }
            const size_t nbytes = n * 4;
            if (f16) {
                std::vector<float> src(n);
                if (fread(src.data(), 1, nbytes, w.f) != nbytes) {
                    err = "short read for " + kv.first;
                    return false;
                }
                ggml_fp32_to_fp16_row(src.data(), (ggml_fp16_t *)t->data, (int64_t)n);
            } else {
                char * dst  = (char *)t->data;
                size_t left = nbytes;
                while (left > 0) {
                    const size_t chunk = std::min(left, buf.size());
                    if (fread(buf.data(), 1, chunk, w.f) != chunk) {
                        err = "short read for " + kv.first;
                        return false;
                    }
                    memcpy(dst, buf.data(), chunk);
                    dst += chunk;
                    left -= chunk;
                }
            }
            T[kv.first] = t;
        }
    }

    nlog("decode: weights loaded");
    // ---- cos/sin [64, 16*N] and the rotate_half_2d permutation P [64,64] ----
    std::vector<float> cosb((size_t)HD * HEADS * N), sinb((size_t)HD * HEADS * N);
    {
        const int dim_half = (int)HD / 2, dim_quarter = (int)HD / 4;
        const double theta = 10000.0;
        double inv_freq[16];
        for (int j = 0; j < dim_quarter; j++) inv_freq[j] = 1.0 / pow(theta, (2.0 * j) / dim_half);
        for (int64_t t = 0; t < N; t++) {
            int hh = (int)(t / gw), ww = (int)(t % gw);
            for (int h = 0; h < HEADS; h++) {
                int64_t col = h + HEADS * t;
                for (int d = 0; d < HD; d++) {
                    int half = d / dim_half;
                    int dd = d % dim_half;
                    int j = dd % dim_quarter;
                    double ang = (half == 0 ? hh : ww) * inv_freq[j];
                    cosb[(size_t)(col * HD + d)] = (float)cos(ang);
                    sinb[(size_t)(col * HD + d)] = (float)sin(ang);
                }
            }
        }
    }
    std::vector<float> Pmat(64 * 64, 0.0f);
    for (int half = 0; half < 2; half++) {
        int b = half * 32;
        for (int j = 0; j < 16; j++) {
            Pmat[(b + j) * 64 + (b + j + 16)] = -1.0f;
            Pmat[(b + 16 + j) * 64 + (b + j)] = 1.0f;
        }
    }

    // ---- graph ----
    ggml_init_params gp = {ggml_tensor_overhead() * 4096 + 8 * 1024 * 1024, nullptr, true};
    g.gctx = ggml_init(gp);
    if (!g.gctx) {
        err = "no memory for the decoder graph";
        return false;
    }
    ggml_context * c = g.gctx;

    auto need = [&](const std::string & name) -> ggml_tensor * {
        auto it = T.find(name);
        return it == T.end() ? nullptr : it->second;
    };
    for (const char * nm : {"post_quant_embed.weight", "post_quant_embed.bias"}) {
        if (need(nm) == nullptr) {
            err = std::string("missing tensor ") + nm;
            return false;
        }
    }

    struct ggml_tensor * t_codes = ggml_new_tensor_1d(c, GGML_TYPE_I32, N);
    struct ggml_tensor * t_cos = ggml_new_tensor_2d(c, GGML_TYPE_F32, HD, HEADS * N);
    struct ggml_tensor * t_sin = ggml_new_tensor_2d(c, GGML_TYPE_F32, HD, HEADS * N);
    struct ggml_tensor * t_P = ggml_new_tensor_2d(c, GGML_TYPE_F32, 64, 64);

    struct ggml_tensor * quant = ggml_get_rows(c, need("quantize.embedding.weight"), t_codes);  // [24, N]
    quant = ggml_l2_norm(c, quant, 1e-12f);
    struct ggml_tensor * x = ggml_add(c, ggml_mul_mat(c, need("post_quant_embed.weight"), quant),
                                      need("post_quant_embed.bias"));

    for (int il = 0; il < 24; il++) {
        const std::string pre = "decoder.blocks." + std::to_string(il) + ".";
        auto W = [&](const char * suffix) -> ggml_tensor * {
            ggml_tensor * t = need(pre + suffix);
            if (t == nullptr) {
                err = "missing tensor " + pre + suffix;
                return nullptr;
            }
            return t;
        };
        ggml_tensor * q_w = W("attn.q_proj.weight");
        ggml_tensor * k_w = W("attn.k_proj.weight");
        ggml_tensor * v_w = W("attn.v_proj.weight");
        ggml_tensor * o_w = W("attn.out_proj.weight");
        ggml_tensor * n1 = W("norm1.weight");
        ggml_tensor * n2 = W("norm2.weight");
        ggml_tensor * gw_w = W("mlp.gate_proj.weight");
        ggml_tensor * uw = W("mlp.up_proj.weight");
        ggml_tensor * dw = W("mlp.down_proj.weight");
        if (!q_w || !k_w || !v_w || !o_w || !n1 || !n2 || !gw_w || !uw || !dw) return false;

        struct ggml_tensor * h = ggml_mul(c, ggml_rms_norm(c, x, 1e-6f), n1);
        struct ggml_tensor * q = ggml_mul_mat(c, q_w, h);
        struct ggml_tensor * k = ggml_mul_mat(c, k_w, h);
        struct ggml_tensor * v = ggml_mul_mat(c, v_w, h);

        auto rope = [&](struct ggml_tensor * z) {
            struct ggml_tensor * z2 = ggml_reshape_2d(c, z, HD, HEADS * N);
            struct ggml_tensor * zp = ggml_mul_mat(c, t_P, z2);
            struct ggml_tensor * zr = ggml_add(c, ggml_mul(c, z2, t_cos), ggml_mul(c, zp, t_sin));
            return ggml_reshape_4d(c, zr, HD, HEADS, N, 1);
        };
        q = rope(q);
        k = rope(k);
        v = ggml_reshape_4d(c, v, HD, HEADS, N, 1);

        q = ggml_permute(c, q, 0, 2, 1, 3);
        k = ggml_permute(c, k, 0, 2, 1, 3);
        v = ggml_permute(c, v, 0, 2, 1, 3);
        k = ggml_cast(c, k, GGML_TYPE_F16);
        v = ggml_cast(c, v, GGML_TYPE_F16);

        struct ggml_tensor * att = ggml_flash_attn_ext(c, q, k, v, nullptr, 1.0f / sqrtf((float)HD), 0.0f, 0.0f);
        att = ggml_cont(c, att);
        att = ggml_reshape_2d(c, att, HD * HEADS, N);
        x = ggml_add(c, x, ggml_mul_mat(c, o_w, att));

        struct ggml_tensor * h2 = ggml_mul(c, ggml_rms_norm(c, x, 1e-6f), n2);
        struct ggml_tensor * gate = ggml_mul_mat(c, gw_w, h2);
        struct ggml_tensor * up = ggml_mul_mat(c, uw, h2);
        struct ggml_tensor * act = ggml_mul(c, ggml_silu(c, gate), up);
        x = ggml_add(c, x, ggml_mul_mat(c, dw, act));
    }
    {
        ggml_tensor * nf = need("decoder.norm.weight");
        ggml_tensor * f0w = need("decoder.ffn.0.weight");
        ggml_tensor * f0b = need("decoder.ffn.0.bias");
        ggml_tensor * cow = need("decoder.conv_out.weight");
        ggml_tensor * cob = need("decoder.conv_out.bias");
        if (!nf || !f0w || !f0b || !cow || !cob) {
            err = "missing final decoder tensors";
            return false;
        }
        x = ggml_mul(c, ggml_rms_norm(c, x, 1e-6f), nf);
        struct ggml_tensor * f = ggml_add(c, ggml_mul_mat(c, f0w, x), f0b);
        f = ggml_tanh(c, f);
        struct ggml_tensor * out = ggml_add(c, ggml_mul_mat(c, cow, f), cob);  // [768, N]
        struct ggml_cgraph * gf = ggml_new_graph_custom(c, 2048, false);
        ggml_build_forward_expand(gf, out);

        g.backend = ggml_backend_cpu_init();
        if (!g.backend) {
            err = "no CPU backend";
            return false;
        }
        {
            // the decoder ran with the CPU backend's default 4 threads
            unsigned hc = std::thread::hardware_concurrency();
            int      nt = hc > 0 ? (int) hc : 4;
            if (nt > 16) nt = 16;
            ggml_backend_cpu_set_n_threads(g.backend, nt);
            nlog("decode: CPU threads %d, weights %s", nt, "F16 for 2-D");
        }
        g.galloc = ggml_gallocr_new(ggml_backend_get_default_buffer_type(g.backend));
        if (!g.galloc || !ggml_gallocr_alloc_graph(g.galloc, gf)) {
            err = "graph allocation failed";
            return false;
        }
        for (int64_t i = 0; i < N; i++) ((int32_t *)t_codes->data)[i] = codes[(size_t)i];
        memcpy(t_cos->data, cosb.data(), cosb.size() * 4);
        memcpy(t_sin->data, sinb.data(), sinb.size() * 4);
        memcpy(t_P->data, Pmat.data(), Pmat.size() * 4);

        nlog("decode: graph compute start");
        if (ggml_backend_graph_compute(g.backend, gf) != GGML_STATUS_SUCCESS) {
            err = "decoder compute failed";
            return false;
        }

        nlog("decode: graph computed");
        const float * od = (const float *)out->data;
        if (out->ne[0] != 768 || out->ne[1] != N) {
            err = "decoder output shape";
            return false;
        }
        const int H = gh * 16, W = gw * 16;
        std::vector<uint8_t> rgb((size_t)H * W * 3);
        for (int t = 0; t < (int)N; t++) {
            const int hh = t / gw, ww = t % gw;
            for (int ch = 0; ch < 3; ch++)
                for (int sh = 0; sh < 16; sh++)
                    for (int sw = 0; sw < 16; sw++) {
                        float vv = od[(size_t)t * 768 + ch * 256 + sh * 16 + sw];
                        if (vv < -1.0f) vv = -1.0f;
                        if (vv > 1.0f) vv = 1.0f;
                        const int q8 = (int)lroundf((vv + 1.0f) * 0.5f * 255.0f);
                        rgb[((size_t)(hh * 16 + sh) * W + (ww * 16 + sw)) * 3 + ch] = (uint8_t)q8;
                    }
        }
        if (!stbi_write_png(out_png.c_str(), W, H, 3, rgb.data(), W * 3)) {
            err = "cannot write " + out_png;
            return false;
        }
    }
    return true;
}

}  // namespace nemotron
