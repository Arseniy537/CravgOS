/* apps/gl_ddnet_demo.c - Динамически слинкованная OpenGL + SDL2 игра-демо Linux x86_64 ELF64 (в стиле DDNet).
 * Линкуется с libSDL2-2.0.so.0 и libGL.so.1, передаёт настоящие float/double аргументы через XMM0..XMM7,
 * использует текстуры glTexImage2D (Tee + тайлы), glOrtho, glRotatef, GL_BLEND, glDrawArrays и SDL_GL_GetProcAddress! */
#include "lx_sys.h"

typedef union {
    u32 type;
    struct { u32 type, ts, wid; u8 state, rep, p2, p3; u32 scancode, sym; } key;
    struct { u32 type, ts, wid, which, state; int x, y, xrel, yrel; } motion;
    struct { u32 type, ts, wid, which; u8 button, state, clicks, pad; int x, y; } button;
    u8 raw[56];
} SDL_Event;

/* GOT-слоты libSDL2-2.0.so.0 */
int   (*__got_SDL_Init)(u32) = 0;
void  (*__got_SDL_Quit)(void) = 0;
void  (*__got_SDL_Delay)(u32) = 0;
void *(*__got_SDL_CreateWindow)(const char *, int, int, int, int, u32) = 0;
void  (*__got_SDL_DestroyWindow)(void *) = 0;
int   (*__got_SDL_PollEvent)(SDL_Event *) = 0;
u32   (*__got_SDL_GetMouseState)(int *, int *) = 0;
int   (*__got_SDL_GL_SetAttribute)(int, int) = 0;
void *(*__got_SDL_GL_CreateContext)(void *) = 0;
void  (*__got_SDL_GL_DeleteContext)(void *) = 0;
void  (*__got_SDL_GL_SwapWindow)(void *) = 0;
void *(*__got_SDL_GL_GetProcAddress)(const char *) = 0;
int   (*__got_SDL_GL_SetSwapInterval)(int) = 0;

/* GOT-слоты libGL.so.1 */
void (*__got_glViewport)(int, int, int, int) = 0;
void (*__got_glEnable)(u32) = 0;
void (*__got_glDisable)(u32) = 0;
void (*__got_glBlendFunc)(u32, u32) = 0;
void (*__got_glClearColor)(float, float, float, float) = 0;
void (*__got_glClear)(u32) = 0;
void (*__got_glMatrixMode)(u32) = 0;
void (*__got_glLoadIdentity)(void) = 0;
void (*__got_glPushMatrix)(void) = 0;
void (*__got_glPopMatrix)(void) = 0;
void (*__got_glOrtho)(double, double, double, double, double, double) = 0;
void (*__got_glTranslatef)(float, float, float) = 0;
void (*__got_glBegin)(u32) = 0;
void (*__got_glEnd)(void) = 0;
void (*__got_glColor3f)(float, float, float) = 0;
void (*__got_glColor4f)(float, float, float, float) = 0;
void (*__got_glTexCoord2f)(float, float) = 0;
void (*__got_glVertex2f)(float, float) = 0;
void (*__got_glGenTextures)(int, u32 *) = 0;
void (*__got_glDeleteTextures)(int, const u32 *) = 0;
void (*__got_glBindTexture)(u32, u32) = 0;
void (*__got_glTexImage2D)(u32, int, int, int, int, int, u32, u32, const void *) = 0;
void (*__got_glEnableClientState)(u32) = 0;
void (*__got_glDisableClientState)(u32) = 0;
void (*__got_glVertexPointer)(int, u32, int, const void *) = 0;
void (*__got_glColorPointer)(int, u32, int, const void *) = 0;
void (*__got_glDrawArrays)(u32, int, int) = 0;
const char *(*__got_glGetString)(u32) = 0;

static int parse_int(const char *s) {
    int v = 0;
    while (s && *s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return v;
}

/* Процедурный спрайт DDNet Tee (32x32 RGBA) */
static void make_tee_tex(u8 rgba[32 * 32 * 4]) {
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            int dx = x - 16, dy = y - 16;
            int d2 = dx * dx + dy * dy;
            u8 *p = &rgba[(y * 32 + x) * 4];
            if (d2 > 14 * 14) {
                p[0] = p[1] = p[2] = p[3] = 0;
            } else if (d2 >= 12 * 12) {
                /* Чёрный контур Tee */
                p[0] = 18; p[1] = 28; p[2] = 38; p[3] = 255;
            } else {
                /* Бирюзовое тело с градиентом и бликом */
                int r = 46 + (16 - y) * 2;
                int g = 198 + (16 - y) * 2;
                int b = 235 + (16 - y);
                if (dx >= -8 && dx <= -3 && dy >= -8 && dy <= -3) { r += 45; g += 40; b += 20; }
                if (r < 0) r = 0;
                if (r > 255) r = 255;
                if (g < 0) g = 0;
                if (g > 255) g = 255;
                if (b < 0) b = 0;
                if (b > 255) b = 255;
                p[0] = (u8)r; p[1] = (u8)g; p[2] = (u8)b; p[3] = 255;
            }
            /* Два выразительных глаза DDNet Tee */
            int ex1 = x - 12, ex2 = x - 20, ey = y - 14;
            if (ex1 * ex1 + ey * ey <= 7 || ex2 * ex2 + ey * ey <= 7) {
                p[0] = 250; p[1] = 252; p[2] = 255; p[3] = 255;
                if ((x - 13) * (x - 13) + ey * ey <= 2 || (x - 21) * (x - 21) + ey * ey <= 2) {
                    p[0] = 16; p[1] = 20; p[2] = 28; p[3] = 255;
                }
            }
        }
    }
}

/* Процедурный тайл земли/травы DDNet (16x16 RGBA) */
static void make_tile_tex(u8 rgba[16 * 16 * 4]) {
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            u8 *p = &rgba[(y * 16 + x) * 4];
            if (y == 0 || x == 0 || x == 15 || y == 15) {
                p[0] = 36; p[1] = 48; p[2] = 38; p[3] = 255;
            } else if (y < 4) {
                /* Яркая трава сверху */
                int v = ((x + y) & 1) ? 18 : 0;
                p[0] = (u8)(64 + v); p[1] = (u8)(182 + v); p[2] = (u8)(76 + v); p[3] = 255;
            } else {
                /* Кирпичный/каменный блок */
                int chk = (((x / 4) + (y / 4)) & 1) ? 16 : 0;
                p[0] = (u8)(96 + chk); p[1] = (u8)(78 + chk); p[2] = (u8)(64 + chk); p[3] = 255;
            }
        }
    }
}

static void draw_tex_quad(float x, float y, float w, float h) {
    __got_glBegin(0x0007u); /* GL_QUADS */
    __got_glTexCoord2f(0.0f, 0.0f); __got_glVertex2f(x, y);
    __got_glTexCoord2f(1.0f, 0.0f); __got_glVertex2f(x + w, y);
    __got_glTexCoord2f(1.0f, 1.0f); __got_glVertex2f(x + w, y + h);
    __got_glTexCoord2f(0.0f, 1.0f); __got_glVertex2f(x, y + h);
    __got_glEnd();
}

int lx_main(int argc, char **argv) {
    int max_frames = 0;
    for (int i = 1; i + 1 < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] == '-' && argv[i][2] == 'f') max_frames = parse_int(argv[i + 1]);
    }
    if (!__got_SDL_Init || !__got_SDL_GL_CreateContext || !__got_glBegin || !__got_glOrtho) {
        lx_puts("gl_ddnet_demo: dynamic linker did not resolve SDL2/OpenGL GOT imports!\n");
        return 1;
    }

    if (__got_SDL_Init(0x20u) != 0) return 2;
    __got_SDL_GL_SetAttribute(17, 2); /* SDL_GL_CONTEXT_MAJOR_VERSION = 2 */
    __got_SDL_GL_SetAttribute(18, 1); /* SDL_GL_CONTEXT_MINOR_VERSION = 1 */
    const int W = 560, H = 360;
    void *win = __got_SDL_CreateWindow("DDNet OpenGL 2D (Linux ELF64 + libGL.so.1)", 0, 0, W, H, 2u);
    void *ctx = __got_SDL_GL_CreateContext(win);
    if (!win || !ctx) return 3;
    __got_SDL_GL_SetSwapInterval(0);

    /* Резолвим функции OpenGL в рантайме через SDL_GL_GetProcAddress (как делает DDNet!) */
    void (*p_glRotatef)(float, float, float, float) =
        (void (*)(float, float, float, float))__got_SDL_GL_GetProcAddress("glRotatef");
    void (*p_glLineWidth)(float) =
        (void (*)(float))__got_SDL_GL_GetProcAddress("glLineWidth");
    if (!p_glRotatef || !p_glLineWidth) {
        lx_puts("gl_ddnet_demo: SDL_GL_GetProcAddress failed!\n");
        return 4;
    }

    const char *gl_ver = __got_glGetString(0x1F02u);
    const char *gl_ren = __got_glGetString(0x1F01u);
    lx_puts("gl_ddnet_demo: GL=");
    if (gl_ver) lx_puts(gl_ver);
    lx_puts(" | ");
    if (gl_ren) lx_puts(gl_ren);
    lx_puts("\n");

    u32 tex[2] = {0, 0};
    __got_glGenTextures(2, tex);
    u8 tee_px[32 * 32 * 4];
    u8 tile_px[16 * 16 * 4];
    make_tee_tex(tee_px);
    make_tile_tex(tile_px);

    __got_glBindTexture(0x0DE1u, tex[0]);
    __got_glTexImage2D(0x0DE1u, 0, 0x1908, 32, 32, 0, 0x1908u, 0x1401u, tee_px);
    __got_glBindTexture(0x0DE1u, tex[1]);
    __got_glTexImage2D(0x0DE1u, 0, 0x1908, 16, 16, 0, 0x1908u, 0x1401u, tile_px);

    __got_glViewport(0, 0, W, H);
    __got_glMatrixMode(0x1701u); /* GL_PROJECTION */
    __got_glLoadIdentity();
    __got_glOrtho(0.0, (double)W, (double)H, 0.0, -1.0, 1.0);
    __got_glMatrixMode(0x1700u); /* GL_MODELVIEW */

    float tx = 140.0f, ty = 264.0f, vx = 0.0f, vy = 0.0f;
    float aim_x = 390.0f, aim_y = 110.0f;
    int hook_on = 1, frames = 0, running = 1;

    while (running) {
        SDL_Event ev;
        while (__got_SDL_PollEvent(&ev)) {
            if (ev.type == 0x100u) running = 0;
            else if (ev.type == 0x300u) {
                u32 k = ev.key.sym;
                if (k == 27u || k == 'q') running = 0;
                else if (k == 'a' || k == 0x40000050u) vx = -4.5f;
                else if (k == 'd' || k == 0x4000004Fu) vx = 4.5f;
                else if (k == 'w' || k == ' ' || k == 0x40000052u) vy = -8.5f;
            } else if (ev.type == 0x400u) {
                aim_x = (float)ev.motion.x;
                aim_y = (float)ev.motion.y;
            } else if (ev.type == 0x401u) {
                hook_on = 1;
            } else if (ev.type == 0x402u) {
                hook_on = 0;
            }
        }

        if (max_frames > 0) {
            /* Авто-демо: Tee плавно скользит и цепляется крюком к верхней платформе */
            tx = 120.0f + (float)(frames * 3);
            if (tx > 410.0f) tx = 410.0f - (tx - 410.0f);
            int bob = (frames % 40) < 20 ? (frames % 20) : (20 - (frames % 20));
            ty = 252.0f - (float)bob * 2.4f;
            aim_x = 376.0f;
            aim_y = 148.0f;
            hook_on = (frames >= 10) ? 1 : 0;
        } else {
            int mx = 0, my = 0;
            u32 mb = __got_SDL_GetMouseState(&mx, &my);
            if (mx > 0 || my > 0) { aim_x = (float)mx; aim_y = (float)my; }
            if (mb & 1u) hook_on = 1;
            tx += vx; ty += vy;
            vx *= 0.88f;
            vy += 0.45f;
            if (ty > 264.0f) { ty = 264.0f; vy = 0.0f; }
            if (tx < 24.0f) tx = 24.0f;
            if (tx > (float)(W - 24)) tx = (float)(W - 24);
        }

        __got_glClearColor(0.08f, 0.14f, 0.28f, 1.0f);
        __got_glClear(0x4000u);
        __got_glLoadIdentity();

        /* 1. Небо с Gouraud-градиентом */
        __got_glDisable(0x0DE1u);
        __got_glDisable(0x0BE2u);
        __got_glBegin(0x0007u);
        __got_glColor3f(0.07f, 0.13f, 0.29f); __got_glVertex2f(0.0f, 0.0f);
        __got_glColor3f(0.09f, 0.18f, 0.36f); __got_glVertex2f((float)W, 0.0f);
        __got_glColor3f(0.22f, 0.38f, 0.58f); __got_glVertex2f((float)W, (float)H);
        __got_glColor3f(0.18f, 0.32f, 0.50f); __got_glVertex2f(0.0f, (float)H);
        __got_glEnd();

        /* 2. Дальние горы (GL_TRIANGLES) */
        __got_glBegin(0x0004u);
        __got_glColor3f(0.14f, 0.23f, 0.38f);
        __got_glVertex2f(20.0f, 296.0f);  __got_glVertex2f(150.0f, 140.0f); __got_glVertex2f(280.0f, 296.0f);
        __got_glColor3f(0.11f, 0.19f, 0.33f);
        __got_glVertex2f(220.0f, 296.0f); __got_glVertex2f(390.0f, 110.0f); __got_glVertex2f(550.0f, 296.0f);
        __got_glEnd();

        /* 3. Текстурированные тайлы уровня DDNet (GL_TEXTURE_2D) */
        __got_glEnable(0x0DE1u);
        __got_glEnable(0x0BE2u);
        __got_glBlendFunc(0x0302u, 0x0303u);
        __got_glBindTexture(0x0DE1u, tex[1]);
        __got_glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        for (int i = 0; i < 18; i++) draw_tex_quad((float)(i * 32), 296.0f, 32.0f, 32.0f);
        for (int i = 0; i < 18; i++) draw_tex_quad((float)(i * 32), 328.0f, 32.0f, 32.0f);
        /* Подвесная платформа для крюка */
        for (int i = 0; i < 5; i++) draw_tex_quad((float)(320 + i * 32), 140.0f, 32.0f, 32.0f);
        for (int i = 0; i < 3; i++) draw_tex_quad((float)(70 + i * 32), 200.0f, 32.0f, 32.0f);

        /* 4. Вращающаяся золотая звезда-финиш (glPushMatrix + glTranslatef + glRotatef) */
        __got_glDisable(0x0DE1u);
        __got_glPushMatrix();
        __got_glTranslatef(400.0f, 108.0f, 0.0f);
        p_glRotatef((float)(frames * 4), 0.0f, 0.0f, 1.0f);
        __got_glBegin(0x0007u);
        __got_glColor4f(1.0f, 0.84f, 0.15f, 0.92f);
        __got_glVertex2f(-12.0f, -12.0f); __got_glVertex2f(12.0f, -12.0f);
        __got_glVertex2f(12.0f, 12.0f);   __got_glVertex2f(-12.0f, 12.0f);
        __got_glEnd();
        __got_glPopMatrix();

        /* 5. Линия крюка (DDNet Hook) + прицел */
        if (hook_on) {
            p_glLineWidth(3.0f);
            __got_glBegin(0x0001u); /* GL_LINES */
            __got_glColor4f(0.95f, 0.85f, 0.35f, 1.0f);
            __got_glVertex2f(tx, ty);
            __got_glVertex2f(aim_x, aim_y);
            __got_glEnd();
        }
        p_glLineWidth(2.0f);
        __got_glBegin(0x0001u);
        __got_glColor4f(1.0f, 0.35f, 0.35f, 1.0f);
        __got_glVertex2f(aim_x - 8.0f, aim_y); __got_glVertex2f(aim_x + 8.0f, aim_y);
        __got_glVertex2f(aim_x, aim_y - 8.0f); __got_glVertex2f(aim_x, aim_y + 8.0f);
        __got_glEnd();

        /* 6. Текстурированный спрайт DDNet Tee с альфа-блендингом */
        __got_glEnable(0x0DE1u);
        __got_glBindTexture(0x0DE1u, tex[0]);
        __got_glColor4f(1.0f, 1.0f, 1.0f, 1.0f);
        draw_tex_quad(tx - 20.0f, ty - 20.0f, 40.0f, 40.0f);

        /* 7. Верхняя HUD-полоса через Vertex Arrays (glVertexPointer + glColorPointer + glDrawArrays) */
        __got_glDisable(0x0DE1u);
        float hud_v[8] = { 12.0f, 12.0f, 220.0f, 12.0f, 220.0f, 28.0f, 12.0f, 28.0f };
        u8 hud_c[16] = {
            34, 197, 94, 210,
            56, 189, 248, 210,
            56, 189, 248, 210,
            34, 197, 94, 210
        };
        __got_glEnableClientState(0x8074u); /* GL_VERTEX_ARRAY */
        __got_glEnableClientState(0x8076u); /* GL_COLOR_ARRAY */
        __got_glVertexPointer(2, 0x1406u, 0, hud_v);
        __got_glColorPointer(4, 0x1401u, 0, hud_c);
        __got_glDrawArrays(0x0007u, 0, 4);
        __got_glDisableClientState(0x8074u);
        __got_glDisableClientState(0x8076u);

        __got_SDL_GL_SwapWindow(win);
        frames++;
        if (max_frames > 0 && frames >= max_frames) break;
        __got_SDL_Delay(16);
    }

    __got_glDeleteTextures(2, tex);
    __got_SDL_GL_DeleteContext(ctx);
    __got_SDL_DestroyWindow(win);
    __got_SDL_Quit();
    lx_puts("gl_ddnet_demo: OK (frames=");
    lx_putu((u64)frames);
    lx_puts(")\n");
    return 0;
}

__asm__(
    ".text\n"
    ".globl _cravg_start\n"
    "_cravg_start:\n"
    "  movq (%rsp), %rdi\n"
    "  leaq 8(%rsp), %rsi\n"
    "  xorq %rbp, %rbp\n"
    "  andq $-16, %rsp\n"
    "  call lx_main\n"
    "  movq %rax, %rdi\n"
    "  movq $231, %rax\n"
    "  syscall\n"
    "  hlt\n"
);
