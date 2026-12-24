/* apps/cravgdemo.cpp - демонстрационное нативное C++ приложение для CravgOS 0.11.0.
 * Показывает: релокацию ELF64, C++ ООП/виртуальные вызовы, глобальные конструкторы, SSE2 float/double,
 * динамическую кучу kheap (new/delete), чтение файлов с ISO9660 и быстрый прямой рендер в пиксели ARGB. */
#include "../sdk/cravg_sdk.h"

namespace {

int g_demo_ctor = 0;
struct DemoInit { DemoInit() { g_demo_ctor = 2026; } };
DemoInit g_demo_init;

struct Button {
    int x, y, w, h;
    const char *label;
    cravg_u32 bg;
};

struct Ripple {
    int x, y;
    int radius;
    cravg_u32 color;
};

class NativeCanvasApp {
public:
    const cravg_api *api;
    int w, h;
    int paused;
    int palette;
    cravg_u32 frame;
    cravg_u32 phase;
    cravg::Vector<void *> allocs;
    cravg::Vector<Ripple> ripples;
    cravg::String iso_note;
    Button btns[5];

    explicit NativeCanvasApp(const cravg_api *a)
        : api(a), w(520), h(360), paused(0), palette(0), frame(0), phase(0) {
        btns[0] = { 8,  30, 68, 22, "Pause",      0x2563EB };
        btns[1] = { 80, 30, 74, 22, "Palette",    0x0D9488 };
        btns[2] = { 158,30, 56, 22, "Beep",       0x7C3AED };
        btns[3] = { 218,30, 92, 22, "+256K Heap", 0xD97706 };
        btns[4] = { 314,30, 82, 22, "Free Heap",  0xDC2626 };

        cravg_u32 sz = 0;
        cravg_u8 *txt = api->iso_read_alloc("/share/v011.txt", &sz);
        if (txt && sz > 0) {
            char line[80];
            size_t k = 0;
            while (k < 78 && k < sz && txt[k] != '\n' && txt[k] != '\r') { line[k] = (char)txt[k]; k++; }
            line[k] = 0;
            iso_note.assign(line);
            api->free(txt);
        } else {
            iso_note.assign("Native C++ ELF64 Runtime (ISO /share/v011.txt N/A)");
        }
    }

    ~NativeCanvasApp() {
        free_all_chunks();
    }

    void free_all_chunks() {
        for (size_t i = 0; i < allocs.size(); i++) {
            if (allocs[i]) api->free(allocs[i]);
        }
        allocs.clear();
    }

    int tick(cravg_u32 dt) {
        if (paused) return 0;
        phase += (dt > 0 && dt < 100) ? dt : 16;
        for (size_t i = 0; i < ripples.size(); ) {
            ripples[i].radius += 3;
            if (ripples[i].radius > 90) {
                ripples[i] = ripples[ripples.size() - 1];
                ripples.pop_back();
            } else {
                i++;
            }
        }
        return 1;
    }

    void draw_canvas_pixels(cravg_u32 *px, int sw, int sh, int vx, int vy, int vw, int vh) {
        if (!px || vw <= 0 || vh <= 0) return;
        int t = (int)(phase >> 3);
        for (int y = 0; y < vh; y++) {
            int gy = vy + y;
            if (gy < 0 || gy >= sh) continue;
            cravg_u32 *row = px + gy * sw + vx;
            int dy = y - vh / 2;
            for (int x = 0; x < vw; x++) {
                int gx = vx + x;
                if (gx < 0 || gx >= sw) continue;
                int dx = x - vw / 2;
                int v = ((x + t) ^ (y - (t >> 1))) + ((dx * dx + dy * dy) >> 6);
                unsigned c1 = (unsigned)(v & 255);
                unsigned c2 = (unsigned)(((x * 255) / vw + t) & 255);
                unsigned c3 = (unsigned)(((y * 255) / vh - t) & 255);
                cravg_u32 r, g, b;
                if (palette == 0) {
                    r = (c1 >> 2) + 18; g = (c2 >> 1) + 40; b = (c3 >> 1) + 95;
                } else if (palette == 1) {
                    r = (c2 >> 1) + 85; g = (c1 >> 2) + 25; b = (c3 >> 2) + 40;
                } else {
                    r = (c1 >> 2) + 15; g = (c3 >> 1) + 75; b = (c2 >> 2) + 35;
                }
                if (r > 255) r = 255;
                if (g > 255) g = 255;
                if (b > 255) b = 255;
                row[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
            }
        }
        /* Рисуем кольца от кликов мыши прямо в буфер пикселей */
        for (size_t i = 0; i < ripples.size(); i++) {
            const Ripple &rp = ripples[i];
            int r2_in = (rp.radius - 2) * (rp.radius - 2);
            int r2_out = (rp.radius + 2) * (rp.radius + 2);
            int y0 = rp.y - rp.radius - 2, y1 = rp.y + rp.radius + 2;
            int x0 = rp.x - rp.radius - 2, x1 = rp.x + rp.radius + 2;
            if (y0 < vy) y0 = vy;
            if (y1 >= vy + vh) y1 = vy + vh - 1;
            if (x0 < vx) x0 = vx;
            if (x1 >= vx + vw) x1 = vx + vw - 1;
            for (int py = y0; py <= y1; py++) {
                int dy = py - rp.y;
                cravg_u32 *row = px + py * sw;
                for (int px_i = x0; px_i <= x1; px_i++) {
                    int dx = px_i - rp.x;
                    int d2 = dx * dx + dy * dy;
                    if (d2 >= r2_in && d2 <= r2_out) row[px_i] = 0xFF000000u | rp.color;
                }
            }
        }
    }

    void draw(int surf, int cw, int ch) {
        w = cw; h = ch; frame++;
        api->gfx_target(surf);
        api->gfx_fill(0, 0, cw, ch, 0x111622, 255);
        api->gfx_fill(0, 0, cw, 26, 0x1E293B, 255);

        char hdr[96];
        int hn = snprintf(hdr, sizeof hdr, "CravgOS %s Native C++ ELF64 Demo  [ABI v%u]",
                          api->os_version ? api->os_version : "0.11.0", (unsigned)api->abi_version);
        api->gfx_text(8, 5, hdr, hn, 0x38BDF8, 1);

        btns[0].label = paused ? "Play" : "Pause";
        for (int i = 0; i < 5; i++) {
            const Button &b = btns[i];
            api->gfx_fill(b.x, b.y, b.w, b.h, b.bg, 255);
            int lx = b.x + (b.w - (int)strlen(b.label) * 8) / 2;
            api->gfx_text(lx, b.y + 3, b.label, (int)strlen(b.label), 0xFFFFFF, 1);
        }

        int vx = 8, vy = 58, vw = cw - 16, vh = ch - 116;
        if (vw > 16 && vh > 16) {
            int sw = 0, sh = 0;
            cravg_u32 *px = api->gfx_pixels(surf, &sw, &sh);
            if (px) draw_canvas_pixels(px, sw, sh, vx, vy, vw, vh);
            api->gfx_text(vx + 8, vy + 8, "Direct ARGB u32* C++ Pixel Rasterizer (click to ripple)", 55, 0xFFFFFF, 1);
        }

        cravg_u64 used = 0, fr = 0, tot = 0; cravg_u32 blks = 0;
        if (api->heap_stats) api->heap_stats(&used, &fr, &tot, &blks);
        char st1[112];
        int n1 = snprintf(st1, sizeof st1, "kheap: %llu / %llu KiB (%u blocks)  extra=%u x 256K  frame=%u",
                          (unsigned long long)(used / 1024), (unsigned long long)(tot / 1024),
                          (unsigned)blks, (unsigned)allocs.size(), (unsigned)frame);
        api->gfx_fill(0, ch - 52, cw, 52, 0x172033, 255);
        api->gfx_text(8, ch - 46, st1, n1, 0x4ADE80, 1);
        api->gfx_text(8, ch - 24, iso_note.c_str(), (int)iso_note.size(), 0xCBD5E1, 1);
    }

    int mouse(int ev, int x, int y, int btn) {
        if (ev != CRAVG_MEV_DOWN || btn != 1) return 0;
        for (int i = 0; i < 5; i++) {
            const Button &b = btns[i];
            if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) {
                if (i == 0) paused = !paused;
                else if (i == 1) palette = (palette + 1) % 3;
                else if (i == 2 && api->audio_tone) api->audio_tone(660, 110);
                else if (i == 3) {
                    void *p = api->malloc(256 * 1024);
                    if (p) { memset(p, 0x5A, 4096); allocs.push_back(p); }
                } else if (i == 4) {
                    free_all_chunks();
                }
                return 1;
            }
        }
        if (y >= 58 && y < h - 56) {
            static const cravg_u32 cols[4] = { 0x38BDF8, 0x4ADE80, 0xFACC15, 0xF472B6 };
            Ripple rp = { x, y, 4, cols[ripples.size() & 3] };
            ripples.push_back(rp);
            return 1;
        }
        return 0;
    }

    int key(int k) {
        if (k == ' ') { paused = !paused; return 1; }
        if (k == 'p' || k == 'P') { palette = (palette + 1) % 3; return 1; }
        return 0;
    }
};

void cb_draw(void *st, int s, int w, int h) { static_cast<NativeCanvasApp *>(st)->draw(s, w, h); }
int  cb_tick(void *st, cravg_u32 dt) { return static_cast<NativeCanvasApp *>(st)->tick(dt); }
int  cb_key(void *st, int k, int, int) { return static_cast<NativeCanvasApp *>(st)->key(k); }
int  cb_mouse(void *st, int ev, int x, int y, int btn, int, int) { return static_cast<NativeCanvasApp *>(st)->mouse(ev, x, y, btn); }
void cb_resize(void *st, int w, int h) { auto *a = static_cast<NativeCanvasApp *>(st); a->w = w; a->h = h; }
void cb_close(void *st) { delete static_cast<NativeCanvasApp *>(st); }

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *, struct cravg_app_desc *out) {
    if (mode == CRAVG_MODE_CLI) {
        /* Проверка SSE2 double, кучи kheap и глобального конструктора C++ */
        volatile double a = 3.5, b = 4.0;
        int prod = (int)(a * b + 0.5);
        cravg_u64 u0 = 0, f0 = 0, t0 = 0; cravg_u32 b0 = 0;
        if (api->heap_stats) api->heap_stats(&u0, &f0, &t0, &b0);
        void *blk = api->malloc(64 * 1024);
        int mem_ok = blk != nullptr;
        if (blk) { memset(blk, 0xAB, 64 * 1024); api->free(blk); }
        char msg[192];
        snprintf(msg, sizeof msg,
                 "cravgdemo ELF64 OK | ctor=%d | SSE2(3.5*4)=%d | 64K alloc=%s | kheap=%llu/%llu KiB\n",
                 g_demo_ctor, prod, mem_ok ? "ok" : "fail",
                 (unsigned long long)(u0 / 1024), (unsigned long long)(t0 / 1024));
        api->puts(msg);
        return (g_demo_ctor == 2026 && prod == 14 && mem_ok) ? 0 : 1;
    }

    NativeCanvasApp *app = new NativeCanvasApp(api);
    if (!app) return -1;
    strcpy(out->title, "Native C++ Canvas - cravgdemo");
    strcpy(out->class_name, "cravgdemo");
    out->init_w = 520; out->init_h = 360;
    out->min_w = 410; out->min_h = 260;
    out->state = app;
    out->on_draw = cb_draw;
    out->on_tick = cb_tick;
    out->on_key = cb_key;
    out->on_mouse = cb_mouse;
    out->on_resize = cb_resize;
    out->on_close = cb_close;
    return 0;
}
