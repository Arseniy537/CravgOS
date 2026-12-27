/* test_v015.c - интеграционные тесты CravgOS 0.15.0:
 * 1) Единая система приложений (capp.h): упаковка/распаковка CAPP1, реестр TSV, ассоциации файлов, EN/RU локаль;
 * 2) UTF-8 кириллица -> CP866 в gfx.h (gx_textw + gx_text);
 * 3) Потоковый PCM-буфер реального времени (audio.h: audio_stream_push / aud_fill_chunk);
 * 4) Живое выполнение нативных ELF64 из cravgos.iso: CravgStore, CravgCHIP8 и CravgWASM (/share/demo.wasm), 0 утечек! */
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

#define AUD_NO_HW
static u32 vclock = 100;
static u32 now_ms(void) { return vclock += 16; }
static u64 now_us(void) { return (u64)vclock * 1000ULL; }
#include "../audio.h"

static FILE *g_iso_fp;
static int host_iso_read_sec(u32 lba, u8 *buf) {
    if (!g_iso_fp) return -1;
    if (fseek(g_iso_fp, (long)lba * 2048L, SEEK_SET) != 0) return -1;
    return fread(buf, 1, 2048, g_iso_fp) == 2048 ? 0 : -1;
}
#define ISO_NO_HW
#include "../iso9660.h"

static int t_iso_exists(const char *p) { u32 lba = 0, sz = 0; int id = 0; return iso_present && iso_stat(p, &lba, &sz, &id) == 0 && !id; }
#define CAPP_ISO_EXISTS t_iso_exists
#include "../capp.h"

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

static char t_out[2048];
static int t_out_n = 0;
static void t_putc(char c) { if (t_out_n < (int)sizeof(t_out) - 1) { t_out[t_out_n++] = c; t_out[t_out_n] = 0; } }
static void t_puts(const char *s) { while (s && *s) t_putc(*s++); }
static void t_serial(const char *s) { (void)s; }
static void delay_ms(u32 ms) { vclock += ms; }
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) { *y = 2026; *mo = 12; *d = 27; *h = 17; *mi = 30; *s = 0; }
#include "../gfx.h"

static int t_fs_read(const char *p, void *b, int m) {
    int fi = fs_resolve(p); if (fi < 0 || fsn[fi].dir) return -1;
    int n = (int)fsn[fi].size < m ? (int)fsn[fi].size : m;
    if (n > 0 && fsdata[fi]) memcpy(b, fsdata[fi], (size_t)n);
    return n;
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
    if (w) *w = gx_s[s].w;
    if (h) *h = gx_s[s].h;
    return gx_s[s].px;
}
static cravg_u8 *t_fs_read_alloc(const char *p, cravg_u32 *sz_out) {
    if (sz_out) *sz_out = 0;
    int fi = fs_resolve(p); if (fi < 0 || fsn[fi].dir) return 0;
    cravg_u8 *b = (cravg_u8 *)kmalloc((u64)fsn[fi].size + 1u);
    if (!b) return 0;
    if (fsn[fi].size > 0 && fsdata[fi]) memcpy(b, fsdata[fi], fsn[fi].size);
    b[fsn[fi].size] = 0;
    if (sz_out) *sz_out = fsn[fi].size;
    return b;
}
static int t_fs_list_dir(const char *dir, char *outb, int maxb) { (void)dir; if (outb && maxb > 0) outb[0] = 0; return 0; }
static int t_kbd_layout(int m) { (void)m; return 0; }
static char t_launched[128], t_notified[128];
static int t_wm_launch(const char *cmd) { strncpy(t_launched, cmd ? cmd : "", sizeof t_launched - 1); return 0; }
static void t_audio_status(int *p, cravg_u32 *pos, cravg_u32 *dur, int *vol) {
    if (p) *p = aud_playing;
    if (pos) *pos = 0;
    if (dur) *dur = 0;
    if (vol) *vol = aud_vol;
}
static int t_key_down(int sc) { (void)sc; return 0; }
static void t_notify(const char *m) { strncpy(t_notified, m ? m : "", sizeof t_notified - 1); }
static int t_open_file(const char *p) { char c[192]; return capp_resolve_assoc(p, c, sizeof c) ? t_wm_launch(c) : -1; }
static int t_pkg_inst(const char *n) { (void)n; return 0; }
static int t_pkg_rem(const char *n) { (void)n; return 0; }
static cravg_u8 *t_http_get(const char *u, cravg_u32 *l, int *st, char *ct, int cc) { (void)u; (void)l; (void)st; (void)ct; (void)cc; return 0; }
static int t_img_dec(const cravg_u8 *d, cravg_u32 l, int *w, int *h) { (void)d; (void)l; (void)w; (void)h; return -1; }
static const char *t_clip_get(void) { return ""; }
static void t_clip_set(const char *s, int l) { (void)s; (void)l; }
static int t_ha_start(const char *u) { (void)u; return -1; }
static int t_ha_step(cravg_u8 **b, cravg_u32 *l, int *st, char *ct, int cc, char *fu, int fc, char *ph, int pc, cravg_u32 *rx) {
    (void)b;(void)l;(void)st;(void)ct;(void)cc;(void)fu;(void)fc;(void)ph;(void)pc;(void)rx; return -1;
}
static void t_ha_cancel(void) {}

static const struct cravg_api test_api = {
    CRAVG_ABI_VERSION, (cravg_u32)sizeof(struct cravg_api), CRAVGOS_VERSION,
    kmalloc, kcalloc, krealloc, kfree, kheap_stats,
    t_puts, t_putc, t_serial, now_ms, delay_ms, lua_rtc,
    t_fs_read, t_fs_write, t_fs_exists, t_fs_isdir, t_fs_mkdir, t_fs_remove,
    t_iso_stat, iso_read_alloc,
    gx_new, gx_del, gx_target, gx_clip, gx_fill, gx_raw, gx_getpx, gx_text, gx_blit, gx_scale, gx_grad, gx_round,
    t_gfx_px, gx_loadbmp,
    t_http_get, t_img_dec,
    audio_tone_nb, audio_play_wav_buf, audio_stop, audio_set_volume, audio_driver_name,
    t_clip_get, t_clip_set,
    t_ha_start, t_ha_step, t_ha_cancel,
    t_fs_read_alloc, t_fs_list_dir, t_kbd_layout, t_wm_launch, t_audio_status,
    now_us, t_key_down, audio_stream_push, audio_stream_queued,
    t_notify, t_open_file, capp_locale_get, capp_locale_set,
    capp_list_tsv, t_pkg_inst, t_pkg_rem
};

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static u8 g_heap[16 * 1024 * 1024];
static u8 g_gx_arena[12 * 1024 * 1024];
static u32 g_lfb[800 * 600];

static void put16le(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void put32le(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

int main(void) {
    CHECK(strcmp(CRAVGOS_VERSION, "0.19.0") == 0 || strcmp(CRAVGOS_VERSION, "0.18.0") == 0 || strcmp(CRAVGOS_VERSION, "0.17.0") == 0 || strcmp(CRAVGOS_VERSION, "0.16.0") == 0 || strcmp(CRAVGOS_VERSION, "0.15.0") == 0);
    CHECK(CRAVG_ABI_VERSION == 2u);

    kheap_init(g_heap, sizeof g_heap);
    fs_set_alloc(kmalloc, krealloc, kfree);
    fs_init();

    /* Заполним простой ненулевой шрифт для проверки рендера текста */
    gx_setup((u8 *)g_lfb, 800u * 4u, 800, 600, 16, 8, 0, g_gx_arena, sizeof g_gx_arena);
    memset(gx_font, 0x3C, sizeof gx_font);

    /* 1. UTF-8 кириллица -> CP866 в gfx.h */
    const char *ru_str = "\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82"; /* "Привет" (6 глифов, 12 байт) */
    CHECK(gx_textw(ru_str, 12, 1) == 48);
    CHECK(gx_textw("Hello", 5, 1) == 40);
    int s0 = gx_new(200, 40);
    CHECK(s0 > 0);
    gx_target(s0);
    gx_fill(0, 0, 200, 40, 0x000000, 255);
    int tw = gx_text(4, 4, ru_str, 12, 0xFFFFFF, 1);
    CHECK(tw == 48);
    int lit = 0;
    for (int y = 4; y < 20; y++)
        for (int x = 4; x < 52; x++)
            if ((gx_getpx(x, y) & 0xFFFFFFu) == 0xFFFFFFu) lit++;
    CHECK(lit > 100);
    gx_del(s0);

    /* 2. Потоковый PCM-буфер audio.h */
    short sq[256];
    for (int i = 0; i < 256; i++) sq[i] = (i & 16) ? 6000 : -6000;
    int pushed = audio_stream_push(sq, 256, 22050);
    CHECK(pushed > 400);
    CHECK(audio_stream_queued() == pushed);
    s16 mix[AUD_RING_SAMPS];
    aud_fill_chunk(mix);
    int nz = 0;
    for (u32 i = 0; i < AUD_RING_SAMPS; i++) if (mix[i] != 0) nz++;
    CHECK(nz > 100);
    audio_stop();

    /* 3. CAPP1 бинарный пакет + реестр + ассоциации + локаль EN/RU */
    const char *ini = "name=TestCApp\nname_ru=\xD0\xA2\xD0\xB5\xD1\x81\xD1\x82\ncat=Games\ntype=native\nexec=cravgnative /apps/mygame/game.elf\next=mgm\ndesc=Sample CAPP1\n";
    const char *p1 = "app.ini", *p2 = "data.bin";
    u8 bin_d[8] = {1,2,3,4,5,6,7,8};
    u8 pkg[512];
    memcpy(pkg, "CAPP1\n", 6);
    u32 pay_len = (u32)(6 + strlen(p1) + strlen(ini) + 6 + strlen(p2) + sizeof(bin_d));
    put16le(pkg + 6, 0); /* raw */
    put16le(pkg + 8, 2); /* 2 files */
    put32le(pkg + 10, pay_len);
    u32 off = 14;
    put16le(pkg + off, (u16)strlen(p1)); put32le(pkg + off + 2, (u32)strlen(ini)); off += 6;
    memcpy(pkg + off, p1, strlen(p1)); off += (u32)strlen(p1);
    memcpy(pkg + off, ini, strlen(ini)); off += (u32)strlen(ini);
    put16le(pkg + off, (u16)strlen(p2)); put32le(pkg + off + 2, sizeof(bin_d)); off += 6;
    memcpy(pkg + off, p2, strlen(p2)); off += (u32)strlen(p2);
    memcpy(pkg + off, bin_d, sizeof(bin_d)); off += sizeof(bin_d);
    CHECK(capp_is_pkg(pkg, off));
    char cerr[64];
    int inst_n = capp_install_buf("mygame", pkg, off, cerr, sizeof cerr);
    CHECK(inst_n == 2);
    CHECK(fs_resolve("/apps/mygame/app.ini") >= 0);
    CHECK(fs_resolve("/apps/mygame/data.bin") >= 0);

    char cmd[128];
    CHECK(capp_resolve_assoc("/home/level1.mgm", cmd, sizeof cmd));
    CHECK(strstr(cmd, "/apps/mygame/game.elf") && strstr(cmd, "/home/level1.mgm"));
    CHECK(capp_resolve_assoc("/home/pong.ch8", cmd, sizeof cmd) && strstr(cmd, "cravgemu.elf"));
    CHECK(capp_resolve_assoc("/share/demo.wasm", cmd, sizeof cmd) && strstr(cmd, "cravgwasm.elf"));

    char tsv[8192];
    int tlen = capp_list_tsv(tsv, sizeof tsv);
    CHECK(tlen > 200 && strstr(tsv, "cravgstore\t") && strstr(tsv, "cravgemu\t") && strstr(tsv, "cravgwasm\t") && strstr(tsv, "mygame\t"));

    CHECK(capp_locale_set("ru") == 0 && strcmp(capp_locale_get(), "ru") == 0);
    capp_lang[0] = 'e'; capp_lang[1] = 'n';
    capp_locale_load();
    CHECK(strcmp(capp_locale_get(), "ru") == 0);
    CHECK(capp_locale_set("en") == 0 && strcmp(capp_locale_get(), "en") == 0);

    /* 4. Живое тестирование cravgstore.elf, cravgemu.elf и cravgwasm.elf (+ /share/demo.wasm) из cravgos.iso */
    g_iso_fp = fopen("cravgos.iso", "rb");
    CHECK(g_iso_fp != 0);
    iso_read_sec_fn = host_iso_read_sec;
    iso_init();
    CHECK(iso_present);

    u64 u_before = 0, fr = 0, tot = 0; u32 blk = 0;
    kheap_stats(&u_before, &fr, &tot, &blk);

    /* 4a. CravgWASM CLI + WM */
    char ebuf[96];
    t_out_n = 0; t_out[0] = 0;
    int rc_w = elf_run_cli("/bin/cravgwasm.elf", "/share/demo.wasm", &test_api, ebuf, sizeof ebuf);
    CHECK(rc_w == 42);
    CHECK(strstr(t_out, "Hello from WebAssembly 1.0 Sandbox on CravgOS!") != 0);

    int wid = elf_open_wm("/bin/cravgwasm.elf", "/share/demo.wasm", &test_api, ebuf, sizeof ebuf);
    CHECK(wid >= 0);
    int ws = gx_new(480, 300);
    CHECK(ws > 0);
    elf_mods[wid].desc.on_draw(elf_mods[wid].desc.state, ws, 480, 300);
    int w_cyan = 0;
    for (int y = 60; y < 260; y++)
        for (int x = 0; x < 480; x++)
            if ((gx_s[ws].px[y * 480 + x] & 0xFFFFFFu) == 0x38BDF8u) w_cyan++;
    CHECK(w_cyan > 500);
    gx_del(ws);
    elf_unload(wid);

    /* 4b. CravgCHIP8 WM */
    int eid = elf_open_wm("/bin/cravgemu.elf", "", &test_api, ebuf, sizeof ebuf);
    CHECK(eid >= 0);
    int es = gx_new(540, 340);
    CHECK(es > 0);
    for (int f = 0; f < 15; f++) {
        vclock += 20;
        elf_mods[eid].desc.on_tick(elf_mods[eid].desc.state, 20);
    }
    elf_mods[eid].desc.on_draw(elf_mods[eid].desc.state, es, 540, 340);
    int emu_green = 0;
    for (int y = 38; y < 310; y++)
        for (int x = 10; x < 530; x++)
            if ((gx_s[es].px[y * 540 + x] & 0xFFFFFFu) == 0x4DF09Au) emu_green++;
    CHECK(emu_green > 200);
    gx_del(es);
    elf_unload(eid);

    /* 4c. CravgStore WM (EN + RU switch) */
    int sid = elf_open_wm("/bin/cravgstore.elf", "", &test_api, ebuf, sizeof ebuf);
    CHECK(sid >= 0);
    int ss = gx_new(680, 460);
    CHECK(ss > 0);
    elf_mods[sid].desc.on_draw(elf_mods[sid].desc.state, ss, 680, 460);
    capp_locale_set("ru");
    elf_mods[sid].desc.on_draw(elf_mods[sid].desc.state, ss, 680, 460);
    capp_locale_set("en");
    gx_del(ss);
    elf_unload(sid);

    u64 u_after = 0;
    kheap_stats(&u_after, &fr, &tot, &blk);
    CHECK(u_after == u_before);

    fclose(g_iso_fp);
    printf("test_v015: OK (CAPP1 + App Registry + EN/RU UTF-8 + PCM stream + CravgStore + CHIP-8 + WASM sandbox, 0 leaks)\n");
    return 0;
}
