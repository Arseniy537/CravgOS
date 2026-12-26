/* apps/cravgview.cpp - нативный просмотрщик изображений CravgOS 0.13.0 (PNG / JPEG / GIF / WebP / BMP).
 * Поддержка: безлимитные файлы из RAMFS (/downloads/) и ISO9660 (/share/), масштаб, панорамирование,
 * перелистывание каталога (< / >), и установка фото на обои рабочего стола (Set Wallpaper). */
#include "../sdk/cravg_sdk.h"
#include "webp_dec.h"

namespace {

static bool ends_ci(const char *s, const char *suf) {
    size_t sl = strlen(s), fl = strlen(suf);
    if (fl > sl) return false;
    for (size_t i = 0; i < fl; i++) {
        if (tolower((unsigned char)s[sl - fl + i]) != tolower((unsigned char)suf[i])) return false;
    }
    return true;
}

static bool is_img_name(const char *s) {
    return ends_ci(s, ".png") || ends_ci(s, ".jpg") || ends_ci(s, ".jpeg") ||
           ends_ci(s, ".gif") || ends_ci(s, ".webp") || ends_ci(s, ".bmp");
}

static void scpy(char *d, size_t max, const char *s) {
    if (!d || !max) return;
    size_t i = 0;
    if (s) while (s[i] && i + 1 < max) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static const char *detect_fmt(const uint8_t *d, size_t n) {
    if (!d || n < 4) return "RAW";
    if (n >= 8 && d[0] == 0x89 && d[1] == 'P' && d[2] == 'N' && d[3] == 'G') return "PNG";
    if (d[0] == 0xFF && d[1] == 0xD8) return "JPEG";
    if (d[0] == 'G' && d[1] == 'I' && d[2] == 'F') return "GIF";
    if (cravg_webp::is_webp(d, n)) return "WebP";
    if (d[0] == 'B' && d[1] == 'M') return "BMP";
    return "IMG";
}

struct ViewerApp {
    const cravg_api *api;
    int win_w, win_h;

    int img_surf;
    int img_w, img_h;
    uint32_t file_size;
    char cur_path[128];
    char cur_fmt[16];
    char status_msg[128];

    // Галерея файлов
    static constexpr int MAX_FILES = 64;
    char files[MAX_FILES][128];
    int nfiles;
    int cur_idx;

    // Вид / зум / панорамирование
    int zoom_pct; // 0 = Fit, иначе 25..400
    int pan_x, pan_y;
    bool dragging;
    int drag_lx, drag_ly;

    static constexpr int TB_H = 30;
    static constexpr int SB_H = 22;

    explicit ViewerApp(const cravg_api *a)
        : api(a), win_w(720), win_h(520), img_surf(0), img_w(0), img_h(0), file_size(0),
          nfiles(0), cur_idx(-1), zoom_pct(0), pan_x(0), pan_y(0), dragging(false), drag_lx(0), drag_ly(0) {
        cur_path[0] = 0;
        scpy(cur_fmt, sizeof cur_fmt, "-");
        scpy(status_msg, sizeof status_msg, "Ready");
    }

    ~ViewerApp() {
        if (img_surf > 0) { api->gfx_free(img_surf); img_surf = 0; }
    }

    void add_file_unique(const char *p) {
        if (!p || !*p || nfiles >= MAX_FILES) return;
        for (int i = 0; i < nfiles; i++) if (strcmp(files[i], p) == 0) return;
        scpy(files[nfiles++], sizeof files[0], p);
    }

    void scan_dir(const char *dir) {
        if (!api->fs_list_dir) return;
        char buf[2048];
        if (api->fs_list_dir(dir, buf, (int)sizeof buf) <= 0) return;
        const char *p = buf;
        while (*p && nfiles < MAX_FILES) {
            char name[64]; int k = 0;
            while (*p && *p != '\n' && k < 63) name[k++] = *p++;
            name[k] = 0;
            if (*p == '\n') p++;
            if (k > 0 && name[k - 1] != '/' && is_img_name(name)) {
                char full[128];
                if (strcmp(dir, "/") == 0) snprintf(full, sizeof full, "/%s", name);
                else snprintf(full, sizeof full, "%s/%s", dir, name);
                add_file_unique(full);
            }
        }
    }

    void refresh_gallery(const char *initial_path) {
        nfiles = 0;
        if (initial_path && *initial_path) add_file_unique(initial_path);
        scan_dir("/downloads");
        scan_dir("/home");
        // Встроенный WebP-пример на ISO9660
        uint32_t isz = 0; int idir = 0;
        if (api->iso_stat && api->iso_stat("/share/demo.webp", &isz, &idir) == 0 && !idir) {
            add_file_unique("/share/demo.webp");
        }
    }

    bool load_image(const char *path) {
        if (img_surf > 0) { api->gfx_free(img_surf); img_surf = 0; }
        img_w = img_h = 0; file_size = 0;
        zoom_pct = 0; pan_x = pan_y = 0;
        scpy(cur_path, sizeof cur_path, path ? path : "");

        if (!path || !*path) {
            scpy(status_msg, sizeof status_msg, "No images found. Download photos in LiteWeb!");
            return false;
        }

        uint32_t sz = 0;
        uint8_t *raw = nullptr;
        if (api->fs_read_alloc && api->fs_exists(path)) {
            raw = api->fs_read_alloc(path, &sz);
        }
        if (!raw && api->iso_read_alloc) {
            raw = api->iso_read_alloc(path, &sz);
        }
        if (!raw || sz == 0) {
            if (raw) api->free(raw);
            snprintf(status_msg, sizeof status_msg, "Cannot read: %s", path);
            return false;
        }
        file_size = sz;
        scpy(cur_fmt, sizeof cur_fmt, detect_fmt(raw, sz));

        int surf = -1, w = 0, h = 0;
        if (cravg_webp::is_webp(raw, sz)) {
            uint32_t *argb = cravg_webp::decode_argb(raw, sz, &w, &h);
            if (argb && w > 0 && h > 0) {
                surf = api->gfx_surface(w, h);
                if (surf > 0) {
                    int sw = 0, sh = 0;
                    uint32_t *dst = api->gfx_pixels(surf, &sw, &sh);
                    if (dst && sw == w && sh == h) memcpy(dst, argb, (size_t)w * (size_t)h * 4);
                }
                free(argb);
            }
        } else if (sz >= 54 && raw[0] == 'B' && raw[1] == 'M') {
            surf = api->gfx_load_bmp(raw, (int)sz);
            if (surf > 0) api->gfx_pixels(surf, &w, &h);
        } else if (api->img_decode_surf) {
            surf = api->img_decode_surf(raw, sz, &w, &h);
        }
        api->free(raw);

        if (surf <= 0 || w <= 0 || h <= 0) {
            if (surf > 0) api->gfx_free(surf);
            snprintf(status_msg, sizeof status_msg, "Unsupported or damaged %s: %s", cur_fmt, path);
            return false;
        }
        img_surf = surf;
        img_w = w;
        img_h = h;
        snprintf(status_msg, sizeof status_msg, "%s | %dx%d | %u B", cur_fmt, img_w, img_h, file_size);
        for (int i = 0; i < nfiles; i++) if (strcmp(files[i], path) == 0) { cur_idx = i; break; }
        return true;
    }

    bool set_as_wallpaper() {
        if (img_surf <= 0 || img_w <= 0 || img_h <= 0) return false;
        int sw = 0, sh = 0;
        const uint32_t *src = api->gfx_pixels(img_surf, &sw, &sh);
        if (!src || sw <= 0 || sh <= 0) return false;

        // Экспортируем 24-бит BMP (масштабируем до 640x480 если крупнее, чтобы быстро грузился на обои)
        int ow = sw, oh = sh;
        if (ow > 640) { oh = oh * 640 / ow; ow = 640; }
        if (oh > 480) { ow = ow * 480 / oh; oh = 480; }
        if (ow < 1) ow = 1;
        if (oh < 1) oh = 1;
        int stride = (ow * 3 + 3) & ~3;
        uint32_t img_bytes = (uint32_t)stride * (uint32_t)oh;
        uint32_t total = 54u + img_bytes;
        uint8_t *bmp = (uint8_t *)malloc(total);
        if (!bmp) { scpy(status_msg, sizeof status_msg, "Out of memory exporting wallpaper"); return false; }
        memset(bmp, 0, 54);
        bmp[0] = 'B'; bmp[1] = 'M';
        bmp[2] = (uint8_t)total; bmp[3] = (uint8_t)(total >> 8); bmp[4] = (uint8_t)(total >> 16); bmp[5] = (uint8_t)(total >> 24);
        bmp[10] = 54;
        bmp[14] = 40;
        bmp[18] = (uint8_t)ow; bmp[19] = (uint8_t)(ow >> 8);
        bmp[22] = (uint8_t)oh; bmp[23] = (uint8_t)(oh >> 8);
        bmp[26] = 1; bmp[28] = 24;
        bmp[34] = (uint8_t)img_bytes; bmp[35] = (uint8_t)(img_bytes >> 8); bmp[36] = (uint8_t)(img_bytes >> 16); bmp[37] = (uint8_t)(img_bytes >> 24);

        for (int y = 0; y < oh; y++) {
            int sy = (int)((uint64_t)y * (uint64_t)sh / (uint64_t)oh);
            uint8_t *row = bmp + 54 + (size_t)(oh - 1 - y) * (size_t)stride;
            for (int x = 0; x < ow; x++) {
                int sx = (int)((uint64_t)x * (uint64_t)sw / (uint64_t)ow);
                uint32_t px = src[sy * sw + sx];
                row[x * 3 + 0] = (uint8_t)(px & 0xFF);
                row[x * 3 + 1] = (uint8_t)((px >> 8) & 0xFF);
                row[x * 3 + 2] = (uint8_t)((px >> 16) & 0xFF);
            }
            for (int p = ow * 3; p < stride; p++) row[p] = 0;
        }
        api->fs_mkdir("/etc");
        api->fs_mkdir("/etc/cravgwm");
        int wr = api->fs_write("/etc/cravgwm/wallpaper.bmp", bmp, (int)total, 0);
        free(bmp);
        if (wr != (int)total) {
            scpy(status_msg, sizeof status_msg, "Failed to save /etc/cravgwm/wallpaper.bmp");
            return false;
        }
        const char *cfg =
            "<!-- CravgOS Wallpaper -->\n"
            "<cravgbg mode=\"image\" image=\"/etc/cravgwm/wallpaper.bmp\" color1=\"#1B2E4B\" color2=\"#0F1929\"/>\n";
        api->fs_write("/etc/cravgwm/cravgbg.xml", cfg, (int)strlen(cfg), 0);
        scpy(status_msg, sizeof status_msg, "Wallpaper updated! (/etc/cravgwm/wallpaper.bmp)");
        return true;
    }

    void draw_btn(int x, int y, int w, int h, const char *lbl, uint32_t bg) {
        api->gfx_round(x, y, w, h, 3, bg, 255);
        int tw = (int)strlen(lbl) * 8;
        api->gfx_text(x + (w - tw) / 2, y + (h - 16) / 2, lbl, (int)strlen(lbl), 0xF0F4F8, 1);
    }

    void draw(int surf, int w, int h) {
        win_w = w; win_h = h;
        api->gfx_target(surf);
        api->gfx_clip(0, 0, w, h);
        api->gfx_fill(0, 0, w, h, 0x12161E, 255);

        // Тулбар
        api->gfx_fill(0, 0, w, TB_H, 0x1E2532, 255);
        api->gfx_fill(0, TB_H - 1, w, 1, 0x303B4E, 255);
        draw_btn(6,   4, 34, 22, "<", 0x2C3A52);
        draw_btn(44,  4, 34, 22, ">", 0x2C3A52);
        draw_btn(86,  4, 28, 22, "-", 0x2C3A52);
        draw_btn(118, 4, 38, 22, "Fit", zoom_pct == 0 ? 0x2A66C9 : 0x2C3A52);
        draw_btn(160, 4, 42, 22, "100%", zoom_pct == 100 ? 0x2A66C9 : 0x2C3A52);
        draw_btn(206, 4, 28, 22, "+", 0x2C3A52);
        draw_btn(244, 4, 92, 22, "Wallpaper", 0x2B6A4A);

        char info[64];
        if (nfiles > 0 && cur_idx >= 0) snprintf(info, sizeof info, "[%d/%d] %s", cur_idx + 1, nfiles, cur_path);
        else snprintf(info, sizeof info, "%s", cur_path[0] ? cur_path : "(no file)");
        int maxc = (w - 350) / 8;
        if (maxc > 4) {
            int il = (int)strlen(info);
            if (il > maxc) il = maxc;
            api->gfx_text(346, 7, info, il, 0xCBD5E1, 1);
        }

        // Область просмотра
        int vy = TB_H, vh = h - TB_H - SB_H;
        api->gfx_clip(0, vy, w, vh);
        // Шахматный фон для прозрачности
        for (int cy = vy; cy < vy + vh; cy += 16) {
            for (int cx = 0; cx < w; cx += 16) {
                uint32_t c = (((cx >> 4) + (cy >> 4)) & 1) ? 0x1A202B : 0x151A24;
                api->gfx_fill(cx, cy, 16, 16, c, 255);
            }
        }
        if (img_surf > 0 && img_w > 0 && img_h > 0 && vh > 0) {
            int dw, dh;
            if (zoom_pct == 0) {
                int avail_w = w - 16, avail_h = vh - 16;
                if (avail_w < 16) avail_w = 16;
                if (avail_h < 16) avail_h = 16;
                dw = img_w; dh = img_h;
                if (dw > avail_w || dh > avail_h || (dw < avail_w / 2 && dh < avail_h / 2)) {
                    if (dw * avail_h > dh * avail_w) { dw = avail_w; dh = img_h * avail_w / img_w; }
                    else { dh = avail_h; dw = img_w * avail_h / img_h; }
                }
            } else {
                dw = img_w * zoom_pct / 100;
                dh = img_h * zoom_pct / 100;
            }
            if (dw < 4) dw = 4;
            if (dh < 4) dh = 4;
            int dx = (w - dw) / 2 + pan_x;
            int dy = vy + (vh - dh) / 2 + pan_y;
            api->gfx_scale(img_surf, dx, dy, dw, dh, 255);
        } else {
            const char *m = "CravgView: PNG / JPEG / GIF / WebP / BMP";
            api->gfx_text((w - (int)strlen(m) * 8) / 2, vy + vh / 2 - 8, m, (int)strlen(m), 0x8B9BB4, 1);
        }

        // Статус-бар
        api->gfx_clip(0, 0, w, h);
        api->gfx_fill(0, h - SB_H, w, SB_H, 0x1A212D, 255);
        api->gfx_fill(0, h - SB_H, w, 1, 0x303B4E, 255);
        char sb[160];
        if (zoom_pct == 0) snprintf(sb, sizeof sb, "%s  |  Zoom: Fit  |  Left/Right: Gallery, +/-: Zoom, W: Wallpaper", status_msg);
        else snprintf(sb, sizeof sb, "%s  |  Zoom: %d%%  |  Drag to pan, 0: Fit", status_msg, zoom_pct);
        api->gfx_text(8, h - SB_H + 3, sb, (int)strlen(sb), 0xB8C7DC, 1);
    }

    int step_file(int dir) {
        if (nfiles <= 0) return 0;
        int nx = (cur_idx < 0) ? 0 : (cur_idx + dir + nfiles) % nfiles;
        load_image(files[nx]);
        return 1;
    }

    int on_key(int key, int /*mods*/, int base) {
        int k = base ? base : key;
        if (key == CRAVG_KEY_LEFT || k == 'p') return step_file(-1);
        if (key == CRAVG_KEY_RIGHT || k == 'n' || key == ' ') return step_file(1);
        if (key == '+' || key == '=') { zoom_pct = (zoom_pct == 0) ? 125 : (zoom_pct + 25 > 400 ? 400 : zoom_pct + 25); return 1; }
        if (key == '-' || key == '_') { zoom_pct = (zoom_pct == 0) ? 75 : (zoom_pct - 25 < 25 ? 25 : zoom_pct - 25); return 1; }
        if (key == '0') { zoom_pct = 0; pan_x = pan_y = 0; return 1; }
        if (key == '1') { zoom_pct = 100; pan_x = pan_y = 0; return 1; }
        if (k == 'w' || k == 'W') { set_as_wallpaper(); return 1; }
        return 0;
    }

    int on_mouse(int ev, int x, int y, int btn, int wheel) {
        if (ev == CRAVG_MEV_WHEEL && wheel != 0) {
            int cur = zoom_pct == 0 ? 100 : zoom_pct;
            cur += (wheel > 0 ? 25 : -25);
            if (cur < 25) cur = 25;
            if (cur > 400) cur = 400;
            zoom_pct = cur;
            return 1;
        }
        if (ev == CRAVG_MEV_DOWN && (btn & 1)) {
            if (y < TB_H) {
                if (x >= 6 && x < 40) return step_file(-1);
                if (x >= 44 && x < 78) return step_file(1);
                if (x >= 86 && x < 114) { zoom_pct = (zoom_pct == 0) ? 75 : (zoom_pct - 25 < 25 ? 25 : zoom_pct - 25); return 1; }
                if (x >= 118 && x < 156) { zoom_pct = 0; pan_x = pan_y = 0; return 1; }
                if (x >= 160 && x < 202) { zoom_pct = 100; pan_x = pan_y = 0; return 1; }
                if (x >= 206 && x < 234) { zoom_pct = (zoom_pct == 0) ? 125 : (zoom_pct + 25 > 400 ? 400 : zoom_pct + 25); return 1; }
                if (x >= 244 && x < 336) { set_as_wallpaper(); return 1; }
                return 0;
            }
            dragging = true; drag_lx = x; drag_ly = y;
            return 0;
        }
        if (ev == CRAVG_MEV_UP) { dragging = false; return 0; }
        if (ev == CRAVG_MEV_MOVE && dragging) {
            pan_x += (x - drag_lx); pan_y += (y - drag_ly);
            drag_lx = x; drag_ly = y;
            return 1;
        }
        return 0;
    }
};

static void v_draw(void *s, int sf, int w, int h) { static_cast<ViewerApp *>(s)->draw(sf, w, h); }
static int  v_tick(void *, cravg_u32) { return 0; }
static int  v_key(void *s, int k, int m, int b) { return static_cast<ViewerApp *>(s)->on_key(k, m, b); }
static int  v_mouse(void *s, int e, int x, int y, int b, int w, int) { return static_cast<ViewerApp *>(s)->on_mouse(e, x, y, b, w); }
static void v_resize(void *s, int w, int h) { auto *a = static_cast<ViewerApp *>(s); a->win_w = w; a->win_h = h; }
static void v_close(void *s) { delete static_cast<ViewerApp *>(s); }

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    if (mode == CRAVG_MODE_CLI) {
        api->puts("CravgView 0.13.0 — PNG / JPEG / GIF / WebP / BMP photo viewer (open in WM mode)\n");
        return 0;
    }
    ViewerApp *app = new ViewerApp(api);
    if (!app) return -1;
    const char *arg = (args && *args) ? args : "";
    while (*arg == ' ') arg++;
    app->refresh_gallery(arg);
    if (*arg) app->load_image(arg);
    else if (app->nfiles > 0) app->load_image(app->files[0]);

    scpy(out->title, sizeof out->title, "CravgView - Photo Viewer");
    scpy(out->class_name, sizeof out->class_name, "cravgview");
    out->init_w = 720; out->init_h = 520;
    out->min_w = 420;  out->min_h = 300;
    out->state = app;
    out->on_draw = v_draw;
    out->on_tick = v_tick;
    out->on_key = v_key;
    out->on_mouse = v_mouse;
    out->on_resize = v_resize;
    out->on_close = v_close;
    return 0;
}
