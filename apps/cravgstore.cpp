/* apps/cravgstore.cpp - Графический магазин и менеджер приложений CravgStore (ABI v2, поверх stas). */
#include "cravg_sdk.h"
#include "cravg_ui.h"

namespace {

constexpr int MAX_APPS = 48;
constexpr int CARD_H   = 62;
constexpr int TOP_H    = 78;
constexpr int BOT_H    = 24;

struct AppEntry {
    char id[24];
    char name[36];
    char name_ru[52];
    char cat[16];
    char type[12];
    int  installed;
    char exec[128];
    char ext[48];
    char desc[72];
    char desc_ru[104];
};

static const char *const CATS_EN[] = {"All", "Installed", "Internet", "Media", "Games", "System", "Tools", "Dev"};
static const char *const CATS_RU[] = {"Все", "Устан.",    "Сеть",     "Медиа", "Игры",  "Система","Утилиты","Разраб."};
constexpr int NCATS = 8;

enum {
    HIT_SEARCH = 1,
    HIT_LANG   = 2,
    HIT_RELOAD = 3,
    HIT_CAT    = 10,
    HIT_OPEN   = 100,
    HIT_INST   = 200,
    HIT_REM    = 300,
    HIT_CARD   = 400
};

struct StoreState {
    const struct cravg_api *api;
    struct UiCtx ui;
    AppEntry apps[MAX_APPS];
    int napps;
    int filt[MAX_APPS];
    int nfilt;
    int cat;
    int scroll;
    int sel;
    int w, h;
    int mx, my;
    int search_focus;
    char search[40];
    int search_len;
    char status[96];
};

static int str_ci_contains(const char *hay, const char *ndl) {
    if (!ndl || !ndl[0]) return 1;
    if (!hay) return 0;
    for (int i = 0; hay[i]; i++) {
        int j = 0;
        while (ndl[j] && hay[i + j]) {
            char a = hay[i + j], b = ndl[j];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) break;
            j++;
        }
        if (!ndl[j]) return 1;
    }
    return 0;
}

static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}

static void scpy(char *d, int cap, const char *s) {
    int i = 0;
    if (s) while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static void store_filter(StoreState *s) {
    s->nfilt = 0;
    for (int i = 0; i < s->napps; i++) {
        const AppEntry &e = s->apps[i];
        if (s->cat == 1 && !e.installed) continue;
        if (s->cat >= 2 && !str_eq(e.cat, CATS_EN[s->cat])) continue;
        if (s->search_len > 0) {
            if (!str_ci_contains(e.id, s->search) &&
                !str_ci_contains(e.name, s->search) &&
                !str_ci_contains(e.name_ru, s->search) &&
                !str_ci_contains(e.desc, s->search) &&
                !str_ci_contains(e.ext, s->search)) continue;
        }
        s->filt[s->nfilt++] = i;
    }
    if (s->sel >= s->nfilt) s->sel = s->nfilt > 0 ? s->nfilt - 1 : 0;
    if (s->scroll > s->nfilt - 1) s->scroll = s->nfilt > 0 ? s->nfilt - 1 : 0;
    if (s->scroll < 0) s->scroll = 0;
}

static void store_reload(StoreState *s) {
    s->napps = 0;
    if (!s->api->apps_list) return;
    char *buf = (char *)s->api->malloc(8192);
    if (!buf) return;
    int n = s->api->apps_list(buf, 8192);
    int i = 0;
    while (i < n && s->napps < MAX_APPS) {
        AppEntry &e = s->apps[s->napps];
        for (unsigned k = 0; k < sizeof(e); k++) ((cravg_u8 *)&e)[k] = 0;
        int col = 0, p = 0;
        char inst_c = '0';
        while (i < n && buf[i] != '\n') {
            if (buf[i] == '\t') { col++; p = 0; i++; continue; }
            char ch = buf[i++];
            auto put = [&](char *dst, int cap) { if (p < cap - 1) { dst[p++] = ch; dst[p] = 0; } };
            switch (col) {
                case 0: put(e.id, sizeof e.id); break;
                case 1: put(e.name, sizeof e.name); break;
                case 2: put(e.name_ru, sizeof e.name_ru); break;
                case 3: put(e.cat, sizeof e.cat); break;
                case 4: put(e.type, sizeof e.type); break;
                case 5: if (p == 0) { inst_c = ch; p = 1; } break;
                case 6: put(e.exec, sizeof e.exec); break;
                case 7: put(e.ext, sizeof e.ext); break;
                case 8: put(e.desc, sizeof e.desc); break;
                case 9: put(e.desc_ru, sizeof e.desc_ru); break;
                default: break;
            }
        }
        if (i < n && buf[i] == '\n') i++;
        if (e.id[0]) {
            e.installed = (inst_c == '1');
            s->napps++;
        }
    }
    s->api->free(buf);
    store_filter(s);
}

static int store_vis_rows(StoreState *s) {
    int avail = s->h - TOP_H - BOT_H - 8;
    int r = avail / (CARD_H + 6);
    return r > 0 ? r : 1;
}

static void store_action_open(StoreState *s, int idx) {
    if (idx < 0 || idx >= s->napps) return;
    const AppEntry &e = s->apps[idx];
    if (s->api->wm_launch) s->api->wm_launch(e.exec);
    int ru = (s->api->locale_get && s->api->locale_get()[0] == 'r');
    scpy(s->status, sizeof s->status, ru ? "Запуск: " : "Launching: ");
    int k = ui_slen(s->status);
    scpy(s->status + k, (int)sizeof s->status - k, ru ? e.name_ru : e.name);
}

static void store_action_install(StoreState *s, int idx) {
    if (idx < 0 || idx >= s->napps || !s->api->pkg_install) return;
    const AppEntry &e = s->apps[idx];
    int ok = (s->api->pkg_install(e.id) == 0);
    int ru = (s->api->locale_get && s->api->locale_get()[0] == 'r');
    if (ok) {
        scpy(s->status, sizeof s->status, ru ? "Установлено: " : "Installed: ");
        if (s->api->notify) s->api->notify(ru ? "Приложение установлено!" : "App installed via stas!");
    } else {
        scpy(s->status, sizeof s->status, ru ? "Ошибка установки: " : "Install failed: ");
    }
    int k = ui_slen(s->status);
    scpy(s->status + k, (int)sizeof s->status - k, e.id);
    store_reload(s);
}

static void store_action_remove(StoreState *s, int idx) {
    if (idx < 0 || idx >= s->napps || !s->api->pkg_remove) return;
    const AppEntry &e = s->apps[idx];
    int ok = (s->api->pkg_remove(e.id) == 0);
    int ru = (s->api->locale_get && s->api->locale_get()[0] == 'r');
    scpy(s->status, sizeof s->status, ok ? (ru ? "Удалено: " : "Removed: ") : (ru ? "Встроенный пакет: " : "Built-in app: "));
    int k = ui_slen(s->status);
    scpy(s->status + k, (int)sizeof s->status - k, e.id);
    store_reload(s);
}

static void on_draw(void *st, int surf, int w, int h) {
    StoreState *s = (StoreState *)st;
    const struct cravg_api *api = s->api;
    s->w = w; s->h = h;
    int ru = (api->locale_get && api->locale_get()[0] == 'r');

    api->gfx_target(surf);
    api->gfx_fill(0, 0, w, h, UI_COL_BG, 255);
    ui_begin(&s->ui, api, s->mx, s->my);

    /* Шапка */
    api->gfx_fill(0, 0, w, TOP_H, UI_COL_BAR, 255);
    api->gfx_fill(0, TOP_H - 1, w, 1, UI_COL_BORDER, 255);

    const char *hdr = ru ? "CravgStore - Приложения (stas)" : "CravgStore - App Manager (stas)";
    api->gfx_text(12, 10, hdr, ui_slen(hdr), UI_COL_GOLD, 1);

    int lang_w = 56;
    int rel_w  = ru ? 84 : 74;
    int search_w = w - 310 - lang_w - rel_w;
    if (search_w < 100) search_w = 100;
    if (search_w > 220) search_w = 220;
    int rx = w - 10 - lang_w;
    ui_button(&s->ui, rx, 7, lang_w, 24, ru ? "RU" : "EN", 0x3A3F58, UI_COL_GOLD, HIT_LANG, 0);
    rx -= (rel_w + 6);
    ui_button(&s->ui, rx, 7, rel_w, 24, ru ? "Обновить" : "Refresh", 0x2B364E, UI_COL_TEXT, HIT_RELOAD, 0);
    rx -= (search_w + 8);
    if (rx > 240) {
        ui_input(&s->ui, rx, 7, search_w, 24, s->search, ru ? "Поиск..." : "Search...", s->search_focus, HIT_SEARCH);
    }

    /* Вкладки категорий */
    int tx = 10;
    for (int i = 0; i < NCATS; i++) {
        const char *lbl = ru ? CATS_RU[i] : CATS_EN[i];
        int tw = ui_text_w(lbl, 1) + 16;
        if (tx + tw > w - 10) break;
        ui_tab(&s->ui, tx, 42, tw, 24, lbl, s->cat == i, HIT_CAT, i);
        tx += tw + 5;
    }

    /* Список карточек приложений */
    int vis = store_vis_rows(s);
    int max_sc = s->nfilt > vis ? s->nfilt - vis : 0;
    if (s->scroll > max_sc) s->scroll = max_sc;
    int list_w = w - 26;
    int y = TOP_H + 8;

    for (int r = 0; r < vis && (s->scroll + r) < s->nfilt; r++) {
        int fi = s->scroll + r;
        int idx = s->filt[fi];
        const AppEntry &e = s->apps[idx];
        int is_sel = (fi == s->sel);

        api->gfx_round(10, y, list_w, CARD_H, 5, is_sel ? UI_COL_CARD_HI : UI_COL_CARD, 255);
        if (is_sel) api->gfx_fill(10, y, 3, CARD_H, UI_COL_ACCENT, 255);
        ui_add_hit(&s->ui, 10, y, list_w - 170, CARD_H, HIT_CARD, fi);

        /* Бейдж типа */
        cravg_u32 tcol = str_eq(e.type, "native") ? 0x2B5B9E : (str_eq(e.type, "wasm") ? 0x6B3FA0 : 0x246B45);
        const char *tlbl = str_eq(e.type, "native") ? "ELF64" : (str_eq(e.type, "wasm") ? "WASM" : "Lua");
        ui_badge(api, 20, y + 8, tlbl, tcol, 0xFFFFFF);

        const char *nm = ru ? e.name_ru : e.name;
        ui_text_fit(api, 78, y + 9, list_w - 260, nm, 0xFFFFFF, 1);

        const char *ds = ru ? e.desc_ru : e.desc;
        ui_text_fit(api, 20, y + 34, list_w - 200, ds, UI_COL_DIM, 1);

        /* Кнопки справа */
        int bx = 10 + list_w - 10;
        if (e.installed) {
            if (str_eq(e.type, "lua")) {
                int rw = ru ? 74 : 64;
                bx -= rw;
                ui_button(&s->ui, bx, y + 17, rw, 26, ru ? "Удалить" : "Remove", UI_COL_RED, 0xFFFFFF, HIT_REM, idx);
                bx -= 6;
            }
            int ow = ru ? 78 : 66;
            bx -= ow;
            ui_button(&s->ui, bx, y + 17, ow, 26, ru ? "Открыть" : "Open", UI_COL_GREEN, 0xFFFFFF, HIT_OPEN, idx);
        } else {
            int iw = ru ? 96 : 78;
            bx -= iw;
            ui_button(&s->ui, bx, y + 17, iw, 26, ru ? "Установить" : "Install", UI_COL_ACCENT, 0xFFFFFF, HIT_INST, idx);
        }

        y += CARD_H + 6;
    }

    if (s->nfilt == 0) {
        const char *emp = ru ? "Ничего не найдено" : "No matching applications";
        api->gfx_text(20, TOP_H + 24, emp, ui_slen(emp), UI_COL_DIM, 1);
    }

    ui_scrollbar(api, w - 12, TOP_H + 6, 8, h - TOP_H - BOT_H - 12, s->nfilt, vis, s->scroll);

    /* Нижняя строка статуса */
    api->gfx_fill(0, h - BOT_H, w, BOT_H, UI_COL_BAR, 255);
    api->gfx_fill(0, h - BOT_H, w, 1, UI_COL_BORDER, 255);
    const char *st_msg = s->status[0] ? s->status
        : (ru ? "Репозиторий: stas (GitHub + офлайн) | Enter: открыть | Колесо: прокрутка"
              : "Repo: stas (GitHub + offline) | Enter: open/install | Wheel: scroll");
    ui_text_fit(api, 10, h - BOT_H + 4, w - 20, st_msg, UI_COL_TEXT, 1);
}

static int on_key(void *st, int key, int mods, int base) {
    StoreState *s = (StoreState *)st;
    (void)mods; (void)base;
    if (key == CRAVG_KEY_UP) {
        if (s->sel > 0) s->sel--;
        if (s->sel < s->scroll) s->scroll = s->sel;
        return 1;
    }
    if (key == CRAVG_KEY_DOWN) {
        if (s->sel + 1 < s->nfilt) s->sel++;
        int vis = store_vis_rows(s);
        if (s->sel >= s->scroll + vis) s->scroll = s->sel - vis + 1;
        return 1;
    }
    if (key == '\n' || key == '\r') {
        if (s->sel >= 0 && s->sel < s->nfilt) {
            int idx = s->filt[s->sel];
            if (s->apps[idx].installed) store_action_open(s, idx);
            else store_action_install(s, idx);
            return 1;
        }
    }
    if (key == 8 || key == 127) {
        if (s->search_len > 0) {
            s->search[--s->search_len] = 0;
            s->scroll = 0;
            store_filter(s);
            return 1;
        }
    } else if (key == 27) {
        if (s->search_len > 0) {
            s->search_len = 0; s->search[0] = 0; s->scroll = 0;
            store_filter(s);
            return 1;
        }
    } else if (key >= 32 && key < 127 && s->search_len < (int)sizeof(s->search) - 1) {
        s->search_focus = 1;
        s->search[s->search_len++] = (char)key;
        s->search[s->search_len] = 0;
        s->scroll = 0;
        store_filter(s);
        return 1;
    }
    return 0;
}

static int on_mouse(void *st, int ev, int x, int y, int btn, int wheel, int mods) {
    StoreState *s = (StoreState *)st;
    (void)mods;
    s->mx = x; s->my = y;
    if (ev == CRAVG_MEV_WHEEL && wheel != 0) {
        s->scroll += (wheel > 0) ? -1 : 1;
        if (s->scroll < 0) s->scroll = 0;
        int vis = store_vis_rows(s);
        int max_sc = s->nfilt > vis ? s->nfilt - vis : 0;
        if (s->scroll > max_sc) s->scroll = max_sc;
        return 1;
    }
    if (ev == CRAVG_MEV_DOWN && btn == 1) {
        int param = 0;
        int hit = ui_hit_test(&s->ui, x, y, &param);
        s->search_focus = (hit == HIT_SEARCH);
        if (hit == HIT_LANG && s->api->locale_get && s->api->locale_set) {
            s->api->locale_set(s->api->locale_get()[0] == 'r' ? "en" : "ru");
            return 1;
        }
        if (hit == HIT_RELOAD) { store_reload(s); return 1; }
        if (hit == HIT_CAT) { s->cat = param; s->scroll = 0; s->sel = 0; store_filter(s); return 1; }
        if (hit == HIT_CARD) { s->sel = param; return 1; }
        if (hit == HIT_OPEN) { store_action_open(s, param); return 1; }
        if (hit == HIT_INST) { store_action_install(s, param); return 1; }
        if (hit == HIT_REM)  { store_action_remove(s, param); return 1; }
        return 1;
    }
    return 0;
}

static void on_close(void *st) {
    StoreState *s = (StoreState *)st;
    s->api->free(s);
}

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    (void)args;
    if (mode == CRAVG_MODE_CLI) {
        char *buf = (char *)api->malloc(8192);
        if (!buf) return -1;
        int n = api->apps_list ? api->apps_list(buf, 8192) : 0;
        api->puts("=== CravgStore App Catalog ===\n");
        for (int i = 0; i < n; i++) api->putc(buf[i]);
        api->free(buf);
        return 0;
    }
    StoreState *s = (StoreState *)api->calloc(1, sizeof(StoreState));
    if (!s) return -1;
    s->api = api;
    s->w = 680; s->h = 460;
    s->mx = -1; s->my = -1;
    store_reload(s);

    int ru = (api->locale_get && api->locale_get()[0] == 'r');
    scpy(out->title, sizeof out->title, ru ? "CravgStore - Магазин приложений" : "CravgStore - App Store");
    scpy(out->class_name, sizeof out->class_name, "cravgstore");
    out->init_w = 680; out->init_h = 460;
    out->min_w = 500;  out->min_h = 320;
    out->state = s;
    out->on_draw = on_draw;
    out->on_key = on_key;
    out->on_mouse = on_mouse;
    out->on_close = on_close;
    return 0;
}
