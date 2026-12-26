/* apps/webp_dec.h - автономный декодер WebP (RIFF WEBP: VP8L lossless + VP8X) для CravgOS 0.13.0.
 * Полная реализация RFC 9649 VP8L (Huffman prefix codes, LZ77 + 2D distance map, Color Cache,
 * все 4 трансформации Predictor / CrossColor / SubtractGreen / ColorIndexing).
 * Выход: буфер ARGB32 (0xAARRGGBB), выделенный через malloc(). */
#ifndef CRAVG_WEBP_DEC_H
#define CRAVG_WEBP_DEC_H

#include <stdint.h>
#include <stddef.h>
#ifndef CRAVGOS_APP
#include <stdlib.h>
#include <string.h>
#endif

namespace cravg_webp {

static inline uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint8_t clamp8(int v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); }

struct BitReader {
    const uint8_t *data;
    size_t len, pos;
    uint64_t buf;
    int bits;
    bool err;

    void init(const uint8_t *d, size_t n) {
        data = d; len = n; pos = 0; buf = 0; bits = 0; err = false;
    }
    inline void fill(int need) {
        while (bits < need && pos < len) {
            buf |= ((uint64_t)data[pos++]) << bits;
            bits += 8;
        }
    }
    inline uint32_t read_bits(int n) {
        if (n == 0) return 0;
        fill(n);
        if (bits < n) { err = true; return 0; }
        uint32_t v = (uint32_t)(buf & ((1ULL << n) - 1ULL));
        buf >>= n;
        bits -= n;
        return v;
    }
    inline uint32_t peek_bits(int n) {
        fill(n);
        return (uint32_t)(buf & ((1ULL << n) - 1ULL));
    }
    inline void drop_bits(int n) {
        if (bits < n) { err = true; bits = 0; buf = 0; return; }
        buf >>= n;
        bits -= n;
    }
};

struct HuffTable {
    static constexpr int MAX_BITS = 15;
    int max_bits;
    int num_syms;
    uint16_t count[MAX_BITS + 1];
    uint16_t *syms;
    uint32_t first_code[MAX_BITS + 1];
    uint32_t first_sym[MAX_BITS + 1];
    uint16_t single_sym;
    bool is_single;

    HuffTable() : max_bits(0), num_syms(0), syms(nullptr), single_sym(0), is_single(false) {}
    void free_mem() { if (syms) { free(syms); syms = nullptr; } }

    bool build(const uint8_t *lengths, int n) {
        free_mem();
        memset(count, 0, sizeof count);
        int nz = 0, last_sym = 0;
        max_bits = 0;
        for (int i = 0; i < n; i++) {
            uint8_t l = lengths[i];
            if (l > MAX_BITS) return false;
            if (l > 0) {
                count[l]++;
                nz++;
                last_sym = i;
                if (l > max_bits) max_bits = l;
            }
        }
        if (nz == 0) { is_single = true; single_sym = 0; return true; }
        if (nz == 1) { is_single = true; single_sym = (uint16_t)last_sym; return true; }
        is_single = false;
        num_syms = nz;
        syms = (uint16_t *)malloc((size_t)nz * sizeof(uint16_t));
        if (!syms) return false;

        uint32_t code = 0, idx = 0;
        uint16_t offs[MAX_BITS + 1];
        for (int b = 1; b <= MAX_BITS; b++) {
            first_code[b] = code;
            first_sym[b] = idx;
            offs[b] = (uint16_t)idx;
            code = (code + count[b]) << 1;
            idx += count[b];
        }
        for (int i = 0; i < n; i++) {
            if (lengths[i] > 0) syms[offs[lengths[i]]++] = (uint16_t)i;
        }
        return true;
    }

    int decode(BitReader &br) const {
        if (is_single) return single_sym;
        uint32_t code = 0;
        for (int b = 1; b <= max_bits; b++) {
            code = (code << 1) | br.read_bits(1);
            if (br.err) return -1;
            uint32_t c = count[b];
            if (c > 0 && code >= first_code[b] && code - first_code[b] < c) {
                return syms[first_sym[b] + (code - first_code[b])];
            }
        }
        br.err = true;
        return -1;
    }
};

struct HuffGroup {
    HuffTable t[5]; // 0: green+len+cache, 1: red, 2: blue, 3: alpha, 4: dist
    void free_mem() { for (int i = 0; i < 5; i++) t[i].free_mem(); }
};

static bool read_huff_code(BitReader &br, int alphabet_size, HuffTable &out) {
    uint32_t simple = br.read_bits(1);
    if (br.err) return false;
    if (simple) {
        uint32_t num = br.read_bits(1) + 1;
        uint32_t is_first_8 = br.read_bits(1);
        uint32_t s0 = br.read_bits(is_first_8 ? 8 : 1);
        if (br.err || (int)s0 >= alphabet_size) return false;
        uint8_t *lens = (uint8_t *)calloc((size_t)alphabet_size, 1);
        if (!lens) return false;
        lens[s0] = 1;
        if (num == 2) {
            uint32_t s1 = br.read_bits(8);
            if (br.err || (int)s1 >= alphabet_size) { free(lens); return false; }
            lens[s1] = 1;
        }
        bool ok = out.build(lens, alphabet_size);
        free(lens);
        return ok;
    }

    static const uint8_t kCodeOrder[19] = {
        17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15
    };
    int num_cl = (int)br.read_bits(4) + 4;
    if (br.err || num_cl > 19) return false;
    uint8_t cl_lens[19];
    memset(cl_lens, 0, sizeof cl_lens);
    for (int i = 0; i < num_cl; i++) cl_lens[kCodeOrder[i]] = (uint8_t)br.read_bits(3);
    if (br.err) return false;

    HuffTable cl_tab;
    if (!cl_tab.build(cl_lens, 19)) return false;

    int max_sym = alphabet_size;
    if (br.read_bits(1)) {
        int lbits = 2 + 2 * (int)br.read_bits(3);
        max_sym = 2 + (int)br.read_bits(lbits);
        if (max_sym > alphabet_size) max_sym = alphabet_size;
    }
    if (br.err) { cl_tab.free_mem(); return false; }

    uint8_t *lens = (uint8_t *)calloc((size_t)alphabet_size, 1);
    if (!lens) { cl_tab.free_mem(); return false; }

    int sym = 0;
    uint8_t prev = 8;
    while (sym < alphabet_size && max_sym > 0) {
        int code = cl_tab.decode(br);
        if (code < 0 || br.err) { free(lens); cl_tab.free_mem(); return false; }
        max_sym--;
        if (code < 16) {
            lens[sym++] = (uint8_t)code;
            if (code != 0) prev = (uint8_t)code;
        } else if (code == 16) {
            int rep = 3 + (int)br.read_bits(2);
            while (rep-- > 0 && sym < alphabet_size) lens[sym++] = prev;
        } else if (code == 17) {
            int rep = 3 + (int)br.read_bits(3);
            while (rep-- > 0 && sym < alphabet_size) lens[sym++] = 0;
        } else if (code == 18) {
            int rep = 11 + (int)br.read_bits(7);
            while (rep-- > 0 && sym < alphabet_size) lens[sym++] = 0;
        }
    }
    cl_tab.free_mem();
    bool ok = !br.err && out.build(lens, alphabet_size);
    free(lens);
    return ok;
}

static int read_lz77_prefix(BitReader &br, int prefix_code) {
    if (prefix_code < 4) return prefix_code + 1;
    int extra_bits = (prefix_code - 2) >> 1;
    int offset = (2 + (prefix_code & 1)) << extra_bits;
    return offset + (int)br.read_bits(extra_bits) + 1;
}

static int plane_code_to_dist(int xsize, int plane_code) {
    static const int8_t kDistMap[120][2] = {
        {0,1},{1,0},{1,1},{-1,1},{0,2},{2,0},{1,2},{-1,2},{2,1},{-2,1},{2,2},{-2,2},
        {0,3},{3,0},{1,3},{-1,3},{3,1},{-3,1},{2,3},{-2,3},{3,2},{-3,2},{0,4},{4,0},
        {1,4},{-1,4},{4,1},{-4,1},{3,3},{-3,3},{2,4},{-2,4},{4,2},{-4,2},{0,5},{3,4},
        {-3,4},{4,3},{-4,3},{5,0},{1,5},{-1,5},{5,1},{-5,1},{2,5},{-2,5},{5,2},{-5,2},
        {4,4},{-4,4},{3,5},{-3,5},{5,3},{-5,3},{0,6},{6,0},{1,6},{-1,6},{6,1},{-6,1},
        {2,6},{-2,6},{6,2},{-6,2},{4,5},{-4,5},{5,4},{-5,4},{3,6},{-3,6},{6,3},{-6,3},
        {0,7},{7,0},{1,7},{-1,7},{5,5},{-5,5},{7,1},{-7,1},{4,6},{-4,6},{6,4},{-6,4},
        {2,7},{-2,7},{7,2},{-7,2},{3,7},{-3,7},{7,3},{-7,3},{5,6},{-5,6},{6,5},{-6,5},
        {8,0},{4,7},{-4,7},{7,4},{-7,4},{8,1},{8,2},{6,6},{-6,6},{8,3},{5,7},{-5,7},
        {7,5},{-7,5},{8,4},{6,7},{-6,7},{7,6},{-7,6},{8,5},{7,7},{-7,7},{8,6},{8,7}
    };
    if (plane_code > 120) return plane_code - 120;
    int xi = kDistMap[plane_code - 1][0];
    int yi = kDistMap[plane_code - 1][1];
    int dist = xi + yi * xsize;
    return dist < 1 ? 1 : dist;
}

static uint32_t *decode_image_stream(BitReader &br, int w, int h, bool is_top_level) {
    int ccache_bits = 0, ccache_size = 0;
    uint32_t *ccache = nullptr;
    if (br.read_bits(1)) {
        ccache_bits = (int)br.read_bits(4);
        if (br.err || ccache_bits < 1 || ccache_bits > 11) return nullptr;
        ccache_size = 1 << ccache_bits;
        ccache = (uint32_t *)calloc((size_t)ccache_size, sizeof(uint32_t));
        if (!ccache) return nullptr;
    }

    int meta_bits = 0, meta_w = 0, meta_h = 0, num_groups = 1;
    uint32_t *meta_img = nullptr;
    if (is_top_level && br.read_bits(1)) {
        meta_bits = (int)br.read_bits(3) + 2;
        meta_w = (w + (1 << meta_bits) - 1) >> meta_bits;
        meta_h = (h + (1 << meta_bits) - 1) >> meta_bits;
        meta_img = decode_image_stream(br, meta_w, meta_h, false);
        if (!meta_img) { free(ccache); return nullptr; }
        for (int i = 0; i < meta_w * meta_h; i++) {
            int g = (int)((meta_img[i] >> 8) & 0xFFFF);
            if (g + 1 > num_groups) num_groups = g + 1;
        }
    }

    HuffGroup *groups = (HuffGroup *)calloc((size_t)num_groups, sizeof(HuffGroup));
    if (!groups) { free(meta_img); free(ccache); return nullptr; }

    int alpha_sz[5] = { 256 + 24 + ccache_size, 256, 256, 256, 40 };
    bool ok = true;
    for (int g = 0; g < num_groups && ok; g++) {
        for (int k = 0; k < 5 && ok; k++) {
            if (!read_huff_code(br, alpha_sz[k], groups[g].t[k])) ok = false;
        }
    }

    size_t total_px = (size_t)w * (size_t)h;
    uint32_t *out = ok ? (uint32_t *)malloc(total_px * sizeof(uint32_t)) : nullptr;
    if (!out) ok = false;

    size_t idx = 0;
    while (ok && idx < total_px) {
        int gid = 0;
        if (meta_img) {
            int x = (int)(idx % (size_t)w);
            int y = (int)(idx / (size_t)w);
            gid = (int)((meta_img[(y >> meta_bits) * meta_w + (x >> meta_bits)] >> 8) & 0xFFFF);
            if (gid >= num_groups) { ok = false; break; }
        }
        const HuffGroup &hg = groups[gid];
        int sym = hg.t[0].decode(br);
        if (sym < 0 || br.err) { ok = false; break; }
        if (sym < 256) {
            int r = hg.t[1].decode(br);
            int b = hg.t[2].decode(br);
            int a = hg.t[3].decode(br);
            if (r < 0 || b < 0 || a < 0 || br.err) { ok = false; break; }
            uint32_t argb = ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)sym << 8) | (uint32_t)b;
            out[idx++] = argb;
            if (ccache) ccache[(0x1e35a7bdU * argb) >> (32 - ccache_bits)] = argb;
        } else if (sym < 256 + 24) {
            int len = read_lz77_prefix(br, sym - 256);
            int dsym = hg.t[4].decode(br);
            if (dsym < 0 || br.err) { ok = false; break; }
            int pcode = read_lz77_prefix(br, dsym);
            int dist = plane_code_to_dist(w, pcode);
            if (br.err || dist <= 0 || (size_t)dist > idx || idx + (size_t)len > total_px) { ok = false; break; }
            for (int k = 0; k < len; k++) {
                uint32_t argb = out[idx - (size_t)dist];
                out[idx++] = argb;
                if (ccache) ccache[(0x1e35a7bdU * argb) >> (32 - ccache_bits)] = argb;
            }
        } else {
            int ci = sym - 256 - 24;
            if (!ccache || ci < 0 || ci >= ccache_size) { ok = false; break; }
            uint32_t argb = ccache[ci];
            out[idx++] = argb;
        }
    }

    for (int g = 0; g < num_groups; g++) groups[g].free_mem();
    free(groups);
    free(meta_img);
    free(ccache);
    if (!ok) { free(out); return nullptr; }
    return out;
}

static inline uint32_t add_px(uint32_t a, uint32_t b) {
    uint32_t aa = ((a >> 24) + (b >> 24)) & 0xFF;
    uint32_t rr = (((a >> 16) & 0xFF) + ((b >> 16) & 0xFF)) & 0xFF;
    uint32_t gg = (((a >> 8) & 0xFF) + ((b >> 8) & 0xFF)) & 0xFF;
    uint32_t bb = ((a & 0xFF) + (b & 0xFF)) & 0xFF;
    return (aa << 24) | (rr << 16) | (gg << 8) | bb;
}
static inline uint32_t avg2(uint32_t a, uint32_t b) {
    return ((((a ^ b) & 0xfefefefeU) >> 1) + (a & b));
}
static inline uint32_t clamp_add_sub_full(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t out = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        int v = (int)((a >> sh) & 0xFF) + (int)((b >> sh) & 0xFF) - (int)((c >> sh) & 0xFF);
        out |= ((uint32_t)clamp8(v)) << sh;
    }
    return out;
}
static inline uint32_t clamp_add_sub_half(uint32_t a, uint32_t b) {
    uint32_t out = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        int va = (int)((a >> sh) & 0xFF), vb = (int)((b >> sh) & 0xFF);
        int v = va + (va - vb) / 2;
        out |= ((uint32_t)clamp8(v)) << sh;
    }
    return out;
}
static inline uint32_t select_pred(uint32_t L, uint32_t T, uint32_t TL) {
    int pa = 0, pb = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        int l = (int)((L >> sh) & 0xFF), t = (int)((T >> sh) & 0xFF), tl = (int)((TL >> sh) & 0xFF);
        int p = l + t - tl;
        int dl = p - l; if (dl < 0) dl = -dl;
        int dt = p - t; if (dt < 0) dt = -dt;
        pa += dl; pb += dt;
    }
    return (pa < pb) ? L : T;
}

struct Transform {
    int type;
    int bits;
    int tw, th;
    uint32_t *data;
};

static uint32_t *decode_vp8l(const uint8_t *d, size_t len, int *w_out, int *h_out) {
    if (len < 5 || d[0] != 0x2F) return nullptr;
    BitReader br;
    br.init(d + 1, len - 1);
    int w = (int)br.read_bits(14) + 1;
    int h = (int)br.read_bits(14) + 1;
    (void)br.read_bits(1); // alpha_is_used
    int ver = (int)br.read_bits(3);
    if (br.err || ver != 0 || w > 4096 || h > 4096) return nullptr;

    Transform xforms[4];
    int nx = 0;
    int cur_w = w;
    while (br.read_bits(1)) {
        if (br.err || nx >= 4) {
            for (int i = 0; i < nx; i++) free(xforms[i].data);
            return nullptr;
        }
        int tt = (int)br.read_bits(2);
        Transform &xf = xforms[nx++];
        xf.type = tt; xf.bits = 0; xf.tw = 0; xf.th = 0; xf.data = nullptr;
        if (tt == 0 || tt == 1) { // Predictor or CrossColor
            xf.bits = (int)br.read_bits(3) + 2;
            xf.tw = (cur_w + (1 << xf.bits) - 1) >> xf.bits;
            xf.th = (h + (1 << xf.bits) - 1) >> xf.bits;
            xf.data = decode_image_stream(br, xf.tw, xf.th, false);
            if (!xf.data) { for (int i = 0; i < nx; i++) free(xforms[i].data); return nullptr; }
        } else if (tt == 2) { // SubtractGreen
            // no extra data
        } else if (tt == 3) { // ColorIndexing
            int csz = (int)br.read_bits(8) + 1;
            xf.tw = csz; xf.th = 1;
            xf.data = decode_image_stream(br, csz, 1, false);
            if (!xf.data) { for (int i = 0; i < nx; i++) free(xforms[i].data); return nullptr; }
            for (int i = 1; i < csz; i++) xf.data[i] = add_px(xf.data[i], xf.data[i - 1]);
            int wb = (csz <= 2) ? 3 : (csz <= 4) ? 2 : (csz <= 16) ? 1 : 0;
            xf.bits = wb;
            cur_w = (cur_w + (1 << wb) - 1) >> wb;
        }
    }

    uint32_t *px = decode_image_stream(br, cur_w, h, true);
    if (!px) {
        for (int i = 0; i < nx; i++) free(xforms[i].data);
        return nullptr;
    }

    // Apply inverse transforms in reverse order
    for (int ti = nx - 1; ti >= 0; ti--) {
        Transform &xf = xforms[ti];
        if (xf.type == 2) { // SubtractGreen
            size_t tot = (size_t)cur_w * (size_t)h;
            for (size_t i = 0; i < tot; i++) {
                uint32_t p = px[i];
                uint32_t g = (p >> 8) & 0xFF;
                uint32_t r = (((p >> 16) & 0xFF) + g) & 0xFF;
                uint32_t b = ((p & 0xFF) + g) & 0xFF;
                px[i] = (p & 0xFF00FF00U) | (r << 16) | b;
            }
        } else if (xf.type == 1) { // CrossColor
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < cur_w; x++) {
                    uint32_t ct = xf.data[(y >> xf.bits) * xf.tw + (x >> xf.bits)];
                    int8_t g2r = (int8_t)(ct & 0xFF);
                    int8_t g2b = (int8_t)((ct >> 8) & 0xFF);
                    int8_t r2b = (int8_t)((ct >> 16) & 0xFF);
                    uint32_t p = px[(size_t)y * (size_t)cur_w + (size_t)x];
                    int8_t g = (int8_t)((p >> 8) & 0xFF);
                    int r = (int)((p >> 16) & 0xFF) + (((int)g2r * (int)g) >> 5);
                    int8_t rs = (int8_t)(r & 0xFF);
                    int b = (int)(p & 0xFF) + (((int)g2b * (int)g) >> 5) + (((int)r2b * (int)rs) >> 5);
                    px[(size_t)y * (size_t)cur_w + (size_t)x] = (p & 0xFF00FF00U) | ((uint32_t)(r & 0xFF) << 16) | (uint32_t)(b & 0xFF);
                }
            }
        } else if (xf.type == 0) { // Predictor
            px[0] = add_px(px[0], 0xFF000000U);
            for (int x = 1; x < cur_w; x++) px[x] = add_px(px[x], px[x - 1]);
            for (int y = 1; y < h; y++) {
                size_t row = (size_t)y * (size_t)cur_w;
                px[row] = add_px(px[row], px[row - (size_t)cur_w]);
                for (int x = 1; x < cur_w; x++) {
                    int mode = (int)((xf.data[(y >> xf.bits) * xf.tw + (x >> xf.bits)] >> 8) & 0xFF);
                    uint32_t L = px[row + x - 1];
                    uint32_t T = px[row - (size_t)cur_w + x];
                    uint32_t TL = px[row - (size_t)cur_w + x - 1];
                    uint32_t TR = (x + 1 < cur_w) ? px[row - (size_t)cur_w + x + 1] : px[row - (size_t)cur_w];
                    uint32_t pred = 0xFF000000U;
                    switch (mode) {
                        case 0: pred = 0xFF000000U; break;
                        case 1: pred = L; break;
                        case 2: pred = T; break;
                        case 3: pred = TR; break;
                        case 4: pred = TL; break;
                        case 5: pred = avg2(avg2(L, TR), T); break;
                        case 6: pred = avg2(L, TL); break;
                        case 7: pred = avg2(L, T); break;
                        case 8: pred = avg2(TL, T); break;
                        case 9: pred = avg2(T, TR); break;
                        case 10: pred = avg2(avg2(L, TL), avg2(T, TR)); break;
                        case 11: pred = select_pred(L, T, TL); break;
                        case 12: pred = clamp_add_sub_full(L, T, TL); break;
                        case 13: pred = clamp_add_sub_half(avg2(L, T), TL); break;
                        default: pred = 0xFF000000U; break;
                    }
                    px[row + x] = add_px(px[row + x], pred);
                }
            }
        } else if (xf.type == 3) { // ColorIndexing
            int target_w = w;
            uint32_t *exp_px = (uint32_t *)malloc((size_t)target_w * (size_t)h * sizeof(uint32_t));
            if (!exp_px) { free(px); for (int i = 0; i < nx; i++) free(xforms[i].data); return nullptr; }
            int wb = xf.bits;
            int bits_per = 8 >> wb;
            uint32_t mask = (1U << bits_per) - 1U;
            for (int y = 0; y < h; y++) {
                for (int x = 0; x < target_w; x++) {
                    uint32_t packed = (px[(size_t)y * (size_t)cur_w + (size_t)(x >> wb)] >> 8) & 0xFF;
                    int shift = (x & ((1 << wb) - 1)) * bits_per;
                    int ci = (int)((packed >> shift) & mask);
                    exp_px[(size_t)y * (size_t)target_w + (size_t)x] = (ci < xf.tw) ? xf.data[ci] : 0;
                }
            }
            free(px);
            px = exp_px;
            cur_w = target_w;
        }
        free(xf.data);
    }

    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
    return px;
}

static inline bool is_webp(const uint8_t *d, size_t len) {
    return d && len >= 16 &&
           d[0] == 'R' && d[1] == 'I' && d[2] == 'F' && d[3] == 'F' &&
           d[8] == 'W' && d[9] == 'E' && d[10] == 'B' && d[11] == 'P';
}

static inline uint32_t *decode_argb(const uint8_t *d, size_t len, int *w_out, int *h_out) {
    if (!is_webp(d, len)) return nullptr;
    size_t pos = 12;
    while (pos + 8 <= len) {
        uint32_t csz = rd32le(d + pos + 4);
        if (pos + 8 + csz > len) break;
        if (d[pos] == 'V' && d[pos + 1] == 'P' && d[pos + 2] == '8' && d[pos + 3] == 'L') {
            return decode_vp8l(d + pos + 8, csz, w_out, h_out);
        }
        pos += 8 + csz + (csz & 1);
    }
    return nullptr;
}

} // namespace cravg_webp
#endif
