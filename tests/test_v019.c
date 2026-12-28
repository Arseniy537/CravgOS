/* test_v019.c - интеграционные тесты CravgOS 0.19.0:
 * 1) OpenGL software rasterizer shim (libGL.so.1): glOrtho (double), glClearColor/glClear, glTexImage2D (RGBA),
 *    glBegin(GL_QUADS) с текстурой и GL_BLEND, glDrawArrays (Vertex Arrays), glGetString;
 * 2) SDL_GL_* (CreateContext, GetProcAddress, SwapWindow, DeleteContext) + SDL_GetRelativeMouseState + 512 трамплинов;
 * 3) Динамическая загрузка и релокация реального Linux ELF64 /bin/gl_ddnet_demo (DT_NEEDED: libSDL2 + libGL);
 * 4) Проверка быстрого курсора cravgcanvas (W.cur_bg в ccv-loop.lua <= 8192 B, LF);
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
static int test_iso_exists(const char *p) { u32 l = 0, s = 0; int d = 0; return iso_present && iso_stat(p, &l, &s, &d) == 0 && !d; }
#define CAPP_ISO_EXISTS test_iso_exists
#include "../capp.h"

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #c); return 1; } } while (0)

static u8 g_heap[32 * 1024 * 1024];

static void set_xmm_f32(int idx, float val) {
    u32 bits = 0;
    memcpy(&bits, &val, 4);
    *(u32 *)(r3_shim_fx + 160 + idx * 16) = bits;
}
static void set_xmm_f64(int idx, double val) {
    u64 bits = 0;
    memcpy(&bits, &val, 8);
    *(u64 *)(r3_shim_fx + 160 + idx * 16) = bits;
}

static s64 call_shim_rsp(struct r3_proc *pr, u32 sid, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6, u64 rsp_va) {
    struct r3_trap_frame tf;
    memset(&tf, 0, sizeof tf);
    tf.rax = ((u64)sid << 32) | (u64)LX_SYS_SHIM;
    tf.rdi = a1; tf.rsi = a2; tf.rdx = a3; tf.r10 = a4; tf.r8 = a5; tf.r9 = a6;
    tf.rsp = rsp_va;
    r3_dispatch_frame(pr, &tf);
    return (s64)tf.rax;
}
static s64 call_shim(struct r3_proc *pr, u32 sid, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6) {
    return call_shim_rsp(pr, sid, a1, a2, a3, a4, a5, a6, 0);
}

int main(void) {
    CHECK(strcmp(CRAVGOS_VERSION, "0.20.0") == 0);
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

        /* 1. Виртуальная libGL.so.1 + SDL_GL_GetProcAddress + трамплин > 128 слотов */
        long long hgl = r3_dyn_dlopen(&pr, "libGL.so.1");
        CHECK(hgl >= 1);
        u64 fn_ortho = r3_dyn_dlsym(&pr, hgl, "glOrtho");
        u64 fn_draw  = r3_dyn_dlsym(&pr, hgl, "glDrawArrays");
        CHECK(fn_ortho == R3_SHIM_BASE + (u64)SHIM_GL_ORTHO * 32ULL);
        CHECK(fn_draw  == R3_SHIM_BASE + (u64)SHIM_GL_DRAWARRAYS * 32ULL);
        CHECK(fn_draw < R3_SHIM_STR_BASE);

        /* 2. Загрузка и релокация реального Linux ELF64 /bin/gl_ddnet_demo */
        u32 gsz = 0;
        u8 *gb = iso_read_alloc("/bin/gl_ddnet_demo", &gsz);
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

        /* 3. SDL_GL контекст + SDL_GL_GetProcAddress + glGetString */
        CHECK(r3_vmm_map_page(&pr, R3_MMAP_BASE) != 0);
        CHECK(r3_vmm_map_page(&pr, R3_MMAP_BASE + 4096ULL) != 0);
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE, "GLTest", 7) == 0);
        CHECK(call_shim(&pr, SHIM_SDL_INIT, 0x20, 0, 0, 0, 0, 0) == 0);
        s64 win = call_shim(&pr, SHIM_SDL_CREATEWIN, R3_MMAP_BASE, 0, 0, 128, 96, 2);
        s64 ctx = call_shim(&pr, SHIM_SDL_GL_CREATECTX, (u64)win, 0, 0, 0, 0, 0);
        CHECK(win != 0 && ctx != 0 && pr.sdl->fb != 0 && pr.gl->ctx_active == 1);

        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE + 64, "glRotatef", 10) == 0);
        s64 pa = call_shim(&pr, SHIM_SDL_GL_GETPROC, R3_MMAP_BASE + 64, 0, 0, 0, 0, 0);
        CHECK((u64)pa == R3_SHIM_BASE + (u64)SHIM_GL_ROTATEF * 32ULL);

        s64 ver_va = call_shim(&pr, SHIM_GL_GETSTRING, GL_VERSION, 0, 0, 0, 0, 0);
        char verbuf[64] = {0};
        CHECK(ver_va >= (s64)R3_SHIM_STR_BASE && r3_copy_str_from_user(&pr, verbuf, sizeof verbuf, (u64)ver_va) > 0);
        CHECK(strstr(verbuf, "0.20.0") != 0);

        /* 4. OpenGL рендер: glOrtho + glClear + текстурированный GL_QUADS с GL_BLEND */
        call_shim(&pr, SHIM_GL_VIEWPORT, 0, 0, 128, 96, 0, 0);
        call_shim(&pr, SHIM_GL_MATRIXMODE, GL_PROJECTION, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_LOADIDENTITY, 0, 0, 0, 0, 0, 0);
        set_xmm_f64(0, 0.0); set_xmm_f64(1, 128.0); set_xmm_f64(2, 96.0);
        set_xmm_f64(3, 0.0); set_xmm_f64(4, -1.0);  set_xmm_f64(5, 1.0);
        call_shim(&pr, SHIM_GL_ORTHO, 0, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_MATRIXMODE, GL_MODELVIEW, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_LOADIDENTITY, 0, 0, 0, 0, 0, 0);

        /* Очистка в тёмно-синий (0, 0, 255) */
        set_xmm_f32(0, 0.0f); set_xmm_f32(1, 0.0f); set_xmm_f32(2, 1.0f); set_xmm_f32(3, 1.0f);
        call_shim(&pr, SHIM_GL_CLEARCOLOR, 0, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_CLEAR, GL_COLOR_BUFFER_BIT, 0, 0, 0, 0, 0);
        CHECK((pr.sdl->fb[2 * 128 + 2] & 0xFFFFFFu) == 0x0000FFu);

        /* Текстура 4x4 RGBA: красный полупрозрачный (255, 0, 0, 128) */
        u32 tid = 0;
        call_shim(&pr, SHIM_GL_GENTEXTURES, 1, R3_MMAP_BASE + 128, 0, 0, 0, 0);
        CHECK(r3_copy_from_user(&pr, &tid, R3_MMAP_BASE + 128, 4) == 0 && tid == 1);
        call_shim(&pr, SHIM_GL_BINDTEXTURE, GL_TEXTURE_2D, tid, 0, 0, 0, 0);
        u8 tex_rgba[4 * 4 * 4];
        for (int i = 0; i < 16; i++) { tex_rgba[i*4+0] = 255; tex_rgba[i*4+1] = 0; tex_rgba[i*4+2] = 0; tex_rgba[i*4+3] = 128; }
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE + 256, tex_rgba, sizeof tex_rgba) == 0);
        u64 fake_rsp = R3_MMAP_BASE + 512;
        u64 stk_args[4] = { 0, GL_RGBA, GL_UNSIGNED_BYTE, R3_MMAP_BASE + 256 };
        CHECK(r3_copy_to_user(&pr, fake_rsp, stk_args, sizeof stk_args) == 0);
        call_shim_rsp(&pr, SHIM_GL_TEXIMAGE2D, GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, fake_rsp);

        call_shim(&pr, SHIM_GL_ENABLE, GL_TEXTURE_2D, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_ENABLE, GL_BLEND, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_BLENDFUNC, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, 0, 0, 0, 0);
        set_xmm_f32(0, 1.0f); set_xmm_f32(1, 1.0f); set_xmm_f32(2, 1.0f); set_xmm_f32(3, 1.0f);
        call_shim(&pr, SHIM_GL_COLOR4F, 0, 0, 0, 0, 0, 0);

        call_shim(&pr, SHIM_GL_BEGIN, GL_QUADS, 0, 0, 0, 0, 0);
        set_xmm_f32(0, 0.0f); set_xmm_f32(1, 0.0f); call_shim(&pr, SHIM_GL_TEXCOORD2F, 0,0,0,0,0,0);
        set_xmm_f32(0, 20.0f); set_xmm_f32(1, 20.0f); call_shim(&pr, SHIM_GL_VERTEX2F, 0,0,0,0,0,0);
        set_xmm_f32(0, 1.0f); set_xmm_f32(1, 0.0f); call_shim(&pr, SHIM_GL_TEXCOORD2F, 0,0,0,0,0,0);
        set_xmm_f32(0, 60.0f); set_xmm_f32(1, 20.0f); call_shim(&pr, SHIM_GL_VERTEX2F, 0,0,0,0,0,0);
        set_xmm_f32(0, 1.0f); set_xmm_f32(1, 1.0f); call_shim(&pr, SHIM_GL_TEXCOORD2F, 0,0,0,0,0,0);
        set_xmm_f32(0, 60.0f); set_xmm_f32(1, 60.0f); call_shim(&pr, SHIM_GL_VERTEX2F, 0,0,0,0,0,0);
        set_xmm_f32(0, 0.0f); set_xmm_f32(1, 1.0f); call_shim(&pr, SHIM_GL_TEXCOORD2F, 0,0,0,0,0,0);
        set_xmm_f32(0, 20.0f); set_xmm_f32(1, 60.0f); call_shim(&pr, SHIM_GL_VERTEX2F, 0,0,0,0,0,0);
        call_shim(&pr, SHIM_GL_END, 0, 0, 0, 0, 0, 0);

        /* В центре (40,40): 50% красный поверх синего -> R~128, G=0, B~127 */
        u32 mid = pr.sdl->fb[40 * 128 + 40];
        u8 mr = (u8)((mid >> 16) & 0xFFu), mg = (u8)((mid >> 8) & 0xFFu), mb = (u8)(mid & 0xFFu);
        CHECK(mr >= 120 && mr <= 135 && mg == 0 && mb >= 120 && mb <= 135);
        CHECK(pr.gl->quads_drawn == 1 && pr.gl->tris_drawn == 2);

        /* 5. Vertex Arrays (glDrawArrays) — зелёный прямоугольник в правом нижнем углу */
        call_shim(&pr, SHIM_GL_DISABLE, GL_TEXTURE_2D, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_DISABLE, GL_BLEND, 0, 0, 0, 0, 0);
        float va_pos[8] = { 80.0f, 60.0f, 110.0f, 60.0f, 110.0f, 80.0f, 80.0f, 80.0f };
        u8 va_col[16] = { 0,255,0,255, 0,255,0,255, 0,255,0,255, 0,255,0,255 };
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE + 1024, va_pos, sizeof va_pos) == 0);
        CHECK(r3_copy_to_user(&pr, R3_MMAP_BASE + 1152, va_col, sizeof va_col) == 0);
        call_shim(&pr, SHIM_GL_ENABLECLIENTSTATE, GL_VERTEX_ARRAY, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_ENABLECLIENTSTATE, GL_COLOR_ARRAY, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_GL_VERTEXPOINTER, 2, GL_FLOAT, 0, R3_MMAP_BASE + 1024, 0, 0);
        call_shim(&pr, SHIM_GL_COLORPOINTER, 4, GL_UNSIGNED_BYTE, 0, R3_MMAP_BASE + 1152, 0, 0);
        call_shim(&pr, SHIM_GL_DRAWARRAYS, GL_QUADS, 0, 4, 0, 0, 0);
        CHECK((pr.sdl->fb[70 * 128 + 95] & 0xFFFFFFu) == 0x00FF00u);

        /* 6. SDL_GL_SwapWindow + SDL_GetRelativeMouseState */
        call_shim(&pr, SHIM_SDL_GL_SWAPWIN, (u64)win, 0, 0, 0, 0, 0);
        CHECK(pr.sdl->frames_presented == 1);
        pr.sdl->rel_dx = 12; pr.sdl->rel_dy = -7;
        call_shim(&pr, SHIM_SDL_GETRELMOUSE, R3_MMAP_BASE + 1200, R3_MMAP_BASE + 1204, 0, 0, 0, 0);
        int rdx = 0, rdy = 0;
        r3_copy_from_user(&pr, &rdx, R3_MMAP_BASE + 1200, 4);
        r3_copy_from_user(&pr, &rdy, R3_MMAP_BASE + 1204, 4);
        CHECK(rdx == 12 && rdy == -7 && pr.sdl->rel_dx == 0 && pr.sdl->rel_dy == 0);

        call_shim(&pr, SHIM_GL_DELETETEXTURES, 1, R3_MMAP_BASE + 128, 0, 0, 0, 0);
        call_shim(&pr, SHIM_SDL_GL_DELCTX, (u64)ctx, 0, 0, 0, 0, 0);
        call_shim(&pr, SHIM_SDL_QUIT, 0, 0, 0, 0, 0, 0);
        r3_vmm_destroy(&pr);
    }

    /* 7. Проверка fast-cursor ccv-loop.lua (размер <= 8192 B, без CRLF, содержит W.cur_bg) */
    {
        FILE *fp = fopen("wm/cravgcanvas/ccv-loop.lua", "rb");
        CHECK(fp != 0);
        fseek(fp, 0, SEEK_END);
        long sz = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        CHECK(sz > 500 && sz <= 8192);
        char *buf = (char *)malloc((size_t)sz + 1);
        CHECK(fread(buf, 1, (size_t)sz, fp) == (size_t)sz);
        buf[sz] = 0; fclose(fp);
        CHECK(memchr(buf, '\r', (size_t)sz) == 0);
        CHECK(strstr(buf, "W.cur_bg") != 0);
        free(buf);
    }

    /* 7b. Проверка CravgStore: gl_ddnet и sdl2_game определяются как установленные (Open, не Install) */
    CHECK(capp_is_installed_id("gl_ddnet", "native", "cravgterm lxrun /bin/gl_ddnet_demo") == 1);
    CHECK(capp_is_installed_id("sdl2_game", "native", "cravgterm lxrun /bin/sdl2_game") == 1);

    fclose(g_iso_fp);

    /* 8. Проверка на 0 утечек памяти kheap */
    kheap_stats(&u1, &fr, &tot, &blk);
    CHECK(u1 == u0);

    printf("test_v019: ALL CHECKS PASSED (libGL.so.1 SoftGL, SDL_GL, gl_ddnet_demo, fast cursor, 0 kheap leaks)\n");
    return 0;
}
