/* gl_shim.h - Программный растеризатор OpenGL 1.x/2.x (libGL.so.1) для Ring 3 Linux x86_64 ELF64 (CravgOS 0.19.0).
 * Работает полностью в целой 64-битной арифметике (Q16.16 fixed-point, без SSE/FPU в ядре -mgeneral-regs-only):
 *  - Декодирует аргументы float/double из XMM0..XMM7 (захваченных через FXSAVE на входе в syscall трамплина)
 *  - Матрицы GL_PROJECTION / GL_MODELVIEW (glOrtho, glTranslatef, glScalef, glRotatef, Push/Pop)
 *  - Immediate-режим (glBegin/glEnd: QUADS, TRIANGLES, TRIANGLE_STRIP, TRIANGLE_FAN, LINES, LINE_STRIP, LINE_LOOP, POINTS)
 *  - Vertex Arrays и базовые VBO (glVertexPointer, glTexCoordPointer, glColorPointer, glDrawArrays, glDrawElements)
 *  - 2D-текстуры RGBA/RGB/ALPHA (glGenTextures, glBindTexture, glTexImage2D, glTexSubImage2D) + альфа-блендинг + Gouraud
 *  - Вся память (состояние, текстуры, VBO) выделяется в kheap и освобождается в r3_vmm_destroy() с 0 утечек. */
#ifndef GL_SHIM_H
#define GL_SHIM_H

/* OpenGL константы */
#define GL_POINTS             0x0000u
#define GL_LINES              0x0001u
#define GL_LINE_LOOP          0x0002u
#define GL_LINE_STRIP         0x0003u
#define GL_TRIANGLES          0x0004u
#define GL_TRIANGLE_STRIP     0x0005u
#define GL_TRIANGLE_FAN       0x0006u
#define GL_QUADS              0x0007u

#define GL_DEPTH_TEST         0x0B71u
#define GL_BLEND              0x0BE2u
#define GL_SCISSOR_TEST       0x0C11u
#define GL_TEXTURE_2D         0x0DE1u

#define GL_ZERO               0u
#define GL_ONE                1u
#define GL_SRC_ALPHA          0x0302u
#define GL_ONE_MINUS_SRC_ALPHA 0x0303u

#define GL_MODELVIEW          0x1700u
#define GL_PROJECTION         0x1701u

#define GL_BYTE               0x1400u
#define GL_UNSIGNED_BYTE      0x1401u
#define GL_SHORT              0x1402u
#define GL_UNSIGNED_SHORT     0x1403u
#define GL_INT                0x1404u
#define GL_UNSIGNED_INT       0x1405u
#define GL_FLOAT              0x1406u

#define GL_RGB                0x1907u
#define GL_RGBA               0x1908u
#define GL_ALPHA              0x1906u
#define GL_RED                0x1903u
#define GL_BGRA               0x80E1u

#define GL_VERTEX_ARRAY       0x8074u
#define GL_COLOR_ARRAY        0x8076u
#define GL_TEXTURE_COORD_ARRAY 0x8078u

#define GL_ARRAY_BUFFER         0x8892u
#define GL_ELEMENT_ARRAY_BUFFER 0x8893u

#define GL_COLOR_BUFFER_BIT   0x4000u
#define GL_VENDOR             0x1F00u
#define GL_RENDERER           0x1F01u
#define GL_VERSION            0x1F02u
#define GL_EXTENSIONS         0x1F03u

/* Shim IDs (диапазон 100..179) */
enum {
    SHIM_GL_VIEWPORT = 100,
    SHIM_GL_SCISSOR = 101,
    SHIM_GL_ENABLE = 102,
    SHIM_GL_DISABLE = 103,
    SHIM_GL_BLENDFUNC = 104,
    SHIM_GL_CLEARCOLOR = 105,
    SHIM_GL_CLEAR = 106,
    SHIM_GL_MATRIXMODE = 107,
    SHIM_GL_LOADIDENTITY = 108,
    SHIM_GL_PUSHMATRIX = 109,
    SHIM_GL_POPMATRIX = 110,
    SHIM_GL_ORTHO = 111,
    SHIM_GL_TRANSLATEF = 112,
    SHIM_GL_SCALEF = 113,
    SHIM_GL_ROTATEF = 114,
    SHIM_GL_BEGIN = 115,
    SHIM_GL_END = 116,
    SHIM_GL_COLOR3F = 117,
    SHIM_GL_COLOR4F = 118,
    SHIM_GL_COLOR3UB = 119,
    SHIM_GL_COLOR4UB = 120,
    SHIM_GL_TEXCOORD2F = 121,
    SHIM_GL_VERTEX2F = 122,
    SHIM_GL_VERTEX2I = 123,
    SHIM_GL_VERTEX3F = 124,
    SHIM_GL_GENTEXTURES = 125,
    SHIM_GL_DELETETEXTURES = 126,
    SHIM_GL_BINDTEXTURE = 127,
    SHIM_GL_TEXIMAGE2D = 128,
    SHIM_GL_TEXSUBIMAGE2D = 129,
    SHIM_GL_TEXPARAMETERI = 130,
    SHIM_GL_ENABLECLIENTSTATE = 131,
    SHIM_GL_DISABLECLIENTSTATE = 132,
    SHIM_GL_VERTEXPOINTER = 133,
    SHIM_GL_TEXCOORDPOINTER = 134,
    SHIM_GL_COLORPOINTER = 135,
    SHIM_GL_DRAWARRAYS = 136,
    SHIM_GL_DRAWELEMENTS = 137,
    SHIM_GL_GENBUFFERS = 138,
    SHIM_GL_DELETEBUFFERS = 139,
    SHIM_GL_BINDBUFFER = 140,
    SHIM_GL_BUFFERDATA = 141,
    SHIM_GL_BUFFERSUBDATA = 142,
    SHIM_GL_GETSTRING = 143,
    SHIM_GL_GETINTEGERV = 144,
    SHIM_GL_GETERROR = 145,
    SHIM_GL_LINEWIDTH = 146,
    SHIM_GL_POINTSIZE = 147,
    SHIM_GL_FLUSH = 148,
    SHIM_GL_NOOP = 149
};

#define GL_MAX_TEX  32
#define GL_MAX_VBO  16
#define GL_MAX_VBUF 64
#define GL_FX_ONE   65536LL

struct r3_gl_vtx {
    long long x, y, z;   /* Q16.16 */
    long long u, v;      /* Q16.16 */
    u8 r, g, b, a;
};

struct r3_gl_tex {
    int used;
    int w, h;
    u32 *px;             /* ARGB32 (A<<24 | R<<16 | G<<8 | B) */
};

struct r3_gl_vbo {
    int used;
    u32 size;
    u8 *data;
};

struct r3_gl_state {
    int ctx_active;
    int vp_x, vp_y, vp_w, vp_h;
    int sc_en, sc_x, sc_y, sc_w, sc_h;
    int blend_en, tex2d_en, depth_en;
    u32 blend_src, blend_dst;
    u32 clear_rgb;
    u8  clear_a;
    int line_w;
    int point_sz;

    int mat_mode;        /* 0 = MODELVIEW, 1 = PROJECTION */
    long long mv_stk[8][16];
    int mv_top;
    long long pr_stk[4][16];
    int pr_top;

    int in_begin;
    u32 prim_mode;
    int vcnt;
    u8  cur_r, cur_g, cur_b, cur_a;
    long long cur_u, cur_v;
    struct r3_gl_vtx vbuf[GL_MAX_VBUF];

    int va_pos_en, va_tex_en, va_col_en;
    u64 va_pos_ptr, va_tex_ptr, va_col_ptr;
    int va_pos_sz, va_pos_type, va_pos_stride;
    int va_tex_sz, va_tex_type, va_tex_stride;
    int va_col_sz, va_col_type, va_col_stride;

    u32 bound_tex;
    u32 bound_vbo, bound_ebo;
    struct r3_gl_tex tex[GL_MAX_TEX];
    struct r3_gl_vbo vbo[GL_MAX_VBO];

    u32 draw_calls;
    u32 tris_drawn;
    u32 quads_drawn;
};

/* r3_shim_fx[512] определён в ring3.h (XBSS, aligned(16)) для захвата XMM0..XMM7 через FXSAVE */
static inline u32 r3_shim_xmm_u32(int idx) {
    if (idx < 0 || idx > 7) return 0;
    return *(const u32 *)(r3_shim_fx + 160 + idx * 16);
}
static inline u64 r3_shim_xmm_u64(int idx) {
    if (idx < 0 || idx > 7) return 0;
    return *(const u64 *)(r3_shim_fx + 160 + idx * 16);
}

/* Целочисленное декодирование IEEE-754 float (binary32) -> Q16.16 fixed-point */
static long long gl_f32_to_fx16(u32 bits) {
    u32 exp = (bits >> 23) & 0xFFu;
    u32 man = bits & 0x7FFFFFu;
    if (exp == 0 || exp == 0xFFu) return 0;
    int shift = (int)exp - 127 - 7;
    u64 sig = (1ULL << 23) | (u64)man;
    long long v;
    if (shift >= 0) {
        if (shift > 30) v = (1LL << 46);
        else v = (long long)(sig << shift);
    } else {
        int rs = -shift;
        v = (rs >= 63) ? 0 : (long long)(sig >> rs);
    }
    return (bits & 0x80000000u) ? -v : v;
}

/* Целочисленное декодирование IEEE-754 double (binary64) -> Q16.16 fixed-point */
static long long gl_f64_to_fx16(u64 bits) {
    u32 exp = (u32)((bits >> 52) & 0x7FFu);
    u64 man = bits & 0x000FFFFFFFFFFFFFULL;
    if (exp == 0 || exp == 0x7FFu) return 0;
    int shift = (int)exp - 1023 - 36;
    u64 sig = (1ULL << 52) | man;
    long long v;
    if (shift >= 0) {
        if (shift > 10) v = (1LL << 46);
        else v = (long long)(sig << shift);
    } else {
        int rs = -shift;
        v = (rs >= 63) ? 0 : (long long)(sig >> rs);
    }
    return (bits & (1ULL << 63)) ? -v : v;
}

static inline u8 gl_fx16_to_u8(long long fx) {
    if (fx <= 0) return 0;
    if (fx >= GL_FX_ONE) return 255;
    return (u8)((fx * 255LL + 32768LL) >> 16);
}

static inline long long gl_fx_mul(long long a, long long b) {
    return (a * b) >> 16;
}

static inline long long gl_fx_div(long long a, long long b) {
    if (b == 0) return 0;
    return (a << 16) / b;
}

/* Быстрый целочисленный sin(deg) в Q16.16 (аппроксимация Бхаскары, точность ~0.16%) */
static long long gl_sin_deg_fx(long long deg_fx) {
    long long d = deg_fx % (360LL * GL_FX_ONE);
    if (d < 0) d += 360LL * GL_FX_ONE;
    int neg = 0;
    if (d >= 180LL * GL_FX_ONE) { d -= 180LL * GL_FX_ONE; neg = 1; }
    long long x = d >> 8;                 /* 0..180*256 */
    long long p = x * (180LL * 256LL - x);
    long long num = 4LL * p;
    long long den = 40500LL * 65536LL - p;
    long long r = den ? ((num << 16) / den) : 0;
    return neg ? -r : r;
}
static long long gl_cos_deg_fx(long long deg_fx) {
    return gl_sin_deg_fx(deg_fx + 90LL * GL_FX_ONE);
}

static void gl_mat_ident(long long m[16]) {
    for (int i = 0; i < 16; i++) m[i] = 0;
    m[0] = m[5] = m[10] = m[15] = GL_FX_ONE;
}

/* Column-major OpenGL 4x4 умножение: dst = a * b */
static void gl_mat_mul(long long dst[16], const long long a[16], const long long b[16]) {
    long long t[16];
    for (int c = 0; c < 4; c++) {
        for (int r = 0; r < 4; r++) {
            long long s = 0;
            for (int k = 0; k < 4; k++) s += gl_fx_mul(a[k * 4 + r], b[c * 4 + k]);
            t[c * 4 + r] = s;
        }
    }
    for (int i = 0; i < 16; i++) dst[i] = t[i];
}

static long long *gl_cur_mat(struct r3_gl_state *gl) {
    return gl->mat_mode ? gl->pr_stk[gl->pr_top] : gl->mv_stk[gl->mv_top];
}

static void r3_gl_init(struct r3_gl_state *gl, int w, int h) {
    if (!gl) return;
    gl->ctx_active = 1;
    gl->vp_x = 0; gl->vp_y = 0;
    gl->vp_w = w > 0 ? w : 640;
    gl->vp_h = h > 0 ? h : 480;
    gl->sc_en = 0;
    gl->blend_en = 0; gl->tex2d_en = 0; gl->depth_en = 0;
    gl->blend_src = GL_SRC_ALPHA; gl->blend_dst = GL_ONE_MINUS_SRC_ALPHA;
    gl->clear_rgb = 0; gl->clear_a = 255;
    gl->line_w = 1; gl->point_sz = 1;
    gl->mat_mode = 0;
    gl->mv_top = 0; gl->pr_top = 0;
    gl_mat_ident(gl->mv_stk[0]);
    gl_mat_ident(gl->pr_stk[0]);
    gl->cur_r = 255; gl->cur_g = 255; gl->cur_b = 255; gl->cur_a = 255;
    gl->cur_u = 0; gl->cur_v = 0;
    gl->in_begin = 0; gl->vcnt = 0;
}

static void r3_gl_free(struct r3_gl_state *gl) {
    if (!gl) return;
    for (int i = 0; i < GL_MAX_TEX; i++) {
        if (gl->tex[i].px) { kfree(gl->tex[i].px); gl->tex[i].px = 0; }
        gl->tex[i].used = 0;
    }
    for (int i = 0; i < GL_MAX_VBO; i++) {
        if (gl->vbo[i].data) { kfree(gl->vbo[i].data); gl->vbo[i].data = 0; }
        gl->vbo[i].used = 0;
    }
    gl->ctx_active = 0;
}

/* Вывод пикселя с учётом viewport/scissor и GL_BLEND */
static inline void gl_plot_px(struct r3_sdl_state *sdl, struct r3_gl_state *gl, int x, int y, u8 r, u8 g, u8 b, u8 a) {
    if (!sdl || !sdl->fb || x < 0 || y < 0 || x >= sdl->win_w || y >= sdl->win_h) return;
    if (x < gl->vp_x || x >= gl->vp_x + gl->vp_w || y < gl->vp_y || y >= gl->vp_y + gl->vp_h) return;
    if (gl->sc_en) {
        int sy = sdl->win_h - 1 - y; /* scissor задаётся от нижнего левого угла */
        if (x < gl->sc_x || x >= gl->sc_x + gl->sc_w || sy < gl->sc_y || sy >= gl->sc_y + gl->sc_h) return;
    }
    u32 *dst = &sdl->fb[y * sdl->win_w + x];
    if (!gl->blend_en || (a == 255 && gl->blend_dst == GL_ONE_MINUS_SRC_ALPHA)) {
        *dst = 0xFF000000u | ((u32)r << 16) | ((u32)g << 8) | (u32)b;
        return;
    }
    if (a == 0) return;
    u32 bg = *dst;
    u32 br = (bg >> 16) & 0xFFu, bgc = (bg >> 8) & 0xFFu, bb = bg & 0xFFu;
    u32 or_, og_, ob_;
    if (gl->blend_dst == GL_ONE) {
        or_ = br + ((u32)r * a) / 255u; if (or_ > 255u) or_ = 255u;
        og_ = bgc + ((u32)g * a) / 255u; if (og_ > 255u) og_ = 255u;
        ob_ = bb + ((u32)b * a) / 255u; if (ob_ > 255u) ob_ = 255u;
    } else {
        u32 ia = 255u - a;
        or_ = ((u32)r * a + br * ia) / 255u;
        og_ = ((u32)g * a + bgc * ia) / 255u;
        ob_ = ((u32)b * a + bb * ia) / 255u;
    }
    *dst = 0xFF000000u | (or_ << 16) | (og_ << 8) | ob_;
}

/* Преобразование вершины через MVP (Proj * ModelView) в экранные координаты (целые пиксели * 16 субпикс или Q0) */
struct gl_svtx {
    int sx, sy;
    long long u, v;
    u8 r, g, b, a;
};

static void gl_xform_vtx(struct r3_sdl_state *sdl, struct r3_gl_state *gl, const long long mvp[16], const struct r3_gl_vtx *in, struct gl_svtx *out) {
    long long cx = gl_fx_mul(mvp[0], in->x) + gl_fx_mul(mvp[4], in->y) + gl_fx_mul(mvp[8],  in->z) + mvp[12];
    long long cy = gl_fx_mul(mvp[1], in->x) + gl_fx_mul(mvp[5], in->y) + gl_fx_mul(mvp[9],  in->z) + mvp[13];
    long long cw = gl_fx_mul(mvp[3], in->x) + gl_fx_mul(mvp[7], in->y) + gl_fx_mul(mvp[11], in->z) + mvp[15];
    if (cw != GL_FX_ONE && cw != 0) {
        cx = gl_fx_div(cx, cw);
        cy = gl_fx_div(cy, cw);
    }
    /* NDC [-1..+1] -> экранные координаты (Y инвертирован: OpenGL +1 = верх, framebuffer 0 = верх) */
    long long half_w = (long long)gl->vp_w;
    long long half_h = (long long)gl->vp_h;
    int px = gl->vp_x + (int)(((cx + GL_FX_ONE) * half_w) >> 17);
    int py = (sdl->win_h - gl->vp_y - gl->vp_h) + (int)(((GL_FX_ONE - cy) * half_h) >> 17);
    out->sx = px; out->sy = py;
    out->u = in->u; out->v = in->v;
    out->r = in->r; out->g = in->g; out->b = in->b; out->a = in->a;
}

static inline long long gl_edge_fn(int ax, int ay, int bx, int by, int px, int py) {
    return (long long)(px - ax) * (long long)(by - ay) - (long long)(py - ay) * (long long)(bx - ax);
}

static void gl_draw_tri(struct r3_sdl_state *sdl, struct r3_gl_state *gl, const struct gl_svtx *a, const struct gl_svtx *b, const struct gl_svtx *c) {
    if (!sdl || !sdl->fb) return;
    long long area = gl_edge_fn(a->sx, a->sy, b->sx, b->sy, c->sx, c->sy);
    if (area == 0) return;
    struct gl_svtx v0 = *a, v1 = *b, v2 = *c;
    if (area < 0) { struct gl_svtx t = v1; v1 = v2; v2 = t; area = -area; }

    int x0 = v0.sx; if (v1.sx < x0) x0 = v1.sx; if (v2.sx < x0) x0 = v2.sx;
    int y0 = v0.sy; if (v1.sy < y0) y0 = v1.sy; if (v2.sy < y0) y0 = v2.sy;
    int x1 = v0.sx; if (v1.sx > x1) x1 = v1.sx; if (v2.sx > x1) x1 = v2.sx;
    int y1 = v0.sy; if (v1.sy > y1) y1 = v1.sy; if (v2.sy > y1) y1 = v2.sy;

    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= sdl->win_w) x1 = sdl->win_w - 1;
    if (y1 >= sdl->win_h) y1 = sdl->win_h - 1;
    if (x0 > x1 || y0 > y1) return;

    struct r3_gl_tex *tx = 0;
    if (gl->tex2d_en && gl->bound_tex >= 1 && gl->bound_tex <= GL_MAX_TEX) {
        struct r3_gl_tex *cand = &gl->tex[gl->bound_tex - 1];
        if (cand->used && cand->px && cand->w > 0 && cand->h > 0) tx = cand;
    }

    int flat_col = (v0.r == v1.r && v1.r == v2.r && v0.g == v1.g && v1.g == v2.g &&
                    v0.b == v1.b && v1.b == v2.b && v0.a == v1.a && v1.a == v2.a);

    for (int py = y0; py <= y1; py++) {
        for (int px = x0; px <= x1; px++) {
            long long w0 = gl_edge_fn(v1.sx, v1.sy, v2.sx, v2.sy, px, py);
            long long w1 = gl_edge_fn(v2.sx, v2.sy, v0.sx, v0.sy, px, py);
            long long w2 = gl_edge_fn(v0.sx, v0.sy, v1.sx, v1.sy, px, py);
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;

            u32 cr, cg, cb, ca;
            if (flat_col) {
                cr = v0.r; cg = v0.g; cb = v0.b; ca = v0.a;
            } else {
                cr = (u32)((w0 * v0.r + w1 * v1.r + w2 * v2.r) / area);
                cg = (u32)((w0 * v0.g + w1 * v1.g + w2 * v2.g) / area);
                cb = (u32)((w0 * v0.b + w1 * v1.b + w2 * v2.b) / area);
                ca = (u32)((w0 * v0.a + w1 * v1.a + w2 * v2.a) / area);
            }
            if (tx) {
                long long u = (w0 * v0.u + w1 * v1.u + w2 * v2.u) / area;
                long long v = (w0 * v0.v + w1 * v1.v + w2 * v2.v) / area;
                int tu = (int)((u * (long long)tx->w) >> 16);
                int tv = (int)((v * (long long)tx->h) >> 16);
                if (tu < 0) tu = 0; else if (tu >= tx->w) tu = tx->w - 1;
                if (tv < 0) tv = 0; else if (tv >= tx->h) tv = tx->h - 1;
                u32 tp = tx->px[tv * tx->w + tu];
                u32 ta = (tp >> 24) & 0xFFu;
                u32 tr = (tp >> 16) & 0xFFu;
                u32 tg = (tp >> 8)  & 0xFFu;
                u32 tb = tp & 0xFFu;
                cr = (cr * tr) / 255u;
                cg = (cg * tg) / 255u;
                cb = (cb * tb) / 255u;
                ca = (ca * ta) / 255u;
            }
            gl_plot_px(sdl, gl, px, py, (u8)cr, (u8)cg, (u8)cb, (u8)ca);
        }
    }
    gl->tris_drawn++;
}

static void gl_draw_line_2d(struct r3_sdl_state *sdl, struct r3_gl_state *gl, const struct gl_svtx *a, const struct gl_svtx *b) {
    int x0 = a->sx, y0 = a->sy, x1 = b->sx, y1 = b->sy;
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    int half = gl->line_w > 1 ? gl->line_w / 2 : 0;
    for (int step = 0; step < 4096; step++) {
        if (half == 0) {
            gl_plot_px(sdl, gl, x0, y0, a->r, a->g, a->b, a->a);
        } else {
            for (int oy = -half; oy <= half; oy++)
                for (int ox = -half; ox <= half; ox++)
                    gl_plot_px(sdl, gl, x0 + ox, y0 + oy, a->r, a->g, a->b, a->a);
        }
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void gl_flush_prims(struct r3_sdl_state *sdl, struct r3_gl_state *gl, u32 mode, const struct r3_gl_vtx *vs, int n) {
    if (!sdl || !sdl->fb || n <= 0) return;
    long long mvp[16];
    gl_mat_mul(mvp, gl->pr_stk[gl->pr_top], gl->mv_stk[gl->mv_top]);
    gl->draw_calls++;

    if (mode == GL_POINTS) {
        int r = gl->point_sz > 1 ? gl->point_sz / 2 : 0;
        for (int i = 0; i < n; i++) {
            struct gl_svtx sv;
            gl_xform_vtx(sdl, gl, mvp, &vs[i], &sv);
            for (int oy = -r; oy <= r; oy++)
                for (int ox = -r; ox <= r; ox++)
                    gl_plot_px(sdl, gl, sv.sx + ox, sv.sy + oy, sv.r, sv.g, sv.b, sv.a);
        }
    } else if (mode == GL_LINES) {
        for (int i = 0; i + 1 < n; i += 2) {
            struct gl_svtx a, b;
            gl_xform_vtx(sdl, gl, mvp, &vs[i], &a);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 1], &b);
            gl_draw_line_2d(sdl, gl, &a, &b);
        }
    } else if (mode == GL_LINE_STRIP || mode == GL_LINE_LOOP) {
        for (int i = 0; i + 1 < n; i++) {
            struct gl_svtx a, b;
            gl_xform_vtx(sdl, gl, mvp, &vs[i], &a);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 1], &b);
            gl_draw_line_2d(sdl, gl, &a, &b);
        }
        if (mode == GL_LINE_LOOP && n >= 2) {
            struct gl_svtx a, b;
            gl_xform_vtx(sdl, gl, mvp, &vs[n - 1], &a);
            gl_xform_vtx(sdl, gl, mvp, &vs[0], &b);
            gl_draw_line_2d(sdl, gl, &a, &b);
        }
    } else if (mode == GL_TRIANGLES) {
        for (int i = 0; i + 2 < n; i += 3) {
            struct gl_svtx a, b, c;
            gl_xform_vtx(sdl, gl, mvp, &vs[i], &a);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 1], &b);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 2], &c);
            gl_draw_tri(sdl, gl, &a, &b, &c);
        }
    } else if (mode == GL_TRIANGLE_STRIP) {
        for (int i = 0; i + 2 < n; i++) {
            struct gl_svtx a, b, c;
            gl_xform_vtx(sdl, gl, mvp, &vs[i], &a);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 1], &b);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 2], &c);
            gl_draw_tri(sdl, gl, &a, &b, &c);
        }
    } else if (mode == GL_TRIANGLE_FAN) {
        if (n >= 3) {
            struct gl_svtx v0;
            gl_xform_vtx(sdl, gl, mvp, &vs[0], &v0);
            for (int i = 1; i + 1 < n; i++) {
                struct gl_svtx b, c;
                gl_xform_vtx(sdl, gl, mvp, &vs[i], &b);
                gl_xform_vtx(sdl, gl, mvp, &vs[i + 1], &c);
                gl_draw_tri(sdl, gl, &v0, &b, &c);
            }
        }
    } else if (mode == GL_QUADS) {
        for (int i = 0; i + 3 < n; i += 4) {
            struct gl_svtx a, b, c, d;
            gl_xform_vtx(sdl, gl, mvp, &vs[i], &a);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 1], &b);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 2], &c);
            gl_xform_vtx(sdl, gl, mvp, &vs[i + 3], &d);
            gl_draw_tri(sdl, gl, &a, &b, &c);
            gl_draw_tri(sdl, gl, &a, &c, &d);
            gl->quads_drawn++;
        }
    }
}

/* Чтение вершины #idx из клиентского vertex array (или VBO) */
static int gl_fetch_va_bytes(struct r3_proc *pr, struct r3_gl_state *gl, u64 ptr, u32 off, void *dst, u32 len) {
    if (gl->bound_vbo >= 1 && gl->bound_vbo <= GL_MAX_VBO && ptr < 0x100000ULL) {
        struct r3_gl_vbo *vb = &gl->vbo[gl->bound_vbo - 1];
        if (!vb->used || !vb->data || ptr + off + len > vb->size) return -1;
        const u8 *s = vb->data + ptr + off;
        for (u32 i = 0; i < len; i++) ((u8 *)dst)[i] = s[i];
        return 0;
    }
    return r3_copy_from_user(pr, dst, ptr + off, len);
}

static void gl_read_va_vtx(struct r3_proc *pr, struct r3_gl_state *gl, u32 idx, struct r3_gl_vtx *out) {
    out->x = 0; out->y = 0; out->z = 0;
    out->u = gl->cur_u; out->v = gl->cur_v;
    out->r = gl->cur_r; out->g = gl->cur_g; out->b = gl->cur_b; out->a = gl->cur_a;
    if (gl->va_pos_en && gl->va_pos_sz >= 2) {
        int elem_sz = (gl->va_pos_type == GL_SHORT) ? 2 : 4;
        u32 stride = gl->va_pos_stride ? (u32)gl->va_pos_stride : (u32)(gl->va_pos_sz * elem_sz);
        u32 raw[4] = {0, 0, 0, 0};
        if (gl_fetch_va_bytes(pr, gl, gl->va_pos_ptr, idx * stride, raw, (u32)(gl->va_pos_sz * elem_sz)) == 0) {
            if (gl->va_pos_type == GL_FLOAT) {
                out->x = gl_f32_to_fx16(raw[0]);
                out->y = gl_f32_to_fx16(raw[1]);
                if (gl->va_pos_sz >= 3) out->z = gl_f32_to_fx16(raw[2]);
            } else if (gl->va_pos_type == GL_INT) {
                out->x = (long long)(int)raw[0] << 16;
                out->y = (long long)(int)raw[1] << 16;
                if (gl->va_pos_sz >= 3) out->z = (long long)(int)raw[2] << 16;
            }
        }
    }
    if (gl->va_tex_en && gl->va_tex_sz >= 2) {
        u32 stride = gl->va_tex_stride ? (u32)gl->va_tex_stride : (u32)(gl->va_tex_sz * 4);
        u32 raw[2] = {0, 0};
        if (gl_fetch_va_bytes(pr, gl, gl->va_tex_ptr, idx * stride, raw, 8) == 0) {
            out->u = gl_f32_to_fx16(raw[0]);
            out->v = gl_f32_to_fx16(raw[1]);
        }
    }
    if (gl->va_col_en && gl->va_col_sz >= 3) {
        if (gl->va_col_type == GL_UNSIGNED_BYTE) {
            u32 stride = gl->va_col_stride ? (u32)gl->va_col_stride : (u32)gl->va_col_sz;
            u8 c[4] = {255, 255, 255, 255};
            if (gl_fetch_va_bytes(pr, gl, gl->va_col_ptr, idx * stride, c, (u32)gl->va_col_sz) == 0) {
                out->r = c[0]; out->g = c[1]; out->b = c[2];
                out->a = (gl->va_col_sz >= 4) ? c[3] : 255;
            }
        } else if (gl->va_col_type == GL_FLOAT) {
            u32 stride = gl->va_col_stride ? (u32)gl->va_col_stride : (u32)(gl->va_col_sz * 4);
            u32 c[4] = {0, 0, 0, 0x3F800000u};
            if (gl_fetch_va_bytes(pr, gl, gl->va_col_ptr, idx * stride, c, (u32)(gl->va_col_sz * 4)) == 0) {
                out->r = gl_fx16_to_u8(gl_f32_to_fx16(c[0]));
                out->g = gl_fx16_to_u8(gl_f32_to_fx16(c[1]));
                out->b = gl_fx16_to_u8(gl_f32_to_fx16(c[2]));
                out->a = (gl->va_col_sz >= 4) ? gl_fx16_to_u8(gl_f32_to_fx16(c[3])) : 255;
            }
        }
    }
}

static u32 r3_gl_lookup_id(const char *sym) {
    if (!sym || sym[0] != 'g' || sym[1] != 'l') return 0;
    if (r3_streq(sym, "glViewport"))            return SHIM_GL_VIEWPORT;
    if (r3_streq(sym, "glScissor"))             return SHIM_GL_SCISSOR;
    if (r3_streq(sym, "glEnable"))              return SHIM_GL_ENABLE;
    if (r3_streq(sym, "glDisable"))             return SHIM_GL_DISABLE;
    if (r3_streq(sym, "glBlendFunc") || r3_streq(sym, "glBlendFuncSeparate")) return SHIM_GL_BLENDFUNC;
    if (r3_streq(sym, "glClearColor"))          return SHIM_GL_CLEARCOLOR;
    if (r3_streq(sym, "glClear"))               return SHIM_GL_CLEAR;
    if (r3_streq(sym, "glMatrixMode"))          return SHIM_GL_MATRIXMODE;
    if (r3_streq(sym, "glLoadIdentity"))        return SHIM_GL_LOADIDENTITY;
    if (r3_streq(sym, "glPushMatrix"))          return SHIM_GL_PUSHMATRIX;
    if (r3_streq(sym, "glPopMatrix"))           return SHIM_GL_POPMATRIX;
    if (r3_streq(sym, "glOrtho"))               return SHIM_GL_ORTHO;
    if (r3_streq(sym, "glTranslatef"))          return SHIM_GL_TRANSLATEF;
    if (r3_streq(sym, "glScalef"))              return SHIM_GL_SCALEF;
    if (r3_streq(sym, "glRotatef"))             return SHIM_GL_ROTATEF;
    if (r3_streq(sym, "glBegin"))               return SHIM_GL_BEGIN;
    if (r3_streq(sym, "glEnd"))                 return SHIM_GL_END;
    if (r3_streq(sym, "glColor3f"))             return SHIM_GL_COLOR3F;
    if (r3_streq(sym, "glColor4f"))             return SHIM_GL_COLOR4F;
    if (r3_streq(sym, "glColor3ub"))            return SHIM_GL_COLOR3UB;
    if (r3_streq(sym, "glColor4ub"))            return SHIM_GL_COLOR4UB;
    if (r3_streq(sym, "glTexCoord2f"))          return SHIM_GL_TEXCOORD2F;
    if (r3_streq(sym, "glVertex2f"))            return SHIM_GL_VERTEX2F;
    if (r3_streq(sym, "glVertex2i"))            return SHIM_GL_VERTEX2I;
    if (r3_streq(sym, "glVertex3f"))            return SHIM_GL_VERTEX3F;
    if (r3_streq(sym, "glGenTextures"))         return SHIM_GL_GENTEXTURES;
    if (r3_streq(sym, "glDeleteTextures"))      return SHIM_GL_DELETETEXTURES;
    if (r3_streq(sym, "glBindTexture"))         return SHIM_GL_BINDTEXTURE;
    if (r3_streq(sym, "glTexImage2D"))          return SHIM_GL_TEXIMAGE2D;
    if (r3_streq(sym, "glTexSubImage2D"))       return SHIM_GL_TEXSUBIMAGE2D;
    if (r3_streq(sym, "glTexParameteri") || r3_streq(sym, "glTexParameterf")) return SHIM_GL_TEXPARAMETERI;
    if (r3_streq(sym, "glEnableClientState"))   return SHIM_GL_ENABLECLIENTSTATE;
    if (r3_streq(sym, "glDisableClientState"))  return SHIM_GL_DISABLECLIENTSTATE;
    if (r3_streq(sym, "glVertexPointer"))       return SHIM_GL_VERTEXPOINTER;
    if (r3_streq(sym, "glTexCoordPointer"))     return SHIM_GL_TEXCOORDPOINTER;
    if (r3_streq(sym, "glColorPointer"))        return SHIM_GL_COLORPOINTER;
    if (r3_streq(sym, "glDrawArrays"))          return SHIM_GL_DRAWARRAYS;
    if (r3_streq(sym, "glDrawElements"))        return SHIM_GL_DRAWELEMENTS;
    if (r3_streq(sym, "glGenBuffers"))          return SHIM_GL_GENBUFFERS;
    if (r3_streq(sym, "glDeleteBuffers"))       return SHIM_GL_DELETEBUFFERS;
    if (r3_streq(sym, "glBindBuffer"))          return SHIM_GL_BINDBUFFER;
    if (r3_streq(sym, "glBufferData"))          return SHIM_GL_BUFFERDATA;
    if (r3_streq(sym, "glBufferSubData"))       return SHIM_GL_BUFFERSUBDATA;
    if (r3_streq(sym, "glGetString"))           return SHIM_GL_GETSTRING;
    if (r3_streq(sym, "glGetIntegerv"))         return SHIM_GL_GETINTEGERV;
    if (r3_streq(sym, "glGetError"))            return SHIM_GL_GETERROR;
    if (r3_streq(sym, "glLineWidth"))           return SHIM_GL_LINEWIDTH;
    if (r3_streq(sym, "glPointSize"))           return SHIM_GL_POINTSIZE;
    if (r3_streq(sym, "glFlush") || r3_streq(sym, "glFinish")) return SHIM_GL_FLUSH;
    if (r3_streq(sym, "glActiveTexture") || r3_streq(sym, "glDepthMask") ||
        r3_streq(sym, "glAlphaFunc") || r3_streq(sym, "glPixelStorei") ||
        r3_streq(sym, "glHint") || r3_streq(sym, "glCullFace")) return SHIM_GL_NOOP;
    return 0;
}

static long long r3_gl_handle_shim(struct r3_proc *pr, u32 sid, u64 a1, u64 a2, u64 a3, u64 a4, u64 a5, u64 a6, u64 rsp_va) {
    struct r3_gl_state *gl = pr->gl;
    struct r3_sdl_state *sdl = pr->sdl;
    if (!gl || !sdl) return -LX_ENOMEM;
    if (!gl->ctx_active) r3_gl_init(gl, sdl->win_w, sdl->win_h);

    switch (sid) {
        case SHIM_GL_VIEWPORT:
            gl->vp_x = (int)a1; gl->vp_y = (int)a2;
            gl->vp_w = (int)a3 > 0 ? (int)a3 : 1;
            gl->vp_h = (int)a4 > 0 ? (int)a4 : 1;
            return 0;
        case SHIM_GL_SCISSOR:
            gl->sc_x = (int)a1; gl->sc_y = (int)a2;
            gl->sc_w = (int)a3; gl->sc_h = (int)a4;
            return 0;
        case SHIM_GL_ENABLE:
            if ((u32)a1 == GL_BLEND) gl->blend_en = 1;
            else if ((u32)a1 == GL_TEXTURE_2D) gl->tex2d_en = 1;
            else if ((u32)a1 == GL_SCISSOR_TEST) gl->sc_en = 1;
            else if ((u32)a1 == GL_DEPTH_TEST) gl->depth_en = 1;
            return 0;
        case SHIM_GL_DISABLE:
            if ((u32)a1 == GL_BLEND) gl->blend_en = 0;
            else if ((u32)a1 == GL_TEXTURE_2D) gl->tex2d_en = 0;
            else if ((u32)a1 == GL_SCISSOR_TEST) gl->sc_en = 0;
            else if ((u32)a1 == GL_DEPTH_TEST) gl->depth_en = 0;
            return 0;
        case SHIM_GL_BLENDFUNC:
            gl->blend_src = (u32)a1;
            gl->blend_dst = (u32)a2;
            return 0;
        case SHIM_GL_CLEARCOLOR: {
            u8 r = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(0)));
            u8 g = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(1)));
            u8 b = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(2)));
            u8 a = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(3)));
            gl->clear_rgb = ((u32)r << 16) | ((u32)g << 8) | (u32)b;
            gl->clear_a = a;
            return 0;
        }
        case SHIM_GL_CLEAR: {
            if ((a1 & GL_COLOR_BUFFER_BIT) && sdl->fb) {
                u32 v = 0xFF000000u | (gl->clear_rgb & 0xFFFFFFu);
                int n = sdl->win_w * sdl->win_h;
                for (int i = 0; i < n; i++) sdl->fb[i] = v;
            }
            return 0;
        }
        case SHIM_GL_MATRIXMODE:
            gl->mat_mode = ((u32)a1 == GL_PROJECTION) ? 1 : 0;
            return 0;
        case SHIM_GL_LOADIDENTITY:
            gl_mat_ident(gl_cur_mat(gl));
            return 0;
        case SHIM_GL_PUSHMATRIX:
            if (gl->mat_mode == 0 && gl->mv_top < 7) {
                for (int i = 0; i < 16; i++) gl->mv_stk[gl->mv_top + 1][i] = gl->mv_stk[gl->mv_top][i];
                gl->mv_top++;
            } else if (gl->mat_mode == 1 && gl->pr_top < 3) {
                for (int i = 0; i < 16; i++) gl->pr_stk[gl->pr_top + 1][i] = gl->pr_stk[gl->pr_top][i];
                gl->pr_top++;
            }
            return 0;
        case SHIM_GL_POPMATRIX:
            if (gl->mat_mode == 0 && gl->mv_top > 0) gl->mv_top--;
            else if (gl->mat_mode == 1 && gl->pr_top > 0) gl->pr_top--;
            return 0;
        case SHIM_GL_ORTHO: {
            /* glOrtho(double left, right, bottom, top, zNear, zFar) -> XMM0..XMM5 */
            long long l = gl_f64_to_fx16(r3_shim_xmm_u64(0));
            long long r = gl_f64_to_fx16(r3_shim_xmm_u64(1));
            long long b = gl_f64_to_fx16(r3_shim_xmm_u64(2));
            long long t = gl_f64_to_fx16(r3_shim_xmm_u64(3));
            long long zn = gl_f64_to_fx16(r3_shim_xmm_u64(4));
            long long zf = gl_f64_to_fx16(r3_shim_xmm_u64(5));
            if (r == l || t == b) return 0;
            long long m[16]; gl_mat_ident(m);
            m[0]  = gl_fx_div(2LL * GL_FX_ONE, r - l);
            m[5]  = gl_fx_div(2LL * GL_FX_ONE, t - b);
            m[10] = (zf != zn) ? gl_fx_div(-2LL * GL_FX_ONE, zf - zn) : -GL_FX_ONE;
            m[12] = -gl_fx_div(r + l, r - l);
            m[13] = -gl_fx_div(t + b, t - b);
            m[14] = (zf != zn) ? -gl_fx_div(zf + zn, zf - zn) : 0;
            gl_mat_mul(gl_cur_mat(gl), gl_cur_mat(gl), m);
            return 0;
        }
        case SHIM_GL_TRANSLATEF: {
            long long tx = gl_f32_to_fx16(r3_shim_xmm_u32(0));
            long long ty = gl_f32_to_fx16(r3_shim_xmm_u32(1));
            long long tz = gl_f32_to_fx16(r3_shim_xmm_u32(2));
            long long m[16]; gl_mat_ident(m);
            m[12] = tx; m[13] = ty; m[14] = tz;
            gl_mat_mul(gl_cur_mat(gl), gl_cur_mat(gl), m);
            return 0;
        }
        case SHIM_GL_SCALEF: {
            long long sx = gl_f32_to_fx16(r3_shim_xmm_u32(0));
            long long sy = gl_f32_to_fx16(r3_shim_xmm_u32(1));
            long long sz = gl_f32_to_fx16(r3_shim_xmm_u32(2));
            long long m[16]; gl_mat_ident(m);
            m[0] = sx; m[5] = sy; m[10] = sz;
            gl_mat_mul(gl_cur_mat(gl), gl_cur_mat(gl), m);
            return 0;
        }
        case SHIM_GL_ROTATEF: {
            /* 2D/Z-axis rotation glRotatef(angle_deg, x, y, z) */
            long long ang = gl_f32_to_fx16(r3_shim_xmm_u32(0));
            long long c = gl_cos_deg_fx(ang), s = gl_sin_deg_fx(ang);
            long long m[16]; gl_mat_ident(m);
            m[0] = c;  m[4] = -s;
            m[1] = s;  m[5] = c;
            gl_mat_mul(gl_cur_mat(gl), gl_cur_mat(gl), m);
            return 0;
        }
        case SHIM_GL_LINEWIDTH: {
            int lw = (int)((gl_f32_to_fx16(r3_shim_xmm_u32(0)) + 32768LL) >> 16);
            gl->line_w = lw < 1 ? 1 : (lw > 8 ? 8 : lw);
            return 0;
        }
        case SHIM_GL_POINTSIZE: {
            int ps = (int)((gl_f32_to_fx16(r3_shim_xmm_u32(0)) + 32768LL) >> 16);
            gl->point_sz = ps < 1 ? 1 : (ps > 16 ? 16 : ps);
            return 0;
        }
        case SHIM_GL_BEGIN:
            gl->in_begin = 1;
            gl->prim_mode = (u32)a1;
            gl->vcnt = 0;
            return 0;
        case SHIM_GL_END:
            if (gl->in_begin && gl->vcnt > 0) {
                gl_flush_prims(sdl, gl, gl->prim_mode, gl->vbuf, gl->vcnt);
            }
            gl->in_begin = 0;
            gl->vcnt = 0;
            return 0;
        case SHIM_GL_COLOR3F:
            gl->cur_r = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(0)));
            gl->cur_g = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(1)));
            gl->cur_b = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(2)));
            gl->cur_a = 255;
            return 0;
        case SHIM_GL_COLOR4F:
            gl->cur_r = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(0)));
            gl->cur_g = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(1)));
            gl->cur_b = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(2)));
            gl->cur_a = gl_fx16_to_u8(gl_f32_to_fx16(r3_shim_xmm_u32(3)));
            return 0;
        case SHIM_GL_COLOR3UB:
            gl->cur_r = (u8)a1; gl->cur_g = (u8)a2; gl->cur_b = (u8)a3;
            gl->cur_a = 255;
            return 0;
        case SHIM_GL_COLOR4UB:
            gl->cur_r = (u8)a1; gl->cur_g = (u8)a2; gl->cur_b = (u8)a3;
            gl->cur_a = (u8)a4;
            return 0;
        case SHIM_GL_TEXCOORD2F:
            gl->cur_u = gl_f32_to_fx16(r3_shim_xmm_u32(0));
            gl->cur_v = gl_f32_to_fx16(r3_shim_xmm_u32(1));
            return 0;
        case SHIM_GL_VERTEX2F:
        case SHIM_GL_VERTEX2I:
        case SHIM_GL_VERTEX3F: {
            if (!gl->in_begin) return 0;
            if (gl->vcnt >= GL_MAX_VBUF) {
                /* Авто-флаш для независимых примитивов */
                if (gl->prim_mode == GL_QUADS || gl->prim_mode == GL_TRIANGLES || gl->prim_mode == GL_LINES || gl->prim_mode == GL_POINTS) {
                    gl_flush_prims(sdl, gl, gl->prim_mode, gl->vbuf, gl->vcnt);
                    gl->vcnt = 0;
                } else return 0;
            }
            struct r3_gl_vtx *v = &gl->vbuf[gl->vcnt++];
            if (sid == SHIM_GL_VERTEX2I) {
                v->x = (long long)(int)a1 << 16;
                v->y = (long long)(int)a2 << 16;
                v->z = 0;
            } else {
                v->x = gl_f32_to_fx16(r3_shim_xmm_u32(0));
                v->y = gl_f32_to_fx16(r3_shim_xmm_u32(1));
                v->z = (sid == SHIM_GL_VERTEX3F) ? gl_f32_to_fx16(r3_shim_xmm_u32(2)) : 0;
            }
            v->u = gl->cur_u; v->v = gl->cur_v;
            v->r = gl->cur_r; v->g = gl->cur_g; v->b = gl->cur_b; v->a = gl->cur_a;
            return 0;
        }
        case SHIM_GL_GENTEXTURES: {
            int n = (int)a1;
            if (n <= 0 || !a2) return 0;
            for (int k = 0; k < n; k++) {
                u32 id = 0;
                for (int i = 0; i < GL_MAX_TEX; i++) {
                    if (!gl->tex[i].used) {
                        gl->tex[i].used = 1; gl->tex[i].w = 0; gl->tex[i].h = 0; gl->tex[i].px = 0;
                        id = (u32)(i + 1);
                        break;
                    }
                }
                r3_copy_to_user(pr, a2 + (u64)k * 4ULL, &id, 4);
            }
            return 0;
        }
        case SHIM_GL_DELETETEXTURES: {
            int n = (int)a1;
            if (n <= 0 || !a2) return 0;
            for (int k = 0; k < n; k++) {
                u32 id = 0;
                if (r3_copy_from_user(pr, &id, a2 + (u64)k * 4ULL, 4) == 0 && id >= 1 && id <= GL_MAX_TEX) {
                    if (gl->tex[id - 1].px) { kfree(gl->tex[id - 1].px); gl->tex[id - 1].px = 0; }
                    gl->tex[id - 1].used = 0;
                    if (gl->bound_tex == id) gl->bound_tex = 0;
                }
            }
            return 0;
        }
        case SHIM_GL_BINDTEXTURE:
            gl->bound_tex = (u32)a2;
            return 0;
        case SHIM_GL_TEXIMAGE2D: {
            /* glTexImage2D(target=a1, level=a2, internalFormat=a3, w=a4, h=a5, border=a6,
             *              format=[rsp+8], type=[rsp+16], pixels=[rsp+24]) */
            if (gl->bound_tex < 1 || gl->bound_tex > GL_MAX_TEX) return 0;
            int w = (int)a4, h = (int)a5;
            if (w <= 0 || h <= 0 || w > 1024 || h > 1024) return 0;
            u64 stk[3] = { GL_RGBA, GL_UNSIGNED_BYTE, 0 };
            if (rsp_va) r3_copy_from_user(pr, stk, rsp_va + 8ULL, 24);
            u32 fmt = (u32)stk[0];
            u64 pix_va = stk[2];
            struct r3_gl_tex *tx = &gl->tex[gl->bound_tex - 1];
            if (tx->px) { kfree(tx->px); tx->px = 0; }
            tx->px = (u32 *)kcalloc((u64)w * (u64)h, 4);
            if (!tx->px) return 0;
            tx->used = 1; tx->w = w; tx->h = h;
            if (pix_va) {
                int bpp = (fmt == GL_RGBA || fmt == GL_BGRA) ? 4 : (fmt == GL_RGB ? 3 : 1);
                static u8 gl_row_tmp[4096] XBSS;
                for (int y = 0; y < h; y++) {
                    u32 rbytes = (u32)(w * bpp);
                    if (rbytes > sizeof gl_row_tmp) rbytes = sizeof gl_row_tmp;
                    if (r3_copy_from_user(pr, gl_row_tmp, pix_va + (u64)y * (u64)(w * bpp), rbytes) < 0) break;
                    for (int x = 0; x < w; x++) {
                        u8 cr = 255, cg = 255, cb = 255, ca = 255;
                        if (fmt == GL_RGBA) {
                            cr = gl_row_tmp[x * 4 + 0]; cg = gl_row_tmp[x * 4 + 1];
                            cb = gl_row_tmp[x * 4 + 2]; ca = gl_row_tmp[x * 4 + 3];
                        } else if (fmt == GL_BGRA) {
                            cb = gl_row_tmp[x * 4 + 0]; cg = gl_row_tmp[x * 4 + 1];
                            cr = gl_row_tmp[x * 4 + 2]; ca = gl_row_tmp[x * 4 + 3];
                        } else if (fmt == GL_RGB) {
                            cr = gl_row_tmp[x * 3 + 0]; cg = gl_row_tmp[x * 3 + 1]; cb = gl_row_tmp[x * 3 + 2];
                        } else {
                            ca = gl_row_tmp[x];
                        }
                        tx->px[y * w + x] = ((u32)ca << 24) | ((u32)cr << 16) | ((u32)cg << 8) | (u32)cb;
                    }
                }
            }
            return 0;
        }
        case SHIM_GL_TEXSUBIMAGE2D: {
            /* glTexSubImage2D(target=a1, level=a2, xoff=a3, yoff=a4, w=a5, h=a6, format=[rsp+8], type=[rsp+16], pixels=[rsp+24]) */
            if (gl->bound_tex < 1 || gl->bound_tex > GL_MAX_TEX) return 0;
            struct r3_gl_tex *tx = &gl->tex[gl->bound_tex - 1];
            if (!tx->used || !tx->px) return 0;
            int xo = (int)a3, yo = (int)a4, w = (int)a5, h = (int)a6;
            u64 stk[3] = { GL_RGBA, GL_UNSIGNED_BYTE, 0 };
            if (rsp_va) r3_copy_from_user(pr, stk, rsp_va + 8ULL, 24);
            u32 fmt = (u32)stk[0]; u64 pix_va = stk[2];
            if (!pix_va || w <= 0 || h <= 0) return 0;
            int bpp = (fmt == GL_RGBA || fmt == GL_BGRA) ? 4 : (fmt == GL_RGB ? 3 : 1);
            static u8 gl_sub_tmp[4096] XBSS;
            for (int y = 0; y < h && yo + y < tx->h; y++) {
                if (yo + y < 0) continue;
                u32 rbytes = (u32)(w * bpp);
                if (rbytes > sizeof gl_sub_tmp) rbytes = sizeof gl_sub_tmp;
                if (r3_copy_from_user(pr, gl_sub_tmp, pix_va + (u64)y * (u64)(w * bpp), rbytes) < 0) break;
                for (int x = 0; x < w && xo + x < tx->w; x++) {
                    if (xo + x < 0) continue;
                    u8 cr = 255, cg = 255, cb = 255, ca = 255;
                    if (fmt == GL_RGBA) {
                        cr = gl_sub_tmp[x * 4 + 0]; cg = gl_sub_tmp[x * 4 + 1];
                        cb = gl_sub_tmp[x * 4 + 2]; ca = gl_sub_tmp[x * 4 + 3];
                    } else if (fmt == GL_RGB) {
                        cr = gl_sub_tmp[x * 3 + 0]; cg = gl_sub_tmp[x * 3 + 1]; cb = gl_sub_tmp[x * 3 + 2];
                    } else {
                        ca = gl_sub_tmp[x];
                    }
                    tx->px[(yo + y) * tx->w + (xo + x)] = ((u32)ca << 24) | ((u32)cr << 16) | ((u32)cg << 8) | (u32)cb;
                }
            }
            return 0;
        }
        case SHIM_GL_TEXPARAMETERI:
            return 0;
        case SHIM_GL_ENABLECLIENTSTATE:
            if ((u32)a1 == GL_VERTEX_ARRAY) gl->va_pos_en = 1;
            else if ((u32)a1 == GL_TEXTURE_COORD_ARRAY) gl->va_tex_en = 1;
            else if ((u32)a1 == GL_COLOR_ARRAY) gl->va_col_en = 1;
            return 0;
        case SHIM_GL_DISABLECLIENTSTATE:
            if ((u32)a1 == GL_VERTEX_ARRAY) gl->va_pos_en = 0;
            else if ((u32)a1 == GL_TEXTURE_COORD_ARRAY) gl->va_tex_en = 0;
            else if ((u32)a1 == GL_COLOR_ARRAY) gl->va_col_en = 0;
            return 0;
        case SHIM_GL_VERTEXPOINTER:
            gl->va_pos_sz = (int)a1; gl->va_pos_type = (int)a2;
            gl->va_pos_stride = (int)a3; gl->va_pos_ptr = a4;
            return 0;
        case SHIM_GL_TEXCOORDPOINTER:
            gl->va_tex_sz = (int)a1; gl->va_tex_type = (int)a2;
            gl->va_tex_stride = (int)a3; gl->va_tex_ptr = a4;
            return 0;
        case SHIM_GL_COLORPOINTER:
            gl->va_col_sz = (int)a1; gl->va_col_type = (int)a2;
            gl->va_col_stride = (int)a3; gl->va_col_ptr = a4;
            return 0;
        case SHIM_GL_DRAWARRAYS: {
            u32 mode = (u32)a1; int first = (int)a2, cnt = (int)a3;
            if (cnt <= 0) return 0;
            if (cnt > 256) cnt = 256;
            static struct r3_gl_vtx va_tmp[256] XBSS;
            for (int i = 0; i < cnt; i++) gl_read_va_vtx(pr, gl, (u32)(first + i), &va_tmp[i]);
            gl_flush_prims(sdl, gl, mode, va_tmp, cnt);
            return 0;
        }
        case SHIM_GL_DRAWELEMENTS: {
            u32 mode = (u32)a1; int cnt = (int)a2; u32 itype = (u32)a3; u64 iptr = a4;
            if (cnt <= 0 || !iptr) return 0;
            if (cnt > 256) cnt = 256;
            static struct r3_gl_vtx ea_tmp[256] XBSS;
            for (int i = 0; i < cnt; i++) {
                u32 idx = 0;
                if (itype == GL_UNSIGNED_SHORT) {
                    u16 s = 0; r3_copy_from_user(pr, &s, iptr + (u64)i * 2ULL, 2); idx = s;
                } else {
                    r3_copy_from_user(pr, &idx, iptr + (u64)i * 4ULL, 4);
                }
                gl_read_va_vtx(pr, gl, idx, &ea_tmp[i]);
            }
            gl_flush_prims(sdl, gl, mode, ea_tmp, cnt);
            return 0;
        }
        case SHIM_GL_GENBUFFERS: {
            int n = (int)a1;
            if (n <= 0 || !a2) return 0;
            for (int k = 0; k < n; k++) {
                u32 id = 0;
                for (int i = 0; i < GL_MAX_VBO; i++) {
                    if (!gl->vbo[i].used) {
                        gl->vbo[i].used = 1; gl->vbo[i].size = 0; gl->vbo[i].data = 0;
                        id = (u32)(i + 1); break;
                    }
                }
                r3_copy_to_user(pr, a2 + (u64)k * 4ULL, &id, 4);
            }
            return 0;
        }
        case SHIM_GL_DELETEBUFFERS: {
            int n = (int)a1;
            if (n <= 0 || !a2) return 0;
            for (int k = 0; k < n; k++) {
                u32 id = 0;
                if (r3_copy_from_user(pr, &id, a2 + (u64)k * 4ULL, 4) == 0 && id >= 1 && id <= GL_MAX_VBO) {
                    if (gl->vbo[id - 1].data) { kfree(gl->vbo[id - 1].data); gl->vbo[id - 1].data = 0; }
                    gl->vbo[id - 1].used = 0; gl->vbo[id - 1].size = 0;
                }
            }
            return 0;
        }
        case SHIM_GL_BINDBUFFER:
            if ((u32)a1 == GL_ELEMENT_ARRAY_BUFFER) gl->bound_ebo = (u32)a2;
            else gl->bound_vbo = (u32)a2;
            return 0;
        case SHIM_GL_BUFFERDATA: {
            u32 bid = ((u32)a1 == GL_ELEMENT_ARRAY_BUFFER) ? gl->bound_ebo : gl->bound_vbo;
            if (bid < 1 || bid > GL_MAX_VBO) return 0;
            u32 sz = (u32)a2;
            if (sz > 1024u * 1024u) sz = 1024u * 1024u;
            struct r3_gl_vbo *vb = &gl->vbo[bid - 1];
            if (vb->data) { kfree(vb->data); vb->data = 0; }
            vb->size = sz;
            if (sz > 0) {
                vb->data = (u8 *)kmalloc(sz);
                if (vb->data && a3) r3_copy_from_user(pr, vb->data, a3, sz);
            }
            return 0;
        }
        case SHIM_GL_BUFFERSUBDATA: {
            u32 bid = ((u32)a1 == GL_ELEMENT_ARRAY_BUFFER) ? gl->bound_ebo : gl->bound_vbo;
            if (bid < 1 || bid > GL_MAX_VBO) return 0;
            struct r3_gl_vbo *vb = &gl->vbo[bid - 1];
            if (vb->data && a4 && a2 + a3 <= vb->size) r3_copy_from_user(pr, vb->data + a2, a4, a3);
            return 0;
        }
        case SHIM_GL_GETSTRING: {
            const char *s = "CravgOS SoftGL";
            u64 off = 0x000ULL;
            if ((u32)a1 == GL_VENDOR)        { s = "CravgOS Project"; off = 0x000ULL; }
            else if ((u32)a1 == GL_RENDERER) { s = "CravgGL Software Rasterizer " CRAVGOS_VERSION; off = 0x040ULL; }
            else if ((u32)a1 == GL_VERSION)  { s = "2.1 CravgOS-SoftGL " CRAVGOS_VERSION; off = 0x080ULL; }
            else if ((u32)a1 == GL_EXTENSIONS) { s = "GL_ARB_vertex_buffer_object GL_EXT_bgra"; off = 0x0C0ULL; }
            u64 va = R3_SHIM_STR_BASE + off;
            r3_vmm_copy_to_user(pr, va, (const u8 *)s, (u64)r3_slen(s) + 1ULL);
            return (long long)va;
        }
        case SHIM_GL_GETINTEGERV: {
            if (!a2) return 0;
            int vals[4] = {0, 0, 0, 0}; int cnt = 1;
            if ((u32)a1 == 0x0D33u) vals[0] = 1024; /* GL_MAX_TEXTURE_SIZE */
            else if ((u32)a1 == 0x0BA2u) { vals[0] = gl->vp_x; vals[1] = gl->vp_y; vals[2] = gl->vp_w; vals[3] = gl->vp_h; cnt = 4; }
            else if ((u32)a1 == 0x821Bu) vals[0] = 2; /* GL_MAJOR_VERSION */
            else if ((u32)a1 == 0x821Cu) vals[0] = 1; /* GL_MINOR_VERSION */
            r3_copy_to_user(pr, a2, vals, (u64)cnt * 4ULL);
            return 0;
        }
        case SHIM_GL_GETERROR:
        case SHIM_GL_FLUSH:
        case SHIM_GL_NOOP:
            return 0;
        default:
            return -LX_ENOSYS;
    }
}

#endif
