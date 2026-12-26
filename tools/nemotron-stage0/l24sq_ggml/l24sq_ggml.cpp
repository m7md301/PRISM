// l24sq_ggml — host prototype of the Nemotron L24SQ pixel decoder in ggml.
//
// Input: codebook codes (int32, row-major grid), weights (F32 bin + manifest).
// Output: PPM (P6) image + a few stats.
//
// Graph (all ggml, CPU):
//   codes[N] -> codebook rows -> L2 norm -> post_quant_embed (24->1024)
//   24 x [ rmsnorm -> full non-causal attention (16 heads x 64, 2D split-half RoPE) -> out_proj ]
//        [ rmsnorm -> SwiGLU (1024->2752->1024) ]
//   rmsnorm -> ffn Linear(1024->3072) -> tanh -> conv_out Linear(3072->768)
//   unpatchify: (hh ww) (c sh sw) -> c (hh sh) (ww sw), clamp [-1,1] -> [0,255]
//
// RoPE: cos/sin are [64, 16*N] F32 (per token, repeated over the 16 heads);
// rotate_half_2d is the signed permutation of the 64 head columns, applied as
// ggml_mul_mat(P64, q) where P64 is [64,64].
#include "ggml.h"
#include "ggml-alloc.h"
#include "ggml-backend.h"
#include "ggml-cpu.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "check failed: %s (%s:%d)\n", #x, __FILE__, __LINE__); exit(1); } } while (0)

struct Weight {
    std::string name;
    int64_t ne0, ne1;  // ggml dims (ne0 fastest)
    size_t off;        // byte offset into the bin
    size_t bytes;
};

static std::vector<Weight> read_manifest(const char* path) {
    std::vector<Weight> out;
    FILE* f = fopen(path, "r");
    CHECK(f);
    char name[256];
    long long ne0, ne1, off, bytes;
    while (fscanf(f, "%255s %lld %lld %lld %lld", name, &ne0, &ne1, &off, &bytes) == 5) {
        out.push_back({name, ne0, ne1, (size_t)off, (size_t)bytes});
    }
    fclose(f);
    return out;
}

int main(int argc, char** argv) {
    if (argc < 7) {
        fprintf(stderr, "usage: %s weights.txt weights.bin codes.bin gh gw out.ppm\n", argv[0]);
        return 2;
    }
    const char* man_path = argv[1];
    const char* bin_path = argv[2];
    const char* codes_path = argv[3];
    const int gh = atoi(argv[4]), gw = atoi(argv[5]);
    const char* out_path = argv[6];
    const int64_t N = (int64_t)gh * gw;
    const int64_t D = 1024, HEADS = 16, HD = 64, MLP = 2752, FFN = 3072;

    std::vector<Weight> ws = read_manifest(man_path);
    size_t total = 0;
    for (auto& w : ws) total = std::max(total, w.off + w.bytes);

    // ---- weights context (owns all decoder tensors) ----
    const size_t wctx_size = total + ws.size() * ggml_tensor_overhead() + (1u << 20);
    struct ggml_init_params wp = {wctx_size, nullptr, false};
    struct ggml_context* wctx = ggml_init(wp);
    CHECK(wctx);

    FILE* fb = fopen(bin_path, "rb");
    CHECK(fb);
    std::vector<float> fbuf(total / 4);
    CHECK(fread(fbuf.data(), 1, total, fb) == total);
    fclose(fb);

    std::map<std::string, struct ggml_tensor*> T;
    for (auto& w : ws) {
        struct ggml_tensor* t = ggml_new_tensor_2d(wctx, GGML_TYPE_F32, w.ne0, w.ne1);
        CHECK(t->nb[0] * w.ne0 == w.bytes / w.ne1);  // sanity: contiguous
        memcpy(t->data, fbuf.data() + w.off / 4, w.bytes);
        T[w.name] = t;
    }
    const struct ggml_tensor* codebook = T.at("quantize.embedding.weight");  // [24, 196560]

    // ---- codes ----
    std::vector<int32_t> codes(N);
    FILE* fc = fopen(codes_path, "rb");
    CHECK(fc);
    CHECK(fread(codes.data(), 4, N, fc) == (size_t)N);
    fclose(fc);

    // ---- cos/sin [64, 16*N] and P [64,64] (host, F32) ----
    std::vector<float> cosb(HD * HEADS * N), sinb(HD * HEADS * N);
    {
        const int dim_half = HD / 2, dim_quarter = HD / 4;  // 32, 16
        const double theta = 10000.0;
        double inv_freq[16];
        for (int j = 0; j < dim_quarter; j++) inv_freq[j] = 1.0 / pow(theta, (2.0 * j) / dim_half);
        for (int64_t t = 0; t < N; t++) {
            int hh = (int)(t / gw), ww = (int)(t % gw);
            for (int h = 0; h < HEADS; h++) {
                int64_t col = h + HEADS * t;
                for (int d = 0; d < HD; d++) {
                    int half = d / dim_half;       // 0: h-axis emb, 1: w-axis emb
                    int dd = d % dim_half;          // 0..31, duplicated [a(0..15), a(0..15)]
                    int j = dd % dim_quarter;
                    double ang = (half == 0 ? hh : ww) * inv_freq[j];
                    cosb[col * HD + d] = (float)cos(ang);
                    sinb[col * HD + d] = (float)sin(ang);
                }
            }
        }
    }
    std::vector<float> Pmat(64 * 64, 0.0f);
    // q' = q*cos + rotate_half_2d(q)*sin ; rotate_half_2d: per 32-wide half, split 16+16 -> [-x2, x1]
    // Fill P as P[row][k]:  row (out) gets k (in) with sign
    // ggml_mul_mat(P, qv): out[row, col] = sum_k P[row, k] * qv[k, col]; ggml P layout ne0=k, ne1=row -> Pmat[row*64 + k]
    for (int half = 0; half < 2; half++) {
        int b = half * 32;
        for (int j = 0; j < 16; j++) {
            Pmat[(b + j) * 64 + (b + j + 16)] = -1.0f;      // out[blk+j] = -x[blk+j+16]
            Pmat[(b + 16 + j) * 64 + (b + j)] = 1.0f;       // out[blk+16+j] = x[blk+j]
        }
    }

    // ---- graph ----
    struct ggml_init_params gp = {ggml_tensor_overhead() * 4096 + 8 * 1024 * 1024, nullptr, true};
    struct ggml_context* gctx = ggml_init(gp);
    CHECK(gctx);

    struct ggml_tensor* t_codes = ggml_new_tensor_1d(gctx, GGML_TYPE_I32, N);
    struct ggml_tensor* t_cos = ggml_new_tensor_2d(gctx, GGML_TYPE_F32, HD, HEADS * N);
    struct ggml_tensor* t_sin = ggml_new_tensor_2d(gctx, GGML_TYPE_F32, HD, HEADS * N);
    struct ggml_tensor* t_P = ggml_new_tensor_2d(gctx, GGML_TYPE_F32, 64, 64);

    struct ggml_tensor* quant = ggml_get_rows(gctx, (struct ggml_tensor*)codebook, t_codes);  // [24, N]
    quant = ggml_l2_norm(gctx, quant, 1e-12f);
    struct ggml_tensor* x = ggml_add(gctx, ggml_mul_mat(gctx, T.at("post_quant_embed.weight"), quant), T.at("post_quant_embed.bias"));

    for (int il = 0; il < 24; il++) {
        std::string pre = "decoder.blocks." + std::to_string(il) + ".";
        struct ggml_tensor* h = ggml_mul(gctx, ggml_rms_norm(gctx, x, 1e-6f), T.at(pre + "norm1.weight"));

        struct ggml_tensor* q = ggml_mul_mat(gctx, T.at(pre + "attn.q_proj.weight"), h);
        struct ggml_tensor* k = ggml_mul_mat(gctx, T.at(pre + "attn.k_proj.weight"), h);
        struct ggml_tensor* v = ggml_mul_mat(gctx, T.at(pre + "attn.v_proj.weight"), h);

        auto rope = [&](struct ggml_tensor* z) {
            struct ggml_tensor* z2 = ggml_reshape_2d(gctx, z, HD, HEADS * N);  // [64, 16*N]
            struct ggml_tensor* zp = ggml_mul_mat(gctx, t_P, z2);
            struct ggml_tensor* zr = ggml_add(gctx, ggml_mul(gctx, z2, t_cos), ggml_mul(gctx, zp, t_sin));
            return ggml_reshape_4d(gctx, zr, HD, HEADS, N, 1);
        };
        q = rope(q);
        k = rope(k);
        v = ggml_reshape_4d(gctx, v, HD, HEADS, N, 1);

        // [HD, HEADS, N, 1] -> permute(0,2,1,3) -> [HD, N, HEADS, 1]
        q = ggml_permute(gctx, q, 0, 2, 1, 3);
        k = ggml_permute(gctx, k, 0, 2, 1, 3);
        v = ggml_permute(gctx, v, 0, 2, 1, 3);
        k = ggml_cast(gctx, k, GGML_TYPE_F16);
        v = ggml_cast(gctx, v, GGML_TYPE_F16);

        struct ggml_tensor* att = ggml_flash_attn_ext(gctx, q, k, v, nullptr, 1.0f / sqrtf((float)HD), 0.0f, 0.0f);
        att = ggml_cont(gctx, att);
        att = ggml_reshape_2d(gctx, att, HD * HEADS, N);
        struct ggml_tensor* o = ggml_mul_mat(gctx, T.at(pre + "attn.out_proj.weight"), att);
        x = ggml_add(gctx, x, o);

        struct ggml_tensor* h2 = ggml_mul(gctx, ggml_rms_norm(gctx, x, 1e-6f), T.at(pre + "norm2.weight"));
        struct ggml_tensor* gate = ggml_mul_mat(gctx, T.at(pre + "mlp.gate_proj.weight"), h2);
        struct ggml_tensor* up = ggml_mul_mat(gctx, T.at(pre + "mlp.up_proj.weight"), h2);
        struct ggml_tensor* act = ggml_mul(gctx, ggml_silu(gctx, gate), up);
        struct ggml_tensor* down = ggml_mul_mat(gctx, T.at(pre + "mlp.down_proj.weight"), act);
        x = ggml_add(gctx, x, down);
    }

    x = ggml_mul(gctx, ggml_rms_norm(gctx, x, 1e-6f), T.at("decoder.norm.weight"));
    struct ggml_tensor* f = ggml_add(gctx, ggml_mul_mat(gctx, T.at("decoder.ffn.0.weight"), x), T.at("decoder.ffn.0.bias"));
    f = ggml_tanh(gctx, f);
    struct ggml_tensor* out = ggml_add(gctx, ggml_mul_mat(gctx, T.at("decoder.conv_out.weight"), f), T.at("decoder.conv_out.bias"));  // [768, N]

    struct ggml_cgraph* gf = ggml_new_graph_custom(gctx, 2048, false);
    gf = ggml_build_forward_expand(gf, out);

    // backend + gallocr
    ggml_backend_t backend = ggml_backend_cpu_init();
    CHECK(backend);
    struct ggml_gallocr* gall = ggml_gallocr_new(ggml_backend_get_default_buffer_type(backend));
    CHECK(ggml_gallocr_alloc_graph(gall, gf));

    // upload inputs
    memcpy(t_codes->data, codes.data(), N * 4);
    memcpy(t_cos->data, cosb.data(), cosb.size() * 4);
    memcpy(t_sin->data, sinb.data(), sinb.size() * 4);
    memcpy(t_P->data, Pmat.data(), Pmat.size() * 4);

    ggml_backend_graph_compute(backend, gf);

    const float* od = (const float*)out->data;
    CHECK(out->ne[0] == 768 && out->ne[1] == N);

    // ---- unpatchify: (hh ww) (c sh sw) -> c (hh sh) (ww sw) ----
    const int H = gh * 16, W = gw * 16;
    std::vector<uint8_t> rgb((size_t)3 * H * W);
    for (int t = 0; t < N; t++) {
        int hh = t / gw, ww = t % gw;
        for (int c = 0; c < 3; c++)
            for (int sh = 0; sh < 16; sh++)
                for (int sw = 0; sw < 16; sw++) {
                    float vv = od[t * 768 + c * 256 + sh * 16 + sw];
                    if (vv < -1.0f) vv = -1.0f;
                    if (vv > 1.0f) vv = 1.0f;
                    int q8 = (int)lroundf((vv + 1.0f) * 0.5f * 255.0f);
                    rgb[((size_t)c * H + (hh * 16 + sh)) * W + (ww * 16 + sw)] = (uint8_t)q8;
                }
    }
    FILE* fo = fopen(out_path, "wb");
    CHECK(fo);
    fprintf(fo, "P6\n%d %d\n255\n", W, H);
    std::vector<uint8_t> row(3 * W);
    for (int y = 0; y < H; y++) {
        for (int xx = 0; xx < W; xx++) {
            row[xx * 3 + 0] = rgb[((size_t)0 * H + y) * W + xx];
            row[xx * 3 + 1] = rgb[((size_t)1 * H + y) * W + xx];
            row[xx * 3 + 2] = rgb[((size_t)2 * H + y) * W + xx];
        }
        fwrite(row.data(), 1, row.size(), fo);
    }
    fclose(fo);
    fprintf(stderr, "wrote %s (%dx%d)\n", out_path, W, H);
    return 0;
}
