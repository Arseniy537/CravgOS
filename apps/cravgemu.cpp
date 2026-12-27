/* apps/cravgemu.cpp - Эмулятор CHIP-8 (CravgCHIP8) на ABI v2:
 *  - 60 Гц таймер (api->now_us)
 *  - матрица удержания клавиш в реальном времени (api->key_down)
 *  - потоковый PCM-синтезатор бипера 440 Гц (api->audio_stream_push)
 *  - 3 встроенных ROM (Pong, Breakout, Demo) + загрузка любых .ch8 файлов */
#include "cravg_sdk.h"
#include "cravg_ui.h"

namespace {

static const cravg_u8 CHIP8_FONT[80] = {
    0xF0,0x90,0x90,0x90,0xF0, 0x20,0x60,0x20,0x20,0x70, 0xF0,0x10,0xF0,0x80,0xF0, 0xF0,0x10,0xF0,0x10,0xF0,
    0x90,0x90,0xF0,0x10,0x10, 0xF0,0x80,0xF0,0x10,0xF0, 0xF0,0x80,0xF0,0x90,0xF0, 0xF0,0x10,0x20,0x40,0x40,
    0xF0,0x90,0xF0,0x90,0xF0, 0xF0,0x90,0xF0,0x10,0xF0, 0xF0,0x90,0xF0,0x90,0x90, 0xE0,0x90,0xE0,0x90,0xE0,
    0xF0,0x80,0x80,0x80,0xF0, 0xE0,0x90,0x90,0x90,0xE0, 0xF0,0x80,0xF0,0x80,0xF0, 0xF0,0x80,0xF0,0x80,0x80
};

/* PS/2 Set-1 scancodes для 16 клавиш CHIP-8 (0..F): X 1 2 3 Q W E A S D Z C 4 R F V */
static const int CHIP8_SC[16] = {
    0x2D, 0x02, 0x03, 0x04, 0x10, 0x11, 0x12, 0x1E,
    0x1F, 0x20, 0x2C, 0x2E, 0x05, 0x13, 0x21, 0x2F
};

/* Мини-ассемблер CHIP-8 прямо в коде для 3 безупречных встроенных игр */
struct Asm {
    cravg_u8 *m;
    int pc;
    void op(cravg_u16 w) { m[pc++] = (cravg_u8)(w >> 8); m[pc++] = (cravg_u8)(w & 0xFF); }
};

static void build_rom_pong(cravg_u8 *ram) {
    Asm a{ram, 0x200};
    const int SPR_PAD  = 0x300;
    const int SPR_BALL = 0x308;
    const int SPR_WALL = 0x310;
    for (int i = 0; i < 7; i++) ram[SPR_PAD + i] = 0xC0;
    ram[SPR_BALL] = 0xC0; ram[SPR_BALL + 1] = 0xC0;
    for (int i = 0; i < 8; i++) ram[SPR_WALL + i] = 0x80;

    /* V0=bx, V1=by, V2=dx(+1/-1), V3=dy(+1/-1), V4=py, V5=score */
    a.op(0x6020); a.op(0x610E); a.op(0x6201); a.op(0x6301); a.op(0x640C); a.op(0x6500);
    int loop = a.pc;
    a.op(0x00E0);
    /* Right wall x=62 */
    a.op(0xA000 | SPR_WALL); a.op(0x663E); a.op(0x6700); a.op(0xD678);
    a.op(0x6708); a.op(0xD678); a.op(0x6710); a.op(0xD678); a.op(0x6718); a.op(0xD678);
    /* Paddle x=2, y=V4 */
    a.op(0xA000 | SPR_PAD); a.op(0x6602); a.op(0xD647);
    /* Ball (V0, V1) */
    a.op(0xA000 | SPR_BALL); a.op(0xD012);
    /* Score digit V5 at (30, 1) */
    a.op(0xF529); a.op(0x661E); a.op(0x6701); a.op(0xD675);
    /* Frame sync DT=2 */
    a.op(0x6902); a.op(0xF915);
    int wait = a.pc;
    a.op(0xF907); a.op(0x3900); a.op(0x1000 | wait);
    /* Controls: W (key 5) up, S (key 8) down */
    a.op(0x6A05); a.op(0xEAA1); a.op(0x74FE); /* if key 5 pressed: V4 -= 2 */
    a.op(0x6A08); a.op(0xEAA1); a.op(0x7402); /* if key 8 pressed: V4 += 2 */
    /* Clamp V4: if V4 > 240 -> 0; if V4 > 24 -> 24 */
    a.op(0x6BF0); a.op(0x8C40); a.op(0x8CB5); a.op(0x3F00); a.op(0x6400);
    a.op(0x6B18); a.op(0x8C40); a.op(0x8CB5); a.op(0x3F00); a.op(0x6418);
    /* Move ball */
    a.op(0x8024); a.op(0x8134);
    /* Bounce top/bottom: if V1 == 0 -> V3 = 1; if V1 == 30 -> V3 = -1 */
    a.op(0x4100); a.op(0x6301);
    a.op(0x411E); a.op(0x63FF);
    /* Bounce right wall: if V0 == 60 -> V2 = -1, beep! */
    a.op(0x403C); a.op(0x62FF);
    a.op(0x403C); a.op(0x6903); a.op(0x403C); a.op(0xF918);
    /* Check paddle hit at V0 == 4 */
    int skip_pad = a.pc + 26;
    a.op(0x3004); a.op(0x1000 | skip_pad);
    /* V1 >= V4 and V1 <= V4 + 7? */
    a.op(0x8C10); a.op(0x8C45); a.op(0x3F01); a.op(0x1000 | skip_pad); /* VF=1 if V1>=V4 */
    a.op(0x6B08); a.op(0x8CB5); a.op(0x3F00); a.op(0x1000 | skip_pad); /* VF=0 if (V1-V4)<8 */
    a.op(0x6201); /* bounce right! */
    a.op(0x7501); a.op(0x6B0F); a.op(0x85B2); /* score = (score+1) & 15 */
    a.op(0x6904); a.op(0xF918); /* beep! */
    /* Miss left wall: V0 == 0 -> reset ball */
    a.op(0x4000); a.op(0x6020);
    a.op(0x4020); a.op(0x6201);
    a.op(0x1000 | loop);
}

static void build_rom_breakout(cravg_u8 *ram) {
    Asm a{ram, 0x200};
    const int SPR_PAD   = 0x300;
    const int SPR_BALL  = 0x308;
    const int SPR_BRICK = 0x310;
    ram[SPR_PAD] = 0xFF; ram[SPR_PAD + 1] = 0xFF;
    ram[SPR_BALL] = 0xC0; ram[SPR_BALL + 1] = 0xC0;
    ram[SPR_BRICK] = 0xFC; ram[SPR_BRICK + 1] = 0xFC;

    /* V0=bx, V1=by, V2=dx, V3=dy, V4=px, V5=score */
    a.op(0x6020); a.op(0x6116); a.op(0x6201); a.op(0x63FF); a.op(0x641C); a.op(0x6500);
    /* Draw initial bricks (2 rows x 7 bricks) */
    a.op(0x00E0);
    a.op(0xA000 | SPR_BRICK);
    for (int row = 0; row < 2; row++) {
        for (int col = 0; col < 7; col++) {
            a.op(0x6600 | (4 + col * 8));
            a.op(0x6700 | (3 + row * 4));
            a.op(0xD672);
        }
    }
    /* Draw paddle & ball initially (XOR mode!) */
    a.op(0xA000 | SPR_PAD); a.op(0x671D); a.op(0xD472);
    a.op(0xA000 | SPR_BALL); a.op(0xD012);

    int loop = a.pc;
    /* Wait 2 frames */
    a.op(0x6902); a.op(0xF915);
    int wait = a.pc;
    a.op(0xF907); a.op(0x3900); a.op(0x1000 | wait);

    /* Erase paddle */
    a.op(0xA000 | SPR_PAD); a.op(0x671D); a.op(0xD472);
    /* Input A (key 7) left, D (key 9) right */
    a.op(0x6A07); a.op(0xEAA1); a.op(0x74FE);
    a.op(0x6A09); a.op(0xEAA1); a.op(0x7402);
    a.op(0x6BF0); a.op(0x8C40); a.op(0x8CB5); a.op(0x3F00); a.op(0x6400);
    a.op(0x6B38); a.op(0x8C40); a.op(0x8CB5); a.op(0x3F00); a.op(0x6438);
    /* Redraw paddle */
    a.op(0xA000 | SPR_PAD); a.op(0x671D); a.op(0xD472);

    /* Erase ball */
    a.op(0xA000 | SPR_BALL); a.op(0xD012);
    /* Move ball */
    a.op(0x8024); a.op(0x8134);
    /* Wall bounces */
    a.op(0x4001); a.op(0x6201);
    a.op(0x403D); a.op(0x62FF);
    a.op(0x4101); a.op(0x6301);
    /* Bottom reset */
    a.op(0x411F); a.op(0x6114);
    a.op(0x4114); a.op(0x63FF);
    /* Draw ball and check collision (VF==1 -> hit paddle or brick!) */
    a.op(0xA000 | SPR_BALL); a.op(0xD012);
    int no_hit = a.pc + 14;
    a.op(0x3F01); a.op(0x1000 | no_hit);
    /* Negate dy: V3 = 0 - V3 */
    a.op(0x6B00); a.op(0x83B7);
    a.op(0x6903); a.op(0xF918); /* beep */
    a.op(0x7501);
    a.op(0x1000 | loop);
}

static void build_rom_demo(cravg_u8 *ram) {
    Asm a{ram, 0x200};
    /* Bouncing "C8" sprite + animated counter */
    a.op(0x6008); a.op(0x6106); a.op(0x6201); a.op(0x6301); a.op(0x6400);
    int loop = a.pc;
    a.op(0x00E0);
    /* Draw 'C' at (V0, V1) and '8' at (V0+6, V1) */
    a.op(0x650C); a.op(0xF529); a.op(0xD015);
    a.op(0x8600); a.op(0x7606); a.op(0x6508); a.op(0xF529); a.op(0xD615);
    /* Draw counter V4 at (2, 25) */
    a.op(0xF429); a.op(0x6702); a.op(0x6819); a.op(0xD785);
    a.op(0x6902); a.op(0xF915);
    int wait = a.pc;
    a.op(0xF907); a.op(0x3900); a.op(0x1000 | wait);
    a.op(0x8024); a.op(0x8134);
    a.op(0x4001); a.op(0x6201);
    a.op(0x4034); a.op(0x62FF);
    a.op(0x4101); a.op(0x6301);
    a.op(0x4119); a.op(0x63FF);
    a.op(0x7401); a.op(0x6B0F); a.op(0x84B2);
    a.op(0x1000 | loop);
}

enum {
    HIT_ROM0 = 1, HIT_ROM1 = 2, HIT_ROM2 = 3,
    HIT_PAUSE = 4, HIT_RESET = 5, HIT_MUTE = 6
};

struct EmuState {
    const struct cravg_api *api;
    struct UiCtx ui;
    cravg_u8 ram[4096];
    cravg_u8 v[16];
    cravg_u16 I, pc;
    cravg_u16 stack[16];
    cravg_u8 sp, dt, st;
    cravg_u8 fb[64 * 32];
    cravg_u8 keys[16];
    cravg_u32 rng;
    cravg_u64 last_us;
    cravg_u64 acc_us;
    int rom_idx;
    int paused;
    int muted;
    int mx, my;
    int audio_phase;
    char rom_name[48];
    cravg_u8 *ext_rom;
    cravg_u32 ext_len;
};

static void scpy(char *d, int cap, const char *s) {
    int i = 0;
    if (s) while (s[i] && i < cap - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static cravg_u8 emu_rnd(EmuState *e) {
    e->rng = e->rng * 1664525u + 1013904223u;
    return (cravg_u8)(e->rng >> 24);
}

static void emu_reset(EmuState *e) {
    for (int i = 0; i < 4096; i++) e->ram[i] = 0;
    for (int i = 0; i < 80; i++) e->ram[i] = CHIP8_FONT[i];
    for (int i = 0; i < 16; i++) { e->v[i] = 0; e->stack[i] = 0; e->keys[i] = 0; }
    for (int i = 0; i < 64 * 32; i++) e->fb[i] = 0;
    e->I = 0; e->pc = 0x200; e->sp = 0; e->dt = 0; e->st = 0;
    if (e->rom_idx == -1 && e->ext_rom && e->ext_len > 0) {
        cravg_u32 n = e->ext_len > 3584u ? 3584u : e->ext_len;
        for (cravg_u32 i = 0; i < n; i++) e->ram[0x200 + i] = e->ext_rom[i];
    } else if (e->rom_idx == 0) {
        build_rom_pong(e->ram);
        scpy(e->rom_name, sizeof e->rom_name, "Pong (W/S or Up/Down)");
    } else if (e->rom_idx == 1) {
        build_rom_breakout(e->ram);
        scpy(e->rom_name, sizeof e->rom_name, "Breakout (A/D or Left/Right)");
    } else {
        build_rom_demo(e->ram);
        scpy(e->rom_name, sizeof e->rom_name, "CHIP-8 Bouncing Demo");
    }
    e->last_us = e->api->now_us ? e->api->now_us() : (cravg_u64)e->api->now_ms() * 1000ULL;
    e->acc_us = 0;
}

static void emu_step(EmuState *e) {
    if (e->pc >= 4094) { e->pc = 0x200; return; }
    cravg_u16 op = ((cravg_u16)e->ram[e->pc] << 8) | e->ram[e->pc + 1];
    e->pc += 2;
    cravg_u8 x = (op >> 8) & 0xF;
    cravg_u8 y = (op >> 4) & 0xF;
    cravg_u8 n = op & 0xF;
    cravg_u8 kk = op & 0xFF;
    cravg_u16 nnn = op & 0xFFF;

    switch (op & 0xF000) {
        case 0x0000:
            if (op == 0x00E0) { for (int i = 0; i < 64 * 32; i++) e->fb[i] = 0; }
            else if (op == 0x00EE && e->sp > 0) { e->pc = e->stack[--e->sp]; }
            break;
        case 0x1000: e->pc = nnn; break;
        case 0x2000: if (e->sp < 16) { e->stack[e->sp++] = e->pc; e->pc = nnn; } break;
        case 0x3000: if (e->v[x] == kk) e->pc += 2; break;
        case 0x4000: if (e->v[x] != kk) e->pc += 2; break;
        case 0x5000: if (e->v[x] == e->v[y]) e->pc += 2; break;
        case 0x6000: e->v[x] = kk; break;
        case 0x7000: e->v[x] = (cravg_u8)(e->v[x] + kk); break;
        case 0x8000:
            switch (n) {
                case 0x0: e->v[x] = e->v[y]; break;
                case 0x1: e->v[x] |= e->v[y]; break;
                case 0x2: e->v[x] &= e->v[y]; break;
                case 0x3: e->v[x] ^= e->v[y]; break;
                case 0x4: { int s = e->v[x] + e->v[y]; e->v[0xF] = s > 255 ? 1 : 0; e->v[x] = (cravg_u8)s; break; }
                case 0x5: { cravg_u8 f = e->v[x] >= e->v[y] ? 1 : 0; e->v[x] = (cravg_u8)(e->v[x] - e->v[y]); e->v[0xF] = f; break; }
                case 0x6: { cravg_u8 f = e->v[x] & 1; e->v[x] >>= 1; e->v[0xF] = f; break; }
                case 0x7: { cravg_u8 f = e->v[y] >= e->v[x] ? 1 : 0; e->v[x] = (cravg_u8)(e->v[y] - e->v[x]); e->v[0xF] = f; break; }
                case 0xE: { cravg_u8 f = (e->v[x] >> 7) & 1; e->v[x] <<= 1; e->v[0xF] = f; break; }
            }
            break;
        case 0x9000: if (e->v[x] != e->v[y]) e->pc += 2; break;
        case 0xA000: e->I = nnn; break;
        case 0xB000: e->pc = (cravg_u16)(nnn + e->v[0]); break;
        case 0xC000: e->v[x] = emu_rnd(e) & kk; break;
        case 0xD000: {
            e->v[0xF] = 0;
            for (int r = 0; r < n; r++) {
                cravg_u8 bits = e->ram[(e->I + r) & 4095];
                int py = (e->v[y] + r) & 31;
                for (int c = 0; c < 8; c++) {
                    if (bits & (0x80 >> c)) {
                        int px = (e->v[x] + c) & 63;
                        int idx = py * 64 + px;
                        if (e->fb[idx]) e->v[0xF] = 1;
                        e->fb[idx] ^= 1;
                    }
                }
            }
            break;
        }
        case 0xE000:
            if (kk == 0x9E && e->keys[e->v[x] & 0xF]) e->pc += 2;
            else if (kk == 0xA1 && !e->keys[e->v[x] & 0xF]) e->pc += 2;
            break;
        case 0xF000:
            switch (kk) {
                case 0x07: e->v[x] = e->dt; break;
                case 0x0A: {
                    int got = -1;
                    for (int k = 0; k < 16; k++) if (e->keys[k]) { got = k; break; }
                    if (got < 0) e->pc -= 2; else e->v[x] = (cravg_u8)got;
                    break;
                }
                case 0x15: e->dt = e->v[x]; break;
                case 0x18: e->st = e->v[x]; break;
                case 0x1E: e->I = (cravg_u16)((e->I + e->v[x]) & 4095); break;
                case 0x29: e->I = (cravg_u16)((e->v[x] & 0xF) * 5); break;
                case 0x33:
                    e->ram[e->I & 4095] = e->v[x] / 100;
                    e->ram[(e->I + 1) & 4095] = (e->v[x] / 10) % 10;
                    e->ram[(e->I + 2) & 4095] = e->v[x] % 10;
                    break;
                case 0x55: for (int i = 0; i <= x; i++) e->ram[(e->I + i) & 4095] = e->v[i]; break;
                case 0x65: for (int i = 0; i <= x; i++) e->v[i] = e->ram[(e->I + i) & 4095]; break;
            }
            break;
    }
}

static void emu_poll_keys(EmuState *e) {
    if (!e->api->key_down) return;
    for (int k = 0; k < 16; k++) e->keys[k] = (cravg_u8)(e->api->key_down(CHIP8_SC[k]) ? 1 : 0);
    /* Стрелки дублируют W/S/A/D для удобства */
    if (e->api->key_down(0x48)) e->keys[5] = 1; /* Up -> W */
    if (e->api->key_down(0x50)) e->keys[8] = 1; /* Down -> S */
    if (e->api->key_down(0x4B)) e->keys[7] = 1; /* Left -> A */
    if (e->api->key_down(0x4D)) e->keys[9] = 1; /* Right -> D */
}

static void emu_push_beep(EmuState *e) {
    if (e->muted || !e->api->audio_stream_push) return;
    if (e->api->audio_stream_queued && e->api->audio_stream_queued() > 2400) return;
    short pcm[368]; /* ~16.6 мс при 22050 Гц */
    for (int i = 0; i < 368; i++) {
        e->audio_phase = (e->audio_phase + 1) % 50; /* ~441 Гц прямоугольник */
        pcm[i] = (e->audio_phase < 25) ? 7000 : -7000;
    }
    e->api->audio_stream_push(pcm, 368, 22050);
}

static int on_tick(void *st, cravg_u32 dt_ms) {
    EmuState *e = (EmuState *)st;
    (void)dt_ms;
    if (e->paused) return 0;
    emu_poll_keys(e);
    cravg_u64 now = e->api->now_us ? e->api->now_us() : (cravg_u64)e->api->now_ms() * 1000ULL;
    cravg_u64 diff = now - e->last_us;
    e->last_us = now;
    if (diff > 100000ULL) diff = 16667ULL;
    e->acc_us += diff;
    int stepped = 0;
    while (e->acc_us >= 16667ULL && stepped < 4) {
        e->acc_us -= 16667ULL;
        for (int i = 0; i < 10; i++) emu_step(e); /* ~600 Гц CPU */
        if (e->dt > 0) e->dt--;
        if (e->st > 0) { e->st--; emu_push_beep(e); }
        stepped++;
    }
    return stepped > 0 ? 1 : 0;
}

static void on_draw(void *st, int surf, int w, int h) {
    EmuState *e = (EmuState *)st;
    const struct cravg_api *api = e->api;
    int ru = (api->locale_get && api->locale_get()[0] == 'r');
    api->gfx_target(surf);
    api->gfx_fill(0, 0, w, h, 0x10131C, 255);
    ui_begin(&e->ui, api, e->mx, e->my);

    /* Панель инструментов */
    api->gfx_fill(0, 0, w, 34, UI_COL_BAR, 255);
    api->gfx_fill(0, 33, w, 1, UI_COL_BORDER, 255);
    int x = 8;
    ui_tab(&e->ui, x, 5, 58, 24, "Pong", e->rom_idx == 0, HIT_ROM0, 0); x += 62;
    ui_tab(&e->ui, x, 5, 84, 24, "Breakout", e->rom_idx == 1, HIT_ROM1, 0); x += 88;
    ui_tab(&e->ui, x, 5, 58, 24, "Demo", e->rom_idx == 2, HIT_ROM2, 0); x += 66;
    ui_button(&e->ui, x, 5, 68, 24, e->paused ? (ru ? "Старт" : "Play") : (ru ? "Пауза" : "Pause"),
              e->paused ? UI_COL_GREEN : 0x333B52, 0xFFFFFF, HIT_PAUSE, 0); x += 72;
    ui_button(&e->ui, x, 5, 68, 24, ru ? "Сброс" : "Reset", 0x333B52, 0xFFFFFF, HIT_RESET, 0); x += 72;
    ui_button(&e->ui, x, 5, 58, 24, e->muted ? "Mute" : "Snd", e->muted ? UI_COL_RED : 0x246B45, 0xFFFFFF, HIT_MUTE, 0);

    /* Экран CHIP-8 64x32 с идеальным целочисленным масштабированием */
    int av_w = w - 20, av_h = h - 68;
    int sc = av_w / 64;
    if (av_h / 32 < sc) sc = av_h / 32;
    if (sc < 2) sc = 2;
    int dw = 64 * sc, dh = 32 * sc;
    int ox = (w - dw) / 2;
    int oy = 38 + (av_h - dh) / 2;

    api->gfx_fill(ox - 2, oy - 2, dw + 4, dh + 4, 0x2F3C54, 255);
    api->gfx_fill(ox, oy, dw, dh, 0x0A1612, 255);
    for (int py = 0; py < 32; py++) {
        for (int px = 0; px < 64; px++) {
            if (e->fb[py * 64 + px]) {
                api->gfx_fill(ox + px * sc, oy + py * sc, sc, sc, 0x4DF09A, 255);
            }
        }
    }

    /* Нижняя строка */
    api->gfx_fill(0, h - 24, w, 24, UI_COL_BAR, 255);
    api->gfx_fill(0, h - 24, w, 1, UI_COL_BORDER, 255);
    ui_text_fit(api, 10, h - 20, w - 20, e->rom_name, UI_COL_TEXT, 1);
}

static int on_key(void *st, int key, int mods, int base) {
    EmuState *e = (EmuState *)st;
    (void)mods; (void)base;
    if (key == ' ') { e->paused = !e->paused; return 1; }
    if (key == 'r' || key == 'R') { emu_reset(e); return 1; }
    return 0;
}

static int on_mouse(void *st, int ev, int x, int y, int btn, int wheel, int mods) {
    EmuState *e = (EmuState *)st;
    (void)wheel; (void)mods;
    e->mx = x; e->my = y;
    if (ev == CRAVG_MEV_DOWN && btn == 1) {
        int hit = ui_hit_test(&e->ui, x, y, 0);
        if (hit == HIT_ROM0) { e->rom_idx = 0; emu_reset(e); return 1; }
        if (hit == HIT_ROM1) { e->rom_idx = 1; emu_reset(e); return 1; }
        if (hit == HIT_ROM2) { e->rom_idx = 2; emu_reset(e); return 1; }
        if (hit == HIT_PAUSE) { e->paused = !e->paused; return 1; }
        if (hit == HIT_RESET) { emu_reset(e); return 1; }
        if (hit == HIT_MUTE)  { e->muted = !e->muted; return 1; }
    }
    return 0;
}

static void on_close(void *st) {
    EmuState *e = (EmuState *)st;
    if (e->ext_rom) e->api->free(e->ext_rom);
    if (e->api->audio_stop) e->api->audio_stop();
    e->api->free(e);
}

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    if (mode == CRAVG_MODE_CLI) {
        api->puts("CravgCHIP8 Emulator (ABI v2: 60Hz now_us + key_down + PCM audio)\n");
        api->puts("Run in WM: cravgnative /bin/cravgemu.elf [optional /path/game.ch8]\n");
        return 0;
    }
    EmuState *e = (EmuState *)api->calloc(1, sizeof(EmuState));
    if (!e) return -1;
    e->api = api;
    e->rng = 0x1337BEEFu;
    e->mx = -1; e->my = -1;
    e->rom_idx = 0;

    if (args && args[0]) {
        cravg_u32 sz = 0;
        cravg_u8 *buf = api->fs_read_alloc ? api->fs_read_alloc(args, &sz) : nullptr;
        if (!buf && api->iso_read_alloc) buf = api->iso_read_alloc(args, &sz);
        if (buf && sz > 0) {
            e->ext_rom = buf; e->ext_len = sz; e->rom_idx = -1;
            scpy(e->rom_name, sizeof e->rom_name, args);
        } else if (buf) {
            api->free(buf);
        }
    }
    emu_reset(e);

    int ru = (api->locale_get && api->locale_get()[0] == 'r');
    scpy(out->title, sizeof out->title, ru ? "Эмулятор CHIP-8 - CravgEmu" : "CHIP-8 Emulator - CravgEmu");
    scpy(out->class_name, sizeof out->class_name, "cravgemu");
    out->init_w = 540; out->init_h = 340;
    out->min_w = 420;  out->min_h = 260;
    out->state = e;
    out->on_draw = on_draw;
    out->on_tick = on_tick;
    out->on_key = on_key;
    out->on_mouse = on_mouse;
    out->on_close = on_close;
    return 0;
}
