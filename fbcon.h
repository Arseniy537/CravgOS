/* fbcon.h - текстовая консоль поверх пиксельного режима и команды wm / wmboot / textboot / gfxinfo.
 * В пиксельном режиме видеопамять 0xB8000 не отображается, поэтому ядро продолжает писать в неё как раньше,
 * а fbc_sync() перерисовывает изменившиеся клетки 80x25 на экран шрифтом 8x16 (масштаб - целое число раз). */
#ifndef FBCON_H
#define FBCON_H
#include "version.h"
#ifndef XBSS
#define XBSS
#endif
#ifndef GX_MOUSE_INIT
#define GX_MOUSE_INIT() do {} while (0)
#endif
static int stas_try_app(const char *cmd);              /* stas.h */
static void stas_install(const char *name);
static void stas_update(void);
static void stas_wm_offline(const char *const *pkgs, unsigned n);
static void reboot(void);
static u16 fbc_shadow[W * H] XBSS;
static int fbc_scale = 1, fbc_ox, fbc_oy, fbc_curx = -1, fbc_cury = -1, fbc_curvis;
static u32 fbc_last;
static const u32 fbc_pal[16] = { 0x000000, 0x0000AA, 0x00AA00, 0x00AAAA, 0xAA0000, 0xAA00AA, 0xAA5500, 0xAAAAAA,
                                 0x555555, 0x5555FF, 0x55FF55, 0x55FFFF, 0xFF5555, 0xFF55FF, 0xFFFF55, 0xFFFFFF };
static inline void fbc_put(int px, int py, u32 rgb) {
    volatile u32 *d = (volatile u32 *)(gx_lfb + (u32)py * gx_pitch) + px;
    if (gx_rp == 16 && gx_gp == 8 && gx_bp == 0) *d = rgb;
    else *d = ((rgb >> 16) & 255) << gx_rp | ((rgb >> 8) & 255) << gx_gp | (rgb & 255) << gx_bp;
}
static void fbc_cell(int x, int y, u16 v, int cursor_here) {
    u32 fg = fbc_pal[(v >> 8) & 15], bg = fbc_pal[(v >> 12) & 15];
    const u8 *g = gx_font + (v & 255) * 16;
    int s = fbc_scale;
    for (int r = 0; r < 16; r++) {
        u8 bits = g[r];
        int under = cursor_here && r >= 14;
        for (int c = 0; c < 8; c++) {
            u32 col = (under || (bits & (0x80 >> c))) ? fg : bg;
            for (int sy = 0; sy < s; sy++) for (int sx = 0; sx < s; sx++) fbc_put(fbc_ox + (x * 8 + c) * s + sx, fbc_oy + (y * 16 + r) * s + sy, col);
        }
    }
}
static void fbc_sync(void) {
    if (!gx_ok || gx_wm) return;
    u32 now = now_ms();
    if (!fbc_force && now - fbc_last < 12) return;
    fbc_last = now;
    if (fbc_force) {                                   /* полная перерисовка: чёрный фон и все клетки заново */
        for (int j = 0; j < gx_h; j++) for (int i = 0; i < gx_w; i++) fbc_put(i, j, 0);
        for (int i = 0; i < W * H; i++) fbc_shadow[i] = (u16)~vga[i];
        fbc_curx = fbc_cury = -1; fbc_force = 0;
    }
    int vis = fbc_cur && ((now >> 9) & 1) == 0 && cx >= 0 && cx < W && cy >= 0 && cy < H;
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        u16 v = vga[y * W + x];
        int cur_here = vis && x == cx && y == cy;
        int was_cur = fbc_curvis && x == fbc_curx && y == fbc_cury;
        if (v != fbc_shadow[y * W + x] || cur_here != was_cur) { fbc_cell(x, y, v, cur_here); fbc_shadow[y * W + x] = v; }
    }
    fbc_curx = cx; fbc_cury = cy; fbc_curvis = vis;
}
/* вызывается при старте ядра: включить пиксельный режим, если загрузчик его включил (fbinfo) */
static void gfx_boot(void) {
    if (*(const u32 *)fbinfo != 0x31494246u || fbinfo[14] != 32) return;
    u32 base = *(const u32 *)(fbinfo + 4), pitch = *(const u16 *)(fbinfo + 12);
    int w = *(const u16 *)(fbinfo + 8), h = *(const u16 *)(fbinfo + 10);
    if (base < 0x100000u || w < 320 || h < 200 || w > 4096 || h > 4096 || pitch < (u32)w * 4u) return;
    u8 *arena = (u8 *)0x1000000;
    u32 avail = 0;
#ifdef HI_GX_ARENA
    if (hi_gx_bytes >= 16u * 1024u * 1024u) {
        arena = (u8 *)hi_gx_base;
        avail = hi_gx_bytes;
    } else
#endif
    {
        u32 mb = mem_mib();
        if (mb < 40) return;                           /* на поверхности нужно >= 16 МиБ после 16 МиБ ядра и запаса сверху */
        u32 reserve = (mb <= 96u) ? 8u : 4u;
        if (mb <= 16u + reserve) return;
        u32 avail_mb = mb - 16u - reserve;
        if (avail_mb < 16u) return;
        if (avail_mb > 96u) avail_mb = 96u;
        avail = avail_mb * 1024u * 1024u;
    }
    u64 lfb_end = (u64)base + (u64)pitch * (u64)h;
    if ((u64)base < (u64)(uintptr_t)arena + (u64)avail && lfb_end > (u64)(uintptr_t)arena) return;
    vga = vga_mem;
    for (int i = 0; i < W * H; i++) vga_mem[i] = (0x0E << 8) | ' ';
    int nz = 0;
    for (int i = 0; i < 4096; i++) { gx_font[i] = romfont[i]; if (romfont[i]) nz++; }
    gx_font_ok = nz > 200;
    for (int i = 0; i < CYR_N; i++) for (int r = 0; r < 16; r++) gx_font[cyr_code[i] * 16 + r] = cyr_font[i][r];
    if (gx_setup((u8 *)(uintptr_t)base, pitch, w, h, fbinfo[15], fbinfo[16], fbinfo[17], arena, avail) < 0) return;
    fbc_scale = 1;
    while (w >= 640 * (fbc_scale + 1) && h >= 400 * (fbc_scale + 1)) fbc_scale++;
    fbc_ox = (w - 640 * fbc_scale) / 2; fbc_oy = (h - 400 * fbc_scale) / 2;
    fbc_force = 1;
    fbc_sync();
}
static void cmd_gfxinfo(void) {
    if (!gx_ok) {
        puts("Text mode: no pixel framebuffer. Run 'wmboot' to reboot into 1024x768 pixel mode.\n");
        if (*(const u32 *)fbinfo == 0x31494246u) puts("(the loader set a mode, but it was not usable: not enough RAM or unsupported pixel format)\n");
        return;
    }
    puts("Pixel mode: "); putu((u32)gx_w); putc('x'); putu((u32)gx_h); puts(" 32 bpp, framebuffer at 0x");
    puthex((u32)(uintptr_t)gx_lfb, 8); puts(", pitch "); putu(gx_pitch);
    puts("\nColor order: R<<"); putu((u32)gx_rp); puts(" G<<"); putu((u32)gx_gp); puts(" B<<"); putu((u32)gx_bp);
    puts("\nSurface memory: "); putu(gx_memsz / 1024 / 1024); puts(" MiB, free "); putu(gx_free_bytes() / 1024 / 1024); puts(" MiB\n");
    puts("Console font: "); puts(gx_font_ok ? "BIOS 8x16 + Cyrillic" : "missing (text will be blank)"); puts(", text scale x"); putu((u32)fbc_scale); putc('\n');
}
static void wm_get_default(char *out, int cap) {
    int i = 0;
    const char *def = "cravgwm";
    int fi = fs_resolve("/etc/wm.conf");
    if (fi >= 0 && !fsn[fi].dir && fsn[fi].size > 0 && fsdata[fi]) {
        const char *s = (const char *)fsdata[fi];
        u32 n = fsn[fi].size;
        while (n > 0 && (*s == ' ' || *s == '\n' || *s == '\r')) { s++; n--; }
        while (n > 0 && i < cap - 1 && *s != '\n' && *s != '\r' && *s != ' ') { out[i++] = *s++; n--; }
        out[i] = 0;
        if (i > 0) return;
    }
    while (def[i] && i < cap - 1) { out[i] = def[i]; i++; }
    out[i] = 0;
}
static int wm_set_default(const char *name) {
    if (!name || !*name) return -1;
    if (fs_resolve("/etc") < 0) fs_create("/etc", 1);
    int fi = fs_resolve("/etc/wm.conf");
    if (fi < 0) fi = fs_create("/etc/wm.conf", 0);
    if (fi < 0 || fsn[fi].dir) return -1;
    char buf[32]; int n = 0;
    while (name[n] && n < 28) { buf[n] = name[n]; n++; }
    buf[n++] = '\n'; buf[n] = 0;
    fs_write(fi, buf, n, 0);
    fs_sync();
    return 0;
}
static int fbc_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}
static char *fbc_tok(char **p) {
    if (!p || !*p) return 0;
    char *s = *p;
    while (*s == ' ') s++;
    if (!*s) { *p = s; return 0; }
    char *st = s;
    while (*s && *s != ' ') s++;
    if (*s) *s++ = 0;
    *p = s;
    return st;
}
static void cmd_wm(char *args) {
    char *a = fbc_tok(&args);
    if (a && fbc_eq(a, "list")) {
        char cur[24]; wm_get_default(cur, sizeof cur);
        puts("Available Window Managers (default: "); puts(cur); puts("):\n");
        puts("  cravgwm      - Classic floating Openbox-style WM\n");
        puts("  cravgcanvas  - Infinite 2D zoomable canvas WM (pan, zoom 25-200%, minimap)\n");
        puts("Usage: wm [cravgwm|cravgcanvas] | wm set <name>\n");
        return;
    }
    if (a && fbc_eq(a, "set")) {
        char *nm = fbc_tok(&args);
        if (!nm || (!fbc_eq(nm, "cravgwm") && !fbc_eq(nm, "cravgcanvas"))) {
            puts("usage: wm set cravgwm | wm set cravgcanvas\n"); return;
        }
        wm_set_default(nm);
        puts("Default WM set to: "); puts(nm); putc('\n');
        return;
    }
    if (!gx_ok) { puts("wm needs pixel mode. Run 'wmboot' (reboots into 1024x768), then 'wm'.\n"); return; }
    GX_MOUSE_INIT();
    if (fs_resolve("/etc/cravgwm/exec-allow") < 0) {
        fs_create("/etc", 1);
        fs_create("/etc/cravgwm", 1);
        int f = fs_create("/etc/cravgwm/exec-allow", 0);
        if (f >= 0) fs_write(f, "/apps/cravgterm\n", 16, 0);
    }
    char target[24];
    if (a && *a) {
        int i = 0; while (a[i] && i < 23) { target[i] = a[i]; i++; } target[i] = 0;
    } else {
        wm_get_default(target, sizeof target);
    }
    static const char *const pkgs[] = {
        "cravgwm", "cravgcanvas", "cravgbar", "cravgbg", "cravgrun", "cravgterm",
        "cravgfm", "cravgedit", "cravgpaint", "cravgweb", "cravgplay", "cravginst", "cravgconf", "cravgtask", "cwm-doc"
    };
    int need_wm = (fs_resolve("/apps/cravgwm") < 0) || (fbc_eq(target, "cravgcanvas") && fs_resolve("/apps/cravgcanvas") < 0);
    int need_upg = (!need_wm && (fs_resolve("/apps/cravgedit") < 0 || fs_resolve("/apps/cravgpaint") < 0 ||
                    fs_resolve("/apps/cravgweb") < 0 || fs_resolve("/apps/cravgplay") < 0 ||
                    fs_resolve("/apps/cravginst") < 0 || fs_resolve("/apps/cravgconf") < 0 ||
                    fs_resolve("/apps/cravgtask") < 0 || fs_resolve("/apps/ct-tty") < 0));
    if (need_wm || need_upg) {
        puts("Installing built-in WM " CRAVGOS_VERSION " packages...\n");
        stas_wm_offline(pkgs, (unsigned)(sizeof pkgs / sizeof pkgs[0]));
    }
    if (!stas_try_app(target)) {
        puts(target); puts(" is not installed: stas install "); puts(target); putc('\n');
    }
    fbc_force = 1;                                     /* вернувшись из WM, перерисовать консоль */
}
static void cmd_wmboot(void) {
    if (gx_ok) { puts("Already in pixel mode ("); putu((u32)gx_w); putc('x'); putu((u32)gx_h); puts("). Start the WM with 'wm'.\n"); return; }
    puts("Rebooting into pixel mode. If the screen stays black, power-cycle the machine:\nthe next boot is a normal text boot.\n");
    outb(0x70, 0x7D); outb(0x71, 0x57);                /* одноразовый флаг для загрузчика (boot_iso.s) */
    reboot();
}
static void cmd_textboot(void) {
    if (!gx_ok) { puts("Already in text mode.\n"); return; }
    puts("Rebooting into text mode...\n");
    outb(0x70, 0x7D); outb(0x71, 0);
    reboot();
}
#endif
