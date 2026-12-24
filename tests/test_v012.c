/* test_v012.c - интеграционные тесты браузера CravgOS 0.12.0 (litehtml 0.10 + gumbo + CFP1 fonts):
 * проверяет загрузку /bin/liteweb.elf (>1.1 МиБ) и /share/fonts.cfp с реального cravgos.iso,
 * рендер HTML5+CSS3 (Flexbox, таблицы, градиенты, Кириллица), навигацию, HTTP CSS/HTML, и отсутствие утечек kheap. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;

#include "../version.h"
#include "../fs.h"
#include "../kheap.h"

static FILE *g_iso_fp;
static int host_iso_read_sec(u32 lba, u8 *buf) {
    if (!g_iso_fp) return -1;
    if (fseek(g_iso_fp, (long)lba * 2048L, SEEK_SET) != 0) return -1;
    return fread(buf, 1, 2048, g_iso_fp) == 2048 ? 0 : -1;
}
#define ISO_NO_HW
#include "../iso9660.h"

static void host_protect_exec(void *ptr, u64 sz) {
#ifdef _WIN32
    DWORD oldp = 0;
    VirtualProtect(ptr, (SIZE_T)sz, PAGE_EXECUTE_READWRITE, &oldp);
#else
    uintptr_t p0 = (uintptr_t)ptr & ~(uintptr_t)4095u;
    size_t len = (size_t)((uintptr_t)ptr + sz - p0);
    mprotect((void *)p0, len, PROT_READ | PROT_WRITE | PROT_EXEC);
#endif
}
#define ELF_PROTECT_EXEC host_protect_exec
#include "../elf.h"

static char out[1 << 16]; static int outn;
static void t_putc(char c) { if (outn < (int)sizeof out - 1) out[outn++] = c; out[outn] = 0; }
static void t_puts(const char *s) { while (*s) t_putc(*s++); }
static void t_serial(const char *s) { (void)s; }
static u32 vclock = 100;
static u32 now_ms(void) { return vclock += 16; }
static void delay_ms(u32 ms) { vclock += ms; }
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) { *y = 2026; *mo = 12; *d = 24; *h = 16; *mi = 0; *s = 0; }

#include "../gfx.h"

static int mock_http_calls;
static cravg_u8 *t_http_get(const char *url, cravg_u32 *out_len, int *out_st, char *ct, int cc) {
    mock_http_calls++;
    const char *body = 0;
    const char *ctype = "text/html; charset=utf-8";
    if (strstr(url, "style.css")) {
        ctype = "text/css";
        body = ".banner { background: #1e40af; color: #ffffff; padding: 12px; }";
    } else if (strstr(url, "mock.test/wiki")) {
        body = "<!DOCTYPE html><html><head><title>Вики Тест</title>"
               "<link rel=\"stylesheet\" href=\"/style.css\"></head>"
               "<body><div class=\"banner\"><h1>Википедия на CravgOS</h1></div>"
               "<p>Проверка рендера внешнего CSS и кириллицы.</p></body></html>";
    }
    if (!body) { if (out_len) *out_len = 0; if (out_st) *out_st = 404; return 0; }
    u32 n = (u32)strlen(body);
    cravg_u8 *b = (cravg_u8 *)kmalloc(n + 1u);
    memcpy(b, body, n + 1u);
    if (out_len) *out_len = n;
    if (out_st) *out_st = 200;
    if (ct && cc > 0) snprintf(ct, (size_t)cc, "%s", ctype);
    return b;
}

static int t_fs_read(const char *p, void *b, int m) {
    int fi = fs_resolve(p); if (fi < 0 || fsn[fi].dir) return -1;
    int n = fsn[fi].size < m ? fsn[fi].size : m; memcpy(b, fsdata[fi], (size_t)n); return n;
}
static int t_fs_write(const char *p, const void *b, int l, int ap) {
    int fi = fs_resolve(p); if (fi < 0) fi = fs_create(p, 0);
    return fi >= 0 ? fs_write(fi, (const char *)b, l, ap) : -1;
}
static int t_fs_exists(const char *p) { return fs_resolve(p) >= 0; }
static int t_fs_isdir(const char *p) { int fi = fs_resolve(p); return fi >= 0 && fsn[fi].dir; }
static int t_fs_mkdir(const char *p) { return fs_create(p, 1) >= 0 ? 0 : -1; }
static int t_fs_remove(const char *p) { int fi = fs_resolve(p); return fi >= 0 ? fs_remove(fi) : -1; }
static int t_iso_stat(const char *p, cravg_u32 *sz, int *isd) { u32 lba = 0; return iso_stat(p, &lba, sz, isd); }
static cravg_u32 *t_gfx_px(int s, int *w, int *h) {
    if (s < 0 || s >= GFX_MAXS || !gx_s[s].used) return 0;
    if (w) *w = gx_s[s].w; if (h) *h = gx_s[s].h; return gx_s[s].px;
}
static int t_img_dec(const cravg_u8 *d, cravg_u32 l, int *w, int *h) { (void)d; (void)l; (void)w; (void)h; return -1; }
static void t_tone(cravg_u32 hz, cravg_u32 ms) { (void)hz; (void)ms; }
static int t_wav(const cravg_u8 *d, cravg_u32 l, const char *nm, int lp) { (void)d; (void)l; (void)nm; (void)lp; return 0; }
static void t_stop(void) {}
static void t_vol(int v) { (void)v; }
static const char *t_aud_drv(void) { return "test"; }
static const char *t_clip_get(void) { return ""; }
static void t_clip_set(const char *s, int l) { (void)s; (void)l; }

static int mock_async_step_left;
static char mock_async_url[512];
static int mock_async_starts;
static int t_http_async_start(const char *url) {
    mock_async_starts++;
    snprintf(mock_async_url, sizeof mock_async_url, "%s", url ? url : "");
    mock_async_step_left = 2;
    return 1;
}
static int t_http_async_step(cravg_u8 **out_body, cravg_u32 *out_len, int *out_st,
                             char *ct, int cc, char *fu, int fc, char *ph, int pc, cravg_u32 *rx) {
    if (out_body) *out_body = 0;
    if (out_len) *out_len = 0;
    if (out_st) *out_st = 0;
    if (rx) *rx = 0;
    if (mock_async_step_left > 1) {
        mock_async_step_left--;
        if (ph && pc > 0) snprintf(ph, (size_t)pc, "tls");
        return 1;
    }
    mock_async_step_left = 0;
    if (fu && fc > 0) snprintf(fu, (size_t)fc, "%s", mock_async_url);
    cravg_u32 len = 0; int st = 0;
    cravg_u8 *b = t_http_get(mock_async_url, &len, &st, ct, cc);
    if (!b) {
        const char *fallback = "<html><head><title>Search Result</title></head><body><h1>Operating system</h1><p>Async OK</p></body></html>";
        len = (cravg_u32)strlen(fallback);
        b = (cravg_u8 *)kmalloc(len + 1u);
        memcpy(b, fallback, len + 1u);
        st = 200;
        if (ct && cc > 0) snprintf(ct, (size_t)cc, "text/html; charset=utf-8");
    }
    if (out_body) *out_body = b;
    if (out_len) *out_len = len;
    if (out_st) *out_st = st;
    return 0;
}
static void t_http_async_cancel(void) { mock_async_step_left = 0; }

static const struct cravg_api cravg_test_api = {
    CRAVG_ABI_VERSION, (cravg_u32)sizeof(struct cravg_api), CRAVGOS_VERSION,
    kmalloc, kcalloc, krealloc, kfree, kheap_stats,
    t_puts, t_putc, t_serial, now_ms, delay_ms, lua_rtc,
    t_fs_read, t_fs_write, t_fs_exists, t_fs_isdir, t_fs_mkdir, t_fs_remove,
    t_iso_stat, iso_read_alloc,
    gx_new, gx_del, gx_target, gx_clip, gx_fill, gx_raw, gx_getpx, gx_text, gx_blit, gx_scale, gx_grad, gx_round,
    t_gfx_px, gx_loadbmp,
    t_http_get, t_img_dec,
    t_tone, t_wav, t_stop, t_vol, t_aud_drv,
    t_clip_get, t_clip_set,
    t_http_async_start, t_http_async_step, t_http_async_cancel
};

static u8 fake_lfb[1024 * 768 * 4];
static u8 gx_arena[16 * 1024 * 1024];
static u8 native_arena[16 * 1024 * 1024];
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n  out=[%s]\n", __LINE__, #c, out); fails++; } } while (0)

int main(void) {
    fs_init();
    gx_setup(fake_lfb, 1024u * 4u, 1024, 768, 16, 8, 0, gx_arena, sizeof gx_arena);
    kheap_init(native_arena, sizeof native_arena);

    g_iso_fp = fopen("cravgos.iso", "rb");
    CHECK(g_iso_fp != 0);
    if (!g_iso_fp) return 1;
    iso_read_sec_fn = host_iso_read_sec;
    CHECK(iso_init() == 1);

    /* 1. CLI self-test: about:demo (CSS3 Flexbox + Table + Cyrillic + 13 CFP1 faces) */
    char err[96]; err[0] = 0;
    outn = 0; out[0] = 0;
    int rc1 = elf_run_cli("/bin/liteweb.elf", "about:demo", &cravg_test_api, err, sizeof err);
    CHECK(rc1 == 0 && strstr(out, "liteweb ELF64 OK") && strstr(out, "engine=litehtml-0.10") && strstr(out, "fonts=13 faces"));

    /* 2. CLI test with mock HTTP + external <link rel="stylesheet"> CSS */
    outn = 0; out[0] = 0; mock_http_calls = 0;
    int rc2 = elf_run_cli("/bin/liteweb.elf", "http://mock.test/wiki", &cravg_test_api, err, sizeof err);
    CHECK(rc2 == 0 && mock_http_calls >= 2 && strstr(out, "Вики Тест"));

    /* 3. WM mode: open about:start, draw to 780x540 surface, click Demo button, scroll, close with 0 leaks */
    int mid = elf_open_wm("/bin/liteweb.elf", "about:start", &cravg_test_api, err, sizeof err);
    CHECK(mid >= 0);
    if (mid >= 0) {
        int sf = gx_new(780, 540); CHECK(sf > 0);
        elf_mods[mid].desc.on_draw(elf_mods[mid].desc.state, sf, 780, 540);
        /* проверяем градиентный hero-баннер под панелью вкладок+инструментов (y=75) */
        u32 hero_l = gx_s[sf].px[75 * 780 + 40] & 0xFFFFFFu;
        u32 hero_r = gx_s[sf].px[75 * 780 + 700] & 0xFFFFFFu;
        CHECK(hero_l != hero_r && hero_l != 0xFFFFFFu);
        /* колесо мыши + нажатие клавиш прокрутки + вкладки Ctrl+T / Ctrl+W */
        CHECK(elf_mods[mid].desc.on_mouse(elf_mods[mid].desc.state, CRAVG_MEV_WHEEL, 300, 200, 0, -1, 0) >= 0);
        CHECK(elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, 't', 2, 't') == 1);
        elf_mods[mid].desc.on_draw(elf_mods[mid].desc.state, sf, 780, 540);
        CHECK(elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, 'w', 2, 'w') == 1);
        /* асинхронный переход по URL + кэш-поверхность + LRU кэш */
        CHECK(elf_mods[mid].desc.on_tick != 0);
        mock_async_starts = 0;
        elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, 'l', 2, 'l');
        const char *u = "http://mock.test/wiki";
        for (int i = 0; u[i]; i++) elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, u[i], 0, u[i]);
        elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, 13, 0, 13);
        CHECK(mock_async_starts >= 1);
        /* прогоняем тики асинхронной загрузки (страница + внешний CSS) */
        for (int t = 0; t < 12; t++) {
            elf_mods[mid].desc.on_tick(elf_mods[mid].desc.state, 16);
            elf_mods[mid].desc.on_draw(elf_mods[mid].desc.state, sf, 780, 540);
        }
        /* повторный переход на тот же URL должен сработать из LRU-кэша (0 новых сетевых запросов!) */
        int starts_before = mock_async_starts;
        elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, 'l', 2, 'l');
        for (int i = 0; u[i]; i++) elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, u[i], 0, u[i]);
        elf_mods[mid].desc.on_key(elf_mods[mid].desc.state, 13, 0, 13);
        CHECK(mock_async_starts == starts_before);
        gx_del(sf);
        elf_unload(mid);
    }

    u64 u1, f1, t1; u32 b1;
    kheap_stats(&u1, &f1, &t1, &b1);
    CHECK(elf_active_count() == 0 && u1 == 0 && b1 == 1); /* 0 байт утечек kheap! */

    fclose(g_iso_fp);
    if (fails) { printf("test_v012: %d FAILED\n", fails); return 1; }
    printf("test_v012: OK\n");
    return 0;
}
