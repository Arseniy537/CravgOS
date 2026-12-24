/* apps/fontpack.h - рендерер сглаженных пропорциональных UTF-8 шрифтов CFP1 (iso_root/share/fonts.cfp)
 * прямо в буфер пикселей u32* (ARGB) для браузера litehtml в CravgOS 0.12.0. */
#ifndef CRAVG_FONTPACK_H
#define CRAVG_FONTPACK_H

#include "../sdk/cravg_sdk.h"

struct cfp_header {
    char magic[4];      /* "CFP1" */
    cravg_u32 nfaces;
    cravg_u32 glyph_off;
    cravg_u32 alpha_off;
    cravg_u32 total_glyphs;
};

struct cfp_face {
    cravg_u8  family;   /* 0=sans, 1=mono */
    cravg_u8  bold;     /* 0/1 */
    cravg_u8  px;
    cravg_u8  ascent;
    cravg_u8  descent;
    cravg_u8  line_h;
    cravg_u16 g_cnt;
    cravg_u32 g_start;
    cravg_u32 reserved;
};

struct cfp_glyph {
    cravg_u16 cp;
    cravg_u8  w;
    cravg_u8  h;
    signed char xoff;
    signed char yoff;
    cravg_u8  adv;
    cravg_u8  pad;
    cravg_u32 a_off;
};

struct FontPack {
    cravg_u8 *data = nullptr;
    cravg_u32 size = 0;
    const cfp_header *hdr = nullptr;
    const cfp_face *faces = nullptr;
    const cfp_glyph *glyphs = nullptr;
    const cravg_u8 *alpha = nullptr;

    bool load(const cravg_api *api, const char *path = "/share/fonts.cfp") {
        unload(api);
        if (!api || !api->iso_read_alloc) return false;
        cravg_u32 sz = 0;
        cravg_u8 *d = api->iso_read_alloc(path, &sz);
        if (!d || sz < sizeof(cfp_header)) { if (d) api->free(d); return false; }
        const cfp_header *h = (const cfp_header *)d;
        if (h->magic[0] != 'C' || h->magic[1] != 'F' || h->magic[2] != 'P' || h->magic[3] != '1') {
            api->free(d); return false;
        }
        if (h->glyph_off >= sz || h->alpha_off >= sz || h->nfaces == 0 || h->nfaces > 64) {
            api->free(d); return false;
        }
        data = d; size = sz; hdr = h;
        faces = (const cfp_face *)(d + sizeof(cfp_header));
        glyphs = (const cfp_glyph *)(d + h->glyph_off);
        alpha = d + h->alpha_off;
        return true;
    }

    void unload(const cravg_api *api) {
        if (data && api) api->free(data);
        data = nullptr; size = 0; hdr = nullptr; faces = nullptr; glyphs = nullptr; alpha = nullptr;
    }

    int pick_face(int family, int bold, int px) const {
        if (!hdr || !faces) return -1;
        int best = 0, best_score = 1000000;
        for (cravg_u32 i = 0; i < hdr->nfaces; i++) {
            const cfp_face &f = faces[i];
            int score = (f.family != family ? 40 : 0) + (f.bold != (bold ? 1 : 0) ? 12 : 0);
            int dp = (int)f.px - px;
            if (dp < 0) dp = -dp;
            score += dp * 3;
            if (score < best_score) { best_score = score; best = (int)i; }
        }
        return best;
    }

    const cfp_glyph *find_glyph(int fi, cravg_u32 cp) const {
        if (!hdr || fi < 0 || (cravg_u32)fi >= hdr->nfaces) return nullptr;
        const cfp_face &f = faces[fi];
        int lo = 0, hi = (int)f.g_cnt - 1;
        const cfp_glyph *base = glyphs + f.g_start;
        while (lo <= hi) {
            int mid = (lo + hi) >> 1;
            cravg_u32 c = base[mid].cp;
            if (c == cp) return &base[mid];
            if (c < cp) lo = mid + 1; else hi = mid - 1;
        }
        /* fallback к '?' */
        if (cp != '?') return find_glyph(fi, '?');
        return nullptr;
    }

    static cravg_u32 next_utf8(const char *&p) {
        cravg_u8 c = (cravg_u8)*p++;
        if (c < 0x80) return c;
        if ((c & 0xE0) == 0xC0 && p[0]) {
            cravg_u32 v = ((c & 0x1Fu) << 6) | ((cravg_u8)*p++ & 0x3Fu);
            return v;
        }
        if ((c & 0xF0) == 0xE0 && p[0] && p[1]) {
            cravg_u32 v = ((c & 0x0Fu) << 12) | (((cravg_u8)p[0] & 0x3Fu) << 6) | ((cravg_u8)p[1] & 0x3Fu);
            p += 2;
            return v;
        }
        if ((c & 0xF8) == 0xF0 && p[0] && p[1] && p[2]) {
            cravg_u32 v = ((c & 0x07u) << 18) | (((cravg_u8)p[0] & 0x3Fu) << 12) | (((cravg_u8)p[1] & 0x3Fu) << 6) | ((cravg_u8)p[2] & 0x3Fu);
            p += 3;
            return v;
        }
        return '?';
    }

    int text_width(int fi, const char *s) const {
        if (!s || !*s) return 0;
        if (!hdr || fi < 0) {
            int n = 0; const char *p = s;
            while (*p) { next_utf8(p); n++; }
            return n * 8;
        }
        int w = 0;
        const char *p = s;
        while (*p) {
            cravg_u32 cp = next_utf8(p);
            const cfp_glyph *g = find_glyph(fi, cp);
            w += g ? (int)g->adv : ((int)faces[fi].px / 2);
        }
        return w;
    }

    void draw_text(cravg_u32 *px, int sw, int sh,
                   int cx0, int cy0, int cx1, int cy1,
                   int fi, int x, int y, const char *s, cravg_u32 rgb, cravg_u8 opa = 255) const {
        if (!px || !s || !*s || !hdr || fi < 0 || opa == 0) return;
        cravg_u32 sr = (rgb >> 16) & 255u, sg = (rgb >> 8) & 255u, sb = rgb & 255u;
        const char *p = s;
        int pen_x = x;
        cravg_u32 alpha_max = size - hdr->alpha_off;
        while (*p) {
            cravg_u32 cp = next_utf8(p);
            const cfp_glyph *g = find_glyph(fi, cp);
            if (!g) { pen_x += (int)faces[fi].px / 2; continue; }
            if (g->w > 0 && g->h > 0 && g->a_off + (cravg_u32)g->w * g->h <= alpha_max) {
                int gx0 = pen_x + (int)g->xoff;
                int gy0 = y + (int)g->yoff;
                const cravg_u8 *ab = alpha + g->a_off;
                for (int row = 0; row < (int)g->h; row++) {
                    int dy = gy0 + row;
                    if (dy < cy0 || dy >= cy1 || dy < 0 || dy >= sh) continue;
                    cravg_u32 *dst = px + dy * sw;
                    const cravg_u8 *ar = ab + row * g->w;
                    for (int col = 0; col < (int)g->w; col++) {
                        int dx = gx0 + col;
                        if (dx < cx0 || dx >= cx1 || dx < 0 || dx >= sw) continue;
                        cravg_u32 a = ((cravg_u32)ar[col] * (cravg_u32)opa) / 255u;
                        if (a == 0) continue;
                        if (a >= 252) {
                            dst[dx] = 0xFF000000u | (sr << 16) | (sg << 8) | sb;
                        } else {
                            cravg_u32 d = dst[dx];
                            cravg_u32 ia = 255u - a;
                            cravg_u32 dr = (sr * a + ((d >> 16) & 255u) * ia) / 255u;
                            cravg_u32 dg = (sg * a + ((d >> 8) & 255u) * ia) / 255u;
                            cravg_u32 db = (sb * a + (d & 255u) * ia) / 255u;
                            dst[dx] = 0xFF000000u | (dr << 16) | (dg << 8) | db;
                        }
                    }
                }
            }
            pen_x += (int)g->adv;
        }
    }
};

#endif
