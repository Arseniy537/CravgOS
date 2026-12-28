/* test_v014.c - интеграционные тесты CravgOS 0.14.0:
 * 1) ACPI RSDP/XSDT/FADT/DSDT(_S5_) парсер (acpi.h);
 * 2) Исправленный декодер CVA1 в нативном /bin/cravgmedia.elf (intro.cva: цветные кадры + звук + 0 утечек);
 * 3) Проверка версии 0.14.0 и целостности ISO-образа. */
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

#define ACPI_NO_HW
#include "../acpi.h"

#define AUD_NO_HW
static u32 vclock = 100;
static u32 now_ms(void) { return vclock += 16; }
#include "../audio.h"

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

static void t_putc(char c) { (void)c; }
static void t_puts(const char *s) { (void)s; }
static void t_serial(const char *s) { (void)s; }
static void delay_ms(u32 ms) { vclock += ms; }
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) { *y = 2026; *mo = 12; *d = 27; *h = 0; *mi = 10; *s = 0; }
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
static int t_fs_list_dir(const char *dir, char *outb, int maxb) {
    int d = fs_resolve(dir && *dir ? dir : "/");
    if (d < 0 || !fsn[d].dir) return -1;
    int lst[FS_MAXN], cnt = fs_list(d, lst), pos = 0;
    for (int i = 0; i < cnt; i++) {
        int nl = (int)strlen(fsn[lst[i]].name);
        if (pos + nl + 3 >= maxb) break;
        memcpy(outb + pos, fsn[lst[i]].name, (size_t)nl); pos += nl;
        if (fsn[lst[i]].dir) outb[pos++] = '/';
        outb[pos++] = '\n';
    }
    outb[pos] = 0;
    return cnt;
}
static int wav_plays;
static u32 last_wav_len;
static int t_wav(const cravg_u8 *d, cravg_u32 l, const char *nm, int lp) {
    (void)nm; (void)lp;
    if (d && l >= 44 && memcmp(d, "RIFF", 4) == 0 && memcmp(d + 8, "WAVE", 4) == 0) {
        wav_plays++; last_wav_len = l; return 0;
    }
    return -1;
}
static void t_aud_status(int *pl, cravg_u32 *pos, cravg_u32 *dur, int *vol) {
    if (pl) *pl = wav_plays > 0 ? 1 : 0;
    if (pos) *pos = 200;
    if (dur) *dur = 1600;
    if (vol) *vol = 85;
}
static int t_img_dec(const cravg_u8 *d, cravg_u32 l, int *w, int *h) { (void)d; (void)l; (void)w; (void)h; return -1; }
static void t_tone(cravg_u32 hz, cravg_u32 ms) { (void)hz; (void)ms; }
static void t_stop(void) {}
static void t_vol(int v) { (void)v; }
static const char *t_aud_drv(void) { return "Intel HD Audio"; }
static const char *t_clip_get(void) { return ""; }
static void t_clip_set(const char *s, int l) { (void)s; (void)l; }
static cravg_u8 *t_http_get(const char *u, cravg_u32 *ol, int *st, char *ct, int cc) { (void)u; (void)ol; (void)st; (void)ct; (void)cc; return 0; }
static int t_kbd(int m) { (void)m; return 0; }
static int t_wml(const char *c) { (void)c; return 0; }

static const struct cravg_api test_api = {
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
    0, 0, 0,
    t_fs_read_alloc, t_fs_list_dir, t_kbd, t_wml, t_aud_status
};

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void precommit_host_stack(void) {
    volatile u8 stk[128 * 1024];
    for (size_t i = 0; i < sizeof stk; i += 4096) stk[i] = 0;
}

static void fix_acpi_cksum(u8 *t, u32 len, u32 ck_off) {
    t[ck_off] = 0;
    u8 s = 0;
    for (u32 i = 0; i < len; i++) s = (u8)(s + t[i]);
    t[ck_off] = (u8)(0 - s);
}

int main(void) {
    precommit_host_stack();
    static u8 heap_arena[32u * 1024u * 1024u];
    static u8 gx_arena[16u * 1024u * 1024u];
    static u32 lfb[1024 * 768];

    CHECK(strcmp(CRAVGOS_VERSION, "0.20.0") == 0 || strcmp(CRAVGOS_VERSION, "0.18.0") == 0 || strcmp(CRAVGOS_VERSION, "0.17.0") == 0 || strcmp(CRAVGOS_VERSION, "0.16.0") == 0 || strcmp(CRAVGOS_VERSION, "0.15.0") == 0 || strcmp(CRAVGOS_VERSION, "0.14.0") == 0);
    kheap_init(heap_arena, sizeof heap_arena);
    fs_set_alloc(kmalloc, krealloc, kfree);
    fs_init();

    /* 1. Тест ACPI парсера DSDT _S5_ AML + FADT Reset/PM1a */
    {
        u8 dsdt[64]; memset(dsdt, 0, sizeof dsdt);
        memcpy(dsdt, "DSDT", 4);
        dsdt[4] = 64;
        /* NameOp (0x08) "_S5_" PackageOp (0x12) PkgLen (0x06) NumElem (0x04) BytePrefix(0x0A) 0x05 BytePrefix(0x0A) 0x05 */
        u8 aml[] = { 0x08, '_', 'S', '5', '_', 0x12, 0x06, 0x04, 0x0A, 0x05, 0x0A, 0x05 };
        memcpy(dsdt + 36, aml, sizeof aml);
        acpi_s5_ok = 0; acpi_slp_typa = 0; acpi_slp_typb = 0;
        CHECK(acpi_parse_s5_aml(dsdt, sizeof dsdt) == 1);
        CHECK(acpi_s5_ok == 1 && acpi_slp_typa == 5 && acpi_slp_typb == 5);

        /* Проверка FADT (PM1a=0x4004, Reset=I/O 0xCF9 val 0x06) */
        u8 fadt[148]; memset(fadt, 0, sizeof fadt);
        memcpy(fadt, "FACP", 4);
        fadt[4] = 148;
        fadt[64] = 0x04; fadt[65] = 0x40; /* PM1a_CNT = 0x4004 */
        fadt[113] = 0x04;                 /* Flags bit 10 = RESET_REG_SUP */
        fadt[116] = 1;                    /* System I/O */
        fadt[120] = 0xF9; fadt[121] = 0x0C; /* 0x0CF9 */
        fadt[128] = 0x06;                 /* reset value */
        acpi_pm1a_cnt = 0; acpi_reset_ok = 0;
        acpi_parse_fadt(fadt, sizeof fadt);
        CHECK(acpi_pm1a_cnt == 0x4004 && acpi_reset_ok == 1 && acpi_reset_port == 0xCF9 && acpi_reset_val == 0x06);

        /* Проверка RSDP checksum */
        u8 rsdp[36]; memset(rsdp, 0, sizeof rsdp);
        memcpy(rsdp, "RSD PTR ", 8);
        memcpy(rsdp + 9, "CRAVG ", 6);
        rsdp[15] = 2;
        rsdp[20] = 36;
        fix_acpi_cksum(rsdp, 20, 8);
        fix_acpi_cksum(rsdp, 36, 32);
        acpi_ok = 0;
        CHECK(acpi_init_from_rsdp(rsdp) == 1 && acpi_ok == 1 && acpi_rev == 2 && strcmp(acpi_oem, "CRAVG ") == 0);
    }

    /* 2. Тест исправленного CVA1 (intro.cva) в реальном /bin/cravgmedia.elf */
    g_iso_fp = fopen("cravgos.iso", "rb");
    CHECK(g_iso_fp != 0);
    if (g_iso_fp) {
        iso_read_sec_fn = host_iso_read_sec;
        CHECK(iso_init() == 1);
        gx_setup((u8 *)lfb, 1024u * 4u, 1024, 768, 16, 8, 0, gx_arena, sizeof gx_arena);

        fs_create("/home", 1);
        static u8 cva_buf[8192];
        int cn = cva_build_sample(cva_buf, (int)sizeof cva_buf);
        CHECK(cn > 100);
        int fi = fs_create("/home/intro.cva", 0);
        CHECK(fi > 0 && fs_write(fi, (const char *)cva_buf, cn, 0) == cn);

        u64 u0, f0, t0; u32 b0;
        kheap_stats(&u0, &f0, &t0, &b0);
        wav_plays = 0; last_wav_len = 0;
        char err[96];
        int mm = elf_open_wm("/bin/cravgmedia.elf", "/home/intro.cva", &test_api, err, sizeof err);
        CHECK(mm >= 0);
        if (mm >= 0) {
            int sf = gx_new(720, 460);
            elf_mods[mm].desc.on_draw(elf_mods[mm].desc.state, sf, 720, 460);
            /* Проверяем, что в области видео есть яркие пиксели (зелёная земля / жёлтые огни / цветной блок), а не чёрный экран! */
            int bright_px = 0;
            for (int y = 40; y < 380; y += 4) for (int x = 220; x < 700; x += 4) {
                u32 c = gx_s[sf].px[y * 720 + x] & 0xFFFFFFu;
                if (c != 0x090C12u && c != 0x0A0E18u) bright_px++;
            }
            CHECK(bright_px > 200);
            CHECK(wav_plays >= 1 && last_wav_len > 3000u);
            /* Проверяем анимацию кадров на tick */
            int chg = elf_mods[mm].desc.on_tick(elf_mods[mm].desc.state, 120);
            CHECK(chg == 1);
            gx_del(sf);
            elf_unload(mm);
        }
        u64 u1, f1, t1; u32 b1;
        kheap_stats(&u1, &f1, &t1, &b1);
        CHECK(u1 == u0);
        fclose(g_iso_fp);
    }

    if (fails) { printf("test_v014: %d FAILED\n", fails); return 1; }
    printf("test_v014: OK (ACPI RSDP/FADT/S5 + intro.cva video/audio fix in cravgmedia.elf, 0 leaks)\n");
    return 0;
}
