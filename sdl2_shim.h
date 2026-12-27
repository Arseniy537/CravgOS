/* sdl2_shim.h - Прослойка SDL2 (libSDL2-2.0.so.0) и libdl (dlopen/dlsym) для Ring 3 Linux x86_64 ELF64 (CravgOS 0.18.0).
 * Рендерит 2D-окна, примитивы и текстуры прямо поверх фреймбуфера CravgOS (gx_s[0] в пиксельном режиме
 * или headless-буфер в текстовом режиме/тестах), отдаёт события клавиатуры/мыши и PCM-звук через audio_stream_push(). */
#ifndef SDL2_SHIM_H
#define SDL2_SHIM_H

#define LX_SYS_SHIM 500u

/* ID встроенных функций-трамплинов Ring 3 */
enum {
    SHIM_SDL_INIT = 1,
    SHIM_SDL_QUIT = 2,
    SHIM_SDL_GETERROR = 3,
    SHIM_SDL_GETTICKS = 4,
    SHIM_SDL_DELAY = 5,
    SHIM_SDL_CREATEWIN = 6,
    SHIM_SDL_DESTROYWIN = 7,
    SHIM_SDL_SETWINTITLE = 8,
    SHIM_SDL_CREATEREN = 9,
    SHIM_SDL_DESTROYREN = 10,
    SHIM_SDL_SETDRAWCOL = 11,
    SHIM_SDL_SETBLEND = 12,
    SHIM_SDL_RENDERCLEAR = 13,
    SHIM_SDL_RENDERFILLRECT = 14,
    SHIM_SDL_RENDERDRAWRECT = 15,
    SHIM_SDL_RENDERDRAWLINE = 16,
    SHIM_SDL_RENDERDRAWPT = 17,
    SHIM_SDL_RENDERPRESENT = 18,
    SHIM_SDL_CREATETEX = 19,
    SHIM_SDL_DESTROYTEX = 20,
    SHIM_SDL_UPDATETEX = 21,
    SHIM_SDL_RENDERCOPY = 22,
    SHIM_SDL_POLLEVENT = 23,
    SHIM_SDL_OPENAUDIO = 24,
    SHIM_SDL_PAUSEAUDIO = 25,
    SHIM_SDL_QUEUEAUDIO = 26,
    SHIM_SDL_GETQUEUEDAUDIO = 27,
    SHIM_SDL_CLOSEAUDIO = 28,
    SHIM_SDL_GETMOUSESTATE = 29,
    SHIM_SDL_GETTICKS64 = 30,
    SHIM_SDL_GETRELMOUSE = 31,
    SHIM_SDL_SETRELMOUSE = 32,
    SHIM_SDL_SHOWCURSOR = 33,
    SHIM_SDL_GETWINSIZE = 34,
    SHIM_SDL_GL_SETATTR = 35,
    SHIM_SDL_GL_CREATECTX = 36,
    SHIM_SDL_GL_MAKECUR = 37,
    SHIM_SDL_GL_SWAPWIN = 38,
    SHIM_SDL_GL_DELCTX = 39,
    SHIM_SDL_GL_GETPROC = 40,
    SHIM_SDL_GL_SETSWAPINT = 41,
    SHIM_SDL_GL_GETDRAWSIZE = 42,
    SHIM_SDL_GETDISPMODE = 43,
    SHIM_SDL_GETVERSION = 44,
    SHIM_DLOPEN = 80,
    SHIM_DLSYM = 81,
    SHIM_DLCLOSE = 82,
    SHIM_DLERROR = 83
};

#define SDL_MAX_TEX 16
#define SDL_EVQ_CAP 32

struct r3_sdl_ev {
    u8 raw[56];
};

struct r3_sdl_tex {
    int used;
    int w, h;
    u32 *px;
};

struct r3_sdl_state {
    int inited;
    int win_open;
    int ren_open;
    int win_w, win_h;
    int win_x, win_y;
    char title[64];
    u32 *fb;               /* win_w * win_h ARGB32 */
    u8  dr, dg, db, da;
    int blend;
    u32 start_ms;
    u32 frames_presented;
    int audio_open;
    int audio_paused;
    int audio_rate;
    int audio_ch;
    u32 audio_queued_bytes;
    int quit_sent;
    int last_mx, last_my, last_mb;
    int rel_mode, rel_dx, rel_dy;
    int gl_swap_interval;
    u32 ev_h, ev_t;
    struct r3_sdl_ev evq[SDL_EVQ_CAP];
    struct r3_sdl_tex tex[SDL_MAX_TEX];
};

static void r3_sdl_free(struct r3_sdl_state *st) {
    if (!st) return;
    if (st->fb) { kfree(st->fb); st->fb = 0; }
    for (int i = 0; i < SDL_MAX_TEX; i++) {
        if (st->tex[i].px) { kfree(st->tex[i].px); st->tex[i].px = 0; }
        st->tex[i].used = 0;
    }
    st->win_open = 0; st->ren_open = 0; st->audio_open = 0;
}

static inline void sdl_put_px(struct r3_sdl_state *st, int x, int y, u32 rgb, u8 a) {
    if (!st || !st->fb || x < 0 || y < 0 || x >= st->win_w || y >= st->win_h) return;
    u32 *dst = &st->fb[y * st->win_w + x];
    if (!st->blend || a == 255) { *dst = 0xFF000000u | (rgb & 0xFFFFFFu); return; }
    if (a == 0) return;
    u32 bg = *dst;
    u32 ia = 255u - a;
    u32 r = (((rgb >> 16) & 0xFFu) * a + ((bg >> 16) & 0xFFu) * ia) / 255u;
    u32 g = (((rgb >> 8)  & 0xFFu) * a + ((bg >> 8)  & 0xFFu) * ia) / 255u;
    u32 b = ((rgb         & 0xFFu) * a + (bg         & 0xFFu) * ia) / 255u;
    *dst = 0xFF000000u | (r << 16) | (g << 8) | b;
}

static void sdl_fill_rect_raw(struct r3_sdl_state *st, int x, int y, int w, int h) {
    if (!st || !st->fb || w <= 0 || h <= 0) return;
    int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
    int x1 = x + w; if (x1 > st->win_w) x1 = st->win_w;
    int y1 = y + h; if (y1 > st->win_h) y1 = st->win_h;
    u32 col = ((u32)st->dr << 16) | ((u32)st->dg << 8) | (u32)st->db;
    if (!st->blend || st->da == 255) {
        u32 v = 0xFF000000u | col;
        for (int yy = y0; yy < y1; yy++) {
            u32 *row = &st->fb[yy * st->win_w];
            for (int xx = x0; xx < x1; xx++) row[xx] = v;
        }
    } else {
        for (int yy = y0; yy < y1; yy++)
            for (int xx = x0; xx < x1; xx++) sdl_put_px(st, xx, yy, col, st->da);
    }
}

static void sdl_present_hw(struct r3_sdl_state *st) {
    if (!st || !st->fb) return;
    st->frames_presented++;
#if defined(GFX_H) && !defined(RING3_NO_HW)
    if (!gx_ok || !gx_s[0].used || !gx_s[0].px) return;
    int w = st->win_w, h = st->win_h;
    int wx = st->win_x, wy = st->win_y;
    if (wx < 4) wx = 4;
    if (wy < 28) wy = 28;
    if (wx + w > gx_w - 4) wx = (gx_w - w) / 2;
    if (wy + h > gx_h - 4) wy = (gx_h - h) / 2;
    if (wx < 0) wx = 0;
    if (wy < 26) wy = 26;
    st->win_x = wx; st->win_y = wy;

    int prev_t = gx_tgt;
    gx_target(0);
    gx_clip(0, 0, gx_w, gx_h);
    /* Рамка и заголовок окна SDL2 поверх фреймбуфера */
    gx_fill(wx - 2, wy - 24, w + 4, h + 26, 0x2a5caa, 255);
    gx_fill(wx - 1, wy - 23, w + 2, 22, 0x1b3b70, 255);
    gx_text(wx + 6, wy - 20, st->title, r3_slen(st->title), 0xFFFFFF, 1);
    /* Кнопка закрытия [X] */
    gx_fill(wx + w - 20, wy - 20, 18, 16, 0xB91C1C, 255);
    gx_text(wx + w - 15, wy - 20, "X", 1, 0xFFFFFF, 1);

    /* Копируем ARGB32 пиксели в backbuffer gx_s[0] */
    int cw = w; if (wx + cw > gx_w) cw = gx_w - wx;
    int ch = h; if (wy + ch > gx_h) ch = gx_h - wy;
    for (int yy = 0; yy < ch; yy++) {
        u32 *dst = &gx_s[0].px[(wy + yy) * gx_w + wx];
        const u32 *src = &st->fb[yy * w];
        for (int xx = 0; xx < cw; xx++) dst[xx] = src[xx];
    }
    /* Рисуем лёгкий курсор поверх окна, чтобы в WM было видно кнопку [X] и прицел */
    if (gx_mx >= wx - 2 && gx_mx < wx + cw + 2 && gx_my >= wy - 24 && gx_my < wy + ch + 2) {
        static const char *const cur[10] = { "X","XX","X.X","X..X","X...X","X....X","X..XXX","X.X","XX","X" };
        for (int cy = 0; cy < 10; cy++) {
            for (int cx = 0; cur[cy][cx]; cx++) {
                int px = gx_mx + cx, py = gx_my + cy;
                if (px >= wx - 2 && px < wx + cw + 2 && py >= wy - 24 && py < wy + ch + 2 && px >= 0 && py >= 0 && px < gx_w && py < gx_h) {
                    gx_s[0].px[py * gx_w + px] = (cur[cy][cx] == 'X') ? 0xFF000000u : 0xFFFFFFFFu;
                }
            }
        }
    }
    gx_flip(wx - 2, wy - 24, wx + cw + 2, wy + ch + 2);
    gx_target(prev_t);
#endif
}

/* Преобразование кода клавиши CravgOS в SDL_Keycode */
static u32 sdl_map_key(int k) {
    if (k == 27) return 27u;                 /* SDLK_ESCAPE */
    if (k == 10 || k == 13) return 13u;      /* SDLK_RETURN */
    if (k == 32) return 32u;                 /* SDLK_SPACE */
    if (k == 8)  return 8u;                  /* SDLK_BACKSPACE */
    if (k == 9)  return 9u;                  /* SDLK_TAB */
    if (k >= 32 && k < 127) return (u32)k;
#ifndef RING3_NO_HW
    if (k == K_LEFT)  return 0x40000050u;    /* SDLK_LEFT */
    if (k == K_RIGHT) return 0x4000004Fu;    /* SDLK_RIGHT */
    if (k == K_UP)    return 0x40000052u;    /* SDLK_UP */
    if (k == K_DOWN)  return 0x40000051u;    /* SDLK_DOWN */
#endif
    return (u32)k;
}

/* Прототипы OpenGL шима (gl_shim.h) и динамического линкера (ring3.h) */
static u32       r3_gl_lookup_id(const char *sym);
static void      r3_gl_init(struct r3_gl_state *gl, int w, int h);
static void      r3_gl_free(struct r3_gl_state *gl);
static long long r3_gl_handle_shim(struct r3_proc *pr, u32 sid, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6, u64 rsp_va);
static long long r3_dyn_dlopen(struct r3_proc *pr, const char *name);
static u64       r3_dyn_dlsym(struct r3_proc *pr, long long handle, const char *sym);
static u64       r3_dyn_resolve_sym(struct r3_proc *pr, const char *name);

static u32 r3_shim_lookup_id(const char *sym) {
    if (!sym) return 0;
    u32 gid = r3_gl_lookup_id(sym);
    if (gid) return gid;
    if (r3_streq(sym, "SDL_Init") || r3_streq(sym, "SDL_InitSubSystem")) return SHIM_SDL_INIT;
    if (r3_streq(sym, "SDL_Quit") || r3_streq(sym, "SDL_QuitSubSystem")) return SHIM_SDL_QUIT;
    if (r3_streq(sym, "SDL_GetError"))           return SHIM_SDL_GETERROR;
    if (r3_streq(sym, "SDL_GetTicks"))           return SHIM_SDL_GETTICKS;
    if (r3_streq(sym, "SDL_GetTicks64"))         return SHIM_SDL_GETTICKS64;
    if (r3_streq(sym, "SDL_Delay"))              return SHIM_SDL_DELAY;
    if (r3_streq(sym, "SDL_CreateWindow"))       return SHIM_SDL_CREATEWIN;
    if (r3_streq(sym, "SDL_DestroyWindow"))      return SHIM_SDL_DESTROYWIN;
    if (r3_streq(sym, "SDL_SetWindowTitle"))     return SHIM_SDL_SETWINTITLE;
    if (r3_streq(sym, "SDL_GetWindowSize"))      return SHIM_SDL_GETWINSIZE;
    if (r3_streq(sym, "SDL_CreateRenderer"))     return SHIM_SDL_CREATEREN;
    if (r3_streq(sym, "SDL_DestroyRenderer"))    return SHIM_SDL_DESTROYREN;
    if (r3_streq(sym, "SDL_SetRenderDrawColor")) return SHIM_SDL_SETDRAWCOL;
    if (r3_streq(sym, "SDL_SetRenderDrawBlendMode")) return SHIM_SDL_SETBLEND;
    if (r3_streq(sym, "SDL_RenderClear"))        return SHIM_SDL_RENDERCLEAR;
    if (r3_streq(sym, "SDL_RenderFillRect"))     return SHIM_SDL_RENDERFILLRECT;
    if (r3_streq(sym, "SDL_RenderDrawRect"))     return SHIM_SDL_RENDERDRAWRECT;
    if (r3_streq(sym, "SDL_RenderDrawLine"))     return SHIM_SDL_RENDERDRAWLINE;
    if (r3_streq(sym, "SDL_RenderDrawPoint"))    return SHIM_SDL_RENDERDRAWPT;
    if (r3_streq(sym, "SDL_RenderPresent"))      return SHIM_SDL_RENDERPRESENT;
    if (r3_streq(sym, "SDL_CreateTexture"))      return SHIM_SDL_CREATETEX;
    if (r3_streq(sym, "SDL_DestroyTexture"))     return SHIM_SDL_DESTROYTEX;
    if (r3_streq(sym, "SDL_UpdateTexture"))      return SHIM_SDL_UPDATETEX;
    if (r3_streq(sym, "SDL_RenderCopy"))         return SHIM_SDL_RENDERCOPY;
    if (r3_streq(sym, "SDL_PollEvent"))          return SHIM_SDL_POLLEVENT;
    if (r3_streq(sym, "SDL_OpenAudioDevice"))    return SHIM_SDL_OPENAUDIO;
    if (r3_streq(sym, "SDL_PauseAudioDevice"))   return SHIM_SDL_PAUSEAUDIO;
    if (r3_streq(sym, "SDL_QueueAudio"))         return SHIM_SDL_QUEUEAUDIO;
    if (r3_streq(sym, "SDL_GetQueuedAudioSize")) return SHIM_SDL_GETQUEUEDAUDIO;
    if (r3_streq(sym, "SDL_CloseAudioDevice"))   return SHIM_SDL_CLOSEAUDIO;
    if (r3_streq(sym, "SDL_GetMouseState"))      return SHIM_SDL_GETMOUSESTATE;
    if (r3_streq(sym, "SDL_GetRelativeMouseState")) return SHIM_SDL_GETRELMOUSE;
    if (r3_streq(sym, "SDL_SetRelativeMouseMode"))  return SHIM_SDL_SETRELMOUSE;
    if (r3_streq(sym, "SDL_ShowCursor"))         return SHIM_SDL_SHOWCURSOR;
    if (r3_streq(sym, "SDL_GL_SetAttribute"))    return SHIM_SDL_GL_SETATTR;
    if (r3_streq(sym, "SDL_GL_CreateContext"))   return SHIM_SDL_GL_CREATECTX;
    if (r3_streq(sym, "SDL_GL_MakeCurrent"))     return SHIM_SDL_GL_MAKECUR;
    if (r3_streq(sym, "SDL_GL_SwapWindow"))      return SHIM_SDL_GL_SWAPWIN;
    if (r3_streq(sym, "SDL_GL_DeleteContext"))   return SHIM_SDL_GL_DELCTX;
    if (r3_streq(sym, "SDL_GL_GetProcAddress"))  return SHIM_SDL_GL_GETPROC;
    if (r3_streq(sym, "SDL_GL_SetSwapInterval")) return SHIM_SDL_GL_SETSWAPINT;
    if (r3_streq(sym, "SDL_GL_GetDrawableSize")) return SHIM_SDL_GL_GETDRAWSIZE;
    if (r3_streq(sym, "SDL_GetCurrentDisplayMode") || r3_streq(sym, "SDL_GetDesktopDisplayMode")) return SHIM_SDL_GETDISPMODE;
    if (r3_streq(sym, "SDL_GetVersion"))         return SHIM_SDL_GETVERSION;
    if (r3_streq(sym, "dlopen"))                 return SHIM_DLOPEN;
    if (r3_streq(sym, "dlsym"))                  return SHIM_DLSYM;
    if (r3_streq(sym, "dlclose"))                return SHIM_DLCLOSE;
    if (r3_streq(sym, "dlerror"))                return SHIM_DLERROR;
    return 0;
}

static void sdl_ev_push(struct r3_sdl_state *st, const u8 ev[56]) {
    if (!st || (st->ev_t - st->ev_h) >= SDL_EVQ_CAP) return;
    struct r3_sdl_ev *slot = &st->evq[st->ev_t & (SDL_EVQ_CAP - 1u)];
    for (int i = 0; i < 56; i++) slot->raw[i] = ev[i];
    st->ev_t++;
}

/* Полный дренаж контроллера PS/2 (все накопившиеся байты клавиатуры и мыши за один вызов, без 4-кадрового лага!) */
static void sdl_pump_hw(struct r3_sdl_state *st) {
#ifndef RING3_NO_HW
    if (!st) return;
    u32 ts = (u32)(r3_now_ms_hw() - (u64)st->start_ms);
    for (int guard = 0; guard < 256 && (inb(0x64) & 1); guard++) {
        int k = key_poll();
        if (k >= 0) {
            u8 ev[56]; for (int i = 0; i < 56; i++) ev[i] = 0;
            if (k == 27) {
                *(u32 *)(ev + 0) = 0x100u; /* SDL_QUIT */
            } else {
                *(u32 *)(ev + 0) = 0x300u; /* SDL_KEYDOWN */
                *(u32 *)(ev + 4) = ts;
                *(u32 *)(ev + 8) = 1u;
                ev[12] = 1;                /* SDL_PRESSED */
                *(u32 *)(ev + 20) = sdl_map_key(k);
            }
            sdl_ev_push(st, ev);
        }
    }
#ifdef GFX_H
    if (gx_ok) {
        int rx = gx_mx - st->win_x, ry = gx_my - st->win_y;
        int cur_mb = gx_mb;
        int diff = cur_mb ^ st->last_mb;
        if ((cur_mb & 1) && !(st->last_mb & 1) &&
            gx_mx >= st->win_x + st->win_w - 20 && gx_mx <= st->win_x + st->win_w &&
            gx_my >= st->win_y - 22 && gx_my <= st->win_y) {
            u8 ev[56]; for (int i = 0; i < 56; i++) ev[i] = 0;
            *(u32 *)(ev + 0) = 0x100u; /* клик по [X] -> SDL_QUIT */
            sdl_ev_push(st, ev);
        }
        if (rx != st->last_mx || ry != st->last_my) {
            int dx = rx - st->last_mx, dy = ry - st->last_my;
            st->last_mx = rx; st->last_my = ry;
            st->rel_dx += dx; st->rel_dy += dy;
            u8 ev[56]; for (int i = 0; i < 56; i++) ev[i] = 0;
            *(u32 *)(ev + 0)  = 0x400u; /* SDL_MOUSEMOTION */
            *(u32 *)(ev + 4)  = ts;
            *(u32 *)(ev + 8)  = 1u;
            *(u32 *)(ev + 16) = (u32)cur_mb;
            *(int *)(ev + 20) = rx; *(int *)(ev + 24) = ry;
            *(int *)(ev + 28) = dx; *(int *)(ev + 32) = dy;
            sdl_ev_push(st, ev);
        }
        if (diff) {
            for (int b = 0; b < 3; b++) {
                if (!(diff & (1 << b))) continue;
                int down = (cur_mb & (1 << b)) ? 1 : 0;
                u8 ev[56]; for (int i = 0; i < 56; i++) ev[i] = 0;
                *(u32 *)(ev + 0) = down ? 0x401u : 0x402u; /* SDL_MOUSEBUTTONDOWN / UP */
                *(u32 *)(ev + 4) = ts;
                *(u32 *)(ev + 8) = 1u;
                ev[16] = (u8)(b == 0 ? 1 : (b == 1 ? 3 : 2)); /* SDL_BUTTON_LEFT=1, MIDDLE=2, RIGHT=3 */
                ev[17] = (u8)down;
                ev[18] = 1;
                *(int *)(ev + 20) = rx; *(int *)(ev + 24) = ry;
                sdl_ev_push(st, ev);
            }
            st->last_mb = cur_mb;
        }
        if (gx_wheel != 0) {
            int wh = gx_wheel; gx_wheel = 0;
            u8 ev[56]; for (int i = 0; i < 56; i++) ev[i] = 0;
            *(u32 *)(ev + 0)  = 0x403u; /* SDL_MOUSEWHEEL */
            *(u32 *)(ev + 4)  = ts;
            *(u32 *)(ev + 8)  = 1u;
            *(int *)(ev + 16) = 0;
            *(int *)(ev + 20) = wh;
            sdl_ev_push(st, ev);
        }
    }
#endif
#else
    (void)st;
#endif
}

static long long r3_handle_shim(struct r3_proc *pr, u32 sid, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6, u64 rsp_va) {
    struct r3_sdl_state *st = pr->sdl;
    if (!st) return -1;
    if (sid >= 100u) {
#ifndef RING3_NO_HW
        r3_fxsave(r3_shim_fx); /* захватываем XMM0..XMM7 (float/double аргументы OpenGL) */
#endif
        return r3_gl_handle_shim(pr, sid, a1, a2, a3, a4, a5, a6, rsp_va);
    }
    (void)a6; (void)rsp_va;

    switch (sid) {
        case SHIM_DLOPEN: {
            char nm[128];
            if (!a1) return 1; /* RTLD_DEFAULT */
            if (r3_copy_str_from_user(pr, nm, sizeof nm, a1) < 0) return 0;
            return r3_dyn_dlopen(pr, nm);
        }
        case SHIM_DLSYM: {
            char nm[128];
            if (r3_copy_str_from_user(pr, nm, sizeof nm, a2) < 0) return 0;
            return (long long)r3_dyn_dlsym(pr, (long long)a1, nm);
        }
        case SHIM_DLCLOSE: return 0;
        case SHIM_DLERROR: return 0;

        case SHIM_SDL_INIT:
            st->inited = 1;
            st->start_ms = (u32)r3_now_ms_hw();
            st->da = 255;
            return 0;
        case SHIM_SDL_QUIT:
            r3_sdl_free(st);
            st->inited = 0;
            return 0;
        case SHIM_SDL_GETERROR:
            return 0;
        case SHIM_SDL_GETTICKS:
        case SHIM_SDL_GETTICKS64:
            return (long long)(r3_now_ms_hw() - (u64)st->start_ms);
        case SHIM_SDL_DELAY: {
#ifndef RING3_NO_HW
            u64 dl = r3_now_ms_hw() + a1;
            while (r3_now_ms_hw() < dl) {
                sdl_pump_hw(st);
#ifdef AUDIO_H
                audio_pump();
#endif
                __asm__ volatile("pause");
            }
#else
            delay_ms((u32)a1);
#endif
            return 0;
        }
        case SHIM_SDL_CREATEWIN: {
            /* SDL_CreateWindow(title=a1, x=a2, y=a3, w=a4, h=a5, flags=a6) */
            int w = (int)a4, h = (int)a5;
            if (w < 16) w = 320;
            if (w > 1024) w = 1024;
            if (h < 16) h = 200;
            if (h > 720) h = 720;
            if (st->fb) kfree(st->fb);
            st->fb = (u32 *)kcalloc((u64)w * (u64)h, 4u);
            if (!st->fb) return 0;
            st->win_w = w; st->win_h = h;
#if defined(GFX_H) && !defined(RING3_NO_HW)
            st->win_x = gx_ok ? (gx_w - w) / 2 : 0;
            st->win_y = gx_ok ? (gx_h - h) / 2 : 0;
#else
            st->win_x = 0; st->win_y = 0;
#endif
            if (!a1 || r3_copy_str_from_user(pr, st->title, sizeof st->title, a1) < 0)
                r3_scpy(st->title, sizeof st->title, "SDL2 Window");
            st->win_open = 1;
            return 0x5D100001LL;
        }
        case SHIM_SDL_DESTROYWIN:
            if (st->fb) { kfree(st->fb); st->fb = 0; }
            st->win_open = 0;
            return 0;
        case SHIM_SDL_SETWINTITLE:
            if (a2) r3_copy_str_from_user(pr, st->title, sizeof st->title, a2);
            return 0;
        case SHIM_SDL_CREATEREN:
            if (!st->win_open) return 0;
            st->ren_open = 1;
            return 0x5D100002LL;
        case SHIM_SDL_DESTROYREN:
            st->ren_open = 0;
            return 0;
        case SHIM_SDL_SETDRAWCOL:
            st->dr = (u8)a2; st->dg = (u8)a3; st->db = (u8)a4; st->da = (u8)a5;
            return 0;
        case SHIM_SDL_SETBLEND:
            st->blend = (int)a2;
            return 0;
        case SHIM_SDL_RENDERCLEAR:
            sdl_fill_rect_raw(st, 0, 0, st->win_w, st->win_h);
            return 0;
        case SHIM_SDL_RENDERFILLRECT: {
            if (!a2) { sdl_fill_rect_raw(st, 0, 0, st->win_w, st->win_h); return 0; }
            int r[4];
            if (r3_copy_from_user(pr, r, a2, 16) < 0) return -1;
            sdl_fill_rect_raw(st, r[0], r[1], r[2], r[3]);
            return 0;
        }
        case SHIM_SDL_RENDERDRAWRECT: {
            int r[4];
            if (!a2 || r3_copy_from_user(pr, r, a2, 16) < 0) return -1;
            sdl_fill_rect_raw(st, r[0], r[1], r[2], 1);
            sdl_fill_rect_raw(st, r[0], r[1] + r[3] - 1, r[2], 1);
            sdl_fill_rect_raw(st, r[0], r[1], 1, r[3]);
            sdl_fill_rect_raw(st, r[0] + r[2] - 1, r[1], 1, r[3]);
            return 0;
        }
        case SHIM_SDL_RENDERDRAWLINE: {
            int x0 = (int)a2, y0 = (int)a3, x1 = (int)a4, y1 = (int)a5;
            int dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
            int dy = -(y1 > y0 ? y1 - y0 : y0 - y1), sy = y0 < y1 ? 1 : -1;
            int err = dx + dy;
            u32 col = ((u32)st->dr << 16) | ((u32)st->dg << 8) | (u32)st->db;
            for (int guard = 0; guard < 4096; guard++) {
                sdl_put_px(st, x0, y0, col, st->da);
                if (x0 == x1 && y0 == y1) break;
                int e2 = 2 * err;
                if (e2 >= dy) { err += dy; x0 += sx; }
                if (e2 <= dx) { err += dx; y0 += sy; }
            }
            return 0;
        }
        case SHIM_SDL_RENDERDRAWPT: {
            u32 col = ((u32)st->dr << 16) | ((u32)st->dg << 8) | (u32)st->db;
            sdl_put_px(st, (int)a2, (int)a3, col, st->da);
            return 0;
        }
        case SHIM_SDL_RENDERPRESENT:
            sdl_present_hw(st);
            return 0;
        case SHIM_SDL_CREATETEX: {
            int w = (int)a4, h = (int)a5;
            if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return 0;
            for (int i = 0; i < SDL_MAX_TEX; i++) {
                if (!st->tex[i].used) {
                    st->tex[i].px = (u32 *)kcalloc((u64)w * (u64)h, 4u);
                    if (!st->tex[i].px) return 0;
                    st->tex[i].used = 1; st->tex[i].w = w; st->tex[i].h = h;
                    return 0x5D200000LL + i;
                }
            }
            return 0;
        }
        case SHIM_SDL_DESTROYTEX: {
            int idx = (int)(a1 - 0x5D200000LL);
            if (idx >= 0 && idx < SDL_MAX_TEX && st->tex[idx].used) {
                if (st->tex[idx].px) kfree(st->tex[idx].px);
                st->tex[idx].px = 0; st->tex[idx].used = 0;
            }
            return 0;
        }
        case SHIM_SDL_UPDATETEX: {
            int idx = (int)(a1 - 0x5D200000LL);
            if (idx < 0 || idx >= SDL_MAX_TEX || !st->tex[idx].used || !a3) return -1;
            struct r3_sdl_tex *tx = &st->tex[idx];
            int rx = 0, ry = 0, rw = tx->w, rh = tx->h;
            if (a2) {
                int r[4];
                if (r3_copy_from_user(pr, r, a2, 16) < 0) return -1;
                rx = r[0]; ry = r[1]; rw = r[2]; rh = r[3];
            }
            int pitch = (int)a4;
            if (pitch <= 0) pitch = rw * 4;
            for (int y = 0; y < rh && ry + y < tx->h; y++) {
                if (ry + y < 0) continue;
                int cp = rw; if (rx + cp > tx->w) cp = tx->w - rx;
                if (cp > 0 && rx >= 0) {
                    r3_copy_from_user(pr, &tx->px[(ry + y) * tx->w + rx], a3 + (u64)y * (u64)pitch, (u64)cp * 4ULL);
                }
            }
            return 0;
        }
        case SHIM_SDL_RENDERCOPY: {
            int idx = (int)(a2 - 0x5D200000LL);
            if (idx < 0 || idx >= SDL_MAX_TEX || !st->tex[idx].used || !st->fb) return -1;
            struct r3_sdl_tex *tx = &st->tex[idx];
            int sx = 0, sy = 0, sw = tx->w, sh = tx->h;
            int dx = 0, dy = 0, dw = st->win_w, dh = st->win_h;
            if (a3) { int sr[4]; if (r3_copy_from_user(pr, sr, a3, 16) == 0) { sx = sr[0]; sy = sr[1]; sw = sr[2]; sh = sr[3]; } }
            if (a4) { int dr[4]; if (r3_copy_from_user(pr, dr, a4, 16) == 0) { dx = dr[0]; dy = dr[1]; dw = dr[2]; dh = dr[3]; } }
            if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0) return 0;
            for (int y = 0; y < dh; y++) {
                int ty = sy + (y * sh) / dh;
                if (ty < 0 || ty >= tx->h) continue;
                for (int x = 0; x < dw; x++) {
                    int txp = sx + (x * sw) / dw;
                    if (txp < 0 || txp >= tx->w) continue;
                    u32 px = tx->px[ty * tx->w + txp];
                    u8 al = (u8)(px >> 24);
                    sdl_put_px(st, dx + x, dy + y, px & 0xFFFFFFu, al ? al : 255u);
                }
            }
            return 0;
        }
        case SHIM_SDL_POLLEVENT: {
            if (!a1) return 0;
            sdl_pump_hw(st);
            if (st->ev_h == st->ev_t) return 0;
            struct r3_sdl_ev *ev = &st->evq[st->ev_h & (SDL_EVQ_CAP - 1u)];
            st->ev_h++;
            r3_copy_to_user(pr, a1, ev->raw, 56);
            return 1;
        }
        case SHIM_SDL_GETMOUSESTATE: {
            sdl_pump_hw(st);
            int rx = st->last_mx, ry = st->last_my;
            if (a1) r3_copy_to_user(pr, a1, &rx, 4);
            if (a2) r3_copy_to_user(pr, a2, &ry, 4);
            return st->last_mb;
        }
        case SHIM_SDL_GETRELMOUSE: {
            sdl_pump_hw(st);
            int dx = st->rel_dx, dy = st->rel_dy;
            st->rel_dx = 0; st->rel_dy = 0;
            if (a1) r3_copy_to_user(pr, a1, &dx, 4);
            if (a2) r3_copy_to_user(pr, a2, &dy, 4);
            return st->last_mb;
        }
        case SHIM_SDL_SETRELMOUSE:
            st->rel_mode = (int)a1;
            return 0;
        case SHIM_SDL_SHOWCURSOR:
            return 1;
        case SHIM_SDL_GETWINSIZE:
        case SHIM_SDL_GL_GETDRAWSIZE:
            if (a2) r3_copy_to_user(pr, a2, &st->win_w, 4);
            if (a3) r3_copy_to_user(pr, a3, &st->win_h, 4);
            return 0;
        case SHIM_SDL_GL_SETATTR:
            return 0;
        case SHIM_SDL_GL_CREATECTX:
            if (!st->win_open || !pr->gl) return 0;
            r3_gl_init(pr->gl, st->win_w, st->win_h);
            return 0x5D300001LL;
        case SHIM_SDL_GL_MAKECUR:
            return 0;
        case SHIM_SDL_GL_SWAPWIN:
            sdl_present_hw(st);
            return 0;
        case SHIM_SDL_GL_DELCTX:
            if (pr->gl) r3_gl_free(pr->gl);
            return 0;
        case SHIM_SDL_GL_GETPROC: {
            char nm[128];
            if (!a1 || r3_copy_str_from_user(pr, nm, sizeof nm, a1) < 0) return 0;
            return (long long)r3_dyn_resolve_sym(pr, nm);
        }
        case SHIM_SDL_GL_SETSWAPINT:
            st->gl_swap_interval = (int)a1;
            return 0;
        case SHIM_SDL_GETDISPMODE: {
            if (!a2) return -1;
            u32 dm[6] = { 0x16362004u, 1024u, 768u, 60u, 0u, 0u };
#if defined(GFX_H) && !defined(RING3_NO_HW)
            if (gx_ok) { dm[1] = (u32)gx_w; dm[2] = (u32)gx_h; }
#endif
            r3_copy_to_user(pr, a2, dm, sizeof dm);
            return 0;
        }
        case SHIM_SDL_GETVERSION: {
            u8 v[3] = { 2, 28, 5 };
            if (a1) r3_copy_to_user(pr, a1, v, 3);
            return 0;
        }
        case SHIM_SDL_OPENAUDIO: {
            /* desired = SDL_AudioSpec* at a3: offset 0 = int freq, offset 4 = u16 format, offset 6 = u8 channels */
            st->audio_rate = 22050; st->audio_ch = 1;
            if (a3) {
                u8 spec[32];
                if (r3_copy_from_user(pr, spec, a3, 16) == 0) {
                    int fq = *(int *)(spec + 0);
                    if (fq >= 8000 && fq <= 48000) st->audio_rate = fq;
                    if (spec[6] == 2) st->audio_ch = 2;
                    if (a4) r3_copy_to_user(pr, a4, spec, 16);
                }
            }
            st->audio_open = 1; st->audio_paused = 1; st->audio_queued_bytes = 0;
            return 2; /* SDL_AudioDeviceID */
        }
        case SHIM_SDL_PAUSEAUDIO:
            st->audio_paused = (int)a2;
            return 0;
        case SHIM_SDL_QUEUEAUDIO: {
            /* SDL_QueueAudio(dev=a1, data=a2, len_bytes=a3) — 16-bit signed PCM */
            if (!st->audio_open || !a2 || a3 == 0) return -1;
            u32 nb = (u32)a3;
            if (nb > 8192u) nb = 8192u;
            static short sdl_pcm_tmp[4096] XBSS;
            if (r3_copy_from_user(pr, sdl_pcm_tmp, a2, nb) < 0) return -1;
            int samples = (int)(nb / 2u);
            if (st->audio_ch == 2) {
                samples /= 2;
                for (int i = 0; i < samples; i++) sdl_pcm_tmp[i] = (short)(((int)sdl_pcm_tmp[i * 2] + (int)sdl_pcm_tmp[i * 2 + 1]) / 2);
            }
            st->audio_queued_bytes += nb;
#if defined(AUDIO_H) && !defined(RING3_NO_HW)
            audio_stream_push(sdl_pcm_tmp, samples, st->audio_rate);
#endif
            return 0;
        }
        case SHIM_SDL_GETQUEUEDAUDIO:
#if defined(AUDIO_H) && !defined(RING3_NO_HW)
            return (long long)(audio_stream_queued() * 2);
#else
            return (long long)st->audio_queued_bytes;
#endif
        case SHIM_SDL_CLOSEAUDIO:
            st->audio_open = 0;
            return 0;
        default:
            return -LX_ENOSYS;
    }
}

#endif
