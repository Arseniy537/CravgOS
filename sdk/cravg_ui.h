/* sdk/cravg_ui.h - лёгкий переиспользуемый UI-тулкит для нативных C/C++ приложений CravgOS 0.15.0 (ABI v2).
 * Поддерживает UTF-8 кириллицу, кнопки, вкладки, бейджи, поля ввода, скроллбар и hit-testing. */
#ifndef CRAVG_UI_H
#define CRAVG_UI_H

#include "cravg_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define UI_MAX_HITS 128

enum {
    UI_COL_BG      = 0x141720,
    UI_COL_BAR     = 0x1E2332,
    UI_COL_CARD    = 0x1B202E,
    UI_COL_CARD_HI = 0x242C40,
    UI_COL_BORDER  = 0x2F3850,
    UI_COL_ACCENT  = 0x2D68C4,
    UI_COL_GREEN   = 0x228B4E,
    UI_COL_RED     = 0xA83232,
    UI_COL_GOLD    = 0xE5B54F,
    UI_COL_TEXT    = 0xE6ECF5,
    UI_COL_DIM     = 0x8692AC,
    UI_COL_INPUT   = 0x0F121A
};

struct UiHit {
    int x, y, w, h;
    int id;
    int param;
};

struct UiCtx {
    const struct cravg_api *api;
    struct UiHit hits[UI_MAX_HITS];
    int nhits;
    int mx, my;
};

static inline int ui_slen(const char *s) {
    int n = 0; if (!s) return 0;
    while (s[n]) n++;
    return n;
}

/* Количество визуальных глифов (UTF-8 кириллица 0xD0/0xD1 считается как 1 глиф) */
static inline int ui_utf8_chars(const char *s) {
    if (!s) return 0;
    int n = 0, i = 0;
    while (s[i]) {
        unsigned char b = (unsigned char)s[i];
        if ((b == 0xD0u || b == 0xD1u) && s[i + 1]) i += 2;
        else i += 1;
        n++;
    }
    return n;
}

static inline int ui_text_w(const char *s, int scale) {
    if (scale < 1) scale = 1;
    return ui_utf8_chars(s) * 8 * scale;
}

static inline void ui_text_fit(const struct cravg_api *api, int x, int y, int max_w,
                               const char *s, cravg_u32 col, int scale) {
    if (!api || !s || max_w < 8) return;
    if (scale < 1) scale = 1;
    int max_ch = max_w / (8 * scale);
    if (max_ch <= 0) return;
    char tmp[192];
    int bi = 0, ch = 0, i = 0;
    while (s[i] && ch < max_ch && bi < (int)sizeof(tmp) - 4) {
        unsigned char b = (unsigned char)s[i];
        if ((b == 0xD0u || b == 0xD1u) && s[i + 1]) {
            tmp[bi++] = s[i++]; tmp[bi++] = s[i++];
        } else {
            tmp[bi++] = s[i++];
        }
        ch++;
    }
    if (s[i] && ch >= 2 && bi >= 2) {
        /* Добавляем '~' если строка обрезана */
        tmp[bi - 1] = '~';
    }
    tmp[bi] = 0;
    api->gfx_text(x, y, tmp, bi, col, scale);
}

static inline void ui_begin(struct UiCtx *u, const struct cravg_api *api, int mx, int my) {
    u->api = api;
    u->nhits = 0;
    u->mx = mx;
    u->my = my;
}

static inline void ui_add_hit(struct UiCtx *u, int x, int y, int w, int h, int id, int param) {
    if (u->nhits >= UI_MAX_HITS) return;
    struct UiHit *ht = &u->hits[u->nhits++];
    ht->x = x; ht->y = y; ht->w = w; ht->h = h; ht->id = id; ht->param = param;
}

static inline int ui_hit_test(const struct UiCtx *u, int x, int y, int *param_out) {
    for (int i = u->nhits - 1; i >= 0; i--) {
        const struct UiHit *ht = &u->hits[i];
        if (x >= ht->x && x < ht->x + ht->w && y >= ht->y && y < ht->y + ht->h) {
            if (param_out) *param_out = ht->param;
            return ht->id;
        }
    }
    return 0;
}

static inline int ui_hovered(const struct UiCtx *u, int x, int y, int w, int h) {
    return u->mx >= x && u->mx < x + w && u->my >= y && u->my < y + h;
}

static inline void ui_button(struct UiCtx *u, int x, int y, int w, int h,
                             const char *label, cravg_u32 bg, cravg_u32 fg, int id, int param) {
    int hov = ui_hovered(u, x, y, w, h);
    cravg_u32 c = bg;
    if (hov) {
        unsigned r = ((c >> 16) & 0xFF) + 18; if (r > 255) r = 255;
        unsigned g = ((c >> 8) & 0xFF) + 18;  if (g > 255) g = 255;
        unsigned b = (c & 0xFF) + 18;         if (b > 255) b = 255;
        c = (r << 16) | (g << 8) | b;
    }
    u->api->gfx_round(x, y, w, h, 4, c, 255);
    int tw = ui_text_w(label, 1);
    int tx = x + (w - tw) / 2;
    if (tx < x + 4) tx = x + 4;
    ui_text_fit(u->api, tx, y + (h - 16) / 2, w - 8, label, fg, 1);
    if (id) ui_add_hit(u, x, y, w, h, id, param);
}

static inline void ui_tab(struct UiCtx *u, int x, int y, int w, int h,
                          const char *label, int active, int id, int param) {
    ui_button(u, x, y, w, h, label, active ? UI_COL_ACCENT : 0x262D40,
              active ? 0xFFFFFF : UI_COL_TEXT, id, param);
}

static inline void ui_badge(const struct cravg_api *api, int x, int y,
                            const char *label, cravg_u32 bg, cravg_u32 fg) {
    int w = ui_text_w(label, 1) + 10;
    api->gfx_round(x, y, w, 18, 3, bg, 255);
    api->gfx_text(x + 5, y + 1, label, ui_slen(label), fg, 1);
}

static inline void ui_input(struct UiCtx *u, int x, int y, int w, int h,
                            const char *text, const char *placeholder, int focused, int id) {
    u->api->gfx_round(x, y, w, h, 4, UI_COL_INPUT, 255);
    u->api->gfx_fill(x, y + h - 1, w, 1, focused ? UI_COL_ACCENT : UI_COL_BORDER, 255);
    if (text && text[0]) {
        ui_text_fit(u->api, x + 6, y + (h - 16) / 2, w - 14, text, UI_COL_TEXT, 1);
        if (focused) {
            int cx = x + 6 + ui_text_w(text, 1);
            if (cx < x + w - 4) u->api->gfx_fill(cx, y + 4, 2, h - 8, UI_COL_GOLD, 255);
        }
    } else if (placeholder) {
        ui_text_fit(u->api, x + 6, y + (h - 16) / 2, w - 14, placeholder, UI_COL_DIM, 1);
    }
    if (id) ui_add_hit(u, x, y, w, h, id, 0);
}

static inline void ui_scrollbar(const struct cravg_api *api, int x, int y, int w, int h,
                                int total, int visible, int offset) {
    if (total <= visible || h < 16) return;
    api->gfx_fill(x, y, w, h, 0x1D2230, 255);
    int th = (h * visible) / total;
    if (th < 18) th = 18;
    int max_off = total - visible;
    int ty = y + ((h - th) * offset) / (max_off > 0 ? max_off : 1);
    api->gfx_round(x + 1, ty, w - 2, th, 3, 0x4A5878, 255);
}

#ifdef __cplusplus
}
#endif

#endif
