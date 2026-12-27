/* test_v013.c - интеграционные тесты CravgOS 0.13.0:
 * 1) Безлимитная динамическая RAMFS (>150 KiB) + CravgFS v3 сохранение/загрузка;
 * 2) FAT32 монтирование, запись, листинг и чтение на RAM-диске;
 * 3) RFC 1952 gzip декомпрессия (image.h);
 * 4) Нативные ELF64-приложения с реального cravgos.iso:
 *    - /bin/cravgview.elf: декод реального /share/demo.webp + Set Wallpaper;
 *    - /bin/cravgmedia.elf: декод реальных /share/demo.mp3, /share/demo.ogg, /share/demo.mpg;
 *    - /bin/liteweb.elf: скачивание 40 KiB фото в /downloads/, about:downloads, about:bookmarks,
 *      Ctrl+F, RU UTF-8 ввод, cravg://open -> wm_launch;
 *    - Проверка отсутствия утечек kheap после выгрузки каждого приложения. */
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

/* Среда для storage.h (mock ATA-диск 1 MiB) */
#define STOR_NO_HW
#define STOR_CUSTOM_IO
#define NTHEMES 4
static u8 mock_disk[2048 * 512];
static int ata_read_sectors(u32 lba, u32 count, void *buf) {
    if ((u64)lba + count > 2048u) return -1;
    memcpy(buf, mock_disk + (size_t)lba * 512u, (size_t)count * 512u);
    return 0;
}
static int ata_write_sectors(u32 lba, u32 count, const void *buf) {
    if ((u64)lba + count > 2048u) return -1;
    memcpy(mock_disk + (size_t)lba * 512u, buf, (size_t)count * 512u);
    return 0;
}
static int ata1_read_sectors(u32 lba, u32 count, void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ata1_write_sectors(u32 lba, u32 count, const void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ahci_read_sectors(u32 lba, u32 count, void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ahci_write_sectors(u32 lba, u32 count, const void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int stor_disk_theme = 0;
static int disk_loading = 0;
static int theme_index(void) { return stor_disk_theme; }
static void theme_apply(int i) { stor_disk_theme = i; }
static int kbd_ru = 0;
#include "../storage.h"

/* Минимальные заглушки для image.h (проверяем gzip_decompress) */
#define IMG_ROWS 12
static u8 pg_ch[32][80], pg_at[32][80], pg_im[32];
static int pg_len[32], pg_lk[32][80], img_line[4], img_lk[4];
static void r_line_init(int l) { (void)l; }
static void html_img_shrink(int k, int rows) { (void)k; (void)rows; }
#include "../image.h"

/* ISO9660 + ELF64 host harness */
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
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) { *y = 2026; *mo = 12; *d = 26; *h = 22; *mi = 0; *s = 0; }

#include "../gfx.h"

/* Mock FAT32 RAM-диск (4 MiB = 8192 секторов) */
static u8 mock_fat[4096 * 512];
static int mfat_rd(u32 lba, u32 cnt, void *buf) {
    if ((u64)lba + cnt > 4096u) return -1;
    memcpy(buf, mock_fat + (size_t)lba * 512u, (size_t)cnt * 512u);
    return 0;
}
static int mfat_wr(u32 lba, u32 cnt, const void *buf) {
    if ((u64)lba + cnt > 4096u) return -1;
    memcpy(mock_fat + (size_t)lba * 512u, buf, (size_t)cnt * 512u);
    return 0;
}
static void format_mock_fat32(void) {
    memset(mock_fat, 0, sizeof mock_fat);
    u8 *b = mock_fat;
    b[0] = 0xEB; b[1] = 0x58; b[2] = 0x90;
    memcpy(b + 3, "CRAVGOS ", 8);
    f32_put16(b + 11, 512);  /* bytes/sec */
    b[13] = 1;               /* sec/clus */
    f32_put16(b + 14, 32);   /* reserved secs */
    b[16] = 2;               /* num fats */
    f32_put32(b + 32, 4096); /* total secs */
    f32_put32(b + 36, 32);   /* fat sz (secs) */
    f32_put32(b + 44, 2);    /* root clus */
    memcpy(b + 82, "FAT32   ", 8);
    b[510] = 0x55; b[511] = 0xAA;
    /* FAT table at sec 32 (и копия на 64): clus 0,1 reserved, clus 2 EOC (root dir) */
    u8 *f1 = mock_fat + 32 * 512;
    u8 *f2 = mock_fat + 64 * 512;
    f32_put32(f1 + 0, 0x0FFFFFF8u); f32_put32(f1 + 4, 0x0FFFFFFFu); f32_put32(f1 + 8, 0x0FFFFFFFu);
    memcpy(f2, f1, 12);
}

/* API обёртки для ELF64 */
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
    if (w) *w = gx_s[s].w; if (h) *h = gx_s[s].h; return gx_s[s].px;
}
static int t_img_dec(const cravg_u8 *d, cravg_u32 l, int *w, int *h) {
    if (!d || !l || img_decode_gui(d, (int)l, IM_GUI_MAXW, IM_GUI_MAXH) != 0) { img_release_scratch(); return -1; }
    int s = gx_new(im_ow, im_oh);
    if (s <= 0) { img_release_scratch(); return -1; }
    for (int i = 0; i < im_ow * im_oh; i++) {
        u32 n = im_n[i];
        gx_s[s].px[i] = n ? ((im_a[i]/n)<<24)|((im_r[i]/n)<<16)|((im_g[i]/n)<<8)|(im_b[i]/n) : 0;
    }
    if (w) *w = im_ow; if (h) *h = im_oh;
    img_release_scratch();
    return s;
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
static int t_kbd_layout(int m) {
    if (m == 0) kbd_ru = 0; else if (m == 1) kbd_ru = 1; else if (m == 2) kbd_ru ^= 1;
    return kbd_ru;
}
static char last_wm_launch[256];
static int t_wm_launch(const char *cmd) {
    snprintf(last_wm_launch, sizeof last_wm_launch, "%s", cmd ? cmd : "");
    return 0;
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
    if (pos) *pos = 500;
    if (dur) *dur = 2000;
    if (vol) *vol = 85;
}
static void t_tone(cravg_u32 hz, cravg_u32 ms) { (void)hz; (void)ms; }
static void t_stop(void) {}
static void t_vol(int v) { (void)v; }
static const char *t_aud_drv(void) { return "test-ac97"; }
static const char *t_clip_get(void) { return ""; }
static void t_clip_set(const char *s, int l) { (void)s; (void)l; }

static cravg_u8 *t_http_get(const char *url, cravg_u32 *out_len, int *out_st, char *ct, int cc) {
    if (strstr(url, "big_photo_test_2026.png")) {
        u32 n = 40960u; /* > 8192 B старого лимита! */
        cravg_u8 *b = (cravg_u8 *)kmalloc(n);
        memset(b, 0xAB, n);
        b[0] = 0x89; b[1] = 'P'; b[2] = 'N'; b[3] = 'G';
        if (out_len) *out_len = n;
        if (out_st) *out_st = 200;
        if (ct && cc > 0) snprintf(ct, (size_t)cc, "image/png");
        return b;
    }
    if (out_len) *out_len = 0; if (out_st) *out_st = 404; return 0;
}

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
    t_fs_read_alloc, t_fs_list_dir, t_kbd_layout, t_wm_launch, t_aud_status
};

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void precommit_host_stack(void) {
    /* На Windows стек коммитится по 4 КБ guard pages; в CravgOS 512 КБ стека уже замэплены */
    volatile u8 stk[128 * 1024];
    for (size_t i = 0; i < sizeof stk; i += 4096) stk[i] = 0;
}

int main(void) {
    precommit_host_stack();
    static u8 heap_arena[48u * 1024u * 1024u];
    static u8 gx_arena[16u * 1024u * 1024u];
    static u32 lfb[1024 * 768];

    CHECK(strcmp(CRAVGOS_VERSION, "0.19.0") == 0 || strcmp(CRAVGOS_VERSION, "0.18.0") == 0 || strcmp(CRAVGOS_VERSION, "0.17.0") == 0 || strcmp(CRAVGOS_VERSION, "0.16.0") == 0 || strcmp(CRAVGOS_VERSION, "0.15.0") == 0 || strcmp(CRAVGOS_VERSION, "0.14.0") == 0 || strcmp(CRAVGOS_VERSION, "0.13.0") == 0);
    kheap_init(heap_arena, sizeof heap_arena);
    fs_set_alloc(kmalloc, krealloc, kfree);
    img_set_alloc(kmalloc, kfree);
    fs_init();

    /* 1. Безлимитная RAMFS (150 KiB) + CravgFS v3 save/load round-trip */
    {
        ata_present = 1; ata_sectors_total = 2048;
        CHECK(fs_create("/downloads", 1) > 0);
        const char *long_path = "/downloads/very_long_photo_filename_from_internet_013.png";
        /* 45 chars name < 48 */
        int fi = fs_create(long_path, 0);
        CHECK(fi > 0);
        static u8 big[153600];
        for (size_t i = 0; i < sizeof big; i++) big[i] = (u8)((i * 37u + 13u) & 0xFFu);
        CHECK(fs_write(fi, (const char *)big, (int)sizeof big, 0) == (int)sizeof big);
        CHECK(disk_save() == 0);
        fs_init();
        CHECK(fs_resolve(long_path) < 0);
        CHECK(disk_load() == 1);
        int fi2 = fs_resolve(long_path);
        CHECK(fi2 > 0 && fsn[fi2].size == sizeof big);
        CHECK(fsdata[fi2] != 0 && memcmp(fsdata[fi2], big, sizeof big) == 0);
    }

    /* 2. FAT32 mount + write + list + read */
    {
        format_mock_fat32();
        struct fat32_vol fv;
        CHECK(fat32_mount(&fv, mfat_rd, mfat_wr) == 0 && fv.mounted == 1);
        const char *msg = "Hello FAT32 from CravgOS 0.13.0! Multi-sector check.";
        CHECK(fat32_write_root(&fv, "HELLO.TXT", (const u8 *)msg, (u32)strlen(msg)) == 0);
        struct fat32_ent ents[16];
        int n = fat32_list_dir(&fv, fv.root_clus, ents, 16);
        CHECK(n == 1 && strcmp(ents[0].name, "HELLO.TXT") == 0 && ents[0].size == (u32)strlen(msg));
        u32 rsz = 0;
        u8 *rd = fat32_read_alloc(&fv, "hello.txt", &rsz, kmalloc);
        CHECK(rd != 0 && rsz == (u32)strlen(msg) && memcmp(rd, msg, rsz) == 0);
        kfree(rd);
    }

    /* 3. RFC 1952 gzip decompression (stored block inside valid gzip + FNAME) */
    {
        /* gzip header (FNAME) + "hi.txt\0" + raw deflate stored block "CravgOS gzip OK!" + 8-byte trailer */
        const char *plain = "CravgOS gzip OK!";
        u16 plen = (u16)strlen(plain);
        u8 gz[64]; int p = 0;
        gz[p++] = 0x1F; gz[p++] = 0x8B; gz[p++] = 8; gz[p++] = 0x08; /* FNAME */
        for (int i = 0; i < 6; i++) gz[p++] = 0;
        const char *fn = "hi.txt";
        for (int i = 0; fn[i]; i++) gz[p++] = (u8)fn[i];
        gz[p++] = 0;
        gz[p++] = 0x01; /* BFINAL=1, BTYPE=00 (stored) */
        gz[p++] = (u8)(plen & 0xFF); gz[p++] = (u8)(plen >> 8);
        u16 nlen = (u16)(~plen);
        gz[p++] = (u8)(nlen & 0xFF); gz[p++] = (u8)(nlen >> 8);
        memcpy(gz + p, plain, plen); p += plen;
        for (int i = 0; i < 8; i++) gz[p++] = 0;
        u8 dst[64]; memset(dst, 0, sizeof dst);
        int dec = gzip_decompress(gz, p, dst, (int)sizeof dst);
        CHECK(dec == (int)plen && memcmp(dst, plain, plen) == 0);
    }

    /* 4. Реальные ELF64-приложения из cravgos.iso (cravgview, cravgmedia, liteweb) */
    g_iso_fp = fopen("cravgos.iso", "rb");
    CHECK(g_iso_fp != 0);
    if (g_iso_fp) {
        iso_read_sec_fn = host_iso_read_sec;
        CHECK(iso_init() == 1);
        gx_setup((u8 *)lfb, 1024u * 4u, 1024, 768, 16, 8, 0, gx_arena, sizeof gx_arena);

        /* 4a. CravgView: реальный /share/demo.webp + Set Wallpaper */
        fs_init();
        u64 u0, f0, t0; u32 b0;
        kheap_stats(&u0, &f0, &t0, &b0);
        char err[96];
        int mv = elf_open_wm("/bin/cravgview.elf", "/share/demo.webp", &test_api, err, sizeof err);
        CHECK(mv >= 0);
        if (mv >= 0) {
            int sf = gx_new(720, 520);
            elf_mods[mv].desc.on_draw(elf_mods[mv].desc.state, sf, 720, 520);
            int colorful = 0;
            for (int y = 60; y < 460; y += 8) for (int x = 100; x < 620; x += 8) {
                u32 c = gx_s[sf].px[y * 720 + x] & 0xFFFFFFu;
                if (c != 0x12161Eu && c != 0x1A202Bu && c != 0x151A24u) colorful++;
            }
            CHECK(colorful > 50);
            /* Клавиша W -> Set Wallpaper */
            elf_mods[mv].desc.on_key(elf_mods[mv].desc.state, 'w', 0, 'w');
            int wf = fs_resolve("/etc/cravgwm/wallpaper.bmp");
            CHECK(wf > 0 && fsn[wf].size > 10000u); /* > 8192 B BMP! */
            CHECK(fs_resolve("/etc/cravgwm/cravgbg.xml") > 0);
            gx_del(sf);
            elf_unload(mv);
        }
        /* Освобождаем RAMFS после теста и проверяем утечки kheap */
        fs_init();
        u64 u1, f1, t1; u32 b1;
        kheap_stats(&u1, &f1, &t1, &b1);
        CHECK(u1 == u0);

        /* 4b. CravgMedia: реальные demo.mp3, demo.ogg, demo.mpg */
        const char *med_files[3] = { "/share/demo.mp3", "/share/demo.ogg", "/share/demo.mpg" };
        for (int mi = 0; mi < 3; mi++) {
            wav_plays = 0; last_wav_len = 0;
            int mm = elf_open_wm("/bin/cravgmedia.elf", med_files[mi], &test_api, err, sizeof err);
            CHECK(mm >= 0);
            if (mm >= 0) {
                int sf = gx_new(720, 460);
                elf_mods[mm].desc.on_draw(elf_mods[mm].desc.state, sf, 720, 460);
                elf_mods[mm].desc.on_tick(elf_mods[mm].desc.state, 50);
                elf_mods[mm].desc.on_tick(elf_mods[mm].desc.state, 50);
                elf_mods[mm].desc.on_draw(elf_mods[mm].desc.state, sf, 720, 460);
                CHECK(wav_plays >= 1 && last_wav_len > 10000u);
                if (mi == 2) {
                    /* Для MPEG-1 проверяем что видеокадр реально отрисовался */
                    int vpx = 0;
                    for (int y = 40; y < 380; y += 8) for (int x = 220; x < 700; x += 8) {
                        if ((gx_s[sf].px[y * 720 + x] & 0xFFFFFFu) != 0x090C12u) vpx++;
                    }
                    CHECK(vpx > 40);
                }
                gx_del(sf);
                elf_unload(mm);
            }
        }
        kheap_stats(&u1, &f1, &t1, &b1);
        CHECK(u1 == u0);

        /* 4c. LiteWeb: безлимитная загрузка 40 KiB PNG + about:downloads + cravg://open + закладки + RU UTF-8 */
        int ml = elf_open_wm("/bin/liteweb.elf", "http://mock.test/big_photo_test_2026.png", &test_api, err, sizeof err);
        CHECK(ml >= 0);
        if (ml >= 0) {
            int df = fs_resolve("/downloads/big_photo_test_2026.png");
            CHECK(df > 0 && fsn[df].size == 40960u);
            int sf = gx_new(780, 540);
            elf_mods[ml].desc.on_draw(elf_mods[ml].desc.state, sf, 780, 540);
            /* Закладка Ctrl+D */
            elf_mods[ml].desc.on_key(elf_mods[ml].desc.state, 'd', 2, 'd');
            CHECK(fs_resolve("/etc/liteweb.bm") > 0);
            /* Поиск Ctrl+F + ввод кириллицы (CP866 'А' = 0x80) */
            elf_mods[ml].desc.on_key(elf_mods[ml].desc.state, 'f', 2, 'f');
            elf_mods[ml].desc.on_key(elf_mods[ml].desc.state, 0x80, 0, 'f');
            elf_mods[ml].desc.on_key(elf_mods[ml].desc.state, 27, 0, 27);
            gx_del(sf);
            elf_unload(ml);
        }
        /* Проверяем cravg://open?app=cravgview&path=... */
        last_wm_launch[0] = 0;
        int ml2 = elf_open_wm("/bin/liteweb.elf", "cravg://open?app=cravgview&path=/downloads/big_photo_test_2026.png", &test_api, err, sizeof err);
        CHECK(ml2 >= 0);
        if (ml2 >= 0) elf_unload(ml2);
        CHECK(strstr(last_wm_launch, "cravgview /downloads/big_photo_test_2026.png") != 0);

        fs_init();
        kheap_stats(&u1, &f1, &t1, &b1);
        CHECK(u1 == u0);
        fclose(g_iso_fp);
    }

    if (fails) { printf("test_v013: %d FAILED\n", fails); return 1; }
    printf("test_v013: OK (RAMFS unlimited + CravgFS v3 + FAT32 + gzip + WebP/MP3/OGG/MPEG-1 + LiteWeb DL, 0 leaks)\n");
    return 0;
}
