/* test_v018.c - интеграционные тесты CravgOS 0.18.0:
 * 1) Динамический загрузчик ELF64: загрузка реального /lib/libcravgmath.so из cravgos.iso + dlsym экспортов;
 * 2) Виртуальная libSDL2-2.0.so.0 + генерация 16-байтных Ring 3 трамплинов + релокации DT_NEEDED/R_X86_64_GLOB_DAT на /bin/sdl2_game;
 * 3) Полный прогон SDL2 shim (CreateWindow, CreateRenderer, RenderFillRect, Texture/RenderCopy, RenderPresent, Audio Queue);
 * 4) Установка и проверка математики бесконечного холста cravgcanvas (ccv-cam: w2s, s2w, zoom_at, fit_all) на реальной Lua VM;
 * 5) Проверка на 0 утечек памяти kheap. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>

typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32; typedef unsigned long long u64;
typedef signed long long s64;

#include "../version.h"
#include "../fs.h"
#include "../kheap.h"

static char t_out[4096];
static int t_out_n = 0;
static void t_putc(char c) { if (t_out_n < (int)sizeof(t_out) - 1) { t_out[t_out_n++] = c; t_out[t_out_n] = 0; } }
static void t_puts(const char *s) { while (s && *s) t_putc(*s++); }
#define putc t_putc
#define puts t_puts
static u32 vclock = 1000;
static u32 now_ms(void) { return vclock += 16; }
static u64 now_us(void) { return (u64)vclock * 1000ULL; }
static void delay_ms(u32 ms) { vclock += ms; }

static FILE *g_iso_fp;
static int host_iso_read_sec(u32 lba, u8 *buf) {
    if (!g_iso_fp) return -1;
    if (fseek(g_iso_fp, (long)lba * 2048L, SEEK_SET) != 0) return -1;
    return fread(buf, 1, 2048, g_iso_fp) == 2048 ? 0 : -1;
}
#define ISO_NO_HW
#include "../iso9660.h"
#include "../elf.h"
#define RING3_NO_HW
#include "../ring3.h"

/* Включаем Lua VM для теста модуля камеры cravgcanvas (ccv-cam) */
#define W 80
#define H 25
static int cx, cy; static u8 color = 0x07;
static void put_at(int x, int y, char c, u8 at) { (void)x;(void)y;(void)c;(void)at; }
static void clear(void) {} static void cursor(void) {} static void cursor_hide(void) {} static void cursor_show(void) {}
static int key_poll(void) { return -1; }
static int readline(char *b, int m) { if (m > 0) b[0] = 0; return 0; }
static void fs_sync(void) {}
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *s) { *y=2026;*mo=12;*d=27;*h=22;*mi=0;*s=0; }
static int lua_edit(const char *p) { (void)p; return 1; }
#define LUA_HEAP_SIZE (2 * 1024 * 1024)
#include "../lua.h"

static int install_bundle_file(const char *stp_path) {
    FILE *fp = fopen(stp_path, "rb");
    if (!fp) return -1;
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char *b = (char *)malloc((size_t)sz + 1);
    fread(b, 1, (size_t)sz, fp); b[sz] = 0;
    fclose(fp);
    if (fs_resolve("/apps") < 0) fs_create("/apps", 1);
    int p = 0, files = 0;
    while (p < sz && b[p] != '\n') p++;
    p++;
    while (p < sz) {
        if (!(b[p] == '@' && b[p+1] == '@' && b[p+2] == ' ')) break;
        p += 3;
        char nm[32]; int k = 0;
        while (p < sz && b[p] != ' ' && k < 31) nm[k++] = b[p++];
        nm[k] = 0; p++;
        int fsz = 0;
        while (p < sz && b[p] >= '0' && b[p] <= '9') { fsz = fsz * 10 + (b[p] - '0'); p++; }
        p++;
        char dst[64]; snprintf(dst, sizeof dst, "/apps/%s", nm);
        int fi = fs_resolve(dst); if (fi < 0) fi = fs_create(dst, 0);
        if (fi >= 0) fs_write(fi, b + p, fsz, 0);
        p += fsz;
        if (p < sz && b[p] == '\n') p++;
        files++;
    }
    free(b);
    return files;
}

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static u8 g_heap[32 * 1024 * 1024];

static s64 call_shim(struct r3_proc *pr, u32 sid, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6) {
    struct syscall_frame sf;
    memset(&sf, 0, sizeof sf);
    sf.rax = ((u64)sid << 32) | (u64)LX_SYS_SHIM;
    sf.rdi = a1; sf.rsi = a2; sf.rdx = a3; sf.r10 = a4; sf.r8 = a5; sf.r9 = a6;
    return (s64)r3_syscall_core(pr, &sf);
}

int main(void) {
    CHECK(strcmp(CRAVGOS_VERSION, "0.19.0") == 0 || strcmp(CRAVGOS_VERSION, "0.18.0") == 0);
    kheap_init(g_heap, sizeof g_heap);
    fs_set_alloc(kmalloc, krealloc, kfree);
    fs_init();

    g_iso_fp = fopen("cravgos.iso", "rb");
    CHECK(g_iso_fp != 0);
    iso_read_sec_fn = host_iso_read_sec;
    CHECK(iso_init() == 1);

    u64 u0 = 0, u1 = 0, fr = 0, tot = 0; u32 blk = 0;
    kheap_stats(&u0, &fr, &tot, &blk);

    {
        struct r3_proc pr;
        CHECK(r3_vmm_create(&pr) == 0);

        /* 1. Загрузка реальной разделяемой библиотеки /lib/libcravgmath.so + dlsym */
        long long hmath = r3_dyn_dlopen(&pr, "/lib/libcravgmath.so");
        CHECK(hmath >= 1);
        u64 fn_clamp = r3_dyn_dlsym(&pr, hmath, "cm_paddle_clamp");
        u64 fn_score = r3_dyn_dlsym(&pr, hmath, "cm_bounce_score");
        u64 fn_color = r3_dyn_dlsym(&pr, hmath, "cm_brick_color");
        CHECK(fn_clamp >= R3_SO_BASE && fn_score >= R3_SO_BASE && fn_color >= R3_SO_BASE);

        /* 2. Виртуальная libSDL2-2.0.so.0 + генерация 16-байтного трамплина Ring 3 */
        long long hsdl = r3_dyn_dlopen(&pr, "libSDL2-2.0.so.0");
        CHECK(hsdl >= 1);
        u64 fn_sdl_init = r3_dyn_dlsym(&pr, hsdl, "SDL_Init");
        CHECK(fn_sdl_init == R3_SHIM_BASE + (u64)SHIM_SDL_INIT * 32ULL);
        u8 stub[16];
        CHECK(r3_copy_from_user(&pr, stub, fn_sdl_init, 16) == 0);
        CHECK(stub[0] == 0x49 && stub[1] == 0x89 && stub[2] == 0xCA && stub[13] == 0x0F && stub[14] == 0x05 && stub[15] == 0xC3);

        /* 3. Проверка DT_NEEDED + релокации R_X86_64_GLOB_DAT реального /bin/sdl2_game */
        u32 gsz = 0;
        u8 *gb = iso_read_alloc("/bin/sdl2_game", &gsz);
        CHECK(gb != 0 && gsz > 2048);
        const struct elf64_ehdr *eh = (const struct elf64_ehdr *)gb;
        CHECK(eh->e_type == ET_DYN && eh->e_machine == EM_X86_64);
        u64 dyn_va = 0, dyn_sz = 0;
        for (u16 i = 0; i < eh->e_phnum; i++) {
            const struct elf64_phdr *ph = (const struct elf64_phdr *)(gb + eh->e_phoff + (u64)i * eh->e_phentsize);
            if (ph->p_type == PT_DYNAMIC) { dyn_va = R3_PIE_BASE + ph->p_vaddr; dyn_sz = ph->p_memsz; }
            if (ph->p_type == PT_LOAD && ph->p_memsz) {
                CHECK(r3_vmm_copy_to_user(&pr, R3_PIE_BASE + ph->p_vaddr, gb + ph->p_offset, ph->p_filesz) == 0);
            }
        }
        CHECK(dyn_va != 0 && r3_dyn_relocate_obj(&pr, R3_PIE_BASE, dyn_va, dyn_sz) == 0);
        kfree(gb);

        /* 4. Полный тест SDL2 shim: окно, рендер прямоугольника, текстура, звук PCM */
        u64 ub = (u64)r3_vmm_map_page(&pr, R3_MMAP_BASE);
        CHECK(ub != 0);
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE, "TestSDL2", 9) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_INIT, 0x20, 0, 0, 0, 0, 0) == 0);
        s64 win = call_shim(&pr, SHIM_SDL_CREATEWIN, R3_MMAP_BASE, 0, 0, 160, 120, 0);
        s64 ren = call_shim(&pr, SHIM_SDL_CREATEREN, (u64)win, (u64)-1, 0, 0, 0, 0);
        CHECK(win != 0 && ren != 0 && pr.sdl->fb != 0);
        CHECK(call_shim(&pr, SHIM_SDL_SETDRAWCOL, (u64)ren, 0x10, 0x20, 0x30, 0xFF, 0) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_RENDERCLEAR, (u64)ren, 0, 0, 0, 0, 0) == 0);
        CHECK(pr.sdl->fb[0] == 0xFF102030u);
        int rc[4] = { 10, 10, 20, 20 };
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE + 64, rc, 16) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_SETDRAWCOL, (u64)ren, 0xFF, 0x80, 0x00, 0xFF, 0) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_RENDERFILLRECT, (u64)ren, R3_MMAP_BASE + 64, 0, 0, 0, 0) == 0);
        CHECK(pr.sdl->fb[15 * 160 + 15] == 0xFFFF8000u);
        CHECK(call_shim(&pr, SHIM_SDL_RENDERPRESENT, (u64)ren, 0, 0, 0, 0, 0) == 0);
        CHECK(pr.sdl->frames_presented == 1u);

        /* Аудио PCM очередь */
        u8 aspec[16] = {0}; *(int *)(aspec + 0) = 22050; aspec[6] = 1;
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE + 128, aspec, 16) == 0);
        s64 adev = call_shim(&pr, SHIM_SDL_OPENAUDIO, 0, 0, R3_MMAP_BASE + 128, 0, 0, 0);
        CHECK(adev >= 1);
        short pcm[128] = { 1000, -1000, 2000, -2000 };
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE + 256, pcm, sizeof pcm) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_QUEUEAUDIO, (u64)adev, R3_MMAP_BASE + 256, sizeof pcm, 0, 0, 0) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_GETQUEUEDAUDIO, (u64)adev, 0, 0, 0, 0, 0) == (s64)sizeof pcm);
        CHECK(call_shim(&pr, SHIM_SDL_CLOSEAUDIO, (u64)adev, 0, 0, 0, 0, 0) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_QUIT, 0, 0, 0, 0, 0, 0) == 0);

        r3_vmm_destroy(&pr);
    }

    fclose(g_iso_fp);

    /* 5. Тест пакета cravgcanvas (математика бесконечного холста, зум к курсору и fit_all) */
    CHECK(install_bundle_file("stas-repo/cravgwm.stp") >= 10);
    CHECK(install_bundle_file("stas-repo/cravgcanvas.stp") == 3);
    t_out_n = 0; t_out[0] = 0;
    const char *lsrc =
        "local W = {sw=1024, sh=768, wins={}, dirty=false}\n"
        "dofile('/apps/cwm-util')(W)\n"
        "function W.fsize(w) return w.cw, w.ch end\n"
        "dofile('/apps/ccv-cam')(W)\n"
        "local C = W.cam\n"
        "C.x, C.y, C.z = 0, 0, 100\n"
        "local wx0, wy0 = C.s2w(500, 328)\n"
        "assert(wx0 == 500 and wy0 == 300)\n"
        "C.zoom_at(50, 500, 328)\n"
        "assert(C.z == 50)\n"
        "local wx1, wy1 = C.s2w(500, 328)\n"
        "assert(math.abs(wx1 - wx0) <= 2 and math.abs(wy1 - wy0) <= 2)\n"
        "W.wins = {{x=-800, y=-400, cw=500, ch=300}, {x=1200, y=600, cw=500, ch=300}}\n"
        "C.fit_all()\n"
        "assert(C.z >= 25 and C.z < 100)\n"
        "print('CANVAS_OK z=' .. C.z)\n";
    lua_run_src(lsrc, (int)strlen(lsrc), "test_canvas");
    CHECK(strstr(t_out, "CANVAS_OK") != 0);

    /* 6. Проверка 0 утечек в kheap (после сброса fs) */
    fs_init();
    kheap_stats(&u1, &fr, &tot, &blk);
    CHECK(u1 == u0);

    printf("test_v018: OK (ELF64 .so + dlopen/dlsym + SDL2 shim/audio + /bin/sdl2_game + cravgcanvas zoom/fit, 0 leaks)\n");
    return 0;
}
