/* test_v011.c - интеграционные тесты платформы 0.11.0:
 * 1) динамическая куча kheap (alloc/calloc/realloc/free/coalesce/aligned)
 * 2) чтение реального cravgos.iso через iso9660.h (/bin/hello.elf, /bin/demo.elf, /share/v011.txt)
 * 3) загрузчик ELF64 (elf.h): релокация R_X86_64_RELATIVE по ДВУМ разным адресам в памяти,
 *    выполнение реального машинного кода C++ (конструкторы, виртуальные методы, SSE2 double, new/delete),
 *    CLI-режим и WM-режим (on_draw -> проверка пикселей ARGB, on_mouse, on_tick, on_close -> нет утечек кучи)
 * 4) Lua-обёртка cravgnative.lua и native.* / os.heap() API. */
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

#define W 80
#define H 25
static int cx, cy; static u8 color = 0x07;
static char out[1 << 16]; static int outn;
static void t_putc(char c) { if (outn < (int)sizeof out - 1) out[outn++] = c; out[outn] = 0; }
#define putc t_putc
static void puts_(const char *s) { while (*s) t_putc(*s++); }
#define puts puts_
static void put_at(int x, int y, char c, u8 attr) { (void)x; (void)y; (void)c; (void)attr; }
static void clear(void) { cx = cy = 0; }
static void cursor(void) {} static void cursor_hide(void) {} static void cursor_show(void) {}
static u32 vclock = 100;
static u32 now_ms(void) { return vclock += 16; }
static void delay_ms(u32 ms) { vclock += ms; }
static void fs_sync(void) {}
static int key_poll(void) { return -1; }
static int readline(char *b, int max) { b[0] = 0; (void)max; return 0; }
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) { *y = 2026; *mo = 12; *d = 24; *h = 16; *mi = 0; *s = 0; }
static int lua_edit(const char *p) { (void)p; return 1; }
static char lua_exec_buf[4096];
static int lua_exec(const char *cmd, char *buf, int max) { (void)cmd; (void)buf; (void)max; return -1; }

#include "../gfx.h"

static void t_serial(const char *s) { (void)s; }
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
static cravg_u8 *t_http_get(const char *u, cravg_u32 *l, int *st, char *ct, int cc) {
    (void)u; if (l) *l = 0; if (st) *st = 0; if (ct && cc) ct[0] = 0; return 0;
}
static int t_img_dec(const cravg_u8 *d, cravg_u32 l, int *w, int *h) { (void)d; (void)l; (void)w; (void)h; return -1; }
static void t_tone(cravg_u32 hz, cravg_u32 ms) { (void)hz; (void)ms; }
static int t_wav(const cravg_u8 *d, cravg_u32 l, const char *nm, int lp) { (void)d; (void)l; (void)nm; (void)lp; return 0; }
static void t_stop(void) {}
static void t_vol(int v) { (void)v; }
static const char *t_aud_drv(void) { return "test"; }
static const char *t_clip_get(void) { return ""; }
static void t_clip_set(const char *s, int l) { (void)s; (void)l; }

static const struct cravg_api cravg_kernel_api = {
    CRAVG_ABI_VERSION, (cravg_u32)sizeof(struct cravg_api), CRAVGOS_VERSION,
    kmalloc, kcalloc, krealloc, kfree, kheap_stats,
    puts_, t_putc, t_serial, now_ms, delay_ms, lua_rtc,
    t_fs_read, t_fs_write, t_fs_exists, t_fs_isdir, t_fs_mkdir, t_fs_remove,
    t_iso_stat, iso_read_alloc,
    gx_new, gx_del, gx_target, gx_clip, gx_fill, gx_raw, gx_getpx, gx_text, gx_blit, gx_scale, gx_grad, gx_round,
    t_gfx_px, gx_loadbmp,
    t_http_get, t_img_dec,
    t_tone, t_wav, t_stop, t_vol, t_aud_drv,
    t_clip_get, t_clip_set,
    0, 0, 0
};

#define LUA_EXT
#define LUA_NATIVE
#include "../lua.h"
#include "../luagfx.h"

static u8 fake_lfb[1024 * 768 * 4];
static u8 gx_arena[16 * 1024 * 1024];
static u8 native_arena[8 * 1024 * 1024];
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n  out=[%s]\n", __LINE__, #c, out); fails++; } } while (0)

static void install_bundle(const char *file) {
    char path[200]; snprintf(path, sizeof path, "stas-repo/%s", file);
    FILE *f = fopen(path, "rb"); if (!f) { printf("cannot open %s\n", path); exit(2); }
    static char b[200000]; int n = (int)fread(b, 1, sizeof b, f); fclose(f);
    if (fs_resolve("/apps") < 0) fs_create("/apps", 1);
    int p = 14;
    while (p < n) {
        p += 3; char nm[24]; int k = 0; while (b[p] != ' ') nm[k++] = b[p++]; nm[k] = 0; p++;
        int sz = 0; while (b[p] >= '0' && b[p] <= '9') sz = sz * 10 + (b[p++] - '0'); p++;
        char dp[64]; snprintf(dp, sizeof dp, "/apps/%s", nm);
        int i = fs_resolve(dp); if (i < 0) i = fs_create(dp, 0);
        fs_write(i, b + p, sz, 0);
        p += sz + 1;
    }
}

static int run_lua(const char *src) { outn = 0; out[0] = 0; return lua_run_src(src, (int)strlen(src), "t"); }

static int list_cnt;
static void test_list_cb(const char *nm, u32 sz, int isd, void *ctx) {
    (void)ctx;
    if (!isd && (!strcmp(nm, "demo.elf") || !strcmp(nm, "hello.elf")) && sz > 8192) list_cnt++;
}

int main(void) {
    fs_init();
    gx_setup(fake_lfb, 1024u * 4u, 1024, 768, 16, 8, 0, gx_arena, sizeof gx_arena);
    kheap_init(native_arena, sizeof native_arena);

    /* 1. Тесты динамической кучи kheap */
    {
        u64 u0, f0, t0; u32 b0;
        kheap_stats(&u0, &f0, &t0, &b0);
        CHECK(u0 == 0 && b0 == 1 && t0 > 7u * 1024u * 1024u);
        void *a = kmalloc(1000);
        void *b = kcalloc(64, 16);
        CHECK(a && b && ((uintptr_t)a & 15u) == 0 && ((uintptr_t)b & 15u) == 0);
        CHECK(((u8 *)b)[0] == 0 && ((u8 *)b)[1023] == 0);
        memset(a, 0x3C, 1000);
        a = krealloc(a, 4096);
        CHECK(a && ((u8 *)a)[0] == 0x3C && ((u8 *)a)[999] == 0x3C);
        void *pg = kmalloc_aligned(12345, 4096);
        CHECK(pg && ((uintptr_t)pg & 4095u) == 0);
        kfree(a); kfree(b); kfree_aligned(pg);
        kheap_stats(&u0, &f0, &t0, &b0);
        CHECK(u0 == 0 && b0 == 1); /* все блоки полностью объединились обратно */
    }

    /* 2. Тест ISO9660 парсера на реальном cravgos.iso */
    g_iso_fp = fopen("cravgos.iso", "rb");
    CHECK(g_iso_fp != 0);
    if (!g_iso_fp) return 1;
    iso_read_sec_fn = host_iso_read_sec;
    CHECK(iso_init() == 1);
    CHECK(!strcmp(iso_vol_id, "CRAVGOS_64"));
    list_cnt = 0;
    CHECK(iso_list("/bin", test_list_cb, 0) >= 2 && list_cnt == 2);
    u32 vsz = 0;
    u8 *vtxt = iso_read_alloc("/share/v011.txt", &vsz);
    CHECK(vtxt && vsz > 40 && strstr((const char *)vtxt, "CravgOS 0.11.0"));
    kfree(vtxt);

    /* 3. Запуск реальных ELF64 C++ приложений (hello.elf и demo.elf) в CLI и WM режимах */
    {
        char err[96]; err[0] = 0;
        outn = 0; out[0] = 0;
        int rc1 = elf_run_cli("/bin/hello.elf", "cli-test", &cravg_kernel_api, err, sizeof err);
        CHECK(rc1 == 0 && strstr(out, "Hello from Native C++ ELF64 on CravgOS " CRAVGOS_VERSION) && strstr(out, "ctor=110") && strstr(out, "sum(1^2..5^2)=55"));

        outn = 0; out[0] = 0;
        int rc2 = elf_run_cli("/bin/demo.elf", "", &cravg_kernel_api, err, sizeof err);
        CHECK(rc2 == 0 && strstr(out, "cravgdemo ELF64 OK") && strstr(out, "ctor=2026") && strstr(out, "SSE2(3.5*4)=14") && strstr(out, "64K alloc=ok"));

        /* Одновременная загрузка ДВУХ релоцируемых ELF64 модулей по разным адресам в куче! */
        int m1 = elf_open_wm("/bin/demo.elf", "", &cravg_kernel_api, err, sizeof err);
        int m2 = elf_open_wm("/bin/hello.elf", "", &cravg_kernel_api, err, sizeof err);
        CHECK(m1 >= 0 && m2 >= 0 && m1 != m2);
        CHECK(elf_mods[m1].mem_base != elf_mods[m2].mem_base);
        int sf = gx_new(520, 360); CHECK(sf > 0);
        elf_mods[m1].desc.on_draw(elf_mods[m1].desc.state, sf, 520, 360);
        u32 mid_px = gx_s[sf].px[180 * 520 + 260];
        CHECK((mid_px & 0xFFFFFFu) != 0); /* C++ пиксельный растеризатор нарисовал холст */
        CHECK(elf_mods[m1].desc.on_mouse(elf_mods[m1].desc.state, CRAVG_MEV_DOWN, 225, 35, 1, 0, 0) == 1); /* +256K Heap */
        CHECK(elf_mods[m1].desc.on_tick(elf_mods[m1].desc.state, 16) == 1);
        gx_del(sf);
        elf_unload(m2);
        elf_unload(m1);
        CHECK(elf_active_count() == 0);
        u64 u1, f1, t1; u32 b1;
        kheap_stats(&u1, &f1, &t1, &b1);
        CHECK(u1 == 0 && b1 == 1); /* 0 байт утечек после закрытия обоих C++ приложений! */
    }

    /* 4. Тест Lua-моста native.* + cravgnative.lua */
    install_bundle("cravgwm.stp");
    install_bundle("cravgnative.stp");
    run_lua(
        "gfx.init()\n"
        "local W = {sw=1024, sh=768}\n"
        "dofile('/apps/cwm-util')(W)\n"
        "local ls = native.list('/bin')\n"
        "local M = dofile('/apps/cravgnative')\n"
        "local c = M.new(W, '/bin/demo.elf')\n"
        "local sf = gfx.surface(c.w, c.h)\n"
        "c:draw(sf, c.w, c.h)\n"
        "local tk = c:tick(16)\n"
        "local hp = os.heap()\n"
        "c:close()\n"
        "local hp2 = os.heap()\n"
        "gfx.free(sf) gfx.close()\n"
        "print('NAT:', #ls, c.class, tk, hp.mods, hp2.mods)\n");
    CHECK(strstr(out, "NAT:\t5\tcravgdemo\ttrue\t1\t0\n"));

    fclose(g_iso_fp);
    if (fails) { printf("test_v011: %d FAILED\n", fails); return 1; }
    printf("test_v011: OK\n");
    return 0;
}
