/* apps/sdl2_game.c - Динамически слинкованная 2D-игра Linux x86_64 ELF64 (Breakout на libSDL2-2.0.so.0 + libcravgmath.so).
 * Символы __got_<name> заполняются настоящим динамическим загрузчиком ELF64 через DT_NEEDED + R_X86_64_GLOB_DAT!
 * Также проверяет runtime dlopen("/lib/libcravgmath.so") + dlsym("cm_brick_color"). */
#include "lx_sys.h"

typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { int freq; u16 format; u8 channels; u8 silence; u16 samples; u16 pad; u32 size; void *cb; void *ud; } SDL_AudioSpec;
typedef union {
    u32 type;
    struct { u32 type, ts, wid; u8 state, rep, p2, p3; u32 scancode, sym; } key;
    struct { u32 type, ts, wid, which, state; int x, y, xrel, yrel; } motion;
    u8 raw[56];
} SDL_Event;

/* GOT-слоты динамических символов (разрешаются загрузчиком ELF64 через R_X86_64_GLOB_DAT) */
int   (*__got_SDL_Init)(u32) = 0;
void  (*__got_SDL_Quit)(void) = 0;
u32   (*__got_SDL_GetTicks)(void) = 0;
void  (*__got_SDL_Delay)(u32) = 0;
void *(*__got_SDL_CreateWindow)(const char *, int, int, int, int, u32) = 0;
void  (*__got_SDL_DestroyWindow)(void *) = 0;
void *(*__got_SDL_CreateRenderer)(void *, int, u32) = 0;
void  (*__got_SDL_DestroyRenderer)(void *) = 0;
int   (*__got_SDL_SetRenderDrawColor)(void *, u8, u8, u8, u8) = 0;
int   (*__got_SDL_RenderClear)(void *) = 0;
int   (*__got_SDL_RenderFillRect)(void *, const SDL_Rect *) = 0;
int   (*__got_SDL_RenderDrawRect)(void *, const SDL_Rect *) = 0;
void  (*__got_SDL_RenderPresent)(void *) = 0;
int   (*__got_SDL_PollEvent)(SDL_Event *) = 0;
u32   (*__got_SDL_OpenAudioDevice)(const char *, int, const SDL_AudioSpec *, SDL_AudioSpec *, int) = 0;
void  (*__got_SDL_PauseAudioDevice)(u32, int) = 0;
int   (*__got_SDL_QueueAudio)(u32, const void *, u32) = 0;
void  (*__got_SDL_CloseAudioDevice)(u32) = 0;
void *(*__got_dlopen)(const char *, int) = 0;
void *(*__got_dlsym)(void *, const char *) = 0;

/* Функции из реальной ELF64 библиотеки /lib/libcravgmath.so */
int   (*__got_cm_paddle_clamp)(int, int, int) = 0;
int   (*__got_cm_bounce_score)(int, int, int) = 0;

static int parse_int(const char *s) {
    int v = 0;
    while (s && *s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); s++; }
    return v;
}

static void play_beep(u32 dev, int hz) {
    if (!dev) return;
    short pcm[600];
    int period = 22050 / (hz > 50 ? hz : 440);
    if (period < 4) period = 4;
    for (int i = 0; i < 600; i++) {
        pcm[i] = ((i % period) < (period / 2)) ? 5500 : -5500;
    }
    __got_SDL_QueueAudio(dev, pcm, sizeof pcm);
}

int lx_main(int argc, char **argv) {
    int max_frames = 0;
    for (int i = 1; i + 1 < argc; i++) {
        if (argv[i][0] == '-' && argv[i][1] == '-' && argv[i][2] == 'f') max_frames = parse_int(argv[i + 1]);
    }
    if (!__got_SDL_Init || !__got_cm_paddle_clamp || !__got_dlopen || !__got_dlsym) {
        lx_puts("sdl2_game: dynamic linker did not resolve GOT imports!\n");
        return 1;
    }

    /* Дополнительно проверяем runtime dlopen + dlsym на /lib/libcravgmath.so */
    void *hlib = __got_dlopen("/lib/libcravgmath.so", 2);
    unsigned int (*cm_brick_color)(int) = (unsigned int (*)(int))__got_dlsym(hlib, "cm_brick_color");
    if (!hlib || !cm_brick_color) {
        lx_puts("sdl2_game: dlopen/dlsym failed for libcravgmath.so\n");
        return 2;
    }

    if (__got_SDL_Init(0x20u | 0x10u) != 0) return 3;
    const int W = 480, H = 340;
    void *win = __got_SDL_CreateWindow("SDL2 Breakout (Linux ELF64 + .so)", 0, 0, W, H, 0);
    void *ren = __got_SDL_CreateRenderer(win, -1, 0);
    if (!win || !ren) return 4;

    SDL_AudioSpec want = { 22050, 0x8010, 1, 0, 512, 0, 0, 0, 0 };
    u32 adev = __got_SDL_OpenAudioDevice(0, 0, &want, 0, 0);
    __got_SDL_PauseAudioDevice(adev, 0);

    u8 bricks[5][10];
    for (int r = 0; r < 5; r++) for (int c = 0; c < 10; c++) bricks[r][c] = 1;

    int px = W / 2 - 42, pw = 84, py = H - 24;
    int bx = W / 2, by = H - 48, vx = 4, vy = -4;
    int score = 0, combo = 1, frames = 0, running = 1;

    while (running) {
        SDL_Event ev;
        while (__got_SDL_PollEvent(&ev)) {
            if (ev.type == 0x100u) running = 0;
            else if (ev.type == 0x300u) {
                u32 k = ev.key.sym;
                if (k == 27u || k == 'q') running = 0;
                else if (k == 'a' || k == 0x40000050u) px = __got_cm_paddle_clamp(px - 22, pw, W);
                else if (k == 'd' || k == 0x4000004Fu) px = __got_cm_paddle_clamp(px + 22, pw, W);
            } else if (ev.type == 0x400u) {
                px = __got_cm_paddle_clamp(ev.motion.x - pw / 2, pw, W);
            }
        }

        /* В авто-демо режиме слегка ведём ракетку за мячом */
        if (max_frames > 0) px = __got_cm_paddle_clamp(bx - pw / 2, pw, W);

        bx += vx; by += vy;
        if (bx < 8) { bx = 8; vx = -vx; play_beep(adev, 520); }
        if (bx > W - 16) { bx = W - 16; vx = -vx; play_beep(adev, 520); }
        if (by < 26) { by = 26; vy = -vy; play_beep(adev, 600); }
        if (by > H - 12) { by = H - 48; vy = -4; combo = 1; }

        if (vy > 0 && by + 8 >= py && by <= py + 10 && bx + 8 >= px && bx <= px + pw) {
            vy = -vy;
            combo = 1;
            play_beep(adev, 740);
        }

        for (int r = 0; r < 5; r++) {
            for (int c = 0; c < 10; c++) {
                if (!bricks[r][c]) continue;
                int rx = 14 + c * 45, ry = 36 + r * 20;
                if (bx + 8 >= rx && bx <= rx + 41 && by + 8 >= ry && by <= ry + 15) {
                    bricks[r][c] = 0;
                    vy = -vy;
                    score = __got_cm_bounce_score(score, r, combo++);
                    play_beep(adev, 880 + r * 80);
                }
            }
        }

        /* Отрисовка кадра через SDL2 */
        __got_SDL_SetRenderDrawColor(ren, 12, 18, 30, 255);
        __got_SDL_RenderClear(ren);

        /* Полоска счёта */
        __got_SDL_SetRenderDrawColor(ren, 26, 38, 60, 255);
        SDL_Rect top = { 0, 0, W, 24 };
        __got_SDL_RenderFillRect(ren, &top);
        __got_SDL_SetRenderDrawColor(ren, 56, 189, 248, 255);
        SDL_Rect sbar = { 10, 8, (score > 400 ? 400 : score) + 20, 8 };
        __got_SDL_RenderFillRect(ren, &sbar);

        for (int r = 0; r < 5; r++) {
            unsigned int col = cm_brick_color(r);
            __got_SDL_SetRenderDrawColor(ren, (u8)(col >> 16), (u8)(col >> 8), (u8)col, 255);
            for (int c = 0; c < 10; c++) {
                if (!bricks[r][c]) continue;
                SDL_Rect br = { 14 + c * 45, 36 + r * 20, 41, 15 };
                __got_SDL_RenderFillRect(ren, &br);
            }
        }

        /* Ракетка и мяч */
        __got_SDL_SetRenderDrawColor(ren, 226, 232, 240, 255);
        SDL_Rect pad = { px, py, pw, 10 };
        __got_SDL_RenderFillRect(ren, &pad);

        __got_SDL_SetRenderDrawColor(ren, 250, 204, 21, 255);
        SDL_Rect ball = { bx, by, 9, 9 };
        __got_SDL_RenderFillRect(ren, &ball);

        __got_SDL_RenderPresent(ren);
        __got_SDL_Delay(16);
        frames++;
        if (max_frames > 0 && frames >= max_frames) running = 0;
    }

    __got_SDL_CloseAudioDevice(adev);
    __got_SDL_DestroyRenderer(ren);
    __got_SDL_DestroyWindow(win);
    __got_SDL_Quit();

    lx_puts("[OK] SDL2 dynamic game finished: frames="); lx_putu((u64)frames);
    lx_puts(" score="); lx_putu((u64)score);
    lx_puts(" (.so + DT_NEEDED + dlopen/dlsym + SDL2 + PCM audio OK)\n");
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
