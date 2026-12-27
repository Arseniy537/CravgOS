/* luagfx.h - функции gfx.* и os.exec для Lua (расширение lua.h; подключается после lua.h и gfx.h).
 *
 * gfx.init() -> ширина, высота | nil, причина   захватить экран (консоль перестаёт рисоваться)
 * gfx.close()                                   вернуть экран консоли (вызывается и автоматически при выходе)
 * gfx.size() -> w, h     gfx.sizeof(s) -> w, h     gfx.mem() -> свободно КБ, всего КБ
 * gfx.surface(w, h) -> s | nil, причина         gfx.free(s)       gfx.target(s)  (0 = экран)    gfx.clip(x, y, w, h) | gfx.clip()
 * gfx.fill(x, y, w, h, rgb [, alpha])           gfx.raw(x, y, w, h, argb)    gfx.px(x, y) -> argb
 * gfx.text(x, y, str, rgb [, scale 1..4]) -> ширина     gfx.textw(str [, scale]) -> ширина
 * gfx.blit(src, x, y [, alpha [, sx, sy, w, h]])  без alpha - копия, с alpha - смешивание (альфа пикселя * alpha / 255)
 * gfx.scale(src, x, y, w, h [, alpha])          gfx.grad(x, y, w, h, rgb1, rgb2 [, vertical])
 * gfx.round(x, y, w, h, r, rgb [, alpha])       gfx.shadow(x, y, w, h, r, alpha [, rgb [, flags]])  flags: 1 без интерьера, 2 запись ARGB
 * gfx.bmp(path) -> s | nil, причина             gfx.flip([x, y, w, h])
 * gfx.poll() -> nil | {type="key", key=, base=, mods=} | {type="mouse", x=, y=, dx=, dy=, btn=, down=, up=, wheel=}
 * gfx.shot(name)                              снимок экрана (только в тестах)
 * gfx.mouse() -> x, y, btn      gfx.setmouse(x, y)       gfx.mods() -> маска: 1 shift, 2 ctrl, 4 alt, 8 super
 * os.exec(cmd) -> текст | nil, причина          команда оболочки с захватом вывода; только для файлов из /etc/cravgwm/exec-allow
 * Цвета - целые 0xRRGGBB. Кнопки мыши: 1 левая, 2 правая, 4 средняя. */
#ifndef LUAGFX_H
#define LUAGFX_H
#ifndef XBSS
#define XBSS
#endif
enum { G_INIT = C_EXT, G_CLOSE, G_SIZE, G_SIZEOF, G_MEM, G_SURF, G_FREE, G_TARGET, G_CLIP, G_FILL, G_RAW, G_PX, G_TEXT, G_TEXTW,
       G_BLIT, G_SCALE, G_GRAD, G_ROUND, G_SHADOW, G_BMP, G_FLIP, G_POLL, G_MOUSE, G_SETMOUSE, G_MODS, G_SHOT, G_SUSPEND, O_EXEC,
       O_PERF, O_PERF_FRAME, O_PERF_EV, O_PERF_MARK, O_PERF_DUMP, O_PERF_CLR,
       W_OPEN, W_LINE, W_LINK, W_START, W_STEP, W_STOP, W_IMAGES,
       W_DL_INFO, W_DL_SAVE, W_DL_INSTALL, W_DL_SAVE_IMG, W_DL_PLAY,
       A_INFO, A_TONE, A_PLAY, A_DEMO, A_STOP, A_PAUSE, A_VOL, A_SEEK, A_STEP, A_CVA_INFO, A_CVA_FRAME,
       S_DISKS, S_MOUNTS, S_MKFS, S_MOUNT, S_UMOUNT, S_INST_PKG, S_SET_CONF, S_REBOOT,
       N_LIST, N_OPEN, N_DRAW, N_TICK, N_KEY, N_MOUSE, N_RESIZE, N_CLOSE, N_TAKE_LAUNCH, N_TAKE_NOTIFY, O_HEAP, O_KBD, O_NET, O_POWEROFF, G_SAVESHOT, O_LANG, O_APPS, O_OPEN_FILE };

/* среда: ядро (или тест) определяет эти функции до подключения файла */
#ifndef PERF_SERIAL_PUTS
#define PERF_SERIAL_PUTS(s) do { (void)(s); } while (0)
#endif
#ifndef PERF_RAM_TOTAL_MIB
#define PERF_RAM_TOTAL_MIB() 128u
#endif
#ifndef PERF_RAM_USED_KIB
#define PERF_RAM_USED_KIB() 8192u
#endif
#ifndef PERF_FS_SYNC
#define PERF_FS_SYNC() fs_sync()
#endif
#ifndef PERF_WEB_STATE
#define PERF_WEB_STATE() "idle"
#endif

/* среда: ядро (или тест) определяет эти функции до подключения файла */
#ifndef GX_KBD_PENDING
#define GX_KBD_PENDING() 0
#endif
#ifndef GX_MODS
#define GX_MODS() 0
#endif
#ifndef GX_SHOT
#define GX_SHOT(name) do {} while (0)          /* тесты: сохранить снимок экрана */
#endif
#ifndef GX_KBASE
#define GX_KBASE(k) (k)                              /* физическая клавиша (латинская, нижний регистр), не зависит от раскладки */
#endif
#ifndef GX_RELEASE_HOOK
#define GX_RELEASE_HOOK() do {} while (0)
#endif
#ifndef GX_MOUSE_INIT
#define GX_MOUSE_INIT() do {} while (0)
#endif

struct gev { int k, mods, base; };
static struct gev gx_q[64] XBSS;
static u32 gx_qh, gx_qt;
static int gx_mx, gx_my, gx_mb, gx_pmb, gx_wheel, gx_mdx, gx_mdy, gx_mmoved;

/* вызывается драйвером мыши: приращения (вниз - положительное dy), колесо, маска кнопок */
static void gx_mouse_feed(int dx, int dy, int wheel, int btn) {
    int ox = gx_mx, oy = gx_my;
    gx_mx += dx; gx_my += dy;
    if (gx_mx < 0) gx_mx = 0;
    if (gx_my < 0) gx_my = 0;
    if (gx_w && gx_mx >= gx_w) gx_mx = gx_w - 1;
    if (gx_h && gx_my >= gx_h) gx_my = gx_h - 1;
    gx_mdx += dx; gx_mdy += dy; gx_wheel += wheel; gx_mb = btn;
    if (dx || dy || gx_mx != ox || gx_my != oy) gx_mmoved = 1;
}
static void gx_pump(void) {                                     /* забрать все клавиши из контроллера в очередь */
    int guard = 0;
    while (GX_KBD_PENDING() && guard++ < 256) {
        int k = key_poll();
        if (k >= 0 && gx_qt - gx_qh < 64) { gx_q[gx_qt & 63].k = k; gx_q[gx_qt & 63].mods = GX_MODS(); gx_q[gx_qt & 63].base = GX_KBASE(k); gx_qt++; }
    }
}
static void gx_suspend(int on) {                                /* временно отдать экран консоли (1) или вернуть WM (0) */
    if (!gx_ok || !gx_s[0].used) return;
    if (on) {
        if (gx_wm) { gx_wm = 0; GX_RELEASE_HOOK(); }
        gx_qh = gx_qt = 0;
    } else {
        gx_wm = 1;
        gx_target(0); gx_clip(0, 0, gx_w, gx_h);
        gx_dx0 = 0; gx_dy0 = 0; gx_dx1 = gx_w; gx_dy1 = gx_h;
        gx_flip_dirty();
        gx_qh = gx_qt = 0; gx_mdx = gx_mdy = gx_wheel = 0; gx_mmoved = 0; gx_pmb = gx_mb;
    }
}
static void gx_closeall(void) {                                 /* освободить все поверхности, вернуть экран консоли */
    if (!gx_ok) return;
    for (int s = 1; s < GFX_MAXS; s++) if (gx_s[s].used) gx_del(s);
    gx_target(0);
    if (gx_wm) { gx_wm = 0; GX_RELEASE_HOOK(); }
}
/* ---------- Телеметрия производительности и трассировщик пиков ---------- */
#define PERF_MAX_EV 48
#define PERF_SPIKE_MS 35u
struct perf_ev {
    u32 t_ms, dur_ms;
    int dlua_kib, dgfx_kib;
    char tag[24], detail[72];
};
static struct perf_ev pf_ev[PERF_MAX_EV] XBSS;
static int pf_head, pf_cnt;
static u32 pf_fps, pf_fps_cnt, pf_fps_t0;
static u32 pf_frame_ms, pf_poll_ms, pf_tick_ms, pf_render_ms, pf_flip_ms;
static u32 pf_peak_frame_ms, pf_spike_cnt;
static u32 pf_last_lua_kib, pf_last_gfx_kib;
static int pf_wm_fps;
static char pf_log_buf[6144] XBSS;

static void pf_scpy(char *d, int max, const char *s) {
    int i = 0;
    if (s) while (s[i] && i < max - 1) { char c = s[i]; d[i] = (c == '\n' || c == '\r') ? ' ' : c; i++; }
    d[i] = 0;
}
static void pf_apnd(char *d, int *n, int max, const char *s) {
    if (!s) return;
    while (*s && *n < max - 1) d[(*n)++] = *s++;
    d[*n] = 0;
}
static void pf_apnd_u(char *d, int *n, int max, u32 v) {
    char t[12]; int i = 0;
    if (!v) t[i++] = '0';
    while (v) { t[i++] = (char)('0' + v % 10); v /= 10; }
    while (i && *n < max - 1) d[(*n)++] = t[--i];
    d[*n] = 0;
}
static void pf_apnd_i(char *d, int *n, int max, int v) {
    if (v < 0) { if (*n < max - 1) d[(*n)++] = '-'; pf_apnd_u(d, n, max, (u32)(-v)); }
    else pf_apnd_u(d, n, max, (u32)v);
}
static void pf_mem_kib(u32 *lu, u32 *lf, u32 *lfl, u32 *lt, u32 *gu, u32 *gtot, u32 *gf) {
    u32 ub = 0, flb = 0;
    lua_heap_stats(&ub, &flb);
    *lu = ub / 1024u;
    *lfl = flb / 1024u;
    *lt = lua_top / 1024u;
    *lf = (lua_heap_sz > ub ? lua_heap_sz - ub : 0u) / 1024u;
    u32 gfb = gx_free_bytes();
    *gtot = gx_memsz / 1024u;
    *gf = gfb / 1024u;
    *gu = (gx_memsz >= gfb ? gx_memsz - gfb : 0u) / 1024u;
}
static void perf_mark_c(const char *tag, u32 dur_ms, const char *detail, int emit_serial) {
    u32 lu, lf, lfl, lt, gu, gtot, gf;
    pf_mem_kib(&lu, &lf, &lfl, &lt, &gu, &gtot, &gf);
    int dlua = (int)lu - (int)pf_last_lua_kib;
    int dgfx = (int)gu - (int)pf_last_gfx_kib;
    pf_last_lua_kib = lu; pf_last_gfx_kib = gu;
    int idx = (pf_head + pf_cnt) % PERF_MAX_EV;
    if (pf_cnt < PERF_MAX_EV) pf_cnt++; else pf_head = (pf_head + 1) % PERF_MAX_EV;
    struct perf_ev *e = &pf_ev[idx];
    e->t_ms = now_ms(); e->dur_ms = dur_ms;
    e->dlua_kib = dlua; e->dgfx_kib = dgfx;
    pf_scpy(e->tag, sizeof e->tag, tag && *tag ? tag : "mark");
    pf_scpy(e->detail, sizeof e->detail, detail ? detail : "");
    if (dur_ms > pf_peak_frame_ms && tag && tag[0] == 'w' && tag[1] == 'm') pf_peak_frame_ms = dur_ms;
    if (dur_ms >= PERF_SPIKE_MS || dlua >= 128 || dlua <= -128 || dgfx >= 512 || dgfx <= -512) {
        pf_spike_cnt++;
        if (emit_serial) {
            char line[200]; int n = 0; line[0] = 0;
            pf_apnd(line, &n, sizeof line, "SPIKE t="); pf_apnd_u(line, &n, sizeof line, e->t_ms);
            pf_apnd(line, &n, sizeof line, " dur="); pf_apnd_u(line, &n, sizeof line, dur_ms);
            pf_apnd(line, &n, sizeof line, " tag="); pf_apnd(line, &n, sizeof line, e->tag);
            pf_apnd(line, &n, sizeof line, " dlua="); pf_apnd_i(line, &n, sizeof line, dlua); pf_apnd(line, &n, sizeof line, "K");
            pf_apnd(line, &n, sizeof line, " dgfx="); pf_apnd_i(line, &n, sizeof line, dgfx); pf_apnd(line, &n, sizeof line, "K");
            if (e->detail[0]) { pf_apnd(line, &n, sizeof line, " detail="); pf_apnd(line, &n, sizeof line, e->detail); }
            pf_apnd(line, &n, sizeof line, "\n");
            PERF_SERIAL_PUTS(line);
        }
    }
}
static void perf_gc_hook(u32 dt) {
    if (dt >= PERF_SPIKE_MS) perf_mark_c("lua:gc", dt, "mark-sweep", 1);
}
static void perf_fps_tick(void) {
    u32 now = now_ms();
    pf_fps_cnt++;
    if (!pf_fps_t0) pf_fps_t0 = now;
    if (now - pf_fps_t0 >= 1000u) {
        u32 el = now - pf_fps_t0;
        pf_fps = (pf_fps_cnt * 1000u) / (el ? el : 1u);
        pf_fps_cnt = 0; pf_fps_t0 = now;
    }
}
static int perf_format_dump(char *out, int max) {
    u32 lu, lf, lfl, lt, gu, gtot, gf;
    pf_mem_kib(&lu, &lf, &lfl, &lt, &gu, &gtot, &gf);
    int nf = 0, nd = 0, nb = 0;
    fs_usage(&nf, &nd, &nb);
    int n = 0; out[0] = 0;
    pf_apnd(out, &n, max, "PERF t="); pf_apnd_u(out, &n, max, now_ms());
    pf_apnd(out, &n, max, " fps="); pf_apnd_u(out, &n, max, pf_fps);
    pf_apnd(out, &n, max, " frame="); pf_apnd_u(out, &n, max, pf_frame_ms);
    pf_apnd(out, &n, max, " peak="); pf_apnd_u(out, &n, max, pf_peak_frame_ms);
    pf_apnd(out, &n, max, " poll="); pf_apnd_u(out, &n, max, pf_poll_ms);
    pf_apnd(out, &n, max, " tick="); pf_apnd_u(out, &n, max, pf_tick_ms);
    pf_apnd(out, &n, max, " render="); pf_apnd_u(out, &n, max, pf_render_ms);
    pf_apnd(out, &n, max, " flip="); pf_apnd_u(out, &n, max, pf_flip_ms);
    pf_apnd(out, &n, max, " spikes="); pf_apnd_u(out, &n, max, pf_spike_cnt);
    pf_apnd(out, &n, max, "\nMEM ram="); pf_apnd_u(out, &n, max, PERF_RAM_USED_KIB());
    pf_apnd(out, &n, max, "K/"); pf_apnd_u(out, &n, max, PERF_RAM_TOTAL_MIB());
    pf_apnd(out, &n, max, "M lua="); pf_apnd_u(out, &n, max, lu);
    pf_apnd(out, &n, max, "/"); pf_apnd_u(out, &n, max, lua_heap_sz / 1024u);
    pf_apnd(out, &n, max, "K(top="); pf_apnd_u(out, &n, max, lt);
    pf_apnd(out, &n, max, "K,free="); pf_apnd_u(out, &n, max, lf);
    pf_apnd(out, &n, max, "K,gc="); pf_apnd_u(out, &n, max, gc_count);
    pf_apnd(out, &n, max, ",gc_ms="); pf_apnd_u(out, &n, max, gc_total_ms);
    pf_apnd(out, &n, max, "/"); pf_apnd_u(out, &n, max, gc_max_ms);
    pf_apnd(out, &n, max, ") gfx="); pf_apnd_u(out, &n, max, gu);
    pf_apnd(out, &n, max, "/"); pf_apnd_u(out, &n, max, gtot);
    pf_apnd(out, &n, max, "K(slots="); pf_apnd_u(out, &n, max, (u32)gx_used_slots());
    pf_apnd(out, &n, max, "/"); pf_apnd_u(out, &n, max, GFX_MAXS);
    pf_apnd(out, &n, max, ") fs="); pf_apnd_u(out, &n, max, (u32)(nf + nd));
    pf_apnd(out, &n, max, "/"); pf_apnd_u(out, &n, max, FS_MAXN);
    pf_apnd(out, &n, max, "("); pf_apnd_u(out, &n, max, (u32)nb);
    pf_apnd(out, &n, max, "B) web="); pf_apnd(out, &n, max, PERF_WEB_STATE());
    pf_apnd(out, &n, max, "\n");
    for (int i = 0; i < pf_cnt && n < max - 160; i++) {
        const struct perf_ev *e = &pf_ev[(pf_head + i) % PERF_MAX_EV];
        pf_apnd(out, &n, max, "SPIKE t="); pf_apnd_u(out, &n, max, e->t_ms);
        pf_apnd(out, &n, max, " dur="); pf_apnd_u(out, &n, max, e->dur_ms);
        pf_apnd(out, &n, max, " tag="); pf_apnd(out, &n, max, e->tag);
        pf_apnd(out, &n, max, " dlua="); pf_apnd_i(out, &n, max, e->dlua_kib); pf_apnd(out, &n, max, "K");
        pf_apnd(out, &n, max, " dgfx="); pf_apnd_i(out, &n, max, e->dgfx_kib); pf_apnd(out, &n, max, "K");
        if (e->detail[0]) { pf_apnd(out, &n, max, " detail="); pf_apnd(out, &n, max, e->detail); }
        pf_apnd(out, &n, max, "\n");
    }
    return n;
}
static int perf_dump_c(int to_fs, int to_serial) {
    int n = perf_format_dump(pf_log_buf, (int)sizeof pf_log_buf);
    if (to_serial) PERF_SERIAL_PUTS(pf_log_buf);
    if (to_fs) {
        if (fs_resolve("/home") < 0) fs_create("/home", 1);
        int fi = fs_resolve("/home/perf.log");
        if (fi < 0) fi = fs_create("/home/perf.log", 0);
        if (fi < 0 || fsn[fi].dir) return -1;
        fs_write(fi, pf_log_buf, n, 0);
        PERF_FS_SYNC();
    }
    return n;
}
static void perf_clear_c(void) {
    pf_head = 0; pf_cnt = 0; pf_peak_frame_ms = 0; pf_spike_cnt = 0; gc_max_ms = 0;
}

#ifdef LUA_WEB
static int lua_web_abort(void) {
    if (!gx_wm) return key_poll() == 27;
    gx_pump();
    for (u32 i = gx_qh; i != gx_qt; i++) if (gx_q[i & 63].k == 27) { gx_qh = gx_qt; return 1; }
    return 0;
}
#endif
static int cfn_gfx_rgb(struct lval *a, int n, int i, u32 *out) { lint v; if (!arg_i(a, n, i, &v)) return 0; *out = (u32)v & 0xFFFFFF; return 1; }
#ifdef LUA_NATIVE
struct lua_iso_ctx { struct ltab *t; int idx; };
static void lua_iso_list_cb(const char *nm, u32 sz, int isd, void *ctx) {
    struct lua_iso_ctx *ic = (struct lua_iso_ctx *)ctx;
    struct ltab *it = lnewtab();
    lsetfield(it, "name", lcstr_v(nm));
    lsetfield(it, "size", lint_v((lint)sz));
    lsetfield(it, "dir", lbool_v(isd));
    lrawset(ic->t, lint_v(++ic->idx), ltab_v(it));
}
#endif
static int lua_ext(int id, struct lval *a, int n) {
    lint x, y, w, h, r, v;
    u32 c, c2;
    if (id == O_EXEC) {
        const char *cmd; u32 cl;
        if (!arg_s(a, n, 0, &cmd, &cl)) return 0;
        const char *ch = L.chunk ? L.chunk : "";
        int ok = 0, fi = fs_resolve("/etc/cravgwm/exec-allow");
        if (fi >= 0 && !fsn[fi].dir) {
            const u8 *d = fsdata[fi]; int sz = fsn[fi].size, p = 0;
            while (p < sz && !ok) {
                int e = p; while (e < sz && d[e] != '\n' && d[e] != '\r') e++;
                int ln = e - p, k = 0;
                while (k < ln && ch[k] && (u8)ch[k] == d[p + k]) k++;
                if (ln > 0 && k == ln && !ch[k]) ok = 1;
                p = e + 1;
            }
        }
        if (!ok) { L.rv[0] = LNIL; L.rv[1] = lcstr_v("os.exec denied: add this program's path to /etc/cravgwm/exec-allow"); return 2; }
        char *buf = (char *)lua_exec_buf; int m = lua_exec(cmd, buf, (int)sizeof lua_exec_buf);
        if (m < 0) { L.rv[0] = LNIL; L.rv[1] = lcstr_v("command is not allowed here"); return 2; }
        return ret1(lstr_v(buf, (u32)m));
    }
    if (id == O_PERF) {
        u32 lu, lf, lfl, lt, gu, gtot, gf;
        pf_mem_kib(&lu, &lf, &lfl, &lt, &gu, &gtot, &gf);
        int nf = 0, nd = 0, nb = 0; fs_usage(&nf, &nd, &nb);
        u32 rtot = PERF_RAM_TOTAL_MIB(), rused = PERF_RAM_USED_KIB();
        struct ltab *t = lnewtab();
        lsetfield(t, "ms", lint_v((lint)now_ms()));
        lsetfield(t, "fps", lint_v((lint)pf_fps));
        lsetfield(t, "frame_ms", lint_v((lint)pf_frame_ms));
        lsetfield(t, "poll_ms", lint_v((lint)pf_poll_ms));
        lsetfield(t, "tick_ms", lint_v((lint)pf_tick_ms));
        lsetfield(t, "render_ms", lint_v((lint)pf_render_ms));
        lsetfield(t, "flip_ms", lint_v((lint)pf_flip_ms));
        lsetfield(t, "gc_ms", lint_v((lint)gc_last_ms));
        lsetfield(t, "peak_frame_ms", lint_v((lint)pf_peak_frame_ms));
        lsetfield(t, "peak_gc_ms", lint_v((lint)gc_max_ms));
        lsetfield(t, "spike_count", lint_v((lint)pf_spike_cnt));
        lsetfield(t, "lua_used", lint_v((lint)lu));
        lsetfield(t, "lua_max", lint_v((lint)(lua_heap_sz / 1024u)));
        lsetfield(t, "lua_free", lint_v((lint)lf));
        lsetfield(t, "lua_freelist", lint_v((lint)lfl));
        lsetfield(t, "lua_top", lint_v((lint)lt));
        lsetfield(t, "gc_count", lint_v((lint)gc_count));
        lsetfield(t, "gc_total_ms", lint_v((lint)gc_total_ms));
        lsetfield(t, "gc_max_ms", lint_v((lint)gc_max_ms));
        lsetfield(t, "gfx_used", lint_v((lint)gu));
        lsetfield(t, "gfx_total", lint_v((lint)gtot));
        lsetfield(t, "gfx_free", lint_v((lint)gf));
        lsetfield(t, "gfx_slots", lint_v((lint)gx_used_slots()));
        lsetfield(t, "gfx_maxs", lint_v((lint)GFX_MAXS));
        lsetfield(t, "ram_total_mib", lint_v((lint)rtot));
        lsetfield(t, "ram_kib", lint_v((lint)(rtot * 1024u)));
        lsetfield(t, "ram_used_kib", lint_v((lint)rused));
        lsetfield(t, "kernel_kib", lint_v((lint)rused));
        lsetfield(t, "fs_files", lint_v((lint)nf));
        lsetfield(t, "fs_dirs", lint_v((lint)nd));
        lsetfield(t, "fs_nodes", lint_v((lint)(nf + nd)));
        lsetfield(t, "fs_max_files", lint_v((lint)FS_MAXN));
        lsetfield(t, "fs_bytes", lint_v((lint)nb));
        lsetfield(t, "web_state", lcstr_v(PERF_WEB_STATE()));
        return ret1(ltab_v(t));
    }
    if (id == O_PERF_FRAME) {
        lint fm = arg_io(a, n, 0, 0), pm = arg_io(a, n, 1, 0), tm = arg_io(a, n, 2, 0), rm = arg_io(a, n, 3, 0);
        if (L.err) return 0;
        pf_frame_ms = fm < 0 ? 0 : (u32)fm;
        pf_poll_ms = pm < 0 ? 0 : (u32)pm;
        pf_tick_ms = tm < 0 ? 0 : (u32)tm;
        pf_render_ms = rm < 0 ? 0 : (u32)rm;
        if (n > 4 && a[4].t != LT_NIL) { lint flm; if (!arg_i(a, n, 4, &flm)) return 0; pf_flip_ms = flm < 0 ? 0 : (u32)flm; }
        if (pf_frame_ms > pf_peak_frame_ms) pf_peak_frame_ms = pf_frame_ms;
        pf_wm_fps = 1;
        perf_fps_tick();
        if (pf_frame_ms >= PERF_SPIKE_MS) perf_mark_c("wm:frame", pf_frame_ms, "frame loop", 1);
        return 0;
    }
    if (id == O_PERF_EV) {
        struct ltab *t = lnewtab();
        for (int i = 0; i < pf_cnt && !L.err; i++) {
            const struct perf_ev *e = &pf_ev[(pf_head + i) % PERF_MAX_EV];
            struct ltab *et = lnewtab();
            lsetfield(et, "t", lint_v((lint)e->t_ms));
            lsetfield(et, "dur", lint_v((lint)e->dur_ms));
            lsetfield(et, "tag", lcstr_v(e->tag));
            lsetfield(et, "dlua", lint_v((lint)e->dlua_kib));
            lsetfield(et, "dgfx", lint_v((lint)e->dgfx_kib));
            lsetfield(et, "detail", lcstr_v(e->detail));
            lrawset(t, lint_v((lint)(i + 1)), ltab_v(et));
        }
        return ret1(ltab_v(t));
    }
    if (id == O_PERF_MARK) {
        const char *tag; u32 tl; lint dur;
        if (!arg_s(a, n, 0, &tag, &tl) || !arg_i(a, n, 1, &dur)) return 0;
        const char *det = ""; u32 dl = 0;
        if (n > 2 && a[2].t != LT_NIL && !arg_s(a, n, 2, &det, &dl)) return 0;
        perf_mark_c(tag, dur < 0 ? 0 : (u32)dur, det, 1);
        return 0;
    }
    if (id == O_PERF_DUMP) {
        int to_ser = (n == 0 || a[0].t == LT_NIL) ? 1 : ltruthy(a[0]);
        int m = perf_dump_c(1, to_ser);
        if (m < 0) {
            int ln = perf_format_dump(pf_log_buf, (int)sizeof pf_log_buf);
            L.rv[0] = lstr_v(pf_log_buf, (u32)ln); L.rv[1] = lcstr_v("cannot write /home/perf.log"); return 2;
        }
        return ret1(lstr_v(pf_log_buf, (u32)m));
    }
    if (id == O_PERF_CLR) { perf_clear_c(); return ret1(lbool_v(1)); }
#ifdef LUA_WEB
    if (id == W_OPEN) {
        const char *u = ""; u32 ul = 0;
        if (n > 0 && a[0].t != LT_NIL && !arg_s(a, n, 0, &u, &ul)) return 0;
        char furl[256], title[80], err[160];
        int nl = 0, nlk = 0;
        web_abort_cb = lua_web_abort;
        int ok = web_c_open(u, furl, (int)sizeof furl, title, (int)sizeof title, &nl, &nlk, err, (int)sizeof err);
        web_abort_cb = 0;
        L.rv[0] = lbool_v(ok);
        L.rv[1] = lcstr_v(furl);
        L.rv[2] = lcstr_v(title);
        L.rv[3] = lint_v(ok ? nl : 0);
        L.rv[4] = lint_v(ok ? nlk : 0);
        L.rv[5] = lcstr_v(ok ? "" : err);
        return 6;
    }
    if (id == W_LINE) {
        if (!arg_i(a, n, 0, &x)) return 0;
        struct ltab *lt = lnewtab();
        int idx = (int)x - 1;
        if (idx >= 0 && idx < pg_lines) {
            int len = pg_len[idx];
            if (len > PG_W) len = PG_W;
            while (len > 0 && pg_ch[idx][len - 1] == ' ') len--;
            int p = 0, rno = 0;
            while (p < len && !L.err) {
                u8 at = pg_at[idx][p];
                u16 lk = pg_lk[idx][p];
                char seg[PG_W + 1]; int sn = 0;
                while (p < len && pg_lk[idx][p] == lk &&
                       (pg_at[idx][p] == at || (!pg_im[idx] && pg_ch[idx][p] == ' ')) && sn < PG_W) {
                    u8 ch = pg_ch[idx][p++];
                    seg[sn++] = (ch < 32) ? ' ' : (char)ch;
                }
                seg[sn] = 0;
                struct ltab *rt = lnewtab();
                lsetfield(rt, "t", lstr_v(seg, (u32)sn));
                lsetfield(rt, "c", lint_v((lint)web_attr_rgb(at, pg_im[idx])));
                if (lk > 0) lsetfield(rt, "lk", lint_v((lint)lk));
                lrawset(lt, lint_v(++rno), ltab_v(rt));
            }
        }
        return ret1(ltab_v(lt));
    }
    if (id == W_LINK) {
        if (!arg_i(a, n, 0, &x)) return 0;
        char u[256];
        if (!web_c_link((int)x, u, (int)sizeof u)) return ret1(LNIL);
        return ret1(lcstr_v(u));
    }
    if (id == W_START) {
        const char *u = ""; u32 ul = 0;
        if (n > 0 && a[0].t != LT_NIL && !arg_s(a, n, 0, &u, &ul)) return 0;
        char err[160]; err[0] = 0;
        int ok = web_c_start(u, err, (int)sizeof err);
        if (ok) return ret1(lbool_v(1));
        L.rv[0] = lbool_v(0); L.rv[1] = lcstr_v(err); return 2;
    }
    if (id == W_STEP) {
        char det[160], furl[256], title[80], err[160];
        int nl = 0, nlk = 0;
        const char *st = web_c_step(det, (int)sizeof det, furl, (int)sizeof furl, title, (int)sizeof title, &nl, &nlk, err, (int)sizeof err);
        if (st[0] == 'd' && st[1] == 'o') {
            L.rv[0] = lcstr_v("done");
            L.rv[1] = lcstr_v(furl);
            L.rv[2] = lcstr_v(title);
            L.rv[3] = lint_v(nl);
            L.rv[4] = lint_v(nlk);
            return 5;
        }
        if (st[0] == 'e') {
            L.rv[0] = lcstr_v("error");
            L.rv[1] = lcstr_v(err);
            return 2;
        }
        L.rv[0] = lcstr_v(st);
        L.rv[1] = lcstr_v(det);
        return 2;
    }
    if (id == W_STOP) { web_c_stop(); return ret1(lbool_v(1)); }
    if (id == W_IMAGES) {
        struct ltab *t = lnewtab();
        int cnt = web_c_img_count();
        for (int i = 0; i < cnt && !L.err; i++) {
            int line = 0, rows = 1, lk = 0, surf = 0, iw = 0, ih = 0;
            char alt[40]; alt[0] = 0;
            web_c_img_info(i, &line, &rows, alt, (int)sizeof alt, &lk, &surf, &iw, &ih);
            struct ltab *it = lnewtab();
            lsetfield(it, "line", lint_v((lint)(line + 1)));
            lsetfield(it, "rows", lint_v((lint)rows));
            lsetfield(it, "alt", lcstr_v(alt));
            lsetfield(it, "lk", lint_v((lint)lk));
            lsetfield(it, "w", lint_v((lint)iw));
            lsetfield(it, "h", lint_v((lint)ih));
            if (surf > 0) lsetfield(it, "surf", lint_v((lint)surf));
            lrawset(t, lint_v((lint)(i + 1)), ltab_v(it));
        }
        return ret1(ltab_v(t));
    }
#ifdef LUA_WEB_DL
    if (id == W_DL_INFO) {
        struct ltab *t = lnewtab();
        char url[256], name[32], ctype[48], kind[16]; int sz = 0, himg = 0;
        url[0] = name[0] = ctype[0] = kind[0] = 0;
        int ok = web_c_dl_info(url, (int)sizeof url, name, (int)sizeof name, ctype, (int)sizeof ctype, &sz, kind, (int)sizeof kind, &himg);
        lsetfield(t, "ok", lbool_v(ok));
        lsetfield(t, "url", lcstr_v(url));
        lsetfield(t, "name", lcstr_v(name));
        lsetfield(t, "ctype", lcstr_v(ctype));
        lsetfield(t, "size", lint_v(sz));
        lsetfield(t, "kind", lcstr_v(kind));
        lsetfield(t, "has_img", lbool_v(himg));
        return ret1(ltab_v(t));
    }
    if (id == W_DL_SAVE) {
        const char *p = ""; u32 pl = 0;
        if (n > 0 && a[0].t != LT_NIL && !arg_s(a, n, 0, &p, &pl)) return 0;
        char outp[80], err[96]; outp[0] = err[0] = 0;
        int ok = web_c_dl_save(p, outp, (int)sizeof outp, err, (int)sizeof err);
        L.rv[0] = lbool_v(ok); L.rv[1] = lcstr_v(ok ? outp : err); return 2;
    }
    if (id == W_DL_INSTALL) {
        const char *p = ""; u32 pl = 0;
        if (n > 0 && a[0].t != LT_NIL && !arg_s(a, n, 0, &p, &pl)) return 0;
        char pkg[32], msg[128]; pkg[0] = msg[0] = 0;
        int ok = web_c_dl_install(p, pkg, (int)sizeof pkg, msg, (int)sizeof msg);
        L.rv[0] = lbool_v(ok); L.rv[1] = lcstr_v(msg); L.rv[2] = lcstr_v(pkg); return 3;
    }
    if (id == W_DL_SAVE_IMG) {
        if (!arg_i(a, n, 0, &x)) return 0;
        const char *p = ""; u32 pl = 0;
        if (n > 1 && a[1].t != LT_NIL && !arg_s(a, n, 1, &p, &pl)) return 0;
        char outp[80], err[96]; outp[0] = err[0] = 0;
        int ok = web_c_dl_save_img((int)x - 1, p, outp, (int)sizeof outp, err, (int)sizeof err);
        L.rv[0] = lbool_v(ok); L.rv[1] = lcstr_v(ok ? outp : err); return 2;
    }
    if (id == W_DL_PLAY) {
        char msg[96]; msg[0] = 0;
        int ok = web_c_dl_play(msg, (int)sizeof msg);
        L.rv[0] = lbool_v(ok); L.rv[1] = lcstr_v(msg); return 2;
    }
#endif
#endif
#ifdef LUA_AUDIO
    if (id == A_INFO) {
        struct ltab *t = lnewtab();
        lsetfield(t, "driver", lcstr_v(audio_driver_id()));
        lsetfield(t, "name", lcstr_v(audio_driver_name()));
        lsetfield(t, "rate", lint_v((lint)AUD_RATE));
        lsetfield(t, "vol", lint_v((lint)aud_vol));
        lsetfield(t, "muted", lbool_v(aud_muted));
        lsetfield(t, "playing", lbool_v(aud_playing));
        lsetfield(t, "paused", lbool_v(aud_paused));
        lsetfield(t, "pos", lint_v((lint)audio_pos_ms()));
        lsetfield(t, "dur", lint_v((lint)aud_wav_dur_ms));
        lsetfield(t, "mode", lint_v((lint)aud_mode));
        lsetfield(t, "media", lcstr_v(media_name));
        return ret1(ltab_v(t));
    }
    if (id == A_TONE) {
        if (!arg_i(a, n, 0, &x)) return 0;
        y = arg_io(a, n, 1, 180); if (L.err) return 0;
        audio_tone_nb((u32)(x > 0 ? x : 0), (u32)(y > 0 ? y : 0));
        return ret1(lbool_v(1));
    }
    if (id == A_PLAY) {
        const char *p; u32 pl; if (!arg_s(a, n, 0, &p, &pl)) return 0;
        int lp = n > 1 ? ltruthy(a[1]) : 0;
        const u8 *d = 0; u32 dl = 0;
        if (p[0] == 'b' && p[1] == 'u' && p[2] == 'f' && p[3] == 0) {
            d = media_buf; dl = media_len; p = media_name[0] ? media_name : "stream";
        } else {
            int fi = fs_resolve(p);
            if (fi < 0 || fsn[fi].dir) { L.rv[0] = lbool_v(0); L.rv[1] = lcstr_v("cannot open file"); return 2; }
            d = fsdata[fi]; dl = fsn[fi].size;
        }
        struct cva_info ci;
        if (cva_inspect(d, dl, &ci) == 0) {
            cva_start_audio(d, &ci, lp);
            aud_scpy(media_name, sizeof media_name, p);
            L.rv[0] = lbool_v(1); L.rv[1] = lcstr_v("cva"); return 2;
        }
        if (audio_play_wav_buf(d, dl, p, lp) == 0) {
            L.rv[0] = lbool_v(1); L.rv[1] = lcstr_v("wav"); return 2;
        }
        L.rv[0] = lbool_v(0); L.rv[1] = lcstr_v("unsupported format (need PCM WAV or CVA1)"); return 2;
    }
    if (id == A_DEMO) {
        const char *k = "wav"; u32 kl = 3;
        if (n > 0 && a[0].t != LT_NIL && !arg_s(a, n, 0, &k, &kl)) return 0;
        int lp = n > 1 ? ltruthy(a[1]) : 0;
        if (k[0] == 'c' || k[0] == 'v') {
            int sz = cva_build_sample(media_buf, (int)media_cap);
            if (sz <= 0) { L.rv[0] = lbool_v(0); L.rv[1] = lcstr_v("demo build failed"); return 2; }
            media_len = (u32)sz;
            struct cva_info ci;
            if (cva_inspect(media_buf, media_len, &ci) == 0) {
                cva_start_audio(media_buf, &ci, lp);
                aud_scpy(media_name, sizeof media_name, "CravgOS Demo Video");
                L.rv[0] = lbool_v(1); L.rv[1] = lcstr_v("cva"); return 2;
            }
        }
        audio_demo(lp);
        L.rv[0] = lbool_v(1); L.rv[1] = lcstr_v("wav"); return 2;
    }
    if (id == A_STOP) { audio_stop(); return ret1(lbool_v(1)); }
    if (id == A_PAUSE) { aud_paused = n > 0 ? ltruthy(a[0]) : !aud_paused; if (aud_paused) audio_hw_stop(); else audio_pump(); return ret1(lbool_v(aud_paused)); }
    if (id == A_VOL) { if (n > 0 && a[0].t != LT_NIL) { if (!arg_i(a, n, 0, &x)) return 0; audio_set_volume((int)x); } return ret1(lint_v(aud_vol)); }
    if (id == A_SEEK) { if (!arg_i(a, n, 0, &x)) return 0; audio_seek_ms(x < 0 ? 0u : (u32)x); return ret1(lbool_v(1)); }
    if (id == A_STEP) { audio_pump(); return ret1(lbool_v(aud_playing && !aud_paused)); }
    if (id == A_CVA_INFO) {
        struct cva_info ci;
        if (cva_inspect(media_buf, media_len, &ci) != 0) return ret1(LNIL);
        struct ltab *t = lnewtab();
        lsetfield(t, "w", lint_v(ci.w)); lsetfield(t, "h", lint_v(ci.h));
        lsetfield(t, "fps", lint_v(ci.fps)); lsetfield(t, "nframes", lint_v(ci.nframes));
        lsetfield(t, "rate", lint_v(ci.aud_rate)); lsetfield(t, "pcm_len", lint_v(ci.pcm_len));
        lsetfield(t, "name", lcstr_v(media_name));
        return ret1(ltab_v(t));
    }
    if (id == A_CVA_FRAME) {
        if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y)) return 0;
        if (x < 1 || x >= GFX_MAXS || !gx_s[x].used) return ret1(lbool_v(0));
        struct cva_info ci;
        if (cva_inspect(media_buf, media_len, &ci) != 0) return ret1(lbool_v(0));
        if (gx_s[x].w < ci.w || gx_s[x].h < ci.h) return ret1(lbool_v(0));
        int ok = cva_decode_frame(media_buf, media_len, &ci, (int)y, gx_s[x].px, gx_s[x].w * gx_s[x].h) == 0;
        return ret1(lbool_v(ok));
    }
#endif
#ifdef LUA_STORAGE
    if (id == S_DISKS) {
        struct ltab *t = lnewtab();
        lsetfield(t, "ata", lbool_v(ata_present));
        lsetfield(t, "sectors", lint_v((lint)ata_sectors_total));
        lsetfield(t, "size_mib", lint_v((lint)(ata_sectors_total / 2048u)));
        lsetfield(t, "formatted", lbool_v(ata_formatted));
        lsetfield(t, "mounted", lbool_v(ata_mounted));
        lsetfield(t, "fstab", lbool_v(fs_resolve("/etc/fstab") >= 0));
        lsetfield(t, "ram_mib", lint_v((lint)PERF_RAM_TOTAL_MIB()));
        return ret1(ltab_v(t));
    }
    if (id == S_MOUNTS) {
        struct ltab *t = lnewtab(); int idx = 0;
        for (int i = 0; i < MAX_MOUNTS; i++) if (mounts[i].active) {
            struct ltab *m = lnewtab();
            lsetfield(m, "dev", lcstr_v(mounts[i].dev));
            lsetfield(m, "target", lcstr_v(mounts[i].target));
            lsetfield(m, "fstype", lcstr_v(mounts[i].fstype));
            lsetfield(m, "opts", lcstr_v(mounts[i].opts));
            lrawset(t, lint_v(++idx), ltab_v(m));
        }
        return ret1(ltab_v(t));
    }
    if (id == S_MKFS) {
        const char *d = "/dev/ata0"; u32 dl = 9;
        if (n > 0 && a[0].t != LT_NIL && !arg_s(a, n, 0, &d, &dl)) return 0;
        if (!stor_eq(d, "/dev/ata0") && !stor_eq(d, "/dev/ata0p1")) return ret1(lbool_v(0));
        return ret1(lbool_v(mkfs_ata() == 0));
    }
    if (id == S_MOUNT) {
        if (n == 0) {
            if (fs_resolve("/etc/fstab") < 0) fstab_write_default(ata_present || ata_formatted);
            return ret1(lbool_v(mount_from_fstab() >= 0));
        }
        const char *d, *tg = "/mnt"; u32 dl, tl;
        if (!arg_s(a, n, 0, &d, &dl)) return 0;
        if (n > 1 && a[1].t != LT_NIL && !arg_s(a, n, 1, &tg, &tl)) return 0;
        return ret1(lbool_v(mount_dev(d, tg) == 0));
    }
    if (id == S_UMOUNT) {
        const char *tg; u32 tl; if (!arg_s(a, n, 0, &tg, &tl)) return 0;
        return ret1(lbool_v(umount_path(tg) == 0));
    }
    if (id == S_INST_PKG) {
        const char *nm; u32 nl; if (!arg_s(a, n, 0, &nm, &nl)) return 0;
        int ok = stor_install_pkg(nm);
        return ret1(lbool_v(ok));
    }
    if (id == S_SET_CONF) {
        const char *u, *hs, *bm; u32 ul, hl, bl;
        if (!arg_s(a, n, 0, &u, &ul) || !arg_s(a, n, 1, &hs, &hl) || !arg_i(a, n, 2, &x) || !arg_i(a, n, 3, &y) || !arg_s(a, n, 4, &bm, &bl)) return 0;
        int ok = stor_apply_install(u, hs, (int)x, (int)y, bm);
        return ret1(lbool_v(ok == 0));
    }
    if (id == S_REBOOT) {
        stor_reboot();
        return ret1(lbool_v(0));
    }
#endif
#ifdef LUA_NATIVE
    if (id == N_LIST) {
        const char *dp = "/bin"; u32 dl = 4;
        if (n > 0 && a[0].t != LT_NIL && !arg_s(a, n, 0, &dp, &dl)) return 0;
        struct ltab *t = lnewtab();
        struct lua_iso_ctx ic = { t, 0 };
        iso_list(dp, lua_iso_list_cb, &ic);
        return ret1(ltab_v(t));
    }
    if (id == N_OPEN) {
        const char *p, *ar = ""; u32 pl, al = 0;
        if (!arg_s(a, n, 0, &p, &pl)) return 0;
        if (n > 1 && a[1].t != LT_NIL && !arg_s(a, n, 1, &ar, &al)) return 0;
        char err[96]; err[0] = 0;
        int mid = elf_open_wm(p, ar, &cravg_kernel_api, err, (int)sizeof err);
        if (mid < 0) { L.rv[0] = LNIL; L.rv[1] = lcstr_v(err[0] ? err : "elf_open_wm failed"); return 2; }
        struct elf_mod *m = &elf_mods[mid];
        struct ltab *t = lnewtab();
        lsetfield(t, "id", lint_v(mid));
        lsetfield(t, "title", lcstr_v(m->desc.title[0] ? m->desc.title : m->path));
        lsetfield(t, "class", lcstr_v(m->desc.class_name[0] ? m->desc.class_name : "cravgnative"));
        lsetfield(t, "w", lint_v(m->desc.init_w > 0 ? m->desc.init_w : 480));
        lsetfield(t, "h", lint_v(m->desc.init_h > 0 ? m->desc.init_h : 320));
        lsetfield(t, "minw", lint_v(m->desc.min_w > 0 ? m->desc.min_w : 200));
        lsetfield(t, "minh", lint_v(m->desc.min_h > 0 ? m->desc.min_h : 120));
        return ret1(ltab_v(t));
    }
    if (id == N_DRAW) {
        lint mid, sf, dw, dh;
        if (!arg_i(a, n, 0, &mid) || !arg_i(a, n, 1, &sf) || !arg_i(a, n, 2, &dw) || !arg_i(a, n, 3, &dh)) return 0;
        if (mid >= 0 && mid < ELF_MAX_MODS && elf_mods[mid].active && elf_mods[mid].is_wm && elf_mods[mid].desc.on_draw) {
#ifdef ELF_CRASH_GUARD
            guard_is_exit = 0; guard_vec = 0; guard_active = 1;
            if (guard_save() == 0) {
                elf_mods[mid].desc.on_draw(elf_mods[mid].desc.state, (int)sf, (int)dw, (int)dh);
                guard_active = 0;
            } else {
                guard_active = 0;
                elf_mods[mid].desc.on_close = 0;
                elf_unload((int)mid);
                gx_target((int)sf); gx_clip(0, 0, (int)dw, (int)dh);
                gx_fill(0, 0, (int)dw, (int)dh, 0x2B1111, 255);
                gx_text(12, 12, "App crashed (fault isolated by CrashGuard)", 42, 0xFF8888, 1);
                return 0;
            }
#else
            elf_mods[mid].desc.on_draw(elf_mods[mid].desc.state, (int)sf, (int)dw, (int)dh);
#endif
            gx_target((int)sf); gx_clip(0, 0, (int)dw, (int)dh);
        }
        return 0;
    }
    if (id == N_TICK) {
        lint mid, dt;
        if (!arg_i(a, n, 0, &mid)) return 0;
        dt = arg_io(a, n, 1, 16); if (L.err) return 0;
        int chg = 0;
        if (mid >= 0 && mid < ELF_MAX_MODS && elf_mods[mid].active && elf_mods[mid].is_wm && elf_mods[mid].desc.on_tick) {
#ifdef ELF_CRASH_GUARD
            guard_is_exit = 0; guard_vec = 0; guard_active = 1;
            if (guard_save() == 0) {
                chg = elf_mods[mid].desc.on_tick(elf_mods[mid].desc.state, (u32)(dt > 0 ? dt : 0));
                guard_active = 0;
            } else {
                guard_active = 0; elf_mods[mid].desc.on_close = 0; elf_unload((int)mid); chg = 1;
            }
#else
            chg = elf_mods[mid].desc.on_tick(elf_mods[mid].desc.state, (u32)(dt > 0 ? dt : 0));
#endif
        }
        return ret1(lbool_v(chg != 0));
    }
    if (id == N_KEY) {
        lint mid, k, md, bs;
        if (!arg_i(a, n, 0, &mid) || !arg_i(a, n, 1, &k)) return 0;
        md = arg_io(a, n, 2, 0); bs = arg_io(a, n, 3, k); if (L.err) return 0;
        int chg = 0;
        if (mid >= 0 && mid < ELF_MAX_MODS && elf_mods[mid].active && elf_mods[mid].is_wm && elf_mods[mid].desc.on_key)
            chg = elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, (int)k, (int)md, (int)bs);
        return ret1(lbool_v(chg != 0));
    }
    if (id == N_MOUSE) {
        lint mid, mx, my, bt, wh, md; const char *et; u32 el;
        if (!arg_i(a, n, 0, &mid) || !arg_s(a, n, 1, &et, &el) || !arg_i(a, n, 2, &mx) || !arg_i(a, n, 3, &my)) return 0;
        bt = arg_io(a, n, 4, 0); wh = arg_io(a, n, 5, 0); md = arg_io(a, n, 6, 0); if (L.err) return 0;
        int ev = CRAVG_MEV_MOVE;
        if (et[0] == 'd') ev = CRAVG_MEV_DOWN;
        else if (et[0] == 'u') ev = CRAVG_MEV_UP;
        else if (et[0] == 'w') ev = CRAVG_MEV_WHEEL;
        int chg = 0;
        if (mid >= 0 && mid < ELF_MAX_MODS && elf_mods[mid].active && elf_mods[mid].is_wm && elf_mods[mid].desc.on_mouse)
            chg = elf_mods[mid].desc.on_mouse(elf_mods[mid].desc.state, ev, (int)mx, (int)my, (int)bt, (int)wh, (int)md);
        return ret1(lbool_v(chg != 0));
    }
    if (id == N_RESIZE) {
        lint mid, rw, rh;
        if (!arg_i(a, n, 0, &mid) || !arg_i(a, n, 1, &rw) || !arg_i(a, n, 2, &rh)) return 0;
        if (mid >= 0 && mid < ELF_MAX_MODS && elf_mods[mid].active && elf_mods[mid].is_wm && elf_mods[mid].desc.on_resize)
            elf_mods[mid].desc.on_resize(elf_mods[mid].desc.state, (int)rw, (int)rh);
        return 0;
    }
    if (id == N_CLOSE) {
        lint mid; if (!arg_i(a, n, 0, &mid)) return 0;
        elf_unload((int)mid);
        return 0;
    }
    if (id == N_TAKE_LAUNCH) {
#ifdef NATIVE_TAKE_LAUNCH
        char cb[256]; cb[0] = 0;
        if (NATIVE_TAKE_LAUNCH(cb, (int)sizeof cb) && cb[0]) return ret1(lcstr_v(cb));
#endif
        return ret1(LNIL);
    }
    if (id == N_TAKE_NOTIFY) {
#ifdef NATIVE_TAKE_NOTIFY
        char nb[256]; nb[0] = 0;
        if (NATIVE_TAKE_NOTIFY(nb, (int)sizeof nb) && nb[0]) return ret1(lcstr_v(nb));
#endif
        return ret1(LNIL);
    }
    if (id == O_HEAP) {
        u64 u = 0, fr = 0, tot = 0; u32 blk = 0;
        kheap_stats(&u, &fr, &tot, &blk);
        struct ltab *t = lnewtab();
        lsetfield(t, "used", lint_v((lint)(u / 1024u)));
        lsetfield(t, "free", lint_v((lint)(fr / 1024u)));
        lsetfield(t, "total", lint_v((lint)(tot / 1024u)));
        lsetfield(t, "blocks", lint_v((lint)blk));
        lsetfield(t, "mods", lint_v((lint)elf_active_count()));
        return ret1(ltab_v(t));
    }
#endif
    if (id == O_LANG) {
#ifdef OS_LOCALE_GET
        if (n > 0 && a[0].t == LT_STR) {
#ifdef OS_LOCALE_SET
            OS_LOCALE_SET(a[0].u.s->s);
#endif
        }
        return ret1(lcstr_v(OS_LOCALE_GET()));
#else
        return ret1(lcstr_v("en"));
#endif
    }
    if (id == O_APPS) {
#ifdef OS_APPS_LIST
        static char ap_buf[8192] XBSS;
        int k = OS_APPS_LIST(ap_buf, (int)sizeof ap_buf);
        return ret1(lstr_v(ap_buf, (u32)(k > 0 ? k : 0)));
#else
        return ret1(lcstr_v(""));
#endif
    }
    if (id == O_OPEN_FILE) {
        const char *p; u32 pl;
        if (!arg_s(a, n, 0, &p, &pl)) return 0;
#ifdef OS_OPEN_FILE
        int r = OS_OPEN_FILE(p);
        return ret1(lbool_v(r == 0));
#else
        return ret1(lbool_v(0));
#endif
    }
    if (id == O_KBD) {
#ifdef OS_KBD_LAYOUT
        int m = -1;
        if (n > 0 && a[0].t == LT_STR) {
            const char *s = a[0].u.s->s;
            if (s[0] == 'r' || s[0] == 'R') m = 1;
            else if (s[0] == 'e' || s[0] == 'E') m = 0;
            else if (s[0] == 't' || s[0] == 'T') m = 2;
        } else if (n > 0 && a[0].t == LT_INT) {
            m = (int)a[0].u.i;
        }
        int ru = OS_KBD_LAYOUT(m);
        return ret1(lcstr_v(ru ? "ru" : "en"));
#else
        return ret1(lcstr_v("en"));
#endif
    }
    if (id == O_NET) {
        struct ltab *t = lnewtab();
#ifdef OS_NET_STATUS
        char ip[24]; ip[0] = 0;
        int st = OS_NET_STATUS(ip, (int)sizeof ip);
        lsetfield(t, "ok", lbool_v(st > 0));
        lsetfield(t, "up", lbool_v(st >= 2));
        lsetfield(t, "ip", lcstr_v(ip));
#else
        lsetfield(t, "ok", lbool_v(0));
        lsetfield(t, "up", lbool_v(0));
        lsetfield(t, "ip", lcstr_v(""));
#endif
        return ret1(ltab_v(t));
    }
    if (id == O_POWEROFF) {
#ifdef OS_POWEROFF
        OS_POWEROFF();
#endif
        return 0;
    }
    if (id == G_SAVESHOT) {
        const char *p; u32 pl;
        if (!arg_s(a, n, 0, &p, &pl)) return 0;
#ifdef GX_SAVE_SHOT
        int r = GX_SAVE_SHOT(p);
        if (r > 0) return ret1(lint_v(r));
#endif
        L.rv[0] = LNIL; L.rv[1] = lcstr_v("screenshot failed"); return 2;
    }
    if (id == G_INIT) {
        if (!gx_ok) { L.rv[0] = LNIL; L.rv[1] = lcstr_v("no pixel mode (boot with wmboot)"); return 2; }
        GX_MOUSE_INIT();
        for (int s = 1; s < GFX_MAXS; s++) if (gx_s[s].used) gx_del(s);
        gx_target(0); gx_clip(0, 0, gx_w, gx_h);
        for (u32 i = 0, k = (u32)gx_w * (u32)gx_h; i < k; i++) gx_s[0].px[i] = 0xFF000000u;
        gx_wm = 1; gx_dx0 = gx_dy0 = 0; gx_dx1 = gx_w; gx_dy1 = gx_h;
        gx_mx = gx_w / 2; gx_my = gx_h / 2; gx_mb = gx_pmb = 0; gx_wheel = gx_mdx = gx_mdy = 0; gx_mmoved = 0; gx_qh = gx_qt = 0;
        gx_flip_dirty();
        L.rv[0] = lint_v(gx_w); L.rv[1] = lint_v(gx_h); return 2;
    }
    if (id == G_SUSPEND) {
        if (!gx_ok || !gx_s[0].used) { lerr("gfx is not initialized (call gfx.init() first)"); return 0; }
        gx_suspend(n > 0 ? ltruthy(a[0]) : 1);
        return 0;
    }
    if (!gx_ok || !gx_wm) { lerr("gfx is not initialized (call gfx.init() first)"); return 0; }
    switch (id) {
    case G_CLOSE: gx_closeall(); return 0;
    case G_SIZE: L.rv[0] = lint_v(gx_w); L.rv[1] = lint_v(gx_h); return 2;
    case G_SIZEOF: { if (!arg_i(a, n, 0, &x)) return 0; if (x < 0 || x >= GFX_MAXS || !gx_s[x].used) { lerr("bad surface"); return 0; } L.rv[0] = lint_v(gx_s[x].w); L.rv[1] = lint_v(gx_s[x].h); return 2; }
    case G_MEM: { u32 f = gx_free_bytes(); L.rv[0] = lint_v(f / 1024); L.rv[1] = lint_v(gx_memsz / 1024); return 2; }
    case G_SURF: {
        if (!arg_i(a, n, 0, &w) || !arg_i(a, n, 1, &h)) return 0;
        int s = gx_new((int)w, (int)h);
        if (s < 0) { L.rv[0] = LNIL; L.rv[1] = lcstr_v("cannot create surface (size or memory)"); return 2; }
        return ret1(lint_v(s));
    }
    case G_FREE: { if (!arg_i(a, n, 0, &x)) return 0; gx_del((int)x); return 0; }
    case G_TARGET: { if (!arg_i(a, n, 0, &x)) return 0; if (x < 0 || x >= GFX_MAXS || !gx_s[x].used) { lerr("bad surface"); return 0; } gx_target((int)x); return 0; }
    case G_CLIP: {
        if (n == 0) { gx_clip(0, 0, gx_s[gx_tgt].w, gx_s[gx_tgt].h); return 0; }
        if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_i(a, n, 2, &w) || !arg_i(a, n, 3, &h)) return 0;
        gx_clip((int)x, (int)y, (int)w, (int)h); return 0;
    }
    case G_FILL: {
        if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_i(a, n, 2, &w) || !arg_i(a, n, 3, &h) || !cfn_gfx_rgb(a, n, 4, &c)) return 0;
        v = arg_io(a, n, 5, 255); if (L.err) return 0;
        gx_fill((int)x, (int)y, (int)w, (int)h, c, v < 0 ? 0 : v > 255 ? 255 : (u32)v); return 0;
    }
    case G_RAW: { if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_i(a, n, 2, &w) || !arg_i(a, n, 3, &h) || !arg_i(a, n, 4, &v)) return 0; gx_raw((int)x, (int)y, (int)w, (int)h, (u32)v); return 0; }
    case G_PX: { if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y)) return 0; return ret1(lint_v(gx_getpx((int)x, (int)y))); }
    case G_TEXT: {
        const char *s; u32 l;
        if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_s(a, n, 2, &s, &l) || !cfn_gfx_rgb(a, n, 3, &c)) return 0;
        v = arg_io(a, n, 4, 1); if (L.err) return 0;
        return ret1(lint_v(gx_text((int)x, (int)y, s, (int)l, c, (int)v)));
    }
    case G_TEXTW: { const char *s; u32 l; if (!arg_s(a, n, 0, &s, &l)) return 0; v = arg_io(a, n, 1, 1); if (L.err) return 0; return ret1(lint_v(gx_textw(s, (int)l, (int)v))); }
    case G_BLIT: {
        lint src, sx = 0, sy = 0, bw = 0, bh = 0, al = -1;
        if (!arg_i(a, n, 0, &src) || !arg_i(a, n, 1, &x) || !arg_i(a, n, 2, &y)) return 0;
        if (n > 3 && a[3].t != LT_NIL) { if (!arg_i(a, n, 3, &al)) return 0; if (al < 0) al = 0; if (al > 255) al = 255; }
        sx = arg_io(a, n, 4, 0); sy = arg_io(a, n, 5, 0); bw = arg_io(a, n, 6, 0); bh = arg_io(a, n, 7, 0); if (L.err) return 0;
        gx_blit((int)src, (int)x, (int)y, (int)sx, (int)sy, (int)bw, (int)bh, (int)al); return 0;
    }
    case G_SCALE: {
        lint src, al = -1;
        if (!arg_i(a, n, 0, &src) || !arg_i(a, n, 1, &x) || !arg_i(a, n, 2, &y) || !arg_i(a, n, 3, &w) || !arg_i(a, n, 4, &h)) return 0;
        if (n > 5 && a[5].t != LT_NIL) { if (!arg_i(a, n, 5, &al)) return 0; if (al < 0) al = 0; if (al > 255) al = 255; }
        gx_scale((int)src, (int)x, (int)y, (int)w, (int)h, (int)al); return 0;
    }
    case G_GRAD: {
        if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_i(a, n, 2, &w) || !arg_i(a, n, 3, &h) || !cfn_gfx_rgb(a, n, 4, &c) || !cfn_gfx_rgb(a, n, 5, &c2)) return 0;
        gx_grad((int)x, (int)y, (int)w, (int)h, c, c2, n > 6 && ltruthy(a[6])); return 0;
    }
    case G_ROUND: {
        if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_i(a, n, 2, &w) || !arg_i(a, n, 3, &h) || !arg_i(a, n, 4, &r) || !cfn_gfx_rgb(a, n, 5, &c)) return 0;
        v = arg_io(a, n, 6, 255); if (L.err) return 0;
        gx_round((int)x, (int)y, (int)w, (int)h, (int)r, c, v < 0 ? 0 : v > 255 ? 255 : (u32)v); return 0;
    }
    case G_SHADOW: {
        lint al, fl;
        if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_i(a, n, 2, &w) || !arg_i(a, n, 3, &h) || !arg_i(a, n, 4, &r) || !arg_i(a, n, 5, &al)) return 0;
        c = 0; if (n > 6 && a[6].t != LT_NIL && !cfn_gfx_rgb(a, n, 6, &c)) return 0;
        fl = arg_io(a, n, 7, 0); if (L.err) return 0;
        if (al < 0) al = 0;
        if (al > 255) al = 255;
        gx_shadow((int)x, (int)y, (int)w, (int)h, (int)r, (u32)al, c, (int)fl); return 0;
    }
    case G_BMP: {
        const char *p; u32 pl; if (!arg_s(a, n, 0, &p, &pl)) return 0;
        int fi = fs_resolve(p);
        if (fi < 0 || fsn[fi].dir) { L.rv[0] = LNIL; L.rv[1] = lcstr_v("cannot open file"); return 2; }
        int s = gx_loadbmp(fsdata[fi], fsn[fi].size);
        if (s < 0) { L.rv[0] = LNIL; L.rv[1] = lcstr_v("unsupported or damaged BMP (24/32/8/4/1 bit, no compression, up to 8192 bytes)"); return 2; }
        return ret1(lint_v(s));
    }
    case G_FLIP: {
        u32 ft0 = now_ms();
        if (n >= 4) { if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y) || !arg_i(a, n, 2, &w) || !arg_i(a, n, 3, &h)) return 0; gx_flip((int)x, (int)y, (int)(x + w), (int)(y + h)); }
        else gx_flip_dirty();
#ifdef LUA_AUDIO
        audio_pump();
#endif
        u32 fdt = now_ms() - ft0;
        pf_flip_ms = fdt;
        if (!pf_wm_fps) perf_fps_tick();
        if (fdt >= PERF_SPIKE_MS) perf_mark_c("gfx:flip", fdt, "lfb flip", 1);
        return 0;
    }
    case G_POLL: {
        gx_pump(); L.since_key = 0;
        if (gx_qh != gx_qt) {
            struct gev e = gx_q[gx_qh & 63]; gx_qh++;
            struct ltab *t = lnewtab(); struct lval tv = ltab_v(t);
            lsetfield(t, "type", lcstr_v("key")); lsetfield(t, "key", lint_v(e.k)); lsetfield(t, "mods", lint_v(e.mods)); lsetfield(t, "base", lint_v(e.base));
            return ret1(tv);
        }
        if (gx_mmoved || gx_wheel || gx_mb != gx_pmb) {
            struct ltab *t = lnewtab(); struct lval tv = ltab_v(t);
            lsetfield(t, "type", lcstr_v("mouse")); lsetfield(t, "x", lint_v(gx_mx)); lsetfield(t, "y", lint_v(gx_my));
            lsetfield(t, "dx", lint_v(gx_mdx)); lsetfield(t, "dy", lint_v(gx_mdy)); lsetfield(t, "btn", lint_v(gx_mb));
            lsetfield(t, "down", lint_v(gx_mb & ~gx_pmb)); lsetfield(t, "up", lint_v(gx_pmb & ~gx_mb)); lsetfield(t, "wheel", lint_v(gx_wheel));
            lsetfield(t, "mods", lint_v(GX_MODS()));
            gx_pmb = gx_mb; gx_mdx = gx_mdy = gx_wheel = 0; gx_mmoved = 0;
            return ret1(tv);
        }
        return ret1(LNIL);
    }
    case G_MOUSE: L.rv[0] = lint_v(gx_mx); L.rv[1] = lint_v(gx_my); L.rv[2] = lint_v(gx_mb); return 3;
    case G_SETMOUSE: { if (!arg_i(a, n, 0, &x) || !arg_i(a, n, 1, &y)) return 0; gx_mx = (int)x < 0 ? 0 : (int)x >= gx_w ? gx_w - 1 : (int)x; gx_my = (int)y < 0 ? 0 : (int)y >= gx_h ? gx_h - 1 : (int)y; return 0; }
    case G_MODS: return ret1(lint_v(GX_MODS()));
    case G_SHOT: { const char *p; u32 pl; if (!arg_s(a, n, 0, &p, &pl)) return 0; GX_SHOT(p); return 0; }
    }
    lerr("unknown gfx function"); return 0;
}
static void lua_ext_init(void) {
    static const struct { const char *lib, *name; int id; } xr[] = {
        {"gfx","init",G_INIT},{"gfx","close",G_CLOSE},{"gfx","size",G_SIZE},{"gfx","sizeof",G_SIZEOF},{"gfx","mem",G_MEM},{"gfx","surface",G_SURF},
        {"gfx","free",G_FREE},{"gfx","target",G_TARGET},{"gfx","clip",G_CLIP},{"gfx","fill",G_FILL},{"gfx","raw",G_RAW},{"gfx","px",G_PX},
        {"gfx","text",G_TEXT},{"gfx","textw",G_TEXTW},{"gfx","blit",G_BLIT},{"gfx","scale",G_SCALE},{"gfx","grad",G_GRAD},{"gfx","round",G_ROUND},
        {"gfx","shadow",G_SHADOW},{"gfx","bmp",G_BMP},{"gfx","flip",G_FLIP},{"gfx","poll",G_POLL},{"gfx","mouse",G_MOUSE},{"gfx","setmouse",G_SETMOUSE},
        {"gfx","mods",G_MODS},{"gfx","shot",G_SHOT},{"gfx","save_shot",G_SAVESHOT},{"gfx","suspend",G_SUSPEND},{"os","exec",O_EXEC},
        {"os","perf",O_PERF},{"os","perf_frame",O_PERF_FRAME},{"os","perf_events",O_PERF_EV},
        {"os","perf_mark",O_PERF_MARK},{"os","perf_dump",O_PERF_DUMP},{"os","perf_clear",O_PERF_CLR},{"os","perf_reset",O_PERF_CLR},
        {"os","kbd_layout",O_KBD},{"os","net_info",O_NET},{"os","poweroff",O_POWEROFF},
        {"os","lang",O_LANG},{"os","apps",O_APPS},{"os","open_file",O_OPEN_FILE},
#ifdef LUA_WEB
        {"web","open",W_OPEN},{"web","line",W_LINE},{"web","link",W_LINK},
        {"web","start",W_START},{"web","step",W_STEP},{"web","stop",W_STOP},{"web","images",W_IMAGES},
#ifdef LUA_WEB_DL
        {"web","dl_info",W_DL_INFO},{"web","dl_save",W_DL_SAVE},{"web","dl_install",W_DL_INSTALL},
        {"web","dl_save_img",W_DL_SAVE_IMG},{"web","dl_play",W_DL_PLAY},
#endif
#endif
#ifdef LUA_AUDIO
        {"audio","info",A_INFO},{"audio","tone",A_TONE},{"audio","play",A_PLAY},{"audio","demo",A_DEMO},
        {"audio","stop",A_STOP},{"audio","pause",A_PAUSE},{"audio","volume",A_VOL},{"audio","seek",A_SEEK},
        {"audio","step",A_STEP},{"audio","cva_info",A_CVA_INFO},{"audio","cva_frame",A_CVA_FRAME},
#endif
#ifdef LUA_STORAGE
        {"os","disks",S_DISKS},{"os","mounts",S_MOUNTS},{"os","mkfs",S_MKFS},{"os","mount",S_MOUNT},
        {"os","umount",S_UMOUNT},{"os","install_pkg",S_INST_PKG},{"os","apply_install",S_SET_CONF},{"os","reboot",S_REBOOT},
#endif
#ifdef LUA_NATIVE
        {"native","list",N_LIST},{"native","open",N_OPEN},{"native","draw",N_DRAW},{"native","tick",N_TICK},
        {"native","key",N_KEY},{"native","mouse",N_MOUSE},{"native","resize",N_RESIZE},{"native","close",N_CLOSE},
        {"native","take_launch",N_TAKE_LAUNCH},{"native","take_notify",N_TAKE_NOTIFY},
        {"os","heap",O_HEAP},
#endif
    };
    for (unsigned i = 0; i < sizeof xr / sizeof xr[0]; i++) lua_regfn(xr[i].lib, xr[i].name, xr[i].id);
}
static void lua_ext_done(void) { gx_closeall(); }
#endif
