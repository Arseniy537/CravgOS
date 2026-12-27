/* sdk/examples/c_app/main.c - минимальное GUI-приложение на чистом C для CravgOS ABI v2 */
#include "cravg_abi.h"
#include "cravg_ui.h"

struct CAppState {
    const struct cravg_api *api;
    struct UiCtx ui;
    int clicks;
};

static void on_draw(void *st, int surf, int w, int h) {
    struct CAppState *s = (struct CAppState *)st;
    const struct cravg_api *api = s->api;
    api->gfx_target(surf);
    api->gfx_fill(0, 0, w, h, UI_COL_BG, 255);
    ui_begin(&s->ui, api, -1, -1);

    int ru = (api->locale_get && api->locale_get()[0] == 'r');
    const char *hdr = ru ? "Приложение на C (ABI v2)" : "Pure C App (ABI v2)";
    api->gfx_text(16, 16, hdr, ui_slen(hdr), UI_COL_GOLD, 1);

    ui_button(&s->ui, 16, 52, 160, 28, ru ? "Нажми меня" : "Click me",
              UI_COL_ACCENT, 0xFFFFFF, 1, 0);

    char msg[64] = "Clicks: 0";
    int n = s->clicks, p = 8;
    if (n == 0) msg[p++] = '0';
    else {
        char d[12]; int k = 0;
        while (n > 0) { d[k++] = (char)('0' + (n % 10)); n /= 10; }
        while (k > 0) msg[p++] = d[--k];
    }
    msg[p] = 0;
    api->gfx_text(16, 96, msg, p, UI_COL_TEXT, 1);
}

static int on_mouse(void *st, int ev, int x, int y, int btn, int wheel, int mods) {
    struct CAppState *s = (struct CAppState *)st;
    (void)wheel; (void)mods;
    if (ev == CRAVG_MEV_DOWN && btn == 1) {
        int id = ui_hit_test(&s->ui, x, y, 0);
        if (id == 1) {
            s->clicks++;
            if (s->api->notify) s->api->notify("C App clicked!");
            return 1;
        }
    }
    return 0;
}

static void on_close(void *st) {
    struct CAppState *s = (struct CAppState *)st;
    s->api->free(s);
}

int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    (void)args;
    if (mode == CRAVG_MODE_CLI) {
        api->puts("Hello from pure C CravgOS ABI v2 app!\n");
        return 0;
    }
    struct CAppState *s = (struct CAppState *)api->calloc(1, sizeof(*s));
    if (!s) return -1;
    s->api = api;
    const char *t = "C App Demo";
    for (int i = 0; t[i] && i < 63; i++) out->title[i] = t[i];
    out->init_w = 320; out->init_h = 160;
    out->min_w = 220;  out->min_h = 120;
    out->state = s;
    out->on_draw = on_draw;
    out->on_mouse = on_mouse;
    out->on_close = on_close;
    return 0;
}
