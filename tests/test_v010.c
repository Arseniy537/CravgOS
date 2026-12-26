/* test_v010.c - интеграционные тесты функций 0.10.0: audio.h (WAV/CVA), storage.h (fstab/mnt/installer),
 * cravgplay.lua, cravginst.lua и обработчики загрузок браузера (dl://install, dl://save, dl://play). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
#include "../version.h"
#include "../fs.h"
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
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) { *y = 2026; *mo = 12; *d = 14; *h = 10; *mi = 0; *s = 0; }
static int lua_edit(const char *p) { (void)p; return 1; }
static char lua_exec_buf[4096];
static int lua_exec(const char *cmd, char *buf, int max) { (void)cmd; (void)buf; (void)max; return -1; }

static int kbd_ru, disk_loading;
#define NTHEMES 8
static int cur_th_idx;
static int theme_index(void) { return cur_th_idx; }
static void theme_apply(int idx) { cur_th_idx = idx; }

#define AUD_NO_HW
#include "../audio.h"
#define STOR_NO_HW
#include "../storage.h"

static char inst_pkgs[128];
static char inst_user[32], inst_host[32], inst_boot[16];
static int inst_ru = -1, inst_th = -1, reboot_cnt;
static int stor_install_pkg(const char *nm) {
    int l = (int)strlen(inst_pkgs);
    if (l + (int)strlen(nm) + 2 < (int)sizeof inst_pkgs) { if (l) inst_pkgs[l++] = ','; strcpy(inst_pkgs + l, nm); }
    return 1;
}
static int stor_apply_install(const char *u, const char *h, int ru, int th, const char *bm) {
    snprintf(inst_user, sizeof inst_user, "%s", u);
    snprintf(inst_host, sizeof inst_host, "%s", h);
    snprintf(inst_boot, sizeof inst_boot, "%s", bm);
    inst_ru = ru; inst_th = th;
    return 0;
}
static void stor_reboot(void) { reboot_cnt++; }

static int (*web_abort_cb)(void);
#define PG_W 96
static int pg_lines;
static int pg_len[4];
static u8 pg_ch[4][PG_W], pg_at[4][PG_W], pg_im[4];
static u16 pg_lk[4][PG_W];
static u32 web_attr_rgb(u8 a, int im) { (void)a; (void)im; return 0xCCCCCC; }
static int dl_saved, dl_installed, dl_img_saved, dl_played;
static int web_c_open(const char *u, char *fu, int fl, char *ti, int tl, int *nl, int *nk, char *er, int el) {
    (void)u; (void)fu; (void)fl; (void)ti; (void)tl; (void)nl; (void)nk; (void)er; (void)el; return 0;
}
static int web_c_start(const char *u, char *er, int el) { (void)u; (void)er; (void)el; return 0; }
static const char *web_c_step(char *d, int dl, char *f, int fl, char *t, int tl, int *nl, int *nk, char *er, int el) {
    (void)d; (void)dl; (void)f; (void)fl; (void)t; (void)tl; (void)nl; (void)nk; (void)er; (void)el; return "idle";
}
static void web_c_stop(void) {}
static int web_c_link(int id, char *outb, int cap) { (void)id; (void)outb; (void)cap; return 0; }
static int web_c_img_count(void) { return 0; }
static void web_c_img_info(int i, int *ln, int *rw, char *alt, int al, int *lk, int *sf, int *w, int *h) {
    (void)i; (void)ln; (void)rw; (void)al; (void)lk; (void)sf; (void)w; (void)h; if (alt && al > 0) alt[0] = 0;
}
static int web_c_dl_info(char *u, int ul, char *n, int nl, char *ct, int cl, int *sz, char *kd, int kl, int *hi) {
    snprintf(u, (size_t)ul, "http://example.com/app.stp"); snprintf(n, (size_t)nl, "app.stp");
    snprintf(ct, (size_t)cl, "text/plain"); *sz = 42; snprintf(kd, (size_t)kl, "stp"); *hi = 1; return 1;
}
static int web_c_dl_save(const char *p, char *op, int ol, char *er, int el) {
    (void)p; (void)er; (void)el; dl_saved++; snprintf(op, (size_t)ol, "/downloads/app.stp"); return 1;
}
static int web_c_dl_install(const char *p, char *pk, int pl, char *mg, int ml) {
    (void)p; dl_installed++; snprintf(pk, (size_t)pl, "app"); snprintf(mg, (size_t)ml, "Installed app"); return 1;
}
static int web_c_dl_save_img(int idx, const char *p, char *op, int ol, char *er, int el) {
    (void)idx; (void)p; (void)er; (void)el; dl_img_saved++; snprintf(op, (size_t)ol, "/downloads/img1.bmp"); return 1;
}
static int web_c_dl_play(char *mg, int ml) {
    dl_played++; snprintf(mg, (size_t)ml, "stream"); return 1;
}

#include "../gfx.h"
#define LUA_EXT
#define LUA_WEB
#define LUA_WEB_DL
#define LUA_AUDIO
#define LUA_STORAGE
#include "../lua.h"
#include "../luagfx.h"

static u8 fake_lfb[1024 * 768 * 4];
static u8 gx_arena[16 * 1024 * 1024];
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

int main(void) {
    fs_init();
    gx_setup(fake_lfb, 1024u * 4u, 1024, 768, 16, 8, 0, gx_arena, sizeof gx_arena);
    audio_init();

    /* 1. Audio + CVA1 C & Lua API */
    int wlen = aud_build_sample_wav(media_buf, (int)media_cap);
    CHECK(wlen > 44);
    int wh = fs_resolve("/home"); if (wh < 0) wh = fs_create("/home", 1);
    int fw = fs_create("/home/chime.wav", 0); fs_write(fw, (const char *)media_buf, wlen, 0);
    int clen = cva_build_sample(media_buf, (int)media_cap);
    CHECK(clen > 16);
    int fc = fs_create("/home/intro.cva", 0); fs_write(fc, (const char *)media_buf, clen, 0);
    struct cva_info ci; CHECK(cva_inspect(media_buf, (u32)clen, &ci) == 0 && ci.w == 48 && ci.h == 32 && ci.nframes == 16);
    u32 frame0[48 * 32]; CHECK(cva_decode_frame(media_buf, (u32)clen, &ci, 5, frame0, 48 * 32) == 0);

    /* 2. Storage /etc/fstab + /mnt */
    ata_present = 1; ata_sectors_total = 131072;
    storage_boot_sync();
    CHECK(fs_resolve("/etc/fstab") >= 0 && fs_resolve("/mnt") >= 0);
    CHECK(mount_dev("/dev/ata0", "/mnt") == 0 && ata_mounted == 1);
    CHECK(umount_path("/mnt") == 0 && ata_mounted == 0);
    CHECK(mount_from_fstab() >= 1 && ata_mounted == 1);

    /* 3. Install WM & new v0.10.0 apps and test directly via Lua */
    install_bundle("cravgwm.stp");
    install_bundle("cravgplay.stp");
    install_bundle("cravginst.stp");
    install_bundle("cravgweb.stp");

    run_lua(
        "gfx.init()\n"
        "local W = {sw=1024, sh=768, wins={}} W.run=function(cmd) W.last_run = cmd end\n"
        "dofile('/apps/cwm-util')(W) dofile('/apps/cwm-xml')(W) dofile('/apps/cwm-xmlf')(W) dofile('/apps/cwm-ui')(W)\n"
        "local pm = dofile('/apps/cravgplay')\n"
        "local p = pm.new(W, '/home/intro.cva')\n"
        "local sf = gfx.surface(480, 340) gfx.target(sf)\n"
        "p:draw(sf, 480, 340)\n"
        "local ci = audio.cva_info()\n"
        "local p2 = audio.info()\n"
        "p:key(string.byte('l'), 0, {base=string.byte('l')})\n"
        "p:key(32, 0, {base=32})\n"
        "p:close() gfx.free(sf)\n"
        "local im = dofile('/apps/cravginst')\n"
        "local ic = im.new(W, '')\n"
        "local sf2 = gfx.surface(600, 440) gfx.target(sf2)\n"
        "ic:draw(sf2, 600, 440)\n"
        "ic:start_install()\n"
        "for step = 1, 5 do ic:tick() end\n"
        "ic:draw(sf2, 600, 440)\n"
        "gfx.free(sf2) gfx.close()\n"
        "print('PLAY:', p2.playing, ci and ci.w, p.loop)\n"
        "print('INST:', ic.done, ic.prog, os.version())\n");
    CHECK(strstr(out, "PLAY:\ttrue\t48\ttrue\n"));
    CHECK(strstr(out, "INST:\ttrue\t100\t" CRAVGOS_VERSION "\n"));
    CHECK(strstr(inst_pkgs, "cravgwm") && strstr(inst_pkgs, "cravgplay"));
    CHECK(!strcmp(inst_user, "user") && !strcmp(inst_host, "cravgos") && !strcmp(inst_boot, "wmboot"));

    /* 4. Browser dl:// action handler in cw-nav */
    run_lua(
        "local W = {sw=1024, sh=768} W.run=function(s) W.ran = s end\n"
        "dofile('/apps/cwm-util')(W) dofile('/apps/cwm-xml')(W) dofile('/apps/cwm-xmlf')(W) dofile('/apps/cwm-ui')(W)\n"
        "local c = {w=700, h=480, G={TH=28,BH=22,SB=10,PAD=8}, lines={}, links={}, imgs={}, hist={}, top=0, sc=1, inp=W.ui.input(''), bmk={}, msg=''}\n"
        "local N = dofile('/apps/cw-nav')(W, c, W.ui, function() return 20 end, function() end)\n"
        "N.go('dl://save') local m1 = c.msg\n"
        "N.go('dl://install') local m2 = c.msg\n"
        "N.go('dl://play') local r1 = W.ran\n"
        "N.go('dl://saveimg/1') local m3 = c.msg\n"
        "print(m1, m2, r1, m3)\n");
    CHECK(dl_saved == 1 && dl_installed == 1 && dl_played == 1 && dl_img_saved == 1);
    CHECK(strstr(out, "Saved: /downloads/app.stp\tInstalled app\tcravgplay buf\tImage saved: /downloads/img1.bmp"));

    if (fails) { printf("test_v010: %d FAILED\n", fails); return 1; }
    printf("test_v010: OK\n");
    return 0;
}
