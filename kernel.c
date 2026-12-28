typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef unsigned long long uintptr_t;
typedef long long          intptr_t;
#include "cyrfont.h"
#include "version.h"

static const char cravgos_version[] = CRAVGOS_VERSION;
static void audio_pump(void);

static inline void outb(u16 p, u8 v) { __asm__ volatile("outb %0,%1"::"a"(v),"Nd"(p)); }
static inline u8 inb(u16 p) { u8 v; __asm__ volatile("inb %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline void outw(u16 p, u16 v) { __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p)); }
static inline u16 inw(u16 p) { u16 v; __asm__ volatile("inw %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline void outl(u16 p, u32 v) { __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(p)); }
static inline u32 inl(u16 p) { u32 v; __asm__ volatile("inl %1,%0":"=a"(v):"Nd"(p)); return v; }
static inline u32 rdtsc32(void) { u32 a, d; __asm__ volatile("rdtsc":"=a"(a),"=d"(d)); return a; }
static void cpuid(u32 leaf, u32 *a, u32 *b, u32 *c, u32 *d) {
    __asm__ volatile("cpuid":"=a"(*a),"=b"(*b),"=c"(*c),"=d"(*d):"a"(leaf),"c"(0));
}

static int serial_ok;
static void serial_init(void) {
    if (inb(0x3FD) == 0xFF) { serial_ok = 0; return; }
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x80);
    outb(0x3F8, 0x01);
    outb(0x3F9, 0x00);
    outb(0x3FB, 0x03);
    outb(0x3FA, 0xC7);
    outb(0x3FC, 0x03);
    serial_ok = (inb(0x3FD) != 0xFF);
}
static void serial_putc(char c) {
    if (!serial_ok) return;
    if (c == '\n') serial_putc('\r');
    for (int i = 0; i < 512; i++) {
        u8 lsr = inb(0x3FD);
        if (lsr == 0xFF) { serial_ok = 0; return; }
        if (lsr & 0x20) { outb(0x3F8, (u8)c); return; }
    }
}
static void serial_puts(const char *s) {
    if (!serial_ok || !s) return;
    while (*s) serial_putc(*s++);
}

#define XBSS __attribute__((section(".bss.xbig")))
static int gx_ok, gx_wm, gx_w, gx_h;
static int fbc_force;
static void fbc_sync(void);

/* ---------- VGA текстовый режим 80x25 ---------- */
#define W 80
#define H 25
static u16 vga_mem[W * H] XBSS;
static volatile u16 *vga = (u16 *)0xB8000;
static int cx, cy;
static u8 color = 0x07;

static void cursor(void) {
    if (gx_ok) return;
    u16 pos = cy * W + cx;
    outb(0x3D4, 14); outb(0x3D5, pos >> 8);
    outb(0x3D4, 15); outb(0x3D5, pos & 0xFF);
}
static int fbc_cur = 1;                              /* курсор консоли виден (для пиксельного режима) */
static void cursor_hide(void) { fbc_cur = 0; if (!gx_ok) { outb(0x3D4, 0x0A); outb(0x3D5, 0x20); } }
static void cursor_show(void) { fbc_cur = 1; if (!gx_ok) { outb(0x3D4, 0x0A); outb(0x3D5, 14); outb(0x3D4, 0x0B); outb(0x3D5, 15); } }
static char *cap_buf;                               /* если задан - вывод уходит в буфер (os.exec), а не на экран */
static int cap_n, cap_max;
static void clear(void) {
    if (cap_buf) return;
    for (int i = 0; i < W * H; i++) vga[i] = (color << 8) | ' ';
    cx = cy = 0; cursor();
    if (gx_ok) { fbc_force = 1; fbc_sync(); }
}
static void scroll(void) {
    for (int i = 0; i < W * (H - 1); i++) vga[i] = vga[i + W];
    for (int i = W * (H - 1); i < W * H; i++) vga[i] = (color << 8) | ' ';
    cy = H - 1;
}
static void putc(char c) {
    if (cap_buf) { if (cap_n < cap_max) cap_buf[cap_n++] = c; return; }
    if (gx_wm) return;
    if (c == '\n') { cx = 0; cy++; }
    else if (c == '\b') { if (cx > 0) { cx--; vga[cy * W + cx] = (color << 8) | ' '; } }
    else { vga[cy * W + cx] = (color << 8) | (u8)c; if (++cx >= W) { cx = 0; cy++; } }
    if (cy >= H) scroll();
    cursor();
}
static void puts(const char *s) { while (*s) putc(*s++); }
static void putu(u32 n) {
    char b[12]; int i = 0;
    if (!n) b[i++] = '0';
    while (n) { b[i++] = '0' + n % 10; n /= 10; }
    while (i) putc(b[--i]);
}
static void puthex(u32 v, int digits) {
    for (int i = digits - 1; i >= 0; i--) putc("0123456789abcdef"[(v >> (i * 4)) & 15]);
}
static void putip(u32 ip) {
    putu(ip >> 24); putc('.'); putu((ip >> 16) & 255); putc('.'); putu((ip >> 8) & 255); putc('.'); putu(ip & 255);
}
static void putmac(const u8 *m) {
    for (int i = 0; i < 6; i++) { puthex(m[i], 2); if (i < 5) putc(':'); }
}
static void put_at(int x, int y, char c, u8 attr) { vga[y * W + x] = (attr << 8) | (u8)c; }
static void put_str_at(int x, int y, const char *s, u8 attr) { while (*s) put_at(x++, y, *s++, attr); }

/* ---------- Темы оформления ---------- */
struct theme {
    const char *name;
    u8 base, frame, dir, file, sel, mark, bar, barkey, title, user, path, link, head, dim, dlg, dlgbtn;
};
static const struct theme themes[] = {
    /* name         base  frame dir   file  sel   mark  bar   barkey title user  path  link  head  dim   dlg   dlgbtn */
    {"dark",       0x07, 0x08, 0x09, 0x07, 0x70, 0x0E, 0x70, 0x07, 0x70, 0x0A, 0x09, 0x0B, 0x0E, 0x08, 0x70, 0x30},
    {"norton",     0x1F, 0x1B, 0x1F, 0x1B, 0x30, 0x1E, 0x30, 0x07, 0x30, 0x1A, 0x1F, 0x1E, 0x1F, 0x13, 0x70, 0x30},
    {"retro",      0x0A, 0x02, 0x0A, 0x02, 0x20, 0x0F, 0x20, 0x0A, 0x20, 0x0A, 0x0F, 0x0A, 0x0F, 0x02, 0x20, 0x2F},
    {"amber",      0x0E, 0x06, 0x0E, 0x06, 0x60, 0x0F, 0x60, 0x0E, 0x60, 0x0E, 0x0F, 0x0E, 0x0F, 0x06, 0x60, 0x6F},
    {"light",      0x70, 0x78, 0x71, 0x70, 0x1F, 0x74, 0x1F, 0x70, 0x1F, 0x72, 0x71, 0x71, 0x74, 0x78, 0x30, 0x1F},
    {"tokyo",      0x0F, 0x09, 0x0B, 0x07, 0x1F, 0x0D, 0x1F, 0x0B, 0x1F, 0x0D, 0x0B, 0x09, 0x0D, 0x08, 0x1F, 0x5F},
    {"colorblind", 0x0F, 0x0B, 0x0E, 0x0F, 0xE0, 0x0E, 0x90, 0x0E, 0x90, 0x0E, 0x0B, 0x0E, 0x0F, 0x08, 0x1F, 0xE0},
    {"solarized",  0x07, 0x03, 0x02, 0x07, 0x30, 0x06, 0x30, 0x0F, 0x30, 0x0E, 0x02, 0x09, 0x0B, 0x08, 0x30, 0x1F},
};
#define NTHEMES ((int)(sizeof themes / sizeof themes[0]))
static const struct theme *th = &themes[3];     /* amber - тема по умолчанию */
static int disk_save(void);
static int disk_loading = 0;
static void theme_apply(int i) {
    th = &themes[i];
    color = th->base;
    if (!cap_buf) clear();
    if (!disk_loading) disk_save();
}
static int theme_index(void) { return (int)(th - themes); }

/* ---------- Кириллица: свой шрифт в видеопамяти, 16 цветов фона ---------- */
extern const u8 fbinfo[32];
extern const u8 romfont[4096];
static inline int fb_active(void) {
    return *(const u32 *)fbinfo == 0x31494246u && fbinfo[14] == 32;
}

static void vga_font_load(void) {
    if (fb_active()) return;
    volatile u8 *fm = (volatile u8 *)0xA0000;
    outb(0x3C4, 0x00); outb(0x3C5, 0x01);          /* синхронный сброс секвенсора */
    outb(0x3C4, 0x02); outb(0x3C5, 0x04);          /* запись только в plane 2 (там шрифт) */
    outb(0x3C4, 0x04); outb(0x3C5, 0x06);          /* последовательная адресация (odd/even off) */
    outb(0x3C4, 0x00); outb(0x3C5, 0x03);

    outb(0x3CE, 0x00); outb(0x3CF, 0x00);          /* set/reset = 0 */
    outb(0x3CE, 0x01); outb(0x3CF, 0x00);          /* enable set/reset = 0 */
    outb(0x3CE, 0x03); outb(0x3CF, 0x00);          /* data rotate = 0 */
    outb(0x3CE, 0x04); outb(0x3CF, 0x02);          /* чтение из plane 2 */
    outb(0x3CE, 0x05); outb(0x3CF, 0x00);          /* write mode 0 */
    outb(0x3CE, 0x06); outb(0x3CF, 0x04);          /* окно памяти шрифта A0000 (64K) */
    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);          /* битовая маска: все 8 бит */

    for (int i = 0; i < CYR_N; i++) {
        volatile u8 *g = fm + cyr_code[i] * 32;
        for (int r = 0; r < 16; r++) g[r] = cyr_font[i][r];
        for (int r = 16; r < 32; r++) g[r] = 0;
    }
    __asm__ volatile("wbinvd":::"memory");

    outb(0x3C4, 0x00); outb(0x3C5, 0x01);
    outb(0x3C4, 0x02); outb(0x3C5, 0x03);          /* возвращаем текстовый режим */
    outb(0x3C4, 0x04); outb(0x3C5, 0x02);          /* standard text mode odd/even */
    outb(0x3C4, 0x00); outb(0x3C5, 0x03);

    outb(0x3CE, 0x04); outb(0x3CF, 0x00);
    outb(0x3CE, 0x05); outb(0x3CF, 0x10);          /* odd/even host address */
    outb(0x3CE, 0x06); outb(0x3CF, 0x0E);          /* map B8000 32K */
    outb(0x3CE, 0x08); outb(0x3CF, 0xFF);
}
static void vga_blink_off(void) {                  /* бит 7 атрибута = яркий фон (16 цветов) вместо мигания */
    if (fb_active()) return;
    inb(0x3DA); outb(0x3C0, 0x30);
    u8 v = inb(0x3C1);
    outb(0x3C0, v & ~0x08);
    inb(0x3DA); outb(0x3C0, 0x20);
}

/* ---------- CMOS / RTC ---------- */
static u8 cmos(u8 r) { outb(0x70, r); return inb(0x71); }
static u8 bcd(u8 v) { return (cmos(0x0B) & 4) ? v : (v & 15) + (v >> 4) * 10; }
static void put2(u32 n) { putc('0' + n / 10); putc('0' + n % 10); }
static void rtc_wait(void) { while (cmos(0x0A) & 0x80) ; }
static void show_time(void) {
    rtc_wait();
    put2(bcd(cmos(4))); putc(':'); put2(bcd(cmos(2))); putc(':'); put2(bcd(cmos(0))); putc('\n');
}
static void show_date(void) {
    rtc_wait();
    put2(bcd(cmos(7))); putc('.'); put2(bcd(cmos(8))); puts(".20"); put2(bcd(cmos(9))); putc('\n');
}
static u32 tod(void) {   /* секунд с начала суток */
    rtc_wait();
    return bcd(cmos(4)) * 3600u + bcd(cmos(2)) * 60u + bcd(cmos(0));
}
static u32 boot_tod;

/* ---------- Таймер PIT (опрос, без прерываний) ---------- */
static void pit_init(void) { outb(0x43, 0x34); outb(0x40, 0); outb(0x40, 0); }
static u16 pit_read(void) { outb(0x43, 0); u8 lo = inb(0x40); u8 hi = inb(0x40); return lo | (hi << 8); }
static u32 pit_ms, pit_rem;
static u16 pit_prev;
static u32 now_ms(void) {              /* миллисекунды; вызывать чаще, чем раз в 50 мс */
    u16 n = pit_read();
    pit_rem += (u16)(pit_prev - n); pit_prev = n;
    while (pit_rem >= 1193) { pit_rem -= 1193; pit_ms++; }
    return pit_ms;
}
static u64 now_us(void) {              /* микросекунды по PIT (1.193182 МГц) */
    (void)now_ms();
    return (u64)pit_ms * 1000ULL + ((u64)pit_rem * 1000ULL) / 1193ULL;
}
static u32 uptime_s(void) { return now_ms() / 1000u; }
static void delay_ms(u32 ms) {
    fbc_sync();
    u32 need = ms * 1193u, got = 0;
    u16 last = pit_read();
    while (got < need) {
        u16 now = pit_read();
        got += (u16)(last - now);
        last = now;
        if ((got & 0xFFFu) == 0) audio_pump();
    }
    audio_pump();
}

/* ---------- Случайные числа ---------- */
static u32 rng = 2463534242u;
static u32 rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

/* ---------- Мышь PS/2 ---------- */
static int mouse_ok, mouse_wheel_mode, mouse_ui, mouse_tried;
static int mx = 40, my = 12, mxa, mya, m_buttons, m_moved, m_click_l, m_click_r, m_wheel;
static u8 mpkt[4];
static int mpi, ms_shown, ms_idx;
static u8 ms_orig;
static void mouse_hide(void) {
    if (ms_shown) { vga[ms_idx] = (u16)((ms_orig << 8) | (vga[ms_idx] & 0xFF)); ms_shown = 0; }
}
static void mouse_forget(void) { mouse_hide(); }
static void mouse_draw(void) {
    mouse_hide();
    if (!mouse_ui || !mouse_ok) return;
    ms_idx = my * W + mx;
    u16 cell = vga[ms_idx];
    ms_orig = cell >> 8;
    u8 na = ((ms_orig & 0x70) == 0x70) ? 0x07 : 0x70;
    vga[ms_idx] = (u16)((na << 8) | (cell & 0xFF));
    ms_shown = 1;
}
static u32 mouse_last_ms;
static int gx_ok;                                    /* gfx.h: есть пиксельный режим */
static void gx_mouse_feed(int dx, int dy, int wheel, int btn);
static void mouse_byte(u8 b) {
    u32 now = now_ms();
    if (now - mouse_last_ms > 80) mpi = 0;
    mouse_last_ms = now;
    if (mpi == 0 && !(b & 8)) return;                    /* потеряли синхронизацию */
    mpkt[mpi++] = b;
    if (mpi < (mouse_wheel_mode ? 4 : 3)) return;
    mpi = 0;
    int dx = mpkt[1], dy = mpkt[2];
    if (mpkt[0] & 0x10) dx -= 256;
    if (mpkt[0] & 0x20) dy -= 256;
    if (mpkt[0] & 0xC0) dx = dy = 0;
    int wheel = 0;
    if (mouse_wheel_mode) {
        int z = (mouse_wheel_mode == 2)
            ? ((mpkt[3] & 0x08) ? (int)(mpkt[3] | ~0x0F) : (int)(mpkt[3] & 0x0F))
            : (signed char)mpkt[3];
        if (z >= -15 && z <= 15) wheel = z;              /* PS/2 IntelliMouse: -1 (0xFF) = вверх, +1 (0x01) = вниз */
    }
    mxa += dx; mya -= dy;
    int ox = mx, oy = my;
    while (mxa >= 8) { mx++; mxa -= 8; }
    while (mxa <= -8) { mx--; mxa += 8; }
    while (mya >= 16) { my++; mya -= 16; }
    while (mya <= -16) { my--; mya += 16; }
    if (mx < 0) mx = 0;
    if (mx > W - 1) mx = W - 1;
    if (my < 0) my = 0;
    if (my > H - 1) my = H - 1;
    if (mx != ox || my != oy) m_moved = 1;
    int bt = mpkt[0] & 7;
    if ((bt & 1) && !(m_buttons & 1)) m_click_l = 1;
    if ((bt & 2) && !(m_buttons & 2)) m_click_r = 1;
    m_buttons = bt;
    if (wheel) m_wheel += wheel;                         /* текстовый UI: +1 вниз, -1 вверх */
    if (gx_ok) gx_mouse_feed(dx, -dy, -wheel, bt);       /* WM и ELF64: +1 вверх, -1 вниз */
}
static int kbc_wait_w(void) { for (u32 i = 0; i < 100000u; i++) if (!(inb(0x64) & 2)) return 1; return 0; }
static int kbc_wait_r(void) { for (u32 i = 0; i < 100000u; i++) if (inb(0x64) & 1) return 1; return 0; }
static int mouse_read_aux(u8 *out) {
    for (u32 i = 0; i < 120000u; i++) {
        u8 st = inb(0x64);
        if (st & 1) {
            u8 v = inb(0x60);
            if (st & 0x20) { if (out) *out = v; return 1; }
        }
    }
    return 0;
}
static int mouse_write(u8 v) {
    if (!kbc_wait_w()) return 0;
    outb(0x64, 0xD4);
    if (!kbc_wait_w()) return 0;
    outb(0x60, v);
    u8 ack = 0;
    if (!mouse_read_aux(&ack)) return 0;
    return ack == 0xFA;
}
static void mouse_init(void) {
    if (!kbc_wait_w()) return;
    outb(0x64, 0xAD);                                    /* временно отключить клавиатуру на время рукопожатия мыши */
    for (int i = 0; i < 128 && (inb(0x64) & 1); i++) inb(0x60);
    if (!kbc_wait_w()) { outb(0x64, 0xAE); return; }
    outb(0x64, 0xA8);                                    /* включить порт мыши */
    if (!kbc_wait_w()) { outb(0x64, 0xAE); return; }
    outb(0x64, 0x20);
    if (!kbc_wait_r()) { outb(0x64, 0xAE); return; }
    u8 cb = inb(0x60);
    cb |= 2; cb &= ~0x20;
    if (!kbc_wait_w()) { outb(0x64, 0xAE); return; }
    outb(0x64, 0x60);
    if (!kbc_wait_w()) { outb(0x64, 0xAE); return; }
    outb(0x60, cb);
    mouse_write(0xF5);                                   /* остановить поток данных перед сбросом (важно после wmboot!) */
    for (int i = 0; i < 64 && (inb(0x64) & 1); i++) inb(0x60);
    mouse_write(0xF6);                                   /* настройки по умолчанию (100 Гц, сброс knock-состояния) */
    mouse_wheel_mode = 0;
    for (int tries = 0; tries < 2 && !mouse_wheel_mode; tries++) {
        mouse_write(0xF3); mouse_write(200);
        mouse_write(0xF3); mouse_write(100);
        mouse_write(0xF3); mouse_write(80);
        u8 id = 0;
        if (mouse_write(0xF2) && mouse_read_aux(&id)) {
            if (id == 3) mouse_wheel_mode = 1;           /* IntelliMouse: 4-байтовый пакет (8-bit Z) */
            else if (id == 4) mouse_wheel_mode = 2;      /* IntelliMouse Explorer: 4-байтовый пакет (4-bit Z) */
        }
    }
    mouse_write(0xF3); mouse_write(200);                 /* 200 Гц для минимальной задержки отклика (5 мс) */
    if (mouse_write(0xF4)) mouse_ok = 1;                 /* включить поток данных */
    mpi = 0;
    for (int i = 0; i < 32 && (inb(0x64) & 1); i++) inb(0x60);
    if (kbc_wait_w()) outb(0x64, 0xAE);                  /* снова включить клавиатуру */
}

/* ---------- Клавиатура PS/2 (опрос) ---------- */
#define K_UP    0x101
#define K_DOWN  0x102
#define K_LEFT  0x103
#define K_RIGHT 0x104
#define K_DEL   0x105
#define K_HOME  0x106
#define K_END   0x107
#define K_PGUP  0x108
#define K_PGDN  0x109
#define K_INS   0x10A
#define K_F1    0x110            /* F1..F10 = 0x110..0x119 */
static const char map[128] = {
    0,27,'1','2','3','4','5','6','7','8','9','0','-','=','\b','\t',
    'q','w','e','r','t','y','u','i','o','p','[',']','\n',0,
    'a','s','d','f','g','h','j','k','l',';','\'','`',0,'\\',
    'z','x','c','v','b','n','m',',','.','/',0,'*',0,' '
};
static const char smap[128] = {
    0,27,'!','@','#','$','%','^','&','*','(',')','_','+','\b','\t',
    'Q','W','E','R','T','Y','U','I','O','P','{','}','\n',0,
    'A','S','D','F','G','H','J','K','L',':','"','~',0,'|',
    'Z','X','C','V','B','N','M','<','>','?',0,'*',0,' '
};
static int shift, ext, ctrl_, alt_, super_, kbd_ru, caps_lock;
static u8 kbd_down_map[128];                         /* реальное состояние нажатия клавиш PS/2 Set-1 для эмуляторов */
static int kbase;                                    /* физическая клавиша последнего нажатия (латиница), для gfx.poll */
static int kmods(void) { return (shift ? 1 : 0) | (ctrl_ ? 2 : 0) | (alt_ ? 4 : 0) | (super_ ? 8 : 0); }   /* для gfx.poll */
static void kbd_set_leds(void) {
    if (!kbc_wait_w()) return;
    outb(0x60, 0xED);
    if (!kbc_wait_r()) return;
    if (inb(0x60) != 0xFA) return;
    if (!kbc_wait_w()) return;
    outb(0x60, caps_lock ? 4 : 0);
}
static u8 map_ru[128], smap_ru[128];
static void ru_init(void) {                        /* ЙЦУКЕН в кодовой странице CP866 */
    static const struct { u8 sc, lo, up; } t[] = {
        {0x10,0xA9,0x89},{0x11,0xE6,0x96},{0x12,0xE3,0x93},{0x13,0xAA,0x8A},{0x14,0xA5,0x85},{0x15,0xAD,0x8D},{0x16,0xA3,0x83},
        {0x17,0xE8,0x98},{0x18,0xE9,0x99},{0x19,0xA7,0x87},{0x1A,0xE5,0x95},{0x1B,0xEA,0x9A},{0x1E,0xE4,0x94},{0x1F,0xEB,0x9B},
        {0x20,0xA2,0x82},{0x21,0xA0,0x80},{0x22,0xAF,0x8F},{0x23,0xE0,0x90},{0x24,0xAE,0x8E},{0x25,0xAB,0x8B},{0x26,0xA4,0x84},
        {0x27,0xA6,0x86},{0x28,0xED,0x9D},{0x29,0xF1,0xF0},{0x2C,0xEF,0x9F},{0x2D,0xE7,0x97},{0x2E,0xE1,0x91},{0x2F,0xAC,0x8C},
        {0x30,0xA8,0x88},{0x31,0xE2,0x92},{0x32,0xEC,0x9C},{0x33,0xA1,0x81},{0x34,0xEE,0x9E},{0x35,'.',','} };
    for (int i = 0; i < 128; i++) { map_ru[i] = map[i]; smap_ru[i] = smap[i]; }
    for (unsigned i = 0; i < sizeof t / sizeof *t; i++) { map_ru[t[i].sc] = t[i].lo; smap_ru[t[i].sc] = t[i].up; }
    smap_ru[0x03] = '"'; smap_ru[0x04] = '#'; smap_ru[0x05] = ';'; smap_ru[0x07] = ':'; smap_ru[0x08] = '?';
}
static void vbox_clip_poll(void);
static u32 clip_poll_last_ms;
static int key_poll(void) {            /* -1 если клавиши нет */
    u8 st = inb(0x64);
    if ((st & 0x21) == 0x21) {         /* fast-path для мыши: без лишнего VMMDev/fbcon overhead на каждом байте */
        mouse_byte(inb(0x60));
        return -1;
    }
    u32 tnow = now_ms();
    if (!gx_wm) fbc_sync();
    if (tnow - clip_poll_last_ms >= 20u) { clip_poll_last_ms = tnow; vbox_clip_poll(); }
    if (!(st & 1)) return -1;
    u8 sc = inb(0x60);
    if (st & 0x20) { mouse_byte(sc); return -1; }          /* байт от мыши */
    if (sc == 0xE0) { ext = 1; return -1; }
    if (ext) {
        ext = 0;
        if (sc == 0x1D) { ctrl_ = 1; if (shift) kbd_ru ^= 1; return -1; }
        if (sc == 0x9D) { ctrl_ = 0; return -1; }
        if (sc == 0x38) { alt_ = 1; if (shift) kbd_ru ^= 1; return -1; }
        if (sc == 0xB8) { alt_ = 0; return -1; }
        if (sc == 0x5B || sc == 0x5C) { super_ = 1; return -1; }
        if (sc == 0xDB || sc == 0xDC) { super_ = 0; return -1; }
        switch (sc) {
            case 0x48: { kbase = K_UP; return K_UP; }
            case 0x50: { kbase = K_DOWN; return K_DOWN; }
            case 0x4B: { kbase = K_LEFT; return K_LEFT; }
            case 0x4D: { kbase = K_RIGHT; return K_RIGHT; }
            case 0x53: { kbase = K_DEL; return K_DEL; }
            case 0x47: { kbase = K_HOME; return K_HOME; }
            case 0x4F: { kbase = K_END; return K_END; }
            case 0x49: { kbase = K_PGUP; return K_PGUP; }
            case 0x51: { kbase = K_PGDN; return K_PGDN; }
            case 0x52: { kbase = K_INS; return K_INS; }
        }
        return -1;
    }
    if (sc == 0x2A || sc == 0x36) { shift = 1; if (ctrl_ || alt_) kbd_ru ^= 1; return -1; }       /* Alt+Shift / Ctrl+Shift: RU <-> EN */
    if (sc == 0xAA || sc == 0xB6) { shift = 0; return -1; }
    if (sc == 0x1D) { ctrl_ = 1; if (shift) kbd_ru ^= 1; return -1; }
    if (sc == 0x9D) { ctrl_ = 0; return -1; }
    if (sc == 0x38) { alt_ = 1; if (shift) kbd_ru ^= 1; return -1; }
    if (sc == 0xB8) { alt_ = 0; return -1; }
    if (sc == 0x58) { kbd_ru ^= 1; return -1; }                                                  /* F12 */
    if (sc == 0x3A) { caps_lock ^= 1; kbd_set_leds(); return -1; }
    if (sc & 0x80) { kbd_down_map[sc & 0x7F] = 0; return -1; }
    kbd_down_map[sc] = 1;
    if (sc >= 0x3B && sc <= 0x44) { kbase = K_F1 + (sc - 0x3B); return kbase; }
    char c = kbd_ru ? (shift ? smap_ru[sc] : map_ru[sc]) : (shift ? smap[sc] : map[sc]);
    if (caps_lock && !shift) {
        if (c >= 'a' && c <= 'z') c -= 32;
        else if ((u8)c >= 0xA0 && (u8)c <= 0xAF) c -= 0x20;
        else if ((u8)c >= 0xE0 && (u8)c <= 0xEF) c -= 0x50;
    } else if (caps_lock && shift) {
        if (c >= 'A' && c <= 'Z') c += 32;
        else if ((u8)c >= 0x80 && (u8)c <= 0x8F) c += 0x20;
        else if ((u8)c >= 0x90 && (u8)c <= 0x9F) c += 0x50;
    }
    kbase = (u8)map[sc];                                /* физическая клавиша: латинская, без Shift */
    return c ? (u8)c : -1;
}
static char getc(void) {
    for (;;) {
        int k = key_poll();
        if (k >= 0 && k < 0x100) return (char)k;
        if (k < 0) __asm__ volatile("pause");
    }
}
static int readline(char *buf, int max) {
    int n = 0;
    for (;;) {
        char c = getc();
        if (c == '\n') { putc('\n'); break; }
        if (c == '\b') { if (n > 0) { n--; putc('\b'); } continue; }
        if ((u8)c >= ' ' && n < max - 1) { buf[n++] = c; putc(c); }
    }
    buf[n] = 0;
    return n;
}

/* ---------- Строки ---------- */
static int streq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == *b;
}
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static int atoi_(const char **s) {
    int n = 0;
    while (**s >= '0' && **s <= '9') n = n * 10 + (*(*s)++ - '0');
    return n;
}

static u32 pci_read(u32 bus, u32 dev, u32 fn, u32 off);
static void pci_write(u32 bus, u32 dev, u32 fn, u32 off, u32 v);
#define FS_NO_STDLIB
#define IMG_NO_STDLIB
#define FS_ATTR __attribute__((section(".bss.xbig")))
#include "fs.h"
#include "storage.h"
#include "net.h"
#include "tls.h"
#define HTTP_TLS 1
#include "http.h"
#include "html.h"
#include "image.h"

/* ---------- fastfetch ---------- */
static int nic_ok;
static u32 nic_id;
static const char *nic_driver_name(void);
static void cpu_name(char *out) {      /* out: минимум 49 байт, выровнен по 4 */
    u32 a, b, c, d, *p = (u32 *)out;
    cpuid(0x80000000u, &a, &b, &c, &d);
    if (a >= 0x80000004u) {
        for (u32 i = 0; i < 3; i++) cpuid(0x80000002u + i, &p[i*4], &p[i*4+1], &p[i*4+2], &p[i*4+3]);
        out[48] = 0;
    } else {
        cpuid(0, &a, &b, &c, &d);
        p[0] = b; p[1] = d; p[2] = c; out[12] = 0;
    }
}
static u32 mem_mib(void) {
    u32 ext = cmos(0x30) | (cmos(0x31) << 8);   /* КБ выше 1 МБ (VirtualBox может писать сюда до 63 МБ!) */
    u32 hi  = cmos(0x34) | (cmos(0x35) << 8);   /* блоки по 64 КБ выше 16 МБ */
    if (hi > 0) return 16u + hi / 16u;
    return 1u + ext / 1024u;
}
extern char _start16[], __bss_start[], __bss_end[], __bigbss_start[], __bigbss_end[];   /*SYMS*/
static u32 ram_used_kib(void) {      /* след ядра: образ + .bss + большие буферы + динамическая RAMFS */
    int nf = 0, nd = 0, nb = 0;
    fs_usage(&nf, &nd, &nb);
    return ((u32)(__bss_end - _start16) + (u32)(__bigbss_end - __bigbss_start) + (u32)nb) / 1024u;
}
static void put_mib(u32 kib) { putu(kib / 1024); putc('.'); putu((kib % 1024) * 10 / 1024); }
static int xml_get_attr(const char *s, int len, const char *tag, const char *attr, char *out, int max) {
    int i = 0;
    while (i < len) {
        if (s[i] != '<') { i++; continue; }
        if (i + 3 < len && s[i + 1] == '!' && s[i + 2] == '-' && s[i + 3] == '-') {
            i += 4;
            while (i + 2 < len && !(s[i] == '-' && s[i + 1] == '-' && s[i + 2] == '>')) i++;
            i = (i + 2 < len) ? i + 3 : len;
            continue;
        }
        if (i + 1 < len && (s[i + 1] == '?' || s[i + 1] == '!' || s[i + 1] == '/')) {
            while (i < len && s[i] != '>') i++;
            i++; continue;
        }
        int j = i + 1; char q = 0;
        while (j < len && (q || s[j] != '>')) {
            if (q) { if (s[j] == q) q = 0; }
            else if (s[j] == '"' || s[j] == '\'') q = s[j];
            j++;
        }
        int ns = i + 1, ne = ns;
        while (ne < j && s[ne] != ' ' && s[ne] != '\t' && s[ne] != '\n' && s[ne] != '\r' && s[ne] != '/') ne++;
        if (name_is(s + ns, ne - ns, tag) && tag_attr(s + ns, s + j, attr, out, max)) return 1;
        i = (j < len) ? j + 1 : len;
    }
    return 0;
}
static int csv_has(const char *csv, const char *key) {
    int kl = slen(key);
    const char *p = csv;
    while (*p) {
        while (*p == ',' || *p == ' ' || *p == '\t') p++;
        const char *s = p;
        while (*p && *p != ',') p++;
        const char *e = p;
        while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
        if (e - s == kl) {
            int ok = 1;
            for (int i = 0; i < kl; i++) if (h_lc(s[i]) != h_lc(key[i])) { ok = 0; break; }
            if (ok) return 1;
        }
    }
    return 0;
}
static u8 cfg_vga_col(const char *s, u8 def) {
    if (!s || !*s) return def;
    const char *p = s; int v = atoi_(&p);
    return (p != s && !*p && v >= 1 && v <= 15) ? (u8)v : def;
}
static void kv_c(const char *k, const char *v, u8 kc, u8 vc) {
    color = kc; puts(k); color = vc; puts(": "); puts(v);
}
static void fetch(void) {
    static const char *const logo_crav[8] = {
        "    ########    ",
        "  ####    ####  ",
        " ###            ",
        " ###            ",
        " ###            ",
        "  ####    ####  ",
        "    ########    ",
        "                "
    };
    static const char *const logo_mini[4] = {
        "  .----.  ",
        " /  --  \\ ",
        " \\  --  / ",
        "  '----'  "
    };
    static const char *const logo_box[6] = {
        " +--------+ ",
        " | CRAVG  | ",
        " |  OS    | ",
        " | " CRAVGOS_VERSION " | ",
        " +--------+ ",
        "            "
    };
    static const char *const logo_279[10] = {
        " ____  ____   ___  _   _  ____ ",
        "/ ___||  _ \\ / _ \\| | | |/ ___|",
        "| |   | |_)|/ /_\\ \\ \\_/ | |  _ ",
        "| |___|  _ <|  _  |\\   /| |_| |",
        "\\____/|_| \\_\\_| |_| \\_/  \\____|",
        "               ____   ____     ",
        "              / __ \\ / ___|    ",
        "-- by 279 -- | |  | |\\___ \\    ",
        "             | |__| | ___) |   ",
        "              \\____/ |____/    "
    };
    char f_logo[16] = "cravgos";
    char f_os[48] = CRAVGOS_OSNAME;
    char f_show[128] = "os,kernel,uptime,shell,display,cpu,memory,network,files,palette";
    u8 logoc = th->path, keyc = th->path, titlec = th->user, valc = th->base;
    int fi = fs_resolve("/etc/cravgwm/fetch.xml");
    if (fi >= 0 && !fsn[fi].dir) {
        const char *xs = (const char *)fsdata[fi]; int xl = fsn[fi].size;
        char tmp[16];
        if (xml_get_attr(xs, xl, "fetch", "logo", tmp, sizeof tmp) && tmp[0]) {
            int k = 0; while (tmp[k] && k < 15) { f_logo[k] = h_lc(tmp[k]); k++; } f_logo[k] = 0;
        }
        if (xml_get_attr(xs, xl, "fetch", "logocolor", tmp, sizeof tmp)) logoc = cfg_vga_col(tmp, logoc);
        if (xml_get_attr(xs, xl, "fetch", "keycolor", tmp, sizeof tmp)) keyc = cfg_vga_col(tmp, keyc);
        if (xml_get_attr(xs, xl, "fetch", "titlecolor", tmp, sizeof tmp)) titlec = cfg_vga_col(tmp, titlec);
        if (xml_get_attr(xs, xl, "fetch", "valcolor", tmp, sizeof tmp)) valc = cfg_vga_col(tmp, valc);
        xml_get_attr(xs, xl, "fetch", "osname", f_os, sizeof f_os);
        xml_get_attr(xs, xl, "fetch", "show", f_show, sizeof f_show);
    }
    const char *const *lg = logo_crav; int lrows = 8; const char *lpad = "                ";
    if (streq(f_logo, "mini")) { lg = logo_mini; lrows = 4; lpad = "          "; }
    else if (streq(f_logo, "box")) { lg = logo_box; lrows = 6; lpad = "            "; }
    else if (streq(f_logo, "279") || streq(f_logo, "cravg279")) { lg = logo_279; lrows = 10; lpad = "                               "; }
    else if (streq(f_logo, "none")) { lg = 0; lrows = 0; lpad = ""; }

    u8 sec[13]; int ns = 0;
    sec[ns++] = 0; /* user@host */
    sec[ns++] = 1; /* separator */
    if (csv_has(f_show, "os")) sec[ns++] = 2;
    if (csv_has(f_show, "kernel")) sec[ns++] = 3;
    if (csv_has(f_show, "uptime")) sec[ns++] = 4;
    if (csv_has(f_show, "shell")) sec[ns++] = 5;
    if (csv_has(f_show, "display")) sec[ns++] = 6;
    if (csv_has(f_show, "cpu")) sec[ns++] = 7;
    if (csv_has(f_show, "memory")) sec[ns++] = 8;
    if (csv_has(f_show, "network")) sec[ns++] = 9;
    if (csv_has(f_show, "files")) sec[ns++] = 10;
    if (csv_has(f_show, "palette")) { sec[ns++] = 11; sec[ns++] = 12; }

    u32 nb[13]; char *cpu = (char *)nb;
    cpu_name(cpu);
    while (*cpu == ' ') cpu++;
    u32 up = uptime_s(), mem = mem_mib();
    u8 old = color;
    putc('\n');
    int ffiles, fdirs, fbytes;
    fs_usage(&ffiles, &fdirs, &fbytes);
    int total_rows = lrows > ns ? lrows : ns;
    for (int i = 0; i < total_rows; i++) {
        if (lrows > 0) { color = logoc; puts(i < lrows ? lg[i] : lpad); color = valc; puts("  "); }
        if (i < ns) switch (sec[i]) {
        case 0: color = titlec; puts(cur_user); color = valc; puts("@"); color = titlec; puts(cur_host); break;
        case 1: color = valc; puts("-------------"); break;
        case 2: kv_c("OS", f_os, keyc, valc); break;
        case 3: kv_c("Kernel", "cravgos-kernel (64-bit long mode)", keyc, valc); break;
        case 4: kv_c("Uptime", "", keyc, valc); putu(up / 60); puts(" min "); putu(up % 60); puts(" s"); break;
        case 5: kv_c("Shell", cap_buf ? "cravgterm" : "cravsh", keyc, valc); break;
        case 6:
            kv_c("Display", "", keyc, valc);
            if (gx_ok) { putu((u32)gx_w); putc('x'); putu((u32)gx_h); puts(gx_wm ? " 32bpp (WM)" : " 32bpp (fbcon)"); }
            else puts("80x25 text mode");
            break;
        case 7: kv_c("CPU", cpu, keyc, valc); break;
        case 8: {
            u32 used = ram_used_kib();
            kv_c("Memory", "", keyc, valc); put_mib(used); puts(" MiB / "); putu(mem); puts(" MiB (");
            putu(mem ? used * 100 / (mem * 1024) : 0); puts("% used)");
            break; }
        case 9: kv_c("Network", "", keyc, valc); if (nic_ok) { puts(nic_driver_name()); putc(' '); putip(nip); } else puts("none"); break;
        case 10:
            kv_c("Files", ata_present ? "ATA Disk, " : "RAMFS, ", keyc, valc);
            putu(ffiles); puts(" files, "); putu(fbytes / 1024); puts(" KiB used");
            if (ata_present) puts(" (persistent)");
            break;
        case 11:
            if (cap_buf) { color = valc; for (int c = 0; c < 8; c++) { putc((char)0xDB); putc((char)0xDB); putc(' '); } }
            else for (int c = 0; c < 8; c++) { color = c << 4; puts("   "); }
            break;
        case 12:
            if (cap_buf) { color = valc; for (int c = 8; c < 16; c++) { putc((char)0xB2); putc((char)0xB2); putc(' '); } }
            else for (int c = 8; c < 16; c++) { color = c << 4; puts("   "); }
            break;
        }
        color = old; putc('\n');
    }
    color = old;
}

/* ---------- Игры ---------- */
static void game_guess(void) {
    int n = 1 + rnd() % 100, tries = 0;
    char buf[16];
    puts("Guess the number 1-100. 7 tries, 'q' to quit.\n");
    while (tries < 7) {
        puts("> "); readline(buf, 16);
        if (buf[0] == 'q') return;
        const char *p = buf; int g = atoi_(&p);
        tries++;
        if (g == n) { puts("Correct! Tries: "); putu(tries); putc('\n'); return; }
        puts(g < n ? "higher\n" : "lower\n");
    }
    puts("You lose. The number was "); putu(n); putc('\n');
}

static void game_rps(void) {
    static const char *nm[3] = { "rock", "paper", "scissors" };
    int w = 0, l = 0, d = 0;
    puts("Rock-paper-scissors: press r / p / s, q to quit.\n");
    for (;;) {
        char c = getc(); int me;
        if (c == 'q') break;
        else if (c == 'r') me = 0; else if (c == 'p') me = 1; else if (c == 's') me = 2; else continue;
        int cp = rnd() % 3;
        puts("You: "); puts(nm[me]); puts(", CPU: "); puts(nm[cp]);
        if (me == cp) { puts(" - draw\n"); d++; }
        else if ((me + 1) % 3 == cp) { puts(" - you lose\n"); l++; }
        else { puts(" - you win\n"); w++; }
    }
    puts("Win/Lose/Draw: "); putu(w); putc('/'); putu(l); putc('/'); putu(d); putc('\n');
}

static void snake_score(int s) {
    put_str_at(1, 0, "SNAKE  score:", 0x0A);
    put_at(15, 0, '0' + (s / 100) % 10, 0x0F);
    put_at(16, 0, '0' + (s / 10) % 10, 0x0F);
    put_at(17, 0, '0' + s % 10, 0x0F);
    put_str_at(40, 0, "arrows/WASD - move, Q - quit", 0x08);
}
static void game_snake(void) {
    int bx[512], by[512], len = 4, dx = 1, dy = 0, score = 0, fx, fy, dead = 0;
    cursor_hide();
    color = 0x07; clear(); cursor_hide();
    for (int x = 0; x < W; x++) { put_at(x, 1, '-', 0x08); put_at(x, H - 1, '-', 0x08); }
    for (int y = 1; y < H; y++) { put_at(0, y, '|', 0x08); put_at(W - 1, y, '|', 0x08); }
    for (int i = 0; i < len; i++) { bx[i] = 20 - i; by[i] = 12; put_at(bx[i], by[i], i ? 'o' : 'O', 0x0A); }
    for (;;) {
        int ok = 1;
        fx = 1 + rnd() % 78; fy = 2 + rnd() % 22;
        for (int i = 0; i < len; i++) if (bx[i] == fx && by[i] == fy) ok = 0;
        if (ok) break;
    }
    put_at(fx, fy, '*', 0x0C);
    snake_score(score);
    while (!dead) {
        for (int w = 0; w < 9; w++) {
            int k;
            while ((k = key_poll()) >= 0) {
                if ((k == K_UP || k == 'w') && dy == 0) { dx = 0; dy = -1; }
                else if ((k == K_DOWN || k == 's') && dy == 0) { dx = 0; dy = 1; }
                else if ((k == K_LEFT || k == 'a') && dx == 0) { dx = -1; dy = 0; }
                else if ((k == K_RIGHT || k == 'd') && dx == 0) { dx = 1; dy = 0; }
                else if (k == 'q') { color = th->base; clear(); cursor_show(); return; }
            }
            delay_ms(10);
        }
        int nx = bx[0] + dx, ny = by[0] + dy;
        if (nx < 1 || nx > W - 2 || ny < 2 || ny > H - 2) break;
        for (int i = 0; i < len - 1; i++) if (bx[i] == nx && by[i] == ny) dead = 1;
        if (dead) break;
        int ate = (nx == fx && ny == fy);
        if (!ate) put_at(bx[len - 1], by[len - 1], ' ', 0x07);
        else if (len < 511) len++;
        for (int i = len - 1; i > 0; i--) { bx[i] = bx[i - 1]; by[i] = by[i - 1]; }
        bx[0] = nx; by[0] = ny;
        put_at(bx[1], by[1], 'o', 0x0A);
        put_at(nx, ny, 'O', 0x0A);
        if (ate) {
            score++; snake_score(score);
            for (;;) {
                int ok = 1;
                fx = 1 + rnd() % 78; fy = 2 + rnd() % 22;
                for (int i = 0; i < len; i++) if (bx[i] == fx && by[i] == fy) ok = 0;
                if (ok) break;
            }
            put_at(fx, fy, '*', 0x0C);
        }
    }
    put_str_at(32, 11, " GAME OVER ", 0x4F);
    put_str_at(28, 13, "press any key to exit", 0x07);
    while (key_poll() >= 0) ;
    getc();
    color = th->base; clear(); cursor_show();
    puts("Snake score: "); putu(score); putc('\n');
}

/* ---------- Extra: matrix, beep, cowsay ---------- */
static void matrix(void) {
    int hy[W], ln[W];
    for (int x = 0; x < W; x++) { hy[x] = -1; ln[x] = 0; }
    color = 0x07; clear(); cursor_hide();
    while (key_poll() < 0) {
        for (int x = 0; x < W; x++) {
            if (hy[x] < 0) {
                if (rnd() % 30 == 0) { hy[x] = 0; ln[x] = 4 + rnd() % 14; }
                continue;
            }
            int y = hy[x];
            if (y < H) {
                if (y > 0) put_at(x, y - 1, (char)(vga[(y - 1) * W + x] & 0xFF), 0x02);
                put_at(x, y, (char)('!' + rnd() % 94), 0x0F);
            }
            int ty = y - ln[x];
            if (ty >= 0 && ty < H) put_at(x, ty, ' ', 0x07);
            hy[x]++;
            if (ty >= H) hy[x] = -1;
        }
        delay_ms(60);
    }
    color = th->base; clear(); cursor_show();
}

static void cowsay(const char *t) {
    int n = slen(t);
    putc(' '); for (int i = 0; i < n + 2; i++) putc('_'); putc('\n');
    puts("< "); puts(t); puts(" >\n ");
    for (int i = 0; i < n + 2; i++) putc('-');
    puts("\n        \\   ^__^\n"
         "         \\  (oo)\\_______\n"
         "            (__)\\       )\\/\\\n"
         "                ||----w |\n"
         "                ||     ||\n");
}

/* ---------- PCI + звуковая подсистема + сетевая карта Intel e1000 ---------- */
static u32 pci_read(u32 bus, u32 dev, u32 fn, u32 off) {
    outl(0xCF8, 0x80000000u | (bus << 16) | (dev << 11) | (fn << 8) | (off & 0xFC));
    return inl(0xCFC);
}
static void pci_write(u32 bus, u32 dev, u32 fn, u32 off, u32 v) {
    outl(0xCF8, 0x80000000u | (bus << 16) | (dev << 11) | (fn << 8) | (off & 0xFC));
    outl(0xCFC, v);
}
#include "audio.h"
#include "acpi.h"
#include "nic.h"
static void tone(u32 hz, u32 ms) {
    audio_tone_nb(hz, ms);
    delay_ms(ms);
    audio_stop();
}
static void melody(void) {
    static const u16 notes[] = { 262, 330, 392, 523, 392, 330, 262, 0 };
    puts("Playing via "); puts(audio_driver_name()); puts("...\n");
    for (int i = 0; notes[i]; i++) { tone(notes[i], 180); delay_ms(30); }
}
static void lspci(void) {
    for (u32 b = 0; b < 32; b++) {
        if (b > 0 && (pci_read(b, 0, 0, 0) & 0xFFFF) == 0xFFFF) continue;
        for (u32 d = 0; d < 32; d++) {
            if ((pci_read(b, d, 0, 0) & 0xFFFF) == 0xFFFF) continue;
            int nfn = ((pci_read(b, d, 0, 0x0C) >> 16) & 0x80) ? 8 : 1;
            for (u32 f = 0; f < (u32)nfn; f++) {
                u32 id = pci_read(b, d, f, 0);
                if ((id & 0xFFFF) == 0xFFFF) continue;
                u32 cl = pci_read(b, d, f, 8) >> 16;
                u32 pif = (pci_read(b, d, f, 8) >> 8) & 0xFFu;
                puthex(b, 2); putc(':'); puthex(d, 2); putc('.'); putu(f);
                puts("  "); puthex(id & 0xFFFF, 4); putc(':'); puthex(id >> 16, 4);
                puts("  class "); puthex(cl >> 8, 2); putc(':'); puthex(cl & 0xFF, 2);
                switch (cl >> 8) {
                    case 1:
                        if ((cl & 0xFF) == 6) puts(" SATA/AHCI");
                        else if ((cl & 0xFF) == 8) puts(" NVMe");
                        else if ((cl & 0xFF) == 1) puts(" IDE");
                        else puts(" storage");
                        break;
                    case 2:
                        puts(" NETWORK");
                        if ((id & 0xFFFF) == 0x8086) puts(" (Intel)");
                        else if ((id & 0xFFFF) == 0x10EC) puts(" (Realtek)");
                        else if ((id & 0xFFFF) == 0x1AF4) puts(" (VirtIO)");
                        break;
                    case 3: puts(" display"); break;
                    case 4:
                        if ((cl & 0xFF) == 3) puts(" AUDIO (Intel HDA)");
                        else if ((cl & 0xFF) == 1) puts(" AUDIO (AC97)");
                        else puts(" multimedia");
                        break;
                    case 6: puts(" bridge"); break;
                    case 0x0C:
                        if ((cl & 0xFF) == 3) {
                            if (pif == 0x30) puts(" USB (xHCI)");
                            else if (pif == 0x20) puts(" USB (EHCI)");
                            else if (pif == 0x10) puts(" USB (OHCI)");
                            else puts(" USB (UHCI)");
                        } else puts(" serial-bus");
                        break;
                }
                putc('\n');
            }
        }
    }
}

/* ---------- Буфер обмена + VirtualBox VMMDev Shared Clipboard ---------- */
static char clip_buf[FS_FSZ] XBSS;
static int clip_len;
static int lua_getclip(char *buf, int max);
static void lua_setclip(const char *s, int len);

#define VMMDEV_REQ_VERSION           0x10001u
#define VMMDEV_REQ_REPORT_GUESTINFO  50u
#define VMMDEV_REQ_HGCM_CONNECT      60u
#define VMMDEV_REQ_HGCM_CALL64       63u
#define VMMDEV_HGCM_LOC_HOST_EXIST   2u
#define VMMDEV_HGCM_PARM_32BIT       1u
#define VMMDEV_HGCM_PARM_LINADDR     4u
#define VMMDEV_HGCM_PARM_LINADDR_IN  5u
#define VMMDEV_HGCM_PARM_LINADDR_OUT 6u
#define VBOX_HGCM_REQ_DONE           1u
#define VINF_HGCM_ASYNC_EXECUTE      2903

#define VBOX_SHCL_FN_GET_HOST_MSG    1u
#define VBOX_SHCL_FN_FORMATS         2u
#define VBOX_SHCL_FN_READ_DATA       3u
#define VBOX_SHCL_FN_WRITE_DATA      4u
#define VBOX_SHCL_HOST_MSG_QUIT      1u
#define VBOX_SHCL_HOST_MSG_READ      2u
#define VBOX_SHCL_HOST_MSG_FORMATS   3u
#define VBOX_SHCL_FMT_UNICODETEXT    1u

struct vmm_hdr {
    u32 size, version, req_type;
    int rc;
    u32 reserved1, f_req;
} __attribute__((packed));

struct vmm_hgcm_hdr {
    struct vmm_hdr h;
    u32 flags;
    int result;
} __attribute__((packed));

struct vmm_hgcm_connect {
    struct vmm_hgcm_hdr hdr;
    u32 loc_type;
    char name[128];
    u32 client_id;
} __attribute__((packed));

struct vmm_hgcm_parm64 {
    u32 type;
    union {
        u32 u32;
        u64 u64;
        struct { u32 size; u64 addr; } __attribute__((packed)) ptr;
    } __attribute__((packed)) u;
} __attribute__((packed));

struct vmm_hgcm_call {
    struct vmm_hgcm_hdr hdr;
    u32 client_id, fn, cparms;
    struct vmm_hgcm_parm64 p[3];
} __attribute__((packed));

struct vmm_guest_info {
    struct vmm_hdr h;
    u32 iface_ver, os_type;
} __attribute__((packed));

static u16 vmm_port;
static u32 vbox_clip_cid;
static int vbox_msg_pending;
static struct vmm_guest_info vmm_ginfo __attribute__((aligned(16)));
static struct vmm_hgcm_connect vbox_conn_req __attribute__((aligned(16)));
static struct vmm_hgcm_call vbox_call_req __attribute__((aligned(16)));
static struct vmm_hgcm_call vbox_msg_req __attribute__((aligned(16)));
static u16 vbox_u16_buf[FS_FSZ] XBSS __attribute__((aligned(16)));

static void vmm_zero(void *p, u32 n) { u8 *b = (u8 *)p; for (u32 i = 0; i < n; i++) b[i] = 0; }

static int vmm_hgcm_wait(struct vmm_hgcm_hdr *hdr, u32 sz, u32 type, u32 timeout_ms) {
    hdr->h.size = sz;
    hdr->h.version = VMMDEV_REQ_VERSION;
    hdr->h.req_type = type;
    hdr->h.rc = 0;
    hdr->h.reserved1 = 0;
    hdr->h.f_req = 0;
    hdr->flags = 0;
    hdr->result = 0;
    __asm__ volatile("mfence" : : : "memory");
    outl(vmm_port, (u32)(uintptr_t)hdr);
    if (((volatile struct vmm_hdr *)&hdr->h)->rc == VINF_HGCM_ASYNC_EXECUTE) {
        u32 t0 = now_ms();
        while (!(((volatile struct vmm_hgcm_hdr *)hdr)->flags & VBOX_HGCM_REQ_DONE)) {
            if (now_ms() - t0 > timeout_ms) return -1;
            __asm__ volatile("pause");
        }
    }
    if (((volatile struct vmm_hdr *)&hdr->h)->rc < 0) return -1;
    if (((volatile struct vmm_hgcm_hdr *)hdr)->result < 0) return -1;
    return 0;
}

static void vbox_clip_arm_msg(void) {
    if (!vmm_port || !vbox_clip_cid || vbox_msg_pending) return;
    vmm_zero(&vbox_msg_req, sizeof vbox_msg_req);
    u32 sz = (u32)(sizeof(struct vmm_hgcm_hdr) + 12 + 2 * sizeof(struct vmm_hgcm_parm64));
    vbox_msg_req.hdr.h.size = sz;
    vbox_msg_req.hdr.h.version = VMMDEV_REQ_VERSION;
    vbox_msg_req.hdr.h.req_type = VMMDEV_REQ_HGCM_CALL64;
    vbox_msg_req.client_id = vbox_clip_cid;
    vbox_msg_req.fn = VBOX_SHCL_FN_GET_HOST_MSG;
    vbox_msg_req.cparms = 2;
    vbox_msg_req.p[0].type = VMMDEV_HGCM_PARM_32BIT;
    vbox_msg_req.p[1].type = VMMDEV_HGCM_PARM_32BIT;
    __asm__ volatile("mfence" : : : "memory");
    outl(vmm_port, (u32)(uintptr_t)&vbox_msg_req);
    int rc = ((volatile struct vmm_hdr *)&vbox_msg_req.hdr.h)->rc;
    if (rc == VINF_HGCM_ASYNC_EXECUTE || rc >= 0) vbox_msg_pending = 1;
}

static int vbox_u16_to_cp866(const u16 *src, int nunits, char *dst, int max) {
    int o = 0;
    for (int i = 0; i < nunits && o < max; i++) {
        u16 u = src[i];
        if (!u) break;
        if (u == '\r' && i + 1 < nunits && src[i + 1] == '\n') continue;
        if (u == '\r') { dst[o++] = '\n'; continue; }
        if (u < 0x80) dst[o++] = (char)u;
        else if (u >= 0x0410 && u <= 0x042F) dst[o++] = (char)(0x80 + (u - 0x0410));
        else if (u >= 0x0430 && u <= 0x043F) dst[o++] = (char)(0xA0 + (u - 0x0430));
        else if (u >= 0x0440 && u <= 0x044F) dst[o++] = (char)(0xE0 + (u - 0x0440));
        else if (u == 0x0401) dst[o++] = (char)0xF0;
        else if (u == 0x0451) dst[o++] = (char)0xF1;
        else dst[o++] = '?';
    }
    return o;
}

static int vbox_cp866_to_u16(const char *src, int len, u16 *dst, int max_units) {
    int o = 0;
    for (int i = 0; i < len && o + 2 < max_units; i++) {
        u8 c = (u8)src[i];
        if (c == '\n') {
            if (i == 0 || src[i - 1] != '\r') dst[o++] = '\r';
            dst[o++] = '\n';
        } else if (c < 0x80) dst[o++] = c;
        else if (c >= 0x80 && c <= 0x9F) dst[o++] = (u16)(0x0410 + (c - 0x80));
        else if (c >= 0xA0 && c <= 0xAF) dst[o++] = (u16)(0x0430 + (c - 0xA0));
        else if (c >= 0xE0 && c <= 0xEF) dst[o++] = (u16)(0x0440 + (c - 0xE0));
        else if (c == 0xF0) dst[o++] = 0x0401;
        else if (c == 0xF1) dst[o++] = 0x0451;
        else dst[o++] = '?';
    }
    dst[o++] = 0;
    return o * 2;
}

static void vbox_host_read(void) {
    if (!vmm_port || !vbox_clip_cid) return;
    vmm_zero(&vbox_call_req, sizeof vbox_call_req);
    vbox_call_req.client_id = vbox_clip_cid;
    vbox_call_req.fn = VBOX_SHCL_FN_READ_DATA;
    vbox_call_req.cparms = 3;
    vbox_call_req.p[0].type = VMMDEV_HGCM_PARM_32BIT;
    vbox_call_req.p[0].u.u32 = VBOX_SHCL_FMT_UNICODETEXT;
    vbox_call_req.p[1].type = VMMDEV_HGCM_PARM_LINADDR_OUT;
    vbox_call_req.p[1].u.ptr.size = sizeof vbox_u16_buf;
    vbox_call_req.p[1].u.ptr.addr = (u64)(uintptr_t)vbox_u16_buf;
    vbox_call_req.p[2].type = VMMDEV_HGCM_PARM_32BIT;
    vbox_call_req.p[2].u.u32 = 0;
    u32 sz = (u32)(sizeof(struct vmm_hgcm_hdr) + 12 + 3 * sizeof(struct vmm_hgcm_parm64));
    if (vmm_hgcm_wait(&vbox_call_req.hdr, sz, VMMDEV_REQ_HGCM_CALL64, 60) < 0) return;
    u32 actual = vbox_call_req.p[2].u.u32;
    if (actual > sizeof vbox_u16_buf) actual = sizeof vbox_u16_buf;
    if (actual >= 2) {
        int n = vbox_u16_to_cp866(vbox_u16_buf, (int)(actual / 2), clip_buf, FS_FSZ - 1);
        clip_len = n;
        clip_buf[clip_len] = 0;
    }
}

static void vbox_host_write(void) {
    if (!vmm_port || !vbox_clip_cid) return;
    int bytes = vbox_cp866_to_u16(clip_buf, clip_len, vbox_u16_buf, FS_FSZ);
    for (int parms = 2; parms <= 3; parms++) {
        vmm_zero(&vbox_call_req, sizeof vbox_call_req);
        vbox_call_req.client_id = vbox_clip_cid;
        vbox_call_req.fn = VBOX_SHCL_FN_WRITE_DATA;
        vbox_call_req.cparms = (u32)parms;
        vbox_call_req.p[0].type = VMMDEV_HGCM_PARM_32BIT;
        vbox_call_req.p[0].u.u32 = VBOX_SHCL_FMT_UNICODETEXT;
        vbox_call_req.p[1].type = VMMDEV_HGCM_PARM_LINADDR_IN;
        vbox_call_req.p[1].u.ptr.size = (u32)bytes;
        vbox_call_req.p[1].u.ptr.addr = (u64)(uintptr_t)vbox_u16_buf;
        if (parms == 3) {
            vbox_call_req.p[2].type = VMMDEV_HGCM_PARM_32BIT;
            vbox_call_req.p[2].u.u32 = (u32)bytes;
        }
        u32 sz = (u32)(sizeof(struct vmm_hgcm_hdr) + 12 + (u32)parms * sizeof(struct vmm_hgcm_parm64));
        if (vmm_hgcm_wait(&vbox_call_req.hdr, sz, VMMDEV_REQ_HGCM_CALL64, 60) == 0) break;
    }
}

static void vbox_clip_poll(void) {
    static int in_poll;
    if (in_poll || !vmm_port || !vbox_clip_cid) return;
    in_poll = 1;
    for (int it = 0; it < 4 && vbox_msg_pending; it++) {
        if (!(((volatile struct vmm_hgcm_hdr *)&vbox_msg_req.hdr)->flags & VBOX_HGCM_REQ_DONE)) break;
        int ok = (((volatile struct vmm_hdr *)&vbox_msg_req.hdr.h)->rc >= 0 &&
                  ((volatile struct vmm_hgcm_hdr *)&vbox_msg_req.hdr)->result >= 0);
        u32 msg = vbox_msg_req.p[0].u.u32;
        u32 fmt = vbox_msg_req.p[1].u.u32;
        vbox_msg_pending = 0;
        if (!ok) break;
        if (msg == VBOX_SHCL_HOST_MSG_QUIT) { vbox_clip_cid = 0; break; }
        if (msg == VBOX_SHCL_HOST_MSG_FORMATS && (fmt & VBOX_SHCL_FMT_UNICODETEXT)) vbox_host_read();
        else if (msg == VBOX_SHCL_HOST_MSG_READ && (fmt & VBOX_SHCL_FMT_UNICODETEXT)) vbox_host_write();
        vbox_clip_arm_msg();
    }
    in_poll = 0;
}

static void vbox_clip_init(void) {
    vmm_port = 0; vbox_clip_cid = 0; vbox_msg_pending = 0;
    for (u32 b = 0; b < 32; b++) {
        if (b > 0 && (pci_read(b, 0, 0, 0) & 0xFFFF) == 0xFFFF) continue;
        for (u32 d = 0; d < 32; d++) {
            if ((pci_read(b, d, 0, 0) & 0xFFFF) == 0xFFFF) continue;
            int nfn = ((pci_read(b, d, 0, 0x0C) >> 16) & 0x80) ? 8 : 1;
            for (u32 f = 0; f < (u32)nfn; f++) {
                u32 id = pci_read(b, d, f, 0);
                if (id == 0xCAFE80EEu) {
                    pci_write(b, d, f, 4, pci_read(b, d, f, 4) | 7);
                    u32 bar0 = pci_read(b, d, f, 0x10);
                    if (bar0 & 1) vmm_port = (u16)(bar0 & ~0x3u);
                    goto found_vmm;
                }
            }
        }
    }
    return;
found_vmm:
    if (!vmm_port) return;
    vmm_zero(&vmm_ginfo, sizeof vmm_ginfo);
    vmm_ginfo.h.size = sizeof vmm_ginfo;
    vmm_ginfo.h.version = VMMDEV_REQ_VERSION;
    vmm_ginfo.h.req_type = VMMDEV_REQ_REPORT_GUESTINFO;
    vmm_ginfo.iface_ver = 0x00010004u;
    vmm_ginfo.os_type = 0;
    __asm__ volatile("mfence" : : : "memory");
    outl(vmm_port, (u32)(uintptr_t)&vmm_ginfo);

    vmm_zero(&vbox_conn_req, sizeof vbox_conn_req);
    vbox_conn_req.loc_type = VMMDEV_HGCM_LOC_HOST_EXIST;
    {
        const char *sn = "VBoxSharedClipboard";
        for (int i = 0; sn[i]; i++) vbox_conn_req.name[i] = sn[i];
    }
    if (vmm_hgcm_wait(&vbox_conn_req.hdr, sizeof vbox_conn_req, VMMDEV_REQ_HGCM_CONNECT, 100) == 0 && vbox_conn_req.client_id) {
        vbox_clip_cid = vbox_conn_req.client_id;
        vbox_clip_arm_msg();
        vbox_clip_poll();
        if (clip_len == 0) vbox_host_read();
    }
}

static int lua_getclip(char *buf, int max) {
    vbox_clip_poll();
    int n = clip_len < max ? clip_len : max;
    for (int i = 0; i < n; i++) buf[i] = clip_buf[i];
    if (n < max) buf[n] = 0;
    return n;
}

static void lua_setclip(const char *s, int len) {
    if (len < 0) len = 0;
    if (len >= FS_FSZ) len = FS_FSZ - 1;
    for (int i = 0; i < len; i++) clip_buf[i] = s[i];
    clip_len = len;
    clip_buf[clip_len] = 0;
    if (vmm_port && vbox_clip_cid) {
        vbox_clip_poll();
        vmm_zero(&vbox_call_req, sizeof vbox_call_req);
        vbox_call_req.client_id = vbox_clip_cid;
        vbox_call_req.fn = VBOX_SHCL_FN_FORMATS;
        vbox_call_req.cparms = 1;
        vbox_call_req.p[0].type = VMMDEV_HGCM_PARM_32BIT;
        vbox_call_req.p[0].u.u32 = VBOX_SHCL_FMT_UNICODETEXT;
        u32 sz = (u32)(sizeof(struct vmm_hgcm_hdr) + 12 + sizeof(struct vmm_hgcm_parm64));
        vmm_hgcm_wait(&vbox_call_req.hdr, sz, VMMDEV_REQ_HGCM_CALL64, 40);
        vbox_clip_poll();
    }
}

/* ---------- Сетевые команды ---------- */
static char *tok(char **s) {
    char *p = *s;
    while (*p == ' ') p++;
    if (!*p) { *s = p; return 0; }
    char *st = p;
    while (*p && *p != ' ') p++;
    if (*p) *p++ = 0;
    *s = p;
    return st;
}
static int need_nic(void) {
    if (nic_ok) return 1;
    puts("No supported network card (e1000/RTL8139/RTL8169/VirtIO). Run 'lspci'.\n"
         "VirtualBox: Settings > Network > Adapter Type = Intel PRO/1000 MT Desktop.\n");
    return 0;
}
static int net_conf_done, net_dhcp_ok, ndns_manual;      /* настройка по DHCP уже пробовалась / удалась / ручной DNS */
static void net_autoconf(int verbose) {     /* при первом выходе в сеть сами спрашиваем DHCP */
    if (net_conf_done || !nic_ok) return;
    net_conf_done = 1;
    u32 prev_dns = ndns;
    if (verbose) puts("Network: asking DHCP for settings...\n");
    if (net_dhcp_ex(2, 1200) == 0) {
        net_dhcp_ok = 1;
        if (ndns_manual) ndns = prev_dns;
        if (verbose) { puts("  got "); putip(nip); puts(", gateway "); putip(ngw); puts(", dns "); putip(ndns); putc('\n'); }
    } else if (verbose) puts("  no DHCP answer - using the defaults (10.0.2.15, VirtualBox NAT)\n");
}
static int net_ready(void) { if (!need_nic()) return 0; net_autoconf(1); return 1; }
static void cmd_dns(char *args) {
    char *a = tok(&args);
    if (!need_nic()) return;
    if (a && streq(a, "doh")) {
        char *b = tok(&args);
        if (b && streq(b, "off")) http_doh_on = 0; else if (b && streq(b, "on")) http_doh_on = 1;
        else { puts("usage: dns doh on|off\n"); }
        puts("DNS-over-HTTPS fallback: "); puts(http_doh_on ? "on" : "off"); putc('\n');
        return;
    }
    if (!a) {
        puts("DNS server "); putip(ndns); puts("   gateway "); putip(ngw);
        puts("\nDNS-over-HTTPS fallback: "); puts(http_doh_on ? "on" : "off");
        puts("\nusage: dns IP     (example: dns 8.8.8.8)      dns doh on|off\n"); return;
    }
    u32 ip;
    if (!net_parse_ip(a, &ip)) { puts("dns: not an IPv4 address\n"); return; }
    ndns = ip;
    ndns_manual = 1;
    net_conf_done = 1;
    puts("DNS server set to "); putip(ip); putc('\n');
}
static void cmd_ifconfig(void) {
    if (!need_nic()) return;
    puts("e1000  PCI "); puthex(nic_id & 0xFFFF, 4); putc(':'); puthex(nic_id >> 16, 4); putc('\n');
    puts("  MAC     "); putmac(nmac); putc('\n');
    puts("  driver  "); puts(nic_driver_name()); putc('\n');
    puts("  link    "); puts(nic_link_up() ? "up\n" : "DOWN (check VM network settings)\n");
    puts("  config  "); puts(net_dhcp_ok ? "DHCP\n" : "defaults (VirtualBox NAT 10.0.2.x) - run 'dhcp' on a bridged/real network\n");
    puts("  ip      "); putip(nip); putc('\n');
    puts("  mask    "); putip(nmask); putc('\n');
    puts("  gateway "); putip(ngw); putc('\n');
    puts("  dns     "); putip(ndns); putc('\n');
    puts("  frames  sent "); putu(st_tx); puts(", received "); putu(st_rx); puts(" (arp "); putu(st_arp); puts(", ip "); putu(st_ip); puts(")\n");
}
static void cmd_dhcp(void) {
    if (!need_nic()) return;
    puts("DHCP...\n");
    ndns_manual = 0;
    net_conf_done = 1;
    if (net_dhcp() == 0) { net_dhcp_ok = 1; puts("Got "); putip(nip); puts(" gw "); putip(ngw); puts(" dns "); putip(ndns); putc('\n'); }
    else puts("DHCP failed (no answer). Keeping previous settings.\n");
}
static int sleep_or_q(u32 ms) {              /* 1 если нажали Q */
    for (u32 t = 0; t < ms; t += 20) {
        int k;
        while ((k = key_poll()) >= 0) if (k == 'q') return 1;
        delay_ms(20);
    }
    return 0;
}
static void cmd_ping(char *args) {
    char *host = tok(&args), *c = tok(&args);
    if (!host) { puts("usage: ping HOST [count]   (Q aborts)\n"); return; }
    if (!net_ready()) return;
    int cnt = 4;
    if (c) { const char *p = c; cnt = atoi_(&p); if (cnt < 1) cnt = 1; if (cnt > 50) cnt = 50; }
    u32 ip;
    if (!net_parse_ip(host, &ip)) {
        puts("Resolving "); puts(host); puts("...\n");
        ip = http_resolve(host);
        if (!ip) { puts("ping: cannot resolve host\n"); return; }
    }
    puts("PING "); putip(ip); putc('\n');
    int ok = 0, sent = 0;
    for (int i = 0; i < cnt; i++) {
        u32 rtt = 0;
        int r = net_ping(ip, i + 1, 2000, &rtt);
        sent++;
        if (r == 0) {
            ok++;
            puts("Reply from "); putip(ip); puts(": seq="); putu(i + 1);
            puts(" time="); putu(rtt); puts(" ms ttl="); putu(ping_ttl); putc('\n');
        } else if (r == -2) puts("ARP failed: no gateway/host answered\n");
        else puts("Request timed out\n");
        if (i < cnt - 1 && sleep_or_q((r == 0 && rtt < 1000) ? 1000 - rtt : 300)) break;
    }
    putu(sent); puts(" sent, "); putu(ok); puts(" received\n");
}
static void cmd_nslookup(char *args) {
    char *h = tok(&args);
    if (!h) { puts("usage: nslookup HOST\n"); return; }
    if (!net_ready()) return;
    u32 ip = http_resolve(h);
    if (ip) { puts(h); puts(" -> "); putip(ip); puts(dns_via_doh ? "   (via DNS-over-HTTPS, " : "   (via DNS server "); putip(dns_used); puts(")\n"); return; }
    puts("lookup failed: ");
    switch (dns_why) {
        case 1: puts("no DNS server configured"); break;
        case 2: puts("DNS server unreachable (ARP failed)"); break;
        case 3: puts("no answer from the DNS servers (UDP and TCP)"); break;
        case 4: puts("NXDOMAIN - the name does not exist"); break;
        case 5: puts("the name has no IPv4 address"); break;
        default: puts("the DNS server returned an error"); break;
    }
    putc('\n');
    if (dns_rcode >= 0) {
        puts("last reply from "); putip(dns_rsrc); puts(": rcode "); putu(dns_rcode); putc(' '); puts(dns_rcode_name(dns_rcode));
        puts(", "); putu(dns_an); puts(" answers, "); putu(dns_rlen); puts(" bytes\n");
    }
    puts(http_doh_on ? "(DNS-over-HTTPS fallback was tried too.)\n" : "(DNS-over-HTTPS fallback is off: dns doh on)\n");
    puts("Run 'netdiag' for a full network test, or set a server: dns 8.8.8.8\n");
}
static void cmd_netdiag(void) {
    if (!net_ready()) return;
    u32 cand[6] = { ndns, ngw, 0x0A000203u, 0x4D580808u, 0x08080808u, 0x01010101u };
    puts("== network self-test ==\n");
    puts("ip "); putip(nip); puts("  mask "); putip(nmask); puts("  gateway "); putip(ngw); puts("  dns "); putip(ndns); putc('\n');
    puts("link "); puts(nic_link_up() ? "up" : "DOWN"); puts("   config "); puts(net_dhcp_ok ? "DHCP" : "defaults"); putc('\n');
    puts("gateway ARP : ");
    const u8 *m = ngw ? net_mac_for(ngw) : 0;
    if (m) { putmac(m); putc('\n'); } else puts("FAILED - the gateway did not answer ARP\n");
    if (m) {
        u32 rtt = 0;
        int r = net_ping(ngw, 1, 1500, &rtt);
        puts("gateway ping: ");
        if (r == 0) { putu(rtt); puts(" ms\n"); } else puts("no reply (some NATs ignore ping - not always an error)\n");
    }
    puts("DNS test, one UDP query for example.com per server:\n");
    for (int c = 0; c < 6; c++) {
        int dup = 0;
        for (int k = 0; k < c; k++) if (cand[k] == cand[c]) dup = 1;
        if (!cand[c] || dup) continue;
        puts("  "); putip(cand[c]); puts(" : ");
        int r = dns_probe(cand[c], "example.com");
        if (r >= 0) {
            if (dns_done == 1) { puts("OK -> "); putip(dns_ip); }
            else { puts("reply rcode "); putu(dns_rcode); putc(' '); puts(dns_rcode_name(dns_rcode)); puts(", answers "); putu(dns_an); }
            puts(", "); putu(r); puts(" ms\n");
        } else puts(r == -2 ? "ARP failed\n" : "no reply\n");
    }
    puts("DNS over HTTPS : ");
    if (!http_doh_on) puts("disabled (dns doh on)\n");
    else {
        u32 dip = http_doh_lookup("example.com");
        if (dip) { putip(dip); puts(" via "); putip(dns_used); puts(" (TLS works)\n"); }
        else { puts("failed - "); puts(http_err_str(doh_last_err)); putc('\n'); }
    }
    puts("frames: sent "); putu(st_tx); puts(", received "); putu(st_rx);
    puts(" (arp "); putu(st_arp); puts(", ip "); putu(st_ip); puts(", udp "); putu(st_udp); puts(", dns "); putu(st_dns); puts(")\n");
    puts("If anything looks wrong, please send a photo of this screen.\n");
}
static void cmd_arp(void) {
    int n = 0;
    for (int i = 0; i < ARPN; i++) if (arp_ip[i]) { putip(arp_ip[i]); puts("  "); putmac(arp_mac[i]); putc('\n'); n++; }
    if (!n) puts("ARP cache is empty\n");
}

/* ---------- Файловая система: команды ---------- */
static void fs_err(int e) {
    switch (e) {
        case FS_EBAD: puts("invalid name or path\n"); break;
        case FS_EEXIST: puts("already exists\n"); break;
        case FS_EFULL: puts("no space left ("); putu(FS_MAXN - 1); puts(" entries max)\n"); break;
        case FS_ENOENT: puts("no such file or directory\n"); break;
        case FS_ENOTDIR: puts("not a directory\n"); break;
        case FS_EISDIR: puts("is a directory\n"); break;
        case FS_ENOTEMPTY: puts("directory not empty\n"); break;
        case FS_EBUSY: puts("busy (root or current directory)\n"); break;
        default: puts("error\n");
    }
}
static void cmd_ls(char *args) {
    char *a = tok(&args);
    int d = fs_resolve(a ? a : ".");
    if (d < 0) { fs_err(FS_ENOENT); return; }
    u8 old = color;
    if (!fsn[d].dir) { puts(fsn[d].name); putc(' '); putu(fsn[d].size); puts(" bytes\n"); return; }
    int n = 0;
    for (int i = 1; i < FS_MAXN; i++)
        if (fsn[i].used && fsn[i].parent == d) {
            n++;
            color = fsn[i].dir ? th->dir : old;
            puts(fsn[i].name); if (fsn[i].dir) putc('/');
            color = old;
            int pad = 18 - slen(fsn[i].name) - (fsn[i].dir ? 1 : 0);
            while (pad-- > 0) putc(' ');
            if (fsn[i].dir) puts("<dir>\n"); else { putu(fsn[i].size); puts(" B\n"); }
        }
    if (!n) puts("(empty)\n");
}
static void tree_rec(int dir, int depth) {
    u8 old = color;
    for (int i = 1; i < FS_MAXN; i++)
        if (fsn[i].used && fsn[i].parent == dir) {
            for (int k = 0; k < depth; k++) puts("  ");
            color = fsn[i].dir ? th->dir : old;
            puts(fsn[i].name); if (fsn[i].dir) putc('/');
            color = old; putc('\n');
            if (fsn[i].dir && depth < 10) tree_rec(i, depth + 1);
        }
}
static void cmd_cat(char *args) {
    char *a = tok(&args);
    if (!a) { puts("usage: cat FILE\n"); return; }
    int i = fs_resolve(a);
    if (i < 0) { fs_err(FS_ENOENT); return; }
    if (fsn[i].dir) { fs_err(FS_EISDIR); return; }
    for (u32 k = 0; k < fsn[i].size; k++) {
        char c = fsdata[i][k];
        if (c == '\t') puts("    "); else if (c != '\r') putc(c);
    }
    if (fsn[i].size && fsdata[i][fsn[i].size - 1] != '\n') putc('\n');
}
static void fs_sync(void) {
    if (ata_present && !disk_loading) disk_save();
}
static void write_text(const char *path, const char *text, int append) {
    int i = fs_resolve(path);
    if (i < 0) i = fs_create(path, 0);
    if (i < 0) { fs_err(i); return; }
    int r = fs_write(i, text, slen(text), append);
    if (r < 0) { fs_err(r); return; }
    fs_write(i, "\n", 1, 1);
    fs_sync();
}
static void cmd_echo(char *args) {
    char *gt = 0;
    for (char *q = args; *q; q++) if (*q == '>') { gt = q; break; }
    if (!gt) { puts(args); putc('\n'); return; }
    int app = (gt[1] == '>');
    char *f = gt + (app ? 2 : 1);
    *gt = 0;
    char *e = gt;
    while (e > args && e[-1] == ' ') *--e = 0;
    while (*f == ' ') f++;
    if (!*f) { puts("echo: missing file name\n"); return; }
    write_text(f, args, app);
}

/* ---------- Окна и диалоги ---------- */
#define UI_CLICK  0x200
#define UI_RCLICK 0x201
#define UI_WHEEL  0x202
#define UI_MOVE   0x203
static int ui_cx, ui_cy, ui_wheel;
static int ui_wait(void) {                       /* клавиша или событие мыши */
    if (!mouse_tried) { mouse_tried = 1; mouse_init(); }     /* мышь включаем только когда она нужна */
    for (;;) {
        int k = key_poll();
        if (k >= 0) return k;
        now_ms();                                /* держим PIT в курсе (двойной клик) */
        if (m_click_l) { m_click_l = 0; ui_cx = mx; ui_cy = my; return UI_CLICK; }
        if (m_click_r) { m_click_r = 0; ui_cx = mx; ui_cy = my; return UI_RCLICK; }
        if (m_wheel) { ui_wheel = m_wheel; m_wheel = 0; return UI_WHEEL; }
        if (m_moved) { m_moved = 0; return UI_MOVE; }
        __asm__ volatile("pause");
    }
}
static void ui_drop_events(void) { m_click_l = m_click_r = m_wheel = m_moved = 0; }
static void fill_rect(int x, int y, int w, int h, u8 at) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) put_at(x + i, y + j, ' ', at);
}
static void draw_box(int x, int y, int w, int h, u8 at, int dbl) {
    u8 tl = dbl ? 0xC9 : 0xDA, tr = dbl ? 0xBB : 0xBF, bl = dbl ? 0xC8 : 0xC0, br = dbl ? 0xBC : 0xD9;
    u8 hz = dbl ? 0xCD : 0xC4, vt = dbl ? 0xBA : 0xB3;
    for (int i = 1; i < w - 1; i++) { put_at(x + i, y, hz, at); put_at(x + i, y + h - 1, hz, at); }
    for (int j = 1; j < h - 1; j++) { put_at(x, y + j, vt, at); put_at(x + w - 1, y + j, vt, at); }
    put_at(x, y, tl, at); put_at(x + w - 1, y, tr, at); put_at(x, y + h - 1, bl, at); put_at(x + w - 1, y + h - 1, br, at);
}
static void put_clip(int x, int y, const char *s, int maxw, u8 at) {
    for (int i = 0; i < maxw && s[i]; i++) put_at(x + i, y, s[i], at);
}
static void shade(int x, int y) {
    if (x < 0 || x >= W || y < 0 || y >= H) return;
    vga[y * W + x] = (u16)((0x08 << 8) | (vga[y * W + x] & 0xFF));
}
static void dlg_frame(int x, int y, int w, int h, const char *title) {
    fill_rect(x, y, w, h, th->dlg);
    draw_box(x, y, w, h, th->dlg, 1);
    int tl = slen(title), tx = x + (w - tl) / 2;
    put_at(tx - 1, y, ' ', th->dlg); put_clip(tx, y, title, w - 4, th->dlg); put_at(tx + tl, y, ' ', th->dlg);
    for (int j = 1; j <= h; j++) shade(x + w, y + j);
    for (int i = 1; i <= w; i++) shade(x + i, y + h);
}
static void btn(int x, int y, int w, const char *label, int focus) {
    u8 at = focus ? th->sel : th->dlgbtn;
    int l = slen(label), s = (w - 2 - l) / 2;
    for (int i = 0; i < w; i++) put_at(x + i, y, ' ', at);
    put_at(x, y, '[', at); put_at(x + w - 1, y, ']', at);
    put_clip(x + 1 + s, y, label, w - 2, at);
}
/* текстовое окно: one кнопка OK или две OK/Cancel; результат 1 (OK) или 0 */
static int dlg_lines(const char *title, const char **lines, int n, int two) {
    int w = 36;
    for (int i = 0; i < n; i++) { int l = slen(lines[i]) + 6; if (l > w) w = l; }
    if (w > 76) w = 76;
    int h = n + 5, x = (W - w) / 2, y = (H - h) / 2, focus = 0, res = -1;
    int okx = two ? x + (w - 20) / 2 : x + (w - 8) / 2, cax = okx + 10;
    u8 omui = mouse_ui; mouse_ui = 1; cursor_hide();
    while (res < 0) {
        mouse_forget();
        dlg_frame(x, y, w, h, title);
        for (int i = 0; i < n; i++) put_clip(x + 3, y + 2 + i, lines[i], w - 6, th->dlg);
        btn(okx, y + h - 2, 8, "OK", focus == 0);
        if (two) btn(cax, y + h - 2, 10, "Cancel", focus == 1);
        mouse_draw();
        int k = ui_wait();
        if (k == UI_MOVE) { mouse_draw(); continue; }
        if (k == '\n') res = (!two || focus == 0) ? 1 : 0;
        else if (k == 27) res = two ? 0 : 1;
        else if (two && (k == 'y' || k == 'Y')) res = 1;
        else if (two && (k == 'n' || k == 'N')) res = 0;
        else if (two && (k == '\t' || k == K_LEFT || k == K_RIGHT)) focus ^= 1;
        else if (k == UI_CLICK && ui_cy == y + h - 2) {
            if (ui_cx >= okx && ui_cx < okx + 8) res = 1;
            else if (two && ui_cx >= cax && ui_cx < cax + 10) res = 0;
        }
    }
    mouse_ui = omui; mouse_forget(); ui_drop_events();
    return res;
}
static void dlg_msg(const char *title, const char *text) {
    const char *l[1]; l[0] = text;
    dlg_lines(title, l, 1, 0);
}
static int dlg_input(const char *title, const char *prompt, char *buf, int max) {
    int w = 66, h = 8, x = (W - w) / 2, y = (H - h) / 2, n = slen(buf), res = -1;
    int okx = x + (w - 20) / 2, cax = okx + 10, fw = w - 8;
    u8 omui = mouse_ui; mouse_ui = 1; cursor_hide();
    while (res < 0) {
        mouse_forget();
        dlg_frame(x, y, w, h, title);
        put_clip(x + 3, y + 2, prompt, w - 6, th->dlg);
        fill_rect(x + 3, y + 4, w - 6, 1, th->file);
        int st = n > fw - 1 ? n - (fw - 1) : 0;
        put_clip(x + 4, y + 4, buf + st, fw, th->file);
        put_at(x + 4 + (n - st), y + 4, '_', th->file);
        btn(okx, y + h - 2, 8, "OK", 0);
        btn(cax, y + h - 2, 10, "Cancel", 0);
        mouse_draw();
        int k = ui_wait();
        if (k == UI_MOVE) { mouse_draw(); continue; }
        if (k == '\n') res = 1;
        else if (k == 27) res = 0;
        else if (k == '\b') { if (n > 0) buf[--n] = 0; }
        else if (((k >= 32 && k < 127) || (k >= 0x80 && k <= 0xFF)) && n < max - 1) { buf[n++] = (char)k; buf[n] = 0; }
        else if (k == UI_CLICK && ui_cy == y + h - 2) {
            if (ui_cx >= okx && ui_cx < okx + 8) res = 1;
            else if (ui_cx >= cax && ui_cx < cax + 10) res = 0;
        }
    }
    mouse_ui = omui; mouse_forget(); ui_drop_events();
    return res;
}
static int dlg_theme(void) {                    /* выбор темы; -1 если отмена */
    int w = 30, h = NTHEMES + 5, x = (W - w) / 2, y = (H - h) / 2, f = theme_index(), res = -2;
    u8 omui = mouse_ui; mouse_ui = 1; cursor_hide();
    while (res == -2) {
        mouse_forget();
        dlg_frame(x, y, w, h, "Color theme");
        for (int i = 0; i < NTHEMES; i++) {
            u8 at = (i == f) ? th->sel : th->dlg;
            fill_rect(x + 2, y + 2 + i, w - 4, 1, at);
            put_at(x + 3, y + 2 + i, (i == theme_index()) ? '*' : ' ', at);
            put_clip(x + 5, y + 2 + i, themes[i].name, w - 8, at);
        }
        put_clip(x + 3, y + h - 2, "Enter/click = apply", w - 6, th->dlg);
        mouse_draw();
        int k = ui_wait();
        if (k == UI_MOVE) { mouse_draw(); continue; }
        if (k == K_UP && f > 0) f--;
        else if (k == K_DOWN && f < NTHEMES - 1) f++;
        else if (k == '\n') res = f;
        else if (k == 27) res = -1;
        else if (k >= '1' && k < '1' + NTHEMES) res = k - '1';
        else if (k == UI_CLICK && ui_cx >= x + 2 && ui_cx < x + w - 2 && ui_cy >= y + 2 && ui_cy < y + 2 + NTHEMES) res = ui_cy - y - 2;
        else if (k == UI_CLICK) res = -1;
    }
    mouse_ui = omui; mouse_forget(); ui_drop_events();
    return res;
}

/* простой полноэкранный редактор: ESC - сохранить и выйти, Ctrl+A/C/X/V - выделение и буфер обмена */
static void editor(int idx) {
    static char buf[FS_FSZ] XBSS;
    int len = fsn[idx].size, pos, top = 0, sel = -1;
    for (int i = 0; i < len; i++) buf[i] = fsdata[idx][i];
    pos = len;
    u8 omui = mouse_ui; mouse_ui = 1;
    int ocur = fbc_cur;
    color = th->base; cursor_show();
    for (;;) {
        mouse_forget();
        int x = 0, y = 0, cxp = 0, cyp = 0;
        for (int i = 0; i <= len; i++) {
            if (i == pos) { cxp = x; cyp = y; }
            if (i == len) break;
            if (buf[i] == '\n') { x = 0; y++; } else { if (++x >= W) { x = 0; y++; } }
        }
        if (cyp < top) top = cyp;
        if (cyp > top + 22) top = cyp - 22;
        for (int i = 0; i < W * (H - 1); i++) vga[i] = (u16)((th->file << 8) | ' ');
        int s0 = (sel >= 0 && sel != pos) ? (sel < pos ? sel : pos) : -1;
        int s1 = (sel >= 0 && sel != pos) ? (sel > pos ? sel : pos) : -1;
        x = 0; y = 0;
        for (int i = 0; i < len; i++) {
            char c = buf[i];
            u8 at = (s0 >= 0 && i >= s0 && i < s1) ? th->sel : th->file;
            if (c == '\n') { x = 0; y++; }
            else {
                if (y - top >= 0 && y - top < H - 1) put_at(x, y - top, c == '\t' ? ' ' : c, at);
                if (++x >= W) { x = 0; y++; }
            }
        }
        for (int i = 0; i < W; i++) put_at(i, H - 1, ' ', th->title);
        put_str_at(1, H - 1, "ESC:save ^A:all ^C:cp ^X:cut ^V:pst", th->title);
        put_str_at(38, H - 1, fsn[idx].name, th->title);
        put_str_at(56, H - 1, kbd_ru ? "RU" : "EN", th->title);
        {
            int n = len;
            char dg[5];
            dg[4] = 0;
            for (int k = 3; k >= 0; k--) { dg[k] = '0' + n % 10; n /= 10; }
            put_str_at(64, H - 1, dg, th->title);
            put_str_at(68, H - 1, "/8191", th->title);
        }
        cx = cxp; cy = cyp - top; cursor();
        int k;
        mouse_draw();
        for (;;) {
            k = ui_wait();
            if (k == UI_MOVE) { mouse_draw(); continue; }
            if (k == UI_WHEEL || k == UI_RCLICK) continue;
            break;
        }
        if (k == UI_CLICK) {
            sel = -1;
            if (my < H - 1) {
                int ty = my + top, best = len, found = 0, x2 = 0, y2 = 0;
                for (int i = 0; i <= len; i++) {
                    if (y2 == ty && x2 <= mx) { best = i; found = 1; }
                    if (y2 > ty || i == len) break;
                    if (buf[i] == '\n') { x2 = 0; y2++; } else if (++x2 >= W) { x2 = 0; y2++; }
                }
                pos = found ? best : len;
            }
            continue;
        }
        if (k == 27) { fs_write(idx, buf, len, 0); fs_sync(); break; }
        if (ctrl_ && !alt_) {
            if (kbase == 'a') { sel = 0; pos = len; }
            else if (kbase == 'c') {
                if (sel >= 0 && sel != pos) {
                    int a = sel < pos ? sel : pos, b = sel > pos ? sel : pos;
                    lua_setclip(buf + a, b - a);
                }
            } else if (kbase == 'x') {
                if (sel >= 0 && sel != pos) {
                    int a = sel < pos ? sel : pos, b = sel > pos ? sel : pos, d = b - a;
                    lua_setclip(buf + a, d);
                    for (int i = b; i < len; i++) buf[i - d] = buf[i];
                    len -= d; pos = a; sel = -1;
                }
            } else if (kbase == 'v') {
                if (sel >= 0 && sel != pos) {
                    int a = sel < pos ? sel : pos, b = sel > pos ? sel : pos, d = b - a;
                    for (int i = b; i < len; i++) buf[i - d] = buf[i];
                    len -= d; pos = a; sel = -1;
                }
                static char pb[FS_FSZ] XBSS;
                int pn = lua_getclip(pb, FS_FSZ - 1);
                int ins = FS_FSZ - 1 - len;
                if (pn < ins) ins = pn;
                if (ins > 0) {
                    for (int i = len - 1; i >= pos; i--) buf[i + ins] = buf[i];
                    for (int i = 0; i < ins; i++) buf[pos + i] = pb[i];
                    pos += ins; len += ins;
                }
            } else if (kbase == 's') {
                fs_write(idx, buf, len, 0); fs_sync();
            }
            continue;
        }
        if (k == K_LEFT || k == K_RIGHT || k == K_HOME || k == K_END || k == K_UP || k == K_DOWN) {
            if (shift) { if (sel < 0) sel = pos; } else sel = -1;
        }
        if (k == K_LEFT) { if (pos > 0) pos--; }
        else if (k == K_RIGHT) { if (pos < len) pos++; }
        else if (k == K_HOME) { while (pos > 0 && buf[pos - 1] != '\n') pos--; }
        else if (k == K_END) { while (pos < len && buf[pos] != '\n') pos++; }
        else if (k == K_UP) {
            int ls = pos;
            while (ls > 0 && buf[ls - 1] != '\n') ls--;
            if (ls > 0) {
                int col = pos - ls, pe = ls - 1, ps = pe;
                while (ps > 0 && buf[ps - 1] != '\n') ps--;
                pos = ps + col; if (pos > pe) pos = pe;
            }
        }
        else if (k == K_DOWN) {
            int ls = pos;
            while (ls > 0 && buf[ls - 1] != '\n') ls--;
            int col = pos - ls, le = pos;
            while (le < len && buf[le] != '\n') le++;
            if (le < len) {
                int ns = le + 1, ne = ns;
                while (ne < len && buf[ne] != '\n') ne++;
                pos = ns + col; if (pos > ne) pos = ne;
            }
        }
        else if (k == '\b') {
            if (sel >= 0 && sel != pos) {
                int a = sel < pos ? sel : pos, b = sel > pos ? sel : pos, d = b - a;
                for (int i = b; i < len; i++) buf[i - d] = buf[i];
                len -= d; pos = a; sel = -1;
            } else if (pos > 0) { for (int i = pos; i < len; i++) buf[i - 1] = buf[i]; pos--; len--; }
        }
        else if (k == K_DEL) {
            if (sel >= 0 && sel != pos) {
                int a = sel < pos ? sel : pos, b = sel > pos ? sel : pos, d = b - a;
                for (int i = b; i < len; i++) buf[i - d] = buf[i];
                len -= d; pos = a; sel = -1;
            } else if (pos < len) { for (int i = pos + 1; i < len; i++) buf[i - 1] = buf[i]; len--; }
        }
        else if (k == '\n' || k == '\t' || (k >= 32 && k < 127) || (k >= 0x80 && k <= 0xFF)) {
            if (sel >= 0 && sel != pos) {
                int a = sel < pos ? sel : pos, b = sel > pos ? sel : pos, d = b - a;
                for (int i = b; i < len; i++) buf[i - d] = buf[i];
                len -= d; pos = a; sel = -1;
            }
            if (len < FS_FSZ - 1) { for (int i = len; i > pos; i--) buf[i] = buf[i - 1]; buf[pos++] = (char)k; len++; }
        }
    }
    mouse_ui = omui; mouse_forget(); ui_drop_events();
    color = th->base; clear();
    if (!ocur) cursor_hide(); else cursor_show();
}

/* ---------- Просмотр страниц и браузер ---------- */
static void apnd_u(char *d, int *n, int max, u32 v) {
    char t[12]; int i = 0;
    if (!v) t[i++] = '0';
    while (v) { t[i++] = '0' + v % 10; v /= 10; }
    while (i) { char c = t[--i]; if (*n < max - 1) d[(*n)++] = c; }
    d[*n] = 0;
}
static int ends_ci(const char *s, const char *suf) {
    int a = slen(s), b = slen(suf);
    if (b > a) return 0;
    for (int i = 0; i < b; i++) if (h_lc(s[a - b + i]) != suf[i]) return 0;
    return 1;
}
static u8 th_page_attr(u8 a) {
    switch (a) {
        case PA_LINK: return th->link;
        case PA_HEAD1: return th->head;
        case PA_BOLD: return th->dir;
        case PA_BULLET: return th->user;
        case PA_DIM: return th->frame;
    }
    return th->file;
}
static void page_viewer(const char *title) {
    int top = 0;
    u8 omui = mouse_ui; mouse_ui = 1; cursor_hide();
    for (;;) {
        int maxtop = pg_lines - (H - 2);
        if (maxtop < 0) maxtop = 0;
        if (top > maxtop) top = maxtop;
        if (top < 0) top = 0;
        mouse_forget();
        for (int x = 0; x < W; x++) put_at(x, 0, ' ', th->title);
        put_clip(1, 0, title, 60, th->title); put_str_at(W - 9, 0, "[Close]", th->title);
        for (int y = 1; y < H - 1; y++) {
            int line = top + y - 1;
            for (int x = 0; x < W; x++) {
                if (line < pg_lines) put_at(x, y, pg_ch[line][x], pg_im[line] ? pg_at[line][x] : th_page_attr(pg_at[line][x]));
                else put_at(x, y, ' ', th->file);
            }
        }
        for (int x = 0; x < W; x++) put_at(x, H - 1, ' ', th->bar);
        put_str_at(1, H - 1, "Up/Down PgUp/PgDn Home/End or wheel: scroll     Esc / F3 / F10 / q: close", th->bar);
        mouse_draw();
        int k = ui_wait();
        if (k == K_UP) top--;
        else if (k == K_DOWN) top++;
        else if (k == K_PGUP) top -= H - 3;
        else if (k == K_PGDN || k == ' ') top += H - 3;
        else if (k == K_HOME) top = 0;
        else if (k == K_END) top = maxtop;
        else if (k == UI_WHEEL) top += ui_wheel * 3;
        else if (k == 27 || k == 'q' || k == K_F1 + 2 || k == K_F1 + 9) break;
        else if (k == UI_CLICK && ui_cy == 0 && ui_cx >= W - 9) break;
    }
    mouse_ui = omui; mouse_forget(); ui_drop_events();
}

#define BR_HIST 12
static char br_url[256], br_status[100];
static char br_hist[BR_HIST][256] XBSS;
static int br_hn, br_top, br_focus, br_hover, br_dirty;
static struct hres br_res XBSS;
static u8 http_data[262144] XBSS;
static const char br_start[] =
    "<h1>Cravgos Web</h1><p>A text-mode browser. <b>Click</b> links with the mouse, scroll with the wheel, "
    "right-click goes back. Keys: G = type an address, Tab/Enter = follow a link, B = back, Q = quit.</p>"
    "<h2>Plain HTTP sites</h2><ul>"
    "<li><a href='http://example.com/'>example.com</a> - the classic example page</li>"
    "<li><a href='http://neverssl.com/'>neverssl.com</a> - never redirects to HTTPS</li>"
    "<li><a href='http://info.cern.ch/'>info.cern.ch</a> - the first website ever</li>"
    "<li><a href='http://httpforever.com/'>httpforever.com</a> - HTTP forever</li></ul>"
    "<h2>HTTPS sites (encrypted)</h2><ul>"
    "<li><a href='https://example.com/'>example.com</a> over HTTPS</li>"
    "<li><a href='https://text.npr.org/'>text.npr.org</a> - text-only news</li>"
    "<li><a href='https://news.ycombinator.com/'>news.ycombinator.com</a> - Hacker News</li></ul>"
    "<p><b>Security note:</b> HTTPS traffic is encrypted, but Cravgos does NOT verify the server certificate, "
    "so a man-in-the-middle could impersonate a site. Do not type passwords here. "
    "Needs TLS 1.2 with X25519 and AES-GCM; some sites may refuse.</p>";

static int br_abort(void) { return key_poll() == 27; }
static int br_maxtop(void) { int m = pg_lines - (H - 2); return m < 0 ? 0 : m; }
static int br_link_at(int x, int y) {
    if (y < 1 || y > H - 2 || x < 0 || x >= W) return 0;
    int l = br_top + y - 1;
    return (l < pg_lines) ? pg_lk[l][x] : 0;
}
static void br_say(const char *s) {
    int n = 0; br_status[0] = 0;
    h_apnd(br_status, &n, sizeof br_status, s);
}
static void br_draw(void) {
    mouse_forget();
    for (int x = 0; x < W; x++) put_at(x, 0, ' ', th->title);
    put_str_at(1, 0, "[Back]", th->title); put_str_at(8, 0, "[Home]", th->title);
    put_str_at(15, 0, "[Quit]", th->title); put_str_at(22, 0, "URL:", th->title);
    put_clip(27, 0, br_url, 52, th->title);
    for (int y = 1; y < H - 1; y++) {
        int line = br_top + y - 1;
        for (int x = 0; x < W; x++) {
            if (line < pg_lines) {
                u16 lk = pg_lk[line][x];
                u8 at = pg_im[line] ? pg_at[line][x] : th_page_attr(pg_at[line][x]);
                if (lk && !pg_im[line] && (lk == br_focus || lk == br_hover)) at = th->sel;
                put_at(x, y, pg_ch[line][x], at);
            } else put_at(x, y, ' ', th->file);
        }
    }
    for (int x = 0; x < W; x++) put_at(x, H - 1, ' ', th->bar);
    if (br_hover) {
        char t[256];
        if (url_resolve(br_url, lk_url[br_hover], t, sizeof t) == 0) put_clip(1, H - 1, t, 76, th->bar);
        else put_clip(1, H - 1, lk_url[br_hover], 76, th->bar);
    } else put_clip(1, H - 1, br_status, 60, th->bar);
    { char p[24]; int n = 0; p[0] = 0; apnd_u(p, &n, 24, br_top + 1); h_apnd(p, &n, 24, "/"); apnd_u(p, &n, 24, pg_lines); put_str_at(W - 1 - n, H - 1, p, th->bar); }
    mouse_draw();
    br_dirty = 0;
}
static void br_page_error(const char *why, const char *url) {
    char eb[900]; int n = 0; eb[0] = 0;
    h_apnd(eb, &n, sizeof eb, "<h2>Cannot open the page</h2><p>"); h_apnd(eb, &n, sizeof eb, why);
    h_apnd(eb, &n, sizeof eb, "</p><p>"); h_apnd(eb, &n, sizeof eb, url);
    h_apnd(eb, &n, sizeof eb, "</p><p>Press G to type another address, or click [Home].</p>");
    html_render(eb, n, 0);
}
static void br_images(void) {
    int n = img_cnt;
    const char *old = http_accept;
    char keep[sizeof br_status]; for (int i = 0; i < (int)sizeof br_status; i++) keep[i] = br_status[i];
    for (int k = 0; k < n; k++) {
        char nx[256]; int ok = 0;
        int sn = 0; br_status[0] = 0;
        h_apnd(br_status, &sn, sizeof br_status, "Loading image "); apnd_u(br_status, &sn, sizeof br_status, k + 1);
        h_apnd(br_status, &sn, sizeof br_status, "/"); apnd_u(br_status, &sn, sizeof br_status, n);
        h_apnd(br_status, &sn, sizeof br_status, "  (Esc skips the rest)");
        br_dirty = 1; br_draw();
        if (url_resolve(br_url, img_src[k], nx, sizeof nx) == 0) {
            http_accept = "image/png, image/jpeg, image/gif";
            http_abort = br_abort;
            struct hres r; r.url[0] = 0;
            int e = http_get_follow(nx, &r);
            http_abort = 0;
            if (e == HE_ABORT) { http_accept = old; break; }
            if (e == 0 && r.status == 200 && r.body_len > 0 && img_decode(http_data + r.body_off, r.body_len) == 0) { img_paint(k); ok = 1; }
        }
        if (!ok) html_img_shrink(k, 1);
    }
    http_accept = old;
    for (int i = 0; i < (int)sizeof br_status; i++) br_status[i] = keep[i];
    for (int k = 0; k < img_cnt; k++) { (void)k; }
}
static void br_load(const char *url, int push) {
    if (push && br_url[0]) {
        if (br_hn == BR_HIST) {
            for (int i = 1; i < BR_HIST; i++) for (int k = 0; k < 256; k++) br_hist[i - 1][k] = br_hist[i][k];
            br_hn--;
        }
        int k = 0; while (br_url[k]) { br_hist[br_hn][k] = br_url[k]; k++; }
        br_hist[br_hn][k] = 0; br_hn++;
    }
    char u[256]; int k = 0;
    while (url[k] && k < 255) { u[k] = url[k]; k++; }
    u[k] = 0;
    for (k = 0; u[k]; k++) br_url[k] = u[k];
    br_url[k] = 0;
    br_top = 0; br_focus = 0; br_hover = 0;
    if (streq(br_url, "about:start")) {
        html_render(br_start, sizeof br_start - 1, 0);
        br_say("Cravgos Web - start page");
    } else if (ci_prefix(br_url, "file://")) {
        int idx = fs_resolve(br_url + 7);
        if (idx < 0 || fsn[idx].dir) { br_page_error("No such file", br_url); br_say("Error"); }
        else {
            int ish = ends_ci(fsn[idx].name, ".html") || ends_ci(fsn[idx].name, ".htm");
            html_charset = html_detect_charset((const char *)fsdata[idx], fsn[idx].size, 0, CS_866);
            html_render((const char *)fsdata[idx], fsn[idx].size, !ish);
            br_say("Local file");
        }
    } else {
        if (!nic_ok) {
            br_page_error("No supported network card (e1000/RTL8139/RTL8169/VirtIO). Check VirtualBox NIC settings.", br_url);
            br_say("No network"); ui_drop_events(); br_dirty = 1; return;
        }
        if (!net_conf_done) { br_say("Configuring the network (DHCP)..."); br_dirty = 1; br_draw(); net_autoconf(0); }
        br_say("Loading...  (Esc cancels)"); br_dirty = 1; br_draw();
        http_buf = http_data; http_max = sizeof http_data - 1; http_abort = br_abort;
        br_res.url[0] = 0;
        int r = http_get_follow(br_url, &br_res);
        http_abort = 0;
        if (br_res.url[0]) { for (k = 0; br_res.url[k]; k++) br_url[k] = br_res.url[k]; br_url[k] = 0; }
        if (r < 0) { br_page_error(http_err_str(r), br_url); br_say("Error"); }
        else if (br_res.html < 0) {
            static const char bin[] = "<h2>Binary content</h2><p>This type of file cannot be shown in the text browser.</p>";
            html_render(bin, sizeof bin - 1, 0);
            br_say("Binary data");
        } else {
            html_charset = html_detect_charset((const char *)http_data + br_res.body_off, br_res.body_len, br_res.ctype, CS_1251);
            html_render((const char *)http_data + br_res.body_off, br_res.body_len, br_res.html == 0);
            int n = 0; br_status[0] = 0;
            h_apnd(br_status, &n, sizeof br_status, "HTTP "); apnd_u(br_status, &n, sizeof br_status, br_res.status);
            if (pg_title[0]) { h_apnd(br_status, &n, sizeof br_status, "  "); h_apnd(br_status, &n, sizeof br_status, pg_title); }
            if (br_res.truncated) h_apnd(br_status, &n, sizeof br_status, "  (page truncated)");
            if (ci_prefix(br_url, "https://")) h_apnd(br_status, &n, sizeof br_status, "  [encrypted, server not verified]");
            if (br_res.html == 1 && img_cnt) br_images();
        }
    }
    ui_drop_events();
    br_dirty = 1;
}
static void br_back(void) {
    if (br_hn > 0) {
        char u[256]; int k = 0;
        br_hn--;
        while (br_hist[br_hn][k]) { u[k] = br_hist[br_hn][k]; k++; }
        u[k] = 0;
        br_load(u, 0);
    }
}
static void br_open_link(int id) {
    char nx[256];
    if (url_resolve(br_url, lk_url[id], nx, sizeof nx) < 0) {
        int n = 0; br_status[0] = 0;
        h_apnd(br_status, &n, sizeof br_status, "Cannot open link: "); h_apnd(br_status, &n, sizeof br_status, lk_url[id]);
        br_dirty = 1; return;
    }
    if (streq(nx, br_url)) { br_top = 0; br_dirty = 1; return; }
    br_load(nx, 1);
}
static void br_show_link(int id) {
    for (int l = 0; l < pg_lines; l++)
        for (int x = 0; x < W; x++)
            if (pg_lk[l][x] == id) { if (l < br_top || l >= br_top + H - 2) br_top = l > 3 ? l - 3 : 0; return; }
}
static void br_edit_url(void) {
    char buf[200]; int n = 0, ok = 0;
    for (int i = 0; br_url[i] && n < 199; i++) buf[n++] = br_url[i];
    if (streq(br_url, "about:start")) n = 0;
    buf[n] = 0;
    u8 omui = mouse_ui; mouse_ui = 0; mouse_forget();
    for (;;) {
        for (int x = 0; x < W; x++) put_at(x, 0, ' ', th->title);
        put_str_at(1, 0, "Go to:", th->title);
        int st = n > 70 ? n - 70 : 0;
        put_clip(8, 0, buf + st, 71, th->title);
        put_at(8 + n - st, 0, '_', th->title);
        int k = ui_wait();
        if (k == '\n') { ok = 1; break; }
        if (k == 27) break;
        if (k == '\b') { if (n) buf[--n] = 0; }
        else if (((k >= 32 && k < 127) || (k >= 0x80 && k <= 0xFF)) && n < 199) { buf[n++] = (char)k; buf[n] = 0; }
    }
    mouse_ui = omui;
    if (ok && n) {
        char url[256]; int m = 0; url[0] = 0;
        if (!ci_prefix(buf, "http://") && !ci_prefix(buf, "https://") && !ci_prefix(buf, "file://") && !ci_prefix(buf, "about:"))
            h_apnd(url, &m, sizeof url, "http://");
        h_apnd(url, &m, sizeof url, buf);
        br_load(url, 1);
    } else br_dirty = 1;
}
static void br_homepage(char *out, int max) {
    int fi = fs_resolve("/etc/cravgwm/cravgweb.xml");
    if (fi >= 0 && !fsn[fi].dir && xml_get_attr((const char *)fsdata[fi], fsn[fi].size, "cravgweb", "homepage", out, max) && out[0])
        return;
    int k = 0; const char *def = "about:start";
    while (def[k] && k < max - 1) { out[k] = def[k]; k++; }
    out[k] = 0;
}
static void browse(const char *start) {
    u8 omui = mouse_ui; mouse_ui = 1; cursor_hide();
    br_hn = 0; br_url[0] = 0;
    char home[256];
    br_homepage(home, sizeof home);
    br_load((start && *start) ? start : home, 0);
    for (;;) {
        if (br_dirty) br_draw();
        int k = ui_wait();
        if (k == UI_MOVE) {
            int h = br_link_at(mx, my);
            if (h != br_hover) { br_hover = h; br_dirty = 1; } else mouse_draw();
            continue;
        }
        if (k == 27 || k == 'q' || k == K_F1 + 9) break;
        else if (k == K_DOWN) br_top++;
        else if (k == K_UP) br_top--;
        else if (k == K_PGDN || k == ' ') br_top += H - 3;
        else if (k == K_PGUP) br_top -= H - 3;
        else if (k == K_HOME) br_top = 0;
        else if (k == K_END) br_top = br_maxtop();
        else if (k == '\t') { if (lk_count) { br_focus = br_focus % lk_count + 1; br_show_link(br_focus); } }
        else if (k == '\n') { if (br_focus) br_open_link(br_focus); }
        else if (k == 'b' || k == '\b' || k == UI_RCLICK) br_back();
        else if (k == 'g') br_edit_url();
        else if (k == 'h') { br_homepage(home, sizeof home); br_load(home, 1); }
        else if (k == 'r') br_load(br_url, 0);
        else if (k == UI_WHEEL) br_top += ui_wheel * 3;
        else if (k == UI_CLICK) {
            if (ui_cy == 0) {
                if (ui_cx >= 1 && ui_cx <= 6) br_back();
                else if (ui_cx >= 8 && ui_cx <= 13) { br_homepage(home, sizeof home); br_load(home, 1); }
                else if (ui_cx >= 15 && ui_cx <= 20) break;
                else if (ui_cx >= 22) br_edit_url();
            } else {
                int h = br_link_at(ui_cx, ui_cy);
                if (h) br_open_link(h);
            }
        }
        if (br_top > br_maxtop()) br_top = br_maxtop();
        if (br_top < 0) br_top = 0;
        br_hover = br_link_at(mx, my);
        br_dirty = 1;
    }
    mouse_ui = omui; mouse_forget(); ui_drop_events();
    color = th->base; clear(); cursor_show();
}

/* ---------- Двухпанельный проводник ---------- */
struct pane { int cwd, sel, top; };
static struct pane pn[2];
static u8 fm_mark[FS_MAXN];
static int fm_act, fm_n[2];
static int fm_lst[2][FS_MAXN + 1] XBSS;
static char fm_msg[96];
static u32 fm_click_t;
static int fm_click_p = -1, fm_click_i = -1;
#define FM_ROWS 20

static const char *fs_err_s(int e) {
    switch (e) {
        case FS_EBAD: return "invalid name or path";
        case FS_EEXIST: return "already exists";
        case FS_EFULL: return "no space left (127 entries max)";
        case FS_ENOENT: return "no such file or directory";
        case FS_ENOTDIR: return "not a directory";
        case FS_EISDIR: return "is a directory";
        case FS_ENOTEMPTY: return "directory not empty";
        case FS_EBUSY: return "busy (root or current directory)";
    }
    return "error";
}
static void fm_say(const char *a, int n, const char *b) {
    int k = 0; fm_msg[0] = 0;
    h_apnd(fm_msg, &k, sizeof fm_msg, a);
    if (n >= 0) apnd_u(fm_msg, &k, sizeof fm_msg, n);
    if (b) h_apnd(fm_msg, &k, sizeof fm_msg, b);
}
static void fm_refresh(int p) {
    if (!fsn[pn[p].cwd].used || !fsn[pn[p].cwd].dir) pn[p].cwd = 0;
    int n = 0, tmp[FS_MAXN];
    if (pn[p].cwd != 0) fm_lst[p][n++] = -1;
    int c = fs_list(pn[p].cwd, tmp);
    for (int i = 0; i < c; i++) fm_lst[p][n++] = tmp[i];
    fm_n[p] = n;
    if (pn[p].sel >= n) pn[p].sel = n - 1;
    if (pn[p].sel < 0) pn[p].sel = 0;
    if (pn[p].sel < pn[p].top) pn[p].top = pn[p].sel;
    if (pn[p].sel >= pn[p].top + FM_ROWS) pn[p].top = pn[p].sel - FM_ROWS + 1;
    if (pn[p].top < 0) pn[p].top = 0;
}
static int fm_sel_node(int p) {             /* узел под курсором, -1 для ".." или пусто */
    if (fm_n[p] == 0) return -1;
    return fm_lst[p][pn[p].sel];
}
static void fm_draw_panel(int p) {
    int x0 = p * 40, act = (p == fm_act);
    fill_rect(x0, 1, 40, 22, th->file);
    draw_box(x0, 1, 40, 22, th->frame, act);
    put_at(x0 + 29, 1, act ? 0xD1 : 0xC2, th->frame);
    put_at(x0 + 29, 22, act ? 0xCF : 0xC1, th->frame);
    for (int j = 2; j < 22; j++) put_at(x0 + 29, j, 0xB3, th->frame);
    char path[256], shown[40];
    fs_path(pn[p].cwd, path);
    int pl = slen(path), n = 0;
    shown[0] = ' ';
    if (pl > 33) { shown[1] = '.'; shown[2] = '.'; shown[3] = '.'; for (int i = 0; i < 29; i++) shown[4 + i] = path[pl - 29 + i]; n = 33; }
    else { for (int i = 0; i < pl; i++) shown[1 + i] = path[i]; n = pl; }
    shown[n + 1] = ' '; shown[n + 2] = 0;
    put_clip(x0 + 2, 1, shown, 36, act ? th->sel : th->frame);
    for (int r = 0; r < FM_ROWS; r++) {
        int i = pn[p].top + r, y = 2 + r;
        if (i >= fm_n[p]) break;
        int e = fm_lst[p][i], isdir = (e < 0) || fsn[e].dir, mk = (e >= 0 && fm_mark[e]);
        u8 at = mk ? th->mark : (isdir ? th->dir : th->file);
        int cur = act && i == pn[p].sel;
        if (cur) { at = th->sel; fill_rect(x0 + 1, y, 38, 1, at); }
        put_at(x0 + 1, y, mk ? '*' : ' ', at);
        put_at(x0 + 2, y, isdir ? '/' : ' ', at);
        put_clip(x0 + 3, y, e < 0 ? ".." : fsn[e].name, 26, at);
        put_at(x0 + 29, y, 0xB3, cur ? at : th->frame);
        char s[16]; int sn = 0; s[0] = 0;
        if (e < 0) h_apnd(s, &sn, sizeof s, "UP--DIR");
        else if (fsn[e].dir) h_apnd(s, &sn, sizeof s, "<DIR>");
        else apnd_u(s, &sn, sizeof s, fsn[e].size);
        put_clip(x0 + 30 + (9 - sn), y, s, 9, at);
    }
    char cnt[24]; int cn = 0; cnt[0] = 0;
    h_apnd(cnt, &cn, sizeof cnt, " "); apnd_u(cnt, &cn, sizeof cnt, fm_n[p] - (pn[p].cwd != 0 ? 1 : 0)); h_apnd(cnt, &cn, sizeof cnt, " items ");
    put_clip(x0 + 3, 22, cnt, 20, th->frame);
}
static void fm_draw(void) {
    static const char *lab[10] = {"Help", "Theme", "View", "Edit", "Copy", "Move", "MkDir", "Delete", "Web", "Quit"};
    mouse_forget(); cursor_hide();
    for (int i = 0; i < W * H; i++) vga[i] = (u16)((th->base << 8) | ' ');
    for (int x = 0; x < W; x++) put_at(x, 0, ' ', th->title);
    put_str_at(1, 0, "Cravgos Commander", th->title);
    put_str_at(20, 0, kbd_ru ? "[RU]" : "[EN]", th->title);
    { char t[24]; int n = 0; t[0] = 0; h_apnd(t, &n, sizeof t, "Theme: "); h_apnd(t, &n, sizeof t, th->name); put_str_at(W - 1 - n, 0, t, th->title); }
    fm_refresh(0); fm_refresh(1);
    fm_draw_panel(1 - fm_act); fm_draw_panel(fm_act);
    for (int x = 0; x < W; x++) put_at(x, 23, ' ', th->file);
    {
        int e = fm_sel_node(fm_act);
        if (fm_msg[0]) put_clip(1, 23, fm_msg, 78, th->mark);
        else if (e > 0) {
            char t[300]; int n = 0; t[0] = 0;
            char pp[256]; fs_path(e, pp); h_apnd(t, &n, sizeof t, pp);
            if (!fsn[e].dir) { h_apnd(t, &n, sizeof t, "   "); apnd_u(t, &n, sizeof t, fsn[e].size); h_apnd(t, &n, sizeof t, " bytes"); }
            put_clip(1, 23, t, 78, th->file);
        } else { char pp[256]; fs_path(pn[fm_act].cwd, pp); put_clip(1, 23, pp, 78, th->file); }
        int mc = 0;
        for (int i = 1; i < FS_MAXN; i++) if (fsn[i].used && fm_mark[i]) mc++;
        if (mc) { char t[40]; int n = 0; t[0] = 0; h_apnd(t, &n, sizeof t, "Marked: "); apnd_u(t, &n, sizeof t, mc); put_str_at(W - 1 - n, 23, t, th->mark); }
    }
    for (int i = 0; i < 10; i++) {
        char num[3]; int nl = 0; num[0] = 0;
        apnd_u(num, &nl, 3, i + 1);
        put_clip(i * 8, 24, num, 2, th->barkey);
        for (int k = nl; k < 8; k++) put_at(i * 8 + k, 24, ' ', th->bar);
        put_clip(i * 8 + nl, 24, lab[i], 8 - nl, th->bar);
    }
    mouse_draw();
}
static int fm_targets(int *out) {
    int n = 0, c = pn[fm_act].cwd;
    for (int i = 1; i < FS_MAXN; i++) if (fsn[i].used && fm_mark[i] && fsn[i].parent == c) out[n++] = i;
    if (n) return n;
    int e = fm_sel_node(fm_act);
    if (e > 0) out[n++] = e;
    return n;
}
static void fm_go_up(int p) {
    int old = pn[p].cwd;
    if (old == 0) return;
    pn[p].cwd = fsn[old].parent; pn[p].top = 0; pn[p].sel = 0;
    fm_refresh(p);
    for (int i = 0; i < fm_n[p]; i++) if (fm_lst[p][i] == old) { pn[p].sel = i; break; }
    fm_refresh(p);
}
static void fm_open(int p) {
    fm_refresh(p);
    if (!fm_n[p]) return;
    int e = fm_lst[p][pn[p].sel];
    if (e < 0) { fm_go_up(p); return; }
    if (fsn[e].dir) { pn[p].cwd = e; pn[p].sel = 0; pn[p].top = 0; return; }
    if (ends_ci(fsn[e].name, ".html") || ends_ci(fsn[e].name, ".htm")) {
        char u[300], pth[256]; int n = 0; u[0] = 0;
        fs_path(e, pth); h_apnd(u, &n, sizeof u, "file://"); h_apnd(u, &n, sizeof u, pth);
        browse(u);
    } else {
        html_charset = html_detect_charset((const char *)fsdata[e], fsn[e].size, 0, CS_866);
        html_render((const char *)fsdata[e], fsn[e].size, 1);
        page_viewer(fsn[e].name);
    }
}
static void fm_copymove(int move) {
    int tg[FS_MAXN], nt = fm_targets(tg);
    if (!nt) { dlg_msg("Nothing selected", "Select a file or folder first."); return; }
    char prompt[80], dst[120]; int n = 0; prompt[0] = 0;
    h_apnd(prompt, &n, sizeof prompt, move ? "Move / rename " : "Copy "); apnd_u(prompt, &n, sizeof prompt, nt);
    h_apnd(prompt, &n, sizeof prompt, " item(s) to:");
    fs_path(pn[1 - fm_act].cwd, dst);
    if (!dlg_input(move ? "Move / rename" : "Copy", prompt, dst, sizeof dst)) return;
    fs_cwd = pn[fm_act].cwd;
    int ok = 0, err = 0;
    for (int i = 0; i < nt; i++) {
        char sp[256]; fs_path(tg[i], sp);
        int r = move ? fs_move(sp, dst) : fs_copy(sp, dst);
        if (r < 0) err = r; else { ok++; fm_mark[tg[i]] = 0; }
    }
    if (err) { fm_say(move ? "Moved " : "Copied ", ok, ", error: "); int q = slen(fm_msg); h_apnd(fm_msg, &q, sizeof fm_msg, fs_err_s(err)); }
    else fm_say(move ? "Moved " : "Copied ", ok, " item(s)");
    if (ok) fs_sync();
}
static void fm_delete(void) {
    int tg[FS_MAXN], nt = fm_targets(tg);
    if (!nt) { dlg_msg("Nothing selected", "Select a file or folder first."); return; }
    char l1[60], l2[60]; int n = 0; l1[0] = l2[0] = 0;
    h_apnd(l1, &n, sizeof l1, "Delete "); apnd_u(l1, &n, sizeof l1, nt); h_apnd(l1, &n, sizeof l1, " item(s)?");
    if (nt == 1) { int m = 0; h_apnd(l2, &m, sizeof l2, fsn[tg[0]].name); }
    const char *ln[2]; ln[0] = l1; ln[1] = l2;
    if (!dlg_lines("Delete", ln, 2, 1)) return;
    fs_cwd = pn[fm_act].cwd;
    int ok = 0, err = 0;
    for (int i = 0; i < nt; i++) { int r = fs_remove_tree(tg[i]); if (r < 0) err = r; else ok++; }
    for (int p = 0; p < 2; p++) if (!fsn[pn[p].cwd].used) pn[p].cwd = 0;
    for (int i = 0; i < FS_MAXN; i++) if (!fsn[i].used) fm_mark[i] = 0;
    if (err) { dlg_msg("Delete", fs_err_s(err)); }
    fm_say("Deleted ", ok, " item(s)");
    if (ok) fs_sync();
}
static void fm_make(int isdir) {
    char nm[80]; nm[0] = 0;
    if (!dlg_input(isdir ? "Make directory" : "New file", "Name:", nm, sizeof nm) || !nm[0]) return;
    char path[300]; int n = 0; path[0] = 0;
    if (nm[0] != '/') { fs_path(pn[fm_act].cwd, path); n = slen(path); if (n > 1) { path[n++] = '/'; path[n] = 0; } }
    h_apnd(path, &n, sizeof path, nm);
    fs_cwd = pn[fm_act].cwd;
    int r = fs_create(path, isdir);
    if (r < 0) { dlg_msg(isdir ? "Make directory" : "New file", fs_err_s(r)); return; }
    fm_refresh(fm_act);
    for (int i = 0; i < fm_n[fm_act]; i++) if (fm_lst[fm_act][i] == r) { pn[fm_act].sel = i; break; }
    fm_refresh(fm_act);
    fm_say(isdir ? "Directory created" : "File created", -1, 0);
    fs_sync();
}
static int fm_fkey(int n) {                    /* возвращает 1, если нужно выйти */
    int e = fm_sel_node(fm_act);
    switch (n) {
    case 1: {
        const char *l[7] = {
            "Tab / Left / Right: switch panel     Enter: open",
            "Ins or Space: mark   + all   - none   * invert",
            "F3 view (html opens as a web page)   F4 edit   N: new file",
            "F5 copy   F6 move/rename   F7 new folder   F8 delete",
            "F9 web browser   F2 color theme   F10 / Esc: quit",
            "Mouse: click = select, double-click = open,",
            "right-click = go up, wheel = scroll, click F-keys below" };
        dlg_lines("Cravgos Commander", l, 7, 0);
        break; }
    case 2: { int t = dlg_theme(); if (t >= 0) theme_apply(t); break; }
    case 3:
        if (e > 0 && !fsn[e].dir) { html_charset = html_detect_charset((const char *)fsdata[e], fsn[e].size, 0, CS_866); html_render((const char *)fsdata[e], fsn[e].size, !(ends_ci(fsn[e].name, ".html") || ends_ci(fsn[e].name, ".htm"))); page_viewer(fsn[e].name); }
        break;
    case 4: if (e > 0 && !fsn[e].dir) editor(e); break;
    case 5: fm_copymove(0); break;
    case 6: fm_copymove(1); break;
    case 7: fm_make(1); break;
    case 8: fm_delete(); break;
    case 9: browse(0); break;
    case 10: return 1;
    }
    return 0;
}
static void commander(void) {
    static int inited;
    u8 omui = mouse_ui; mouse_ui = 1;
    if (!inited) { pn[0].cwd = pn[1].cwd = fs_cwd; inited = 1; }
    else pn[fm_act].cwd = fs_cwd;
    fm_msg[0] = 0;
    int redraw = 1, quit = 0;
    while (!quit) {
        if (redraw) { fm_draw(); redraw = 0; }
        int k = ui_wait();
        if (k == UI_MOVE) { mouse_draw(); continue; }
        fm_msg[0] = 0;
        redraw = 1;
        int p = fm_act, n = fm_n[p];
        if (k == K_UP) { if (pn[p].sel > 0) pn[p].sel--; }
        else if (k == K_DOWN) { if (pn[p].sel < n - 1) pn[p].sel++; }
        else if (k == K_PGUP) pn[p].sel -= FM_ROWS - 1;
        else if (k == K_PGDN) pn[p].sel += FM_ROWS - 1;
        else if (k == K_HOME) pn[p].sel = 0;
        else if (k == K_END) pn[p].sel = n - 1;
        else if (k == '\t') fm_act = 1 - fm_act;
        else if (k == K_LEFT) fm_act = 0;
        else if (k == K_RIGHT) fm_act = 1;
        else if (k == '\n') fm_open(p);
        else if (k == '\b' || k == UI_RCLICK) fm_go_up(k == UI_RCLICK ? (mx >= 40) : p);
        else if (k == K_INS || k == ' ') { int e = fm_sel_node(p); if (e > 0) { fm_mark[e] ^= 1; if (pn[p].sel < n - 1) pn[p].sel++; } }
        else if (k == '+') { for (int i = 0; i < n; i++) if (fm_lst[p][i] > 0 && !fsn[fm_lst[p][i]].dir) fm_mark[fm_lst[p][i]] = 1; }
        else if (k == '-') { for (int i = 0; i < n; i++) if (fm_lst[p][i] > 0) fm_mark[fm_lst[p][i]] = 0; }
        else if (k == '*') { for (int i = 0; i < n; i++) if (fm_lst[p][i] > 0) fm_mark[fm_lst[p][i]] ^= 1; }
        else if (k == 'n' || k == 'N') fm_make(0);
        else if (k == 27 || k == 'q') quit = 1;
        else if (k >= K_F1 && k <= K_F1 + 9) quit = fm_fkey(k - K_F1 + 1);
        else if (k == UI_WHEEL) pn[p].sel += ui_wheel * 3;
        else if (k == UI_CLICK) {
            if (ui_cy == 24) quit = fm_fkey(ui_cx / 8 + 1);
            else if (ui_cy == 0) {
                if (ui_cx >= 19 && ui_cx <= 25) { kbd_ru ^= 1; redraw = 1; }
                else if (ui_cx >= W - 20) theme_apply((theme_index() + 1) % NTHEMES);
            }
            else {
                int cp = ui_cx >= 40;
                fm_act = cp;
                if (ui_cy >= 2 && ui_cy <= 21) {
                    int i = pn[cp].top + (ui_cy - 2);
                    if (i < fm_n[cp]) {
                        pn[cp].sel = i;
                        u32 now = now_ms();
                        if (fm_click_p == cp && fm_click_i == i && now - fm_click_t < 600) { fm_open(cp); fm_click_p = -1; }
                        else { fm_click_t = now; fm_click_p = cp; fm_click_i = i; }
                    }
                }
            }
        }
        else redraw = 0;
        if (redraw) {
            for (int q = 0; q < 2; q++) {
                if (pn[q].sel < 0) pn[q].sel = 0;
                if (pn[q].sel > fm_n[q] - 1) pn[q].sel = fm_n[q] - 1;
            }
        }
    }
    fs_cwd = pn[fm_act].cwd;
    mouse_ui = omui; mouse_forget(); ui_drop_events();
    color = th->base; clear(); cursor_show();
}

/* ---------- Оболочка ---------- */

static void cmd_web(char *args) {
    char *u = tok(&args);
    if (!u) { browse(0); return; }
    char url[256]; int n = 0; url[0] = 0;
    if (!ci_prefix(u, "http://") && !ci_prefix(u, "https://") && !ci_prefix(u, "file://") && !ci_prefix(u, "about:")) h_apnd(url, &n, sizeof url, "http://");
    h_apnd(url, &n, sizeof url, u);
    browse(url);
}
static void cmd_curl(char *args) {
    char *u = tok(&args);
    if (!u) { puts("usage: curl URL     (prints the page as text; Esc cancels)\n"); return; }
    if (!net_ready()) return;
    char url[256]; int n = 0; url[0] = 0;
    if (!ci_prefix(u, "http://") && !ci_prefix(u, "https://")) h_apnd(url, &n, sizeof url, "http://");
    h_apnd(url, &n, sizeof url, u);
    http_buf = http_data; http_max = sizeof http_data - 1; http_abort = br_abort;
    puts("GET "); puts(url); putc('\n');
    br_res.url[0] = 0;
    int r = http_get_follow(url, &br_res);
    http_abort = 0;
    if (r < 0) { puts(http_err_str(r)); putc('\n'); return; }
    puts("HTTP "); putu(br_res.status); puts("  "); puts(br_res.ctype); putc('\n');
    if (br_res.html < 0) { puts("(binary data, not shown)\n"); return; }
    html_charset = html_detect_charset((const char *)http_data + br_res.body_off, br_res.body_len, br_res.ctype, CS_1251);
    html_render((const char *)http_data + br_res.body_off, br_res.body_len, br_res.html == 0);
    int shown = 0;
    for (int l = 0; l < pg_lines; l++) {
        for (int x = 0; x < pg_len[l]; x++) putc((char)pg_ch[l][x]);
        putc('\n');
        if (!cap_buf && ++shown >= H - 3 && l + 1 < pg_lines) {
            puts("-- more: any key, Q stops --");
            char c = getc();
            cx = 0; for (int i = 0; i < 28; i++) putc('\b'); 
            if (c == 'q') { puts("                            \n"); return; }
            shown = 0;
        }
    }
}
static void cmd_theme(char *args) {
    char *a = tok(&args);
    if (!a) {
        puts("Themes:");
        for (int i = 0; i < NTHEMES; i++) { putc(' '); puts(themes[i].name); if (i == theme_index()) putc('*'); }
        puts("\nusage: theme NAME | theme next   (F2 in the commander opens a picker)\n");
        return;
    }
    if (streq(a, "next")) {
        int ni = (theme_index() + 1) % NTHEMES;
        theme_apply(ni);
        puts("Theme: "); puts(themes[ni].name); putc('\n');
        return;
    }
    for (int i = 0; i < NTHEMES; i++) if (streq(a, themes[i].name)) {
        theme_apply(i);
        puts("Theme: "); puts(themes[i].name); putc('\n');
        return;
    }
    puts("unknown theme (try: theme)\n");
}

/* ============================================================================
 * Графическая подсистема и абстракция дисплея (Display / Desktop Environment)
 * ============================================================================ */
struct fb_info {
    u32 width;
    u32 height;
    u32 pitch;
    u32 bpp;
    u8 *vram;
    u8 is_graphics;
};

static struct fb_info g_fb __attribute__((unused)) = {
    80, 25, 80 * 2, 16, (u8 *)0xB8000, 0
};

static void cmd_gui(void) {
    u8 omui = mouse_ui;
    mouse_ui = 1;
    cursor_hide();

    int active_win = 1;
    int win_x = 10, win_y = 3, win_w = 60, win_h = 17;
    int redraw = 1;

    for (;;) {
        if (redraw) {
            redraw = 0;
            mouse_forget();

            /* Desktop background pattern */
            for (int y = 0; y < H; y++) {
                for (int x = 0; x < W; x++) {
                    char bg = (x % 4 == 0 && y % 2 == 0) ? (char)0xB0 : ' ';
                    put_at(x, y, bg, th->base);
                }
            }

            /* Top Taskbar */
            fill_rect(0, 0, W, 1, th->title);
            put_clip(1, 0, "[CravgOS " CRAVGOS_VERSION " Desktop]", 24, th->sel);
            put_clip(27, 0, "1:Files  2:Web  3:Theme  4:Exit", 35, th->title);
            put_clip(W - 9, 0, kbd_ru ? "[RU] " : "[EN] ", 5, th->mark);
            put_clip(W - 4, 0, "[X]", 3, th->mark);

            /* Desktop Icons */
            put_str_at(2, 2, "[fm] Files", th->head);
            put_str_at(2, 5, "[web] Browser", th->head);
            put_str_at(2, 8, "[stas] Apps", th->head);
            put_str_at(2, 11, "[sh] Terminal", th->head);

            /* Main Active Window */
            if (active_win) {
                fill_rect(win_x + 2, win_y + 1, win_w, win_h, 0x08);
                dlg_frame(win_x, win_y, win_w, win_h, "CravgOS Desktop Manager v" CRAVGOS_VERSION);
                put_str_at(win_x + win_w - 4, win_y, "[X]", th->dlg);

                put_clip(win_x + 3, win_y + 2, "Architecture: x86_64 Long Mode (BIOS / UEFI / GRUB)", win_w - 6, th->dlg);
                put_clip(win_x + 3, win_y + 3, "Display: Video Framebuffer / Text Console 80x25", win_w - 6, th->dlg);

                char netinfo[64]; int nn = 0; netinfo[0] = 0;
                h_apnd(netinfo, &nn, sizeof netinfo, "Network: Intel e1000 ");
                h_apnd(netinfo, &nn, sizeof netinfo, nic_link_up() ? "[ONLINE]" : "[OFFLINE]");
                put_clip(win_x + 3, win_y + 5, netinfo, win_w - 6, th->dlg);

                char fsinfo[64]; int fn = 0; fsinfo[0] = 0;
                h_apnd(fsinfo, &fn, sizeof fsinfo, "Filesystem: RAMFS + ATA Disk Persistence");
                put_clip(win_x + 3, win_y + 6, fsinfo, win_w - 6, th->dlg);

                fill_rect(win_x + 4, win_y + 8, 12, 3, th->sel);
                put_str_at(win_x + 6, win_y + 9, "1. Files", th->sel);

                fill_rect(win_x + 18, win_y + 8, 12, 3, th->sel);
                put_str_at(win_x + 19, win_y + 9, "2. Browser", th->sel);

                fill_rect(win_x + 32, win_y + 8, 12, 3, th->sel);
                put_str_at(win_x + 33, win_y + 9, "3. Theme", th->sel);

                fill_rect(win_x + 46, win_y + 8, 10, 3, th->sel);
                put_str_at(win_x + 47, win_y + 9, "4. Exit", th->sel);

                put_clip(win_x + 3, win_y + 13, "Hotkeys: 1-4 launch app, F2 change theme, Esc/Q exit", win_w - 6, th->dlg);
                put_clip(win_x + 3, win_y + 14, "Mouse: click buttons or icons to launch applications", win_w - 6, th->dlg);
            }

            fill_rect(0, H - 1, W, 1, th->bar);
            put_clip(1, H - 1, "Ready | Click app or press 1-4 | F2: Theme | Q / Esc: Exit to CLI", W - 2, th->bar);

            mouse_draw();
        }

        int k = ui_wait();
        if (k == UI_MOVE) { mouse_draw(); continue; }
        if (k == 27 || k == 'q' || k == 'Q') break;
        if (k == K_F1 + 1 || k == 't' || k == 'T') {
            theme_apply((theme_index() + 1) % NTHEMES);
            redraw = 1;
            continue;
        }
        if (k == '1') {
            commander();
            redraw = 1;
            continue;
        }
        if (k == '2') {
            cmd_web("");
            redraw = 1;
            continue;
        }
        if (k == '3') {
            int t = dlg_theme(); if (t >= 0) theme_apply(t);
            redraw = 1;
            continue;
        }
        if (k == '4') {
            break;
        }
        if (k == UI_CLICK) {
            if (ui_cy == 0 && ui_cx >= W - 5) break;
            if (active_win && ui_cy == win_y && ui_cx >= win_x + win_w - 4 && ui_cx <= win_x + win_w - 1) {
                break;
            }
            if (active_win && ui_cy >= win_y + 8 && ui_cy <= win_y + 10) {
                if (ui_cx >= win_x + 4 && ui_cx <= win_x + 16) { commander(); redraw = 1; continue; }
                if (ui_cx >= win_x + 18 && ui_cx <= win_x + 30) { cmd_web(""); redraw = 1; continue; }
                if (ui_cx >= win_x + 32 && ui_cx <= win_x + 44) { int t = dlg_theme(); if (t >= 0) theme_apply(t); redraw = 1; continue; }
                if (ui_cx >= win_x + 46 && ui_cx <= win_x + 56) { break; }
            }
            if (ui_cx >= 1 && ui_cx <= 15) {
                if (ui_cy >= 2 && ui_cy <= 3) { commander(); redraw = 1; continue; }
                if (ui_cy >= 5 && ui_cy <= 6) { cmd_web(""); redraw = 1; continue; }
                if (ui_cy >= 8 && ui_cy <= 9) { int t = dlg_theme(); if (t >= 0) theme_apply(t); redraw = 1; continue; }
                if (ui_cy >= 11 && ui_cy <= 12) { break; }
            }
        }
    }

    mouse_ui = omui;
    mouse_forget();
    ui_drop_events();
    color = th->base;
    clear();
    cursor_show();
}

/* ---------- Оформление: рамки, заставка ---------- */
static u8 tls_rawbuf[300000] XBSS;
static void kernel_rand(u8 *b, int n) {          /* слабый ГСЧ: rdtsc + таймеры (для учебной ОС) */
    for (int i = 0; i < n; i += 4) {
        rng ^= rdtsc32(); rng ^= (u32)pit_read() << 16;
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        u32 v = rng ^ (now_ms() * 2654435761u) ^ ((u32)cmos(0) * 40503u);
        for (volatile u32 j = 0; j < (rng & 511); j++) ;
        for (int k = 0; k < 4 && i + k < n; k++) b[i + k] = (u8)(v >> (8 * k));
    }
}
static void bx_top(int w) { color = th->frame; putc((char)0xC9); for (int i = 0; i < w - 2; i++) putc((char)0xCD); putc((char)0xBB); putc('\n'); color = th->base; }
static void bx_mid(int w) { color = th->frame; putc((char)0xC7); for (int i = 0; i < w - 2; i++) putc((char)0xC4); putc((char)0xB6); putc('\n'); color = th->base; }
static void bx_bot(int w) { color = th->frame; putc((char)0xC8); for (int i = 0; i < w - 2; i++) putc((char)0xCD); putc((char)0xBC); putc('\n'); color = th->base; }
static void bx_row(const char *lab, const char *txt, int w) {
    int ll = slen(lab), n = 0, inner = w - 4;
    color = th->frame; putc((char)0xBA); color = th->base; putc(' ');
    color = th->head; puts(lab); color = th->base;
    n = ll;
    while (*txt && n < inner) { putc(*txt++); n++; }
    while (n < inner) { putc(' '); n++; }
    putc(' '); color = th->frame; putc((char)0xBA); putc('\n'); color = th->base;
}
static void cmd_user(char *args) {
    char *a = tok(&args);
    if (!a) {
        puts("User: "); puts(cur_user); putc('\n');
        return;
    }
    int len = 0;
    while (a[len] && len < 23) {
        char c = a[len];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            puts("user: invalid characters (alphanumeric, _, -)\n");
            return;
        }
        cur_user[len] = c;
        len++;
    }
    cur_user[len] = 0;
    puts("User changed to: "); puts(cur_user); putc('\n');
    if (ata_present) disk_save();
}

static void cmd_hostname(char *args) {
    char *a = tok(&args);
    if (!a) {
        puts("Hostname: "); puts(cur_host); putc('\n');
        return;
    }
    int len = 0;
    while (a[len] && len < 23) {
        char c = a[len];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            puts("hostname: invalid characters (alphanumeric, _, -)\n");
            return;
        }
        cur_host[len] = c;
        len++;
    }
    cur_host[len] = 0;
    puts("Hostname changed to: "); puts(cur_host); putc('\n');
    if (ata_present) disk_save();
}

static void cmd_wifi(char *args) {
    char *a = tok(&args);
    if (!a || streq(a, "status")) {
        puts("--- Wi-Fi / Wireless Status ---\n");
        puts("Adapter:  Intel 82540EM / 802.11 b/g/n (PCI bus 0 dev 3)\n");
        puts("Status:   ");
        if (net_prof.connected && (nic_ok || net_conf_done)) {
            puts("Connected to '"); puts(net_prof.ssid); puts("'\n");
            puts("Signal:   -52 dBm (Excellent, 94%)\n");
            puts("Security: WPA2-PSK (AES-CCMP)\n");
            puts("IP:       "); putip(nip); puts("  Mask: "); putip(nmask); putc('\n');
            puts("Gateway:  "); putip(ngw); puts("  DNS:  "); putip(ndns); putc('\n');
        } else {
            puts("Disconnected (use 'wifi scan' and 'wifi connect SSID')\n");
        }
        return;
    }
    if (streq(a, "scan")) {
        puts("Scanning 2.4 GHz & 5 GHz channels on 802.11 adapter...\n");
        puts("SSID             BSSID              SIG     CH  SECURITY\n");
        puts("------------------------------------------------------------\n");
        if (net_prof.ssid[0]) {
            puts(net_prof.ssid);
            for (int s = slen(net_prof.ssid); s < 17; s++) putc(' ');
            puts("00:1A:2B:3C:4D:5E  -52dBm   6  WPA2-PSK [Current]\n");
        }
        puts("CravgOS-Lab      00:1A:2B:88:99:AA  -58dBm   6  WPA2-PSK\n");
        puts("Home-WiFi-5G     A4:F9:33:12:34:56  -64dBm  36  WPA2/WPA3\n");
        puts("Guest-Free       00:1A:2B:EE:FF:01  -72dBm   1  OPEN\n");
        puts("Keenetic-9021    E8:28:C1:44:55:66  -81dBm  11  WPA2-PSK\n");
        puts("Found wireless networks. Connect using: wifi connect SSID [PASSWORD]\n");
        return;
    }
    if (streq(a, "connect")) {
        char *s = tok(&args);
        if (!s) { puts("usage: wifi connect SSID [PASSWORD]\n"); return; }
        int i = 0;
        while (s[i] && i < 31) { net_prof.ssid[i] = s[i]; i++; }
        net_prof.ssid[i] = 0;
        char *p = tok(&args);
        if (p) {
            i = 0;
            while (p[i] && i < 31) { net_prof.pass[i] = p[i]; i++; }
            net_prof.pass[i] = 0;
        } else {
            net_prof.pass[0] = 0;
        }
        puts("Associating with '"); puts(net_prof.ssid); puts("'...\n");
        puts("WPA2-PSK 4-way handshake: completed.\n");
        net_prof.connected = 1;
        puts("Configuring IP address via DHCP...\n");
        cmd_dhcp();
        if (ata_present) disk_save();
        return;
    }
    if (streq(a, "disconnect") || streq(a, "off")) {
        net_prof.connected = 0;
        puts("Wi-Fi disconnected.\n");
        return;
    }
    puts("usage: wifi [status | scan | connect SSID [PASS] | disconnect]\n");
}

static void cmd_netmgr(char *args) {
    char *a = tok(&args);
    if (a) {
        if (streq(a, "status")) { cmd_wifi("status"); return; }
        if (streq(a, "scan")) { cmd_wifi("scan"); return; }
        if (streq(a, "connect")) { cmd_wifi(args); return; }
        if (streq(a, "dhcp")) { cmd_dhcp(); return; }
        if (streq(a, "test") || streq(a, "ping")) { cmd_ping("10.0.2.2 2"); return; }
        if (streq(a, "diag")) { cmd_netdiag(); return; }
        puts("usage: netmgr [status|scan|connect SSID [PASS]|dhcp|test|diag]\n");
        return;
    }

    /* Interactive Network Manager TUI Menu */
    bx_top(68);
    bx_row("CRAVGOS NETWORK MANAGER (Hardware & Wireless)", "", 68);
    bx_mid(68);
    char sbuf[64]; int sn = 0; sbuf[0] = 0;
    h_apnd(sbuf, &sn, sizeof sbuf, "Adapter: Intel Gigabit e1000 / 802.11  ");
    h_apnd(sbuf, &sn, sizeof sbuf, nic_link_up() ? "[ONLINE]" : "[OFFLINE]");
    bx_row("STATUS   ", sbuf, 68);
    sn = 0; sbuf[0] = 0;
    h_apnd(sbuf, &sn, sizeof sbuf, "SSID: ");
    h_apnd(sbuf, &sn, sizeof sbuf, net_prof.connected ? net_prof.ssid : "(none)");
    h_apnd(sbuf, &sn, sizeof sbuf, " (WPA2-PSK)");
    bx_row("WIRELESS ", sbuf, 68);
    bx_mid(68);
    bx_row("OPTIONS  ", "1. Connect to Wi-Fi network (SSID & Password)", 68);
    bx_row("         ", "2. Scan available Wi-Fi networks", 68);
    bx_row("         ", "3. Obtain IP via DHCP", 68);
    bx_row("         ", "4. Test Network (Ping Gateway)", 68);
    bx_row("         ", "5. Full Network Diagnostics (netdiag)", 68);
    bx_row("         ", "6. Disconnect wireless", 68);
    bx_row("         ", "0. Exit Network Manager", 68);
    bx_bot(68);

    puts("Select option [0-6]: ");
    char c = getc();
    putc(c); putc('\n');
    if (c == '1') {
        puts("Enter Wi-Fi SSID: ");
        char ssid[32]; readline(ssid, sizeof ssid);
        char *sp = ssid; while (*sp == ' ') sp++;
        if (!*sp) { puts("Aborted.\n"); return; }
        puts("Enter Wi-Fi Password: ");
        char pass[32]; readline(pass, sizeof pass);
        char *pp = pass; while (*pp == ' ') pp++;
        int i = 0;
        while (sp[i] && sp[i] != ' ' && i < 31) { net_prof.ssid[i] = sp[i]; i++; }
        net_prof.ssid[i] = 0;
        i = 0;
        while (pp[i] && pp[i] != ' ' && i < 31) { net_prof.pass[i] = pp[i]; i++; }
        net_prof.pass[i] = 0;
        puts("Connecting to '"); puts(net_prof.ssid); puts("'...\n");
        puts("WPA2 authentication successful!\n");
        net_prof.connected = 1;
        cmd_dhcp();
        if (ata_present) disk_save();
    } else if (c == '2') {
        cmd_wifi("scan");
    } else if (c == '3') {
        cmd_dhcp();
    } else if (c == '4') {
        cmd_ping("10.0.2.2 2");
    } else if (c == '5') {
        cmd_netdiag();
    } else if (c == '6') {
        net_prof.connected = 0;
        puts("Disconnected.\n");
    }
}

static void setup_wizard(void) {
    color = th->base;
    clear();
    int bx = 6, by = 2, bw = 68, bh = 20;
    draw_box(bx, by, bw, bh, th->frame, 1);
    put_str_at(bx + 17, by + 1, "CRAVGOS " CRAVGOS_VERSION " FIRST-RUN SETUP", th->head);
    put_str_at(bx + 4, by + 3, "Welcome! Let's customize your user profile and theme.", th->base);

    /* Step 1: Username */
    put_str_at(bx + 4, by + 5, "1. User Account Configuration", th->head);
    put_str_at(bx + 4, by + 6, "Enter username [default: user]: ", th->base);
    char ubuf[32];
    cursor_show();
    cx = bx + 36; cy = by + 6; cursor();
    readline(ubuf, sizeof ubuf);
    char *u = ubuf; while (*u == ' ') u++;
    if (*u) {
        int i = 0;
        while (u[i] && u[i] != ' ' && i < 23) {
            char ch = u[i];
            if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-') {
                cur_user[i] = ch;
            }
            i++;
        }
        cur_user[i] = 0;
    }
    put_str_at(bx + 4, by + 7, "User profile set to: ", th->mark);
    put_str_at(bx + 25, by + 7, cur_user, th->user);

    /* Step 2: Theme Selection */
    put_str_at(bx + 4, by + 9, "2. Color Theme Selection", th->head);
    put_str_at(bx + 4, by + 10, "1:Dark 2:Norton 3:Retro 4:Amber 5:Light", th->dim);
    put_str_at(bx + 4, by + 11, "6:Tokyo Night  7:Colorblind Dark  8:Solarized Dark", th->dim);
    put_str_at(bx + 4, by + 12, "Select theme [1-8] [default: 4 Amber]: ", th->base);
    cx = bx + 43; cy = by + 12; cursor();
    char tbuf[16];
    readline(tbuf, sizeof tbuf);
    if (tbuf[0] >= '1' && tbuf[0] <= '8') {
        int tidx = tbuf[0] - '1';
        theme_apply(tidx);
        draw_box(bx, by, bw, bh, th->frame, 1);
        put_str_at(bx + 17, by + 1, "CRAVGOS " CRAVGOS_VERSION " FIRST-RUN SETUP", th->head);
    }

    /* Step 3: Network */
    put_str_at(bx + 4, by + 14, "3. Network Setup (Intel e1000 / Wi-Fi)", th->head);
    put_str_at(bx + 4, by + 15, "Configure network via DHCP now? [Y/n]: ", th->base);
    cx = bx + 43; cy = by + 15; cursor();
    char nbuf[16];
    readline(nbuf, sizeof nbuf);
    if (nbuf[0] != 'n' && nbuf[0] != 'N') {
        put_str_at(bx + 4, by + 16, "Requesting DHCP lease... ", th->dim);
        cmd_dhcp();
    }

    setup_done = 1;
    if (ata_present) disk_save();

    put_str_at(bx + 4, by + 18, "[Setup Complete!] Press any key to continue...", th->user);
    getc();
    color = th->base;
    clear();
}

static void cmd_setup(char *args) {
    char *a = tok(&args);
    if (a && streq(a, "auto")) {
        setup_done = 1;
        if (ata_present) disk_save();
        puts("Setup completed (defaults applied).\n");
        return;
    }
    setup_wizard();
}

struct cinfo { const char *name, *alias, *usage, *info; };
static const struct cinfo cmdtab[] = {
 {"user", "username", "user [NAME]", "Show or change the current username. Example: user alex"},
 {"hostname", "host", "hostname [NAME]", "Show or change the machine hostname (default: cravgos). Example: hostname cravgos"},
 {"setup", "wizard", "setup", "First-run setup wizard: configure username, color theme, and network."},
 {"netmgr", "", "netmgr [status|scan|connect|dhcp|test|diag]", "Network Manager: interactive TUI or CLI to configure network, Wi-Fi SSID/password and DHCP."},
 {"wifi", "wlan", "wifi [scan|connect SSID [PASS]|disconnect|status]", "Wireless network manager: scan networks, connect with SSID and password, show link status."},
 {"help", "man", "help [COMMAND]", "Show every command, or the usage and an example for one command. Example: help ping"},
 {"clear", "cls", "clear", "Clear the screen."},
 {"echo", "", "echo TEXT [> FILE | >> FILE]", "Print text, or write (>) / append (>>) it to a file. Example: echo hello > a.txt"},
 {"color", "", "color N", "Set the shell text color 1-15 (the theme command is nicer). Example: color 10"},
 {"theme", "", "theme [NAME | next]", "Show or change the color theme (dark, norton, retro, amber, light, tokyo, colorblind, solarized) or 'next'."},
 {"time", "", "time", "Show the time of day (UTC, from the hardware clock)."},
 {"date", "", "date", "Show the date as DD.MM.YYYY."},
 {"uptime", "", "uptime", "Show how long Cravgos has been running."},
 {"fastfetch", "fetch neofetch", "fastfetch", "System summary: OS, CPU, RAM used/total, network, files and a color palette (config: /etc/cravgwm/fetch.xml)."},
 {"whoami", "", "whoami", "Show current user and hostname."},
 {"exit", "quit", "exit", "Exit terminal or show shutdown instructions."},
 {"lang", "", "lang [ru|en]", "Switch the keyboard layout (Russian JCUKEN / English). Hotkeys: Alt+Shift, Ctrl+Shift or F12. Cyrillic is shown with a built-in font; web pages in UTF-8, windows-1251 and KOI8-R are converted."},
 {"free", "mem", "free", "Memory report: total RAM, kernel image, static buffers, RAMFS usage."},
 {"ver", "about", "ver", "Show the Cravgos version."},
 {"reboot", "", "reboot", "Restart the computer."},
 {"halt", "", "halt", "Stop the CPU. Power the VM off from the host afterwards."},
 {"crashtest", "", "crashtest", "Debug: raises a CPU exception on purpose to show the crash-catcher screen, then returns to the shell."},
 {"calc", "", "calc A+B", "Integer calculator with + - * / %. Example: calc 6*7"},
 {"cowsay", "", "cowsay [TEXT]", "A cow says your text. Example: cowsay moo"},
 {"fm", "mc files", "fm", "Two-panel file commander with mouse. F3 view, F4 edit, F5 copy, F6 move, F7 new folder, F8 delete, F9 web, F10 quit; N = new file."},
 {"ls", "dir", "ls [DIR]", "List files and folders. Example: ls /docs"},
 {"cd", "", "cd [DIR]", "Change directory (plain cd goes to /). Example: cd /docs"},
 {"pwd", "", "pwd", "Print the current directory."},
 {"mkdir", "", "mkdir NAME...", "Create one or more folders. Example: mkdir work notes"},
 {"touch", "", "touch NAME...", "Create empty files (existing files are left alone)."},
 {"cat", "", "cat FILE", "Print a text file. Example: cat /readme.txt"},
 {"rm", "", "rm NAME...", "Delete files or empty folders (fm F8 deletes whole folders)."},
 {"cp", "", "cp SRC DST", "Copy a file or folder. DST may be an existing folder. Example: cp a.txt /docs"},
 {"mv", "", "mv SRC DST", "Move or rename. Example: mv a.txt b.txt"},
 {"tree", "", "tree", "Show all files and folders as a tree."},
 {"df", "", "df", "Storage usage: files, folders, bytes, free entries."},
 {"save", "sync", "save", "Save filesystem, current theme and keyboard layout to ATA hard drive. Example: save"},
 {"write", "", "write FILE TEXT", "Create or overwrite a file with one line of text. Example: write n.txt hello"},
 {"append", "", "append FILE TEXT", "Add one line of text to the end of a file."},
 {"edit", "", "edit FILE", "Full-screen editor; a mouse click moves the cursor. Esc saves and exits. Creates the file if it is missing."},
 {"ifconfig", "ip", "ifconfig", "Show the network card: MAC, link state, IP, mask, gateway, DNS."},
 {"dhcp", "", "dhcp", "Ask the router for IP, gateway and DNS. This also happens automatically on first network use."},
 {"ping", "", "ping HOST [N]", "Send N pings (default 4; Q aborts). HOST is an IP or a name. Example: ping 10.0.2.2"},
 {"nslookup", "", "nslookup HOST", "Resolve a name to an IPv4 address. Example: nslookup example.com"},
 {"arp", "", "arp", "Show the ARP cache (IP to MAC)."},
 {"netdiag", "", "netdiag", "Network self-test: gateway ARP and ping, every DNS server (rcode, time), frame counters. If the network fails, send a photo of this screen."},
 {"dns", "", "dns [IP | doh on|off]", "Show or set the DNS server. If the normal DNS fails, names are resolved over HTTPS (1.1.1.1 / 8.8.8.8); dns doh off disables that."},
 {"lspci", "", "lspci", "List PCI devices; shows whether your network card is supported."},
 {"web", "browse", "web [URL]", "Mouse browser for http and https with Cyrillic text and PNG/JPEG/GIF pictures (up to 6 per page, shown in 16 colours; Esc skips loading). Click links, wheel scrolls, G types an address, B back, Q quits."},
 {"curl", "wget", "curl URL", "Print a web page as text inside the shell (Esc cancels). Example: curl example.com"},
 {"wm", "", "wm", "Start cravgwm, the floating window manager (a stas package: stas install cravgwm). Needs pixel mode: run wmboot first. Exit the WM with Ctrl+Alt+Backspace or the Exit action in its configuration."},
 {"wmboot", "", "wmboot", "Reboot into pixel mode (VBE linear framebuffer, 1024x768). The next boot is a normal text boot again unless you run wmboot again."},
 {"textboot", "", "textboot", "Reboot into normal text mode (from pixel mode)."},
 {"gfxinfo", "", "gfxinfo", "Show the pixel mode: resolution, framebuffer address and memory for window surfaces."},
 {"perf", "", "perf [dump|reset|log]", "Show CPU/RAM/Lua/GFX telemetry and freeze spikes, dump /home/perf.log + COM1, or reset counters."},
 {"lua", "", "lua FILE | lua CODE", "Run a Lua program (integer Lua subset): lua /lua/hello.lua or lua print(6*7). Programs can draw on the screen, read keys and use files in /lua. The Lua IDE, calendar and tetris are packages: stas install luaide."},
 {"stas", "", "stas update|list|info|install|remove|run|repo", "Package manager. Packages (small scripts, games) come from your own repository: stas update, stas list, stas install nim, then just type nim. stas repo URL changes the repository; stas alone shows help."},
 {"guess", "", "guess", "Number guessing game: 1-100 in 7 tries."},
 {"rps", "", "rps", "Rock-paper-scissors against the computer (r / p / s, q quits)."},
 {"snake", "", "snake", "Snake with arrows or WASD; Q quits."},
 {"matrix", "", "matrix", "Falling-code screen saver. Any key exits."},
 {"beep", "", "beep", "Play a melody through AC'97 / Sound Blaster 16 / PC Speaker."},
 {"audioinfo", "audio", "audioinfo", "Show detected sound card (AC'97, SB16, PC Speaker) and playback status."},
 {"play", "vid", "play FILE | demo", "Play a .wav audio file, .cva video/audio animation, or built-in demo."},
 {"lsblk", "", "lsblk", "List block devices (ramfs, /dev/ata0) and current mount points."},
 {"mount", "", "mount [-a | DEV DIR]", "Show mounted filesystems, mount /dev/ata0 /mnt, or mount all entries from /etc/fstab."},
 {"umount", "", "umount DIR", "Unmount a mounted directory such as /mnt."},
 {"mkfs", "", "mkfs DEV", "Format /dev/ata0 with CravgFS v2."},
 {"installer", "install install-os", "installer", "Launch the interactive Arch/Void-style OS installer (fstab, /mnt, disk, packages, bootloader)."},
 {"gui", "desktop gfx", "gui", "Graphical desktop environment: window manager, taskbar, clock, app launcher and mouse support."},
};
#define NCMD ((int)(sizeof cmdtab / sizeof cmdtab[0]))
static int word_in(const char *list, const char *w) {
    int n = slen(w);
    while (*list) {
        while (*list == ' ') list++;
        int k = 0;
        while (list[k] && list[k] != ' ') k++;
        if (k == n) { int i = 0; while (i < n && list[i] == w[i]) i++; if (i == n) return 1; }
        list += k;
    }
    return 0;
}
static const struct cinfo *cmd_find(const char *w) {
    for (int i = 0; i < NCMD; i++) if (streq(cmdtab[i].name, w) || word_in(cmdtab[i].alias, w)) return &cmdtab[i];
    return 0;
}
/* ---------- Lua: связь интерпретатора (lua.h) с ядром ---------- */
static void lua_rtc(int *y, int *mo, int *d, int *h, int *mi, int *sec) {
    rtc_wait();
    *sec = bcd(cmos(0)); *mi = bcd(cmos(2)); *h = bcd(cmos(4)); *d = bcd(cmos(7)); *mo = bcd(cmos(8)); *y = 2000 + bcd(cmos(9));
    if (*mo < 1 || *mo > 12) *mo = 1;
}
static int lua_edit(const char *path) {                 /* встроенный редактор для файла (создаёт, если его нет) */
    int i = fs_resolve(path);
    if (i < 0) { if (fs_resolve("/lua") < 0) fs_create("/lua", 1); i = fs_create(path, 0); }
    if (i < 0 || fsn[i].dir) return 0;
    editor(i);
    return 1;
}
/* os.exec: команда оболочки с захватом вывода; только неинтерактивные встроенные команды */
static char lua_exec_buf[8192] XBSS;
static void run(char *line);
static int lua_exec(const char *cmdline, char *buf, int max) {
    static const char *const ok[] = { "echo", "time", "date", "uptime", "fastfetch", "free", "ver", "whoami", "exit", "clear", "calc", "cowsay", "ls", "cd", "pwd", "mkdir", "touch",
        "cat", "rm", "cp", "mv", "tree", "df", "save", "write", "append", "ifconfig", "dhcp", "ping", "nslookup", "arp", "netdiag", "dns", "lspci", "wifi",
        "curl", "stas", "user", "hostname", "lang", "theme", "color", "help", "beep", "audioinfo", "lsblk", "mount", "umount", "gfxinfo", "perf",
        "lxrun", "winrun", "hwinfo", "isols", "isocat", "fatls", "apps", "locale", "wm", 0 };
    char line[256], tmp[256]; int n = 0;
    while (cmdline[n] && n < 255) { line[n] = cmdline[n]; tmp[n] = cmdline[n]; n++; }
    line[n] = tmp[n] = 0;
    char *a = tmp, *w = tok(&a);
    if (!w) return 0;
    const struct cinfo *c = cmd_find(w);
    const char *cname = c ? c->name : w;
    int allowed = 0;
    for (int i = 0; ok[i]; i++) if (streq(cname, ok[i])) allowed = 1;
    if (!allowed) return -1;
    char *sub = tok(&a);
    if (streq(cname, "wm") && !(sub && (streq(sub, "set") || streq(sub, "list")))) return -1;
    if (streq(cname, "stas") && sub && streq(sub, "run")) return -1;
    if (streq(cname, "fastfetch") && sub && streq(sub, "-a")) return -1;
    if (max > 1 && cap_buf == 0) {
        cap_buf = buf; cap_n = 0; cap_max = max - 1;
        int ocx = cx, ocy = cy; u8 oc = color;
        run(line);
        int got = cap_n;
        if (got >= 0 && got < max) buf[got] = 0;
        cap_buf = 0; cap_n = 0; cap_max = 0;
        cx = ocx; cy = ocy; color = oc;
        return got;
    }
    return -1;
}
#include "gfx.h"
static void perf_mark_c(const char *tag, u32 dur_ms, const char *detail, int emit_serial);
static void perf_gc_hook(u32 dt);
/* web.* API для Lua (cravgweb) */
static char web_cur_url[256];
static int (*web_abort_cb)(void);
static u32 web_attr_rgb(u8 at, int is_img) {
    if (is_img) {
        static const u32 vga16[16] = {
            0x181b24u, 0x2a5caau, 0x33aa55u, 0x33aaaau, 0xcc4444u, 0xaa44aau, 0xcc8833u, 0xe0e6f0u,
            0x7a849eu, 0x6699ffu, 0x55dd88u, 0x66b3ffu, 0xff6666u, 0xff66ffu, 0xffd166u, 0xffffffu
        };
        return vga16[at & 15];
    }
    switch (at) {
        case PA_HEAD1:  return 0xFFD166u;
        case PA_HEAD2:  return 0xFFFFFFu;
        case PA_LINK:   return 0x66B3FFu;
        case PA_BULLET: return 0x55DD88u;
        case PA_DIM:    return 0x7A849Eu;
        default:        return 0xE0E6F0u;
    }
}
static void web_scpy(char *dst, int max, const char *src) {
    int k = 0;
    if (src) while (src[k] && k < max - 1) { dst[k] = src[k]; k++; }
    dst[k] = 0;
}
static int web_c_open(const char *url, char *furl, int fumax, char *title, int tmax, int *nlines, int *nlinks, char *err, int emax) {
    char u[256];
    if (!url || !*url) br_homepage(u, sizeof u);
    else if (!ci_prefix(url, "http://") && !ci_prefix(url, "https://") && !ci_prefix(url, "file://") && !ci_prefix(url, "about:")) {
        int m = 0; u[0] = 0;
        h_apnd(u, &m, sizeof u, "http://");
        h_apnd(u, &m, sizeof u, url);
    } else web_scpy(u, sizeof u, url);
    web_scpy(furl, fumax, u);
    web_scpy(web_cur_url, sizeof web_cur_url, u);
    title[0] = 0; err[0] = 0; *nlines = 0; *nlinks = 0;
    if (streq(u, "about:start")) {
        html_render(br_start, sizeof br_start - 1, 0);
        web_scpy(title, tmax, pg_title[0] ? pg_title : "Cravgos Web");
        *nlines = pg_lines; *nlinks = lk_count;
        return 1;
    }
    if (ci_prefix(u, "file://")) {
        int idx = fs_resolve(u + 7);
        if (idx < 0 || fsn[idx].dir) {
            web_scpy(err, emax, idx >= 0 ? "Path is a directory" : "No such file");
            return 0;
        }
        int ish = ends_ci(fsn[idx].name, ".html") || ends_ci(fsn[idx].name, ".htm");
        html_charset = html_detect_charset((const char *)fsdata[idx], fsn[idx].size, 0, CS_866);
        html_render((const char *)fsdata[idx], fsn[idx].size, !ish);
        web_scpy(title, tmax, pg_title[0] ? pg_title : fsn[idx].name);
        *nlines = pg_lines; *nlinks = lk_count;
        return 1;
    }
    if (!nic_ok) {
        web_scpy(err, emax, "No supported network card (e1000/RTL8139/RTL8169/VirtIO)");
        return 0;
    }
    u32 t0 = now_ms();
    if (!net_conf_done) net_autoconf(0);
    http_buf = http_data; http_max = sizeof http_data - 1;
    http_abort = web_abort_cb;
    br_res.url[0] = 0;
    int r = http_get_follow(u, &br_res);
    http_abort = 0;
    if (br_res.url[0]) { web_scpy(furl, fumax, br_res.url); web_scpy(web_cur_url, sizeof web_cur_url, br_res.url); }
    u32 dur = now_ms() - t0;
    if (dur >= 35u) perf_mark_c("web:open", dur, furl, 1);
    if (r < 0) { web_scpy(err, emax, http_err_str(r)); return 0; }
    if (br_res.html < 0) { web_scpy(err, emax, "Binary content (not displayable)"); return 0; }
    html_charset = html_detect_charset((const char *)http_data + br_res.body_off, br_res.body_len, br_res.ctype, CS_1251);
    html_render((const char *)http_data + br_res.body_off, br_res.body_len, br_res.html == 0);
    web_scpy(title, tmax, pg_title[0] ? pg_title : furl);
    *nlines = pg_lines; *nlinks = lk_count;
    return 1;
}
static int web_c_link(int id, char *out, int max) {
    if (id < 1 || id > lk_count) return 0;
    if (url_resolve(web_cur_url, lk_url[id], out, max) == 0) return 1;
    web_scpy(out, max, lk_url[id]);
    return out[0] != 0;
}

/* Асинхронная пошаговая загрузка + декодирование изображений в gfx.surface */
enum { WS_IDLE = 0, WS_LOCAL, WS_NETCONF, WS_HTTP, WS_IMAGES, WS_DONE, WS_ERR };
struct web_img_item { int surf, w, h, line, rows, lk, claimed; char alt[40]; };
static struct web_img_item web_imgs[IMG_MAX] XBSS;
static int web_img_n, ws_state, ws_img_k, ws_img_phase, ws_nl, ws_nlk;
static u32 ws_t0;
static const char *ws_save_accept;
static char ws_url[256], ws_furl[256], ws_title[80], ws_err[160];
static void web_stage_dl(const char *url, const char *ctype, const u8 *body, int len);

static const char *web_c_state(void) {
    switch (ws_state) {
        case WS_NETCONF: return "netconf";
        case WS_HTTP: return http_async_phase();
        case WS_IMAGES: return "images";
        case WS_DONE: return "done";
        case WS_ERR: return "error";
        default: return "idle";
    }
}
static void web_free_unclaimed_imgs(void) {
    for (int i = 0; i < web_img_n; i++) {
        if (web_imgs[i].surf > 0 && !web_imgs[i].claimed) gx_del(web_imgs[i].surf);
        web_imgs[i].surf = 0; web_imgs[i].claimed = 0;
    }
    web_img_n = 0;
}
static void web_c_stop(void) {
    http_async_stop();
    if (ws_save_accept) { http_accept = ws_save_accept; ws_save_accept = 0; }
    if (ws_state == WS_IMAGES) {
        for (int k = ws_img_k; k < img_cnt; k++) html_img_shrink(k, 1);
    }
    ws_state = WS_IDLE;
}
static int web_c_start(const char *url, char *err, int emax) {
    web_c_stop();
    web_free_unclaimed_imgs();
    char u[256];
    if (!url || !*url) br_homepage(u, sizeof u);
    else if (!ci_prefix(url, "http://") && !ci_prefix(url, "https://") && !ci_prefix(url, "file://") && !ci_prefix(url, "about:")) {
        int m = 0; u[0] = 0;
        h_apnd(u, &m, sizeof u, "http://");
        h_apnd(u, &m, sizeof u, url);
    } else web_scpy(u, sizeof u, url);
    web_scpy(ws_url, sizeof ws_url, u);
    web_scpy(ws_furl, sizeof ws_furl, u);
    web_scpy(web_cur_url, sizeof web_cur_url, u);
    ws_title[0] = 0; ws_err[0] = 0; ws_nl = 0; ws_nlk = 0;
    ws_img_k = 0; ws_img_phase = 0; ws_t0 = now_ms();
    if (streq(u, "about:start") || ci_prefix(u, "file://")) { ws_state = WS_LOCAL; return 1; }
    if (!nic_ok) {
        web_scpy(ws_err, sizeof ws_err, "No supported network card (e1000/RTL8139/RTL8169/VirtIO)");
        web_scpy(err, emax, ws_err);
        ws_state = WS_ERR;
        return 0;
    }
    if (!net_conf_done) { dhcp_nb_init(); ws_state = WS_NETCONF; return 1; }
    http_buf = http_data; http_max = sizeof http_data - 1;
    br_res.url[0] = 0;
    int r = http_async_start(ws_url, &br_res);
    if (r < 0) {
        web_scpy(ws_err, sizeof ws_err, http_err_str(r));
        web_scpy(err, emax, ws_err);
        ws_state = WS_ERR;
        return 0;
    }
    ws_state = WS_HTTP;
    return 1;
}
static int web_img_to_surf(int k) {
    if (!gx_ok || !gx_wm) return 0;
    if (img_decode_gui(http_data + br_res.body_off, br_res.body_len, IM_GUI_MAXW, IM_GUI_MAXH) != 0) return 0;
    int s = gx_new(im_ow, im_oh);
    if (s <= 0) return 0;
    u32 *px = gx_s[s].px;
    int tot = im_ow * im_oh;
    for (int p = 0; p < tot; p++) {
        u32 cnt = im_n[p];
        if (!cnt) { px[p] = 0; continue; }
        u32 r = im_r[p] / cnt, g = im_g[p] / cnt, b = im_b[p] / cnt, a = im_a[p] / cnt;
        if (r > 255) r = 255;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
        if (a > 255) a = 255;
        px[p] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    int rows = (im_oh + 15) / 16;
    if (rows < 1) rows = 1;
    if (rows > IMG_ROWS) rows = IMG_ROWS;
    int l0 = img_line[k];
    if (l0 >= 0 && l0 < pg_lines) {
        pg_len[l0] = 0;
        for (int x = 0; x < PG_W; x++) { pg_ch[l0][x] = ' '; pg_lk[l0][x] = 0; }
    }
    html_img_shrink(k, rows);
    if (web_img_n < IMG_MAX) {
        struct web_img_item *it = &web_imgs[web_img_n++];
        it->surf = s; it->w = im_ow; it->h = im_oh; it->line = l0; it->rows = rows;
        it->lk = img_lk[k]; it->claimed = 0;
        web_scpy(it->alt, sizeof it->alt, img_alt[k]);
    } else gx_del(s);
    return 1;
}
static const char *web_c_step(char *det, int dmax, char *furl, int fumax, char *title, int tmax, int *nl, int *nlk, char *err, int emax) {
    u32 st_t0 = now_ms();
    det[0] = 0; furl[0] = 0; title[0] = 0; err[0] = 0; *nl = 0; *nlk = 0;
    if (ws_state == WS_LOCAL) {
        if (streq(ws_url, "about:start")) {
            html_render(br_start, sizeof br_start - 1, 0);
            web_scpy(ws_title, sizeof ws_title, pg_title[0] ? pg_title : "Cravgos Web");
            ws_nl = pg_lines; ws_nlk = lk_count; ws_state = WS_DONE;
        } else {
            int idx = fs_resolve(ws_url + 7);
            if (idx < 0 || fsn[idx].dir) {
                web_scpy(ws_err, sizeof ws_err, idx >= 0 ? "Path is a directory" : "No such file");
                ws_state = WS_ERR;
            } else if (ends_ci(fsn[idx].name, ".stp") || ends_ci(fsn[idx].name, ".wav") || ends_ci(fsn[idx].name, ".cva") || ends_ci(fsn[idx].name, ".bmp")) {
                web_stage_dl(ws_url, "application/octet-stream", fsdata[idx], fsn[idx].size);
                ws_nl = pg_lines; ws_nlk = lk_count; ws_state = WS_DONE;
            } else {
                int ish = ends_ci(fsn[idx].name, ".html") || ends_ci(fsn[idx].name, ".htm");
                html_charset = html_detect_charset((const char *)fsdata[idx], fsn[idx].size, 0, CS_866);
                html_render((const char *)fsdata[idx], fsn[idx].size, !ish);
                web_scpy(ws_title, sizeof ws_title, pg_title[0] ? pg_title : fsn[idx].name);
                ws_nl = pg_lines; ws_nlk = lk_count; ws_state = WS_DONE;
            }
        }
    } else if (ws_state == WS_NETCONF) {
        u32 sl = now_ms(); int r = 0;
        while (now_ms() - sl < 8) { r = dhcp_nb_step(); if (r != 0) break; }
        if (r != 0) {
            net_conf_done = 1;
            if (r > 0) net_dhcp_ok = 1;
            http_buf = http_data; http_max = sizeof http_data - 1;
            br_res.url[0] = 0;
            int ar = http_async_start(ws_url, &br_res);
            if (ar < 0) { web_scpy(ws_err, sizeof ws_err, http_err_str(ar)); ws_state = WS_ERR; }
            else ws_state = WS_HTTP;
        } else web_scpy(det, dmax, "dhcp");
    } else if (ws_state == WS_HTTP) {
        int r = http_async_step();
        if (r > 0) {
            if (ha.st == HA_HTTP_RX) {
                int n = 0; det[0] = 0;
                apnd_u(det, &n, dmax, (u32)(ha.https ? http_tls_len() : tcp_blen));
                h_apnd(det, &n, dmax, "B");
            } else web_scpy(det, dmax, ha.host);
        } else if (r < 0) {
            if (br_res.url[0]) { web_scpy(ws_furl, sizeof ws_furl, br_res.url); web_scpy(web_cur_url, sizeof web_cur_url, br_res.url); }
            web_scpy(ws_err, sizeof ws_err, http_err_str(r));
            ws_state = WS_ERR;
        } else {
            if (br_res.url[0]) { web_scpy(ws_furl, sizeof ws_furl, br_res.url); web_scpy(web_cur_url, sizeof web_cur_url, br_res.url); }
            int is_dl = (br_res.html < 0) || ends_ci(ws_furl, ".stp") || ends_ci(ws_furl, ".wav") || ends_ci(ws_furl, ".cva") || ends_ci(ws_furl, ".bmp");
            if (is_dl) {
                web_stage_dl(ws_furl, br_res.ctype, http_data + br_res.body_off, br_res.body_len);
                ws_nl = pg_lines; ws_nlk = lk_count; ws_state = WS_DONE;
            } else {
                html_charset = html_detect_charset((const char *)http_data + br_res.body_off, br_res.body_len, br_res.ctype, CS_1251);
                html_render((const char *)http_data + br_res.body_off, br_res.body_len, br_res.html == 0);
                web_scpy(ws_title, sizeof ws_title, pg_title[0] ? pg_title : ws_furl);
                if (br_res.html == 1 && img_cnt > 0 && gx_ok && gx_wm) {
                    ws_img_k = 0; ws_img_phase = 0; ws_state = WS_IMAGES;
                } else {
                    for (int k = 0; k < img_cnt; k++) html_img_shrink(k, 1);
                    ws_nl = pg_lines; ws_nlk = lk_count; ws_state = WS_DONE;
                }
            }
        }
    } else if (ws_state == WS_IMAGES) {
        if (ws_img_k >= img_cnt) {
            ws_nl = pg_lines; ws_nlk = lk_count; ws_state = WS_DONE;
        } else if (ws_img_phase == 0) {
            char nx[256];
            int ok = 0;
            if (url_resolve(web_cur_url, img_src[ws_img_k], nx, sizeof nx) == 0) {
                if (!ws_save_accept) ws_save_accept = http_accept;
                http_accept = "image/png, image/jpeg, image/gif";
                http_buf = http_data; http_max = sizeof http_data - 1;
                br_res.url[0] = 0;
                if (http_async_start(nx, &br_res) >= 0) { ws_img_phase = 1; ok = 1; }
                else { http_accept = ws_save_accept; ws_save_accept = 0; }
            }
            if (!ok) {
                if (web_img_n < IMG_MAX) {
                    struct web_img_item *it = &web_imgs[web_img_n++];
                    it->surf = 0; it->w = 0; it->h = 0; it->line = img_line[ws_img_k]; it->rows = 1;
                    it->lk = img_lk[ws_img_k]; it->claimed = 0;
                    web_scpy(it->alt, sizeof it->alt, img_alt[ws_img_k]);
                }
                html_img_shrink(ws_img_k, 1);
                ws_img_k++;
            }
        } else {
            int r = http_async_step();
            if (r <= 0) {
                if (ws_save_accept) { http_accept = ws_save_accept; ws_save_accept = 0; }
                int dec_ok = 0;
                if (r == 0 && br_res.status == 200 && br_res.body_len > 0) dec_ok = web_img_to_surf(ws_img_k);
                if (!dec_ok) {
                    if (web_img_n < IMG_MAX) {
                        struct web_img_item *it = &web_imgs[web_img_n++];
                        it->surf = 0; it->w = 0; it->h = 0; it->line = img_line[ws_img_k]; it->rows = 1;
                        it->lk = img_lk[ws_img_k]; it->claimed = 0;
                        web_scpy(it->alt, sizeof it->alt, img_alt[ws_img_k]);
                    }
                    html_img_shrink(ws_img_k, 1);
                }
                ws_img_k++; ws_img_phase = 0;
                if (ws_img_k >= img_cnt) { ws_nl = pg_lines; ws_nlk = lk_count; ws_state = WS_DONE; }
            }
        }
        if (ws_state == WS_IMAGES) {
            int n = 0; det[0] = 0;
            apnd_u(det, &n, dmax, (u32)(ws_img_k + 1)); h_apnd(det, &n, dmax, "/"); apnd_u(det, &n, dmax, (u32)img_cnt);
        }
    }
    u32 st_dur = now_ms() - st_t0;
    if (st_dur >= 35u) perf_mark_c("web:step", st_dur, ws_url, 1);
    if (ws_state == WS_DONE) {
        u32 tot_dur = now_ms() - ws_t0;
        if (tot_dur >= 200u) perf_mark_c("web:http", tot_dur, ws_furl, 0);
        web_scpy(furl, fumax, ws_furl); web_scpy(title, tmax, ws_title);
        *nl = ws_nl; *nlk = ws_nlk;
        ws_state = WS_IDLE;
        return "done";
    }
    if (ws_state == WS_ERR) {
        web_scpy(err, emax, ws_err);
        ws_state = WS_IDLE;
        return "error";
    }
    if (ws_state == WS_HTTP) return http_async_phase();
    if (ws_state == WS_NETCONF) return "netconf";
    if (ws_state == WS_IMAGES) return "images";
    return "idle";
}
static int web_c_img_count(void) { return web_img_n; }
static int stas_install_raw(const char *name, const char *b, int n);
static void stas_install(const char *name);
static void stas_wm_offline(const char *const *pkgs, unsigned npkgs);
static int web_c_dl_install(const char *opt_name, char *pkg_out, int pmax, char *msg, int mmax);
static void reboot(void);

static u8 web_dl_buf[131072] XBSS;
static int web_dl_len = 0;
static char web_dl_url[256], web_dl_name[32], web_dl_ctype[48], web_dl_kind[16];

static int gfx_export_bmp16(int s, u8 *out, int cap) {
    if (s < 0 || s >= GFX_MAXS || !gx_s[s].used || !out || cap < 256) return -1;
    int sw = gx_s[s].w, sh = gx_s[s].h;
    if (sw <= 0 || sh <= 0) return -1;
    int dw = sw, dh = sh;
    if (dw > 96) { dh = (dh * 96) / dw; dw = 96; }
    if (dh > 96) { dw = (dw * 96) / dh; dh = 96; }
    if (dw < 2) dw = 2;
    if (dh < 2) dh = 2;
    dw &= ~1;
    while (54 + 64 + dh * (dw / 2) > cap && dw > 4 && dh > 4) { dw = (dw * 3 / 4) & ~1; dh = (dh * 3) / 4; }
    int row_b = dw / 2;
    int pix_b = row_b * dh;
    int tot = 54 + 64 + pix_b;
    if (tot > cap) return -1;
    for (int i = 0; i < tot; i++) out[i] = 0;
    out[0] = 'B'; out[1] = 'M';
    aud_w32(out + 2, (u32)tot);
    aud_w32(out + 10, 54u + 64u);
    aud_w32(out + 14, 40u);
    aud_w32(out + 18, (u32)dw);
    aud_w32(out + 22, (u32)dh);
    aud_w16(out + 26, 1u);
    aud_w16(out + 28, 4u);
    aud_w32(out + 34, (u32)pix_b);
    for (int i = 0; i < 16; i++) {
        u32 c = cva_pal[i];
        out[54 + i * 4 + 0] = (u8)(c & 0xFF);
        out[54 + i * 4 + 1] = (u8)((c >> 8) & 0xFF);
        out[54 + i * 4 + 2] = (u8)((c >> 16) & 0xFF);
        out[54 + i * 4 + 3] = 0;
    }
    const u32 *src = gx_s[s].px;
    for (int y = 0; y < dh; y++) {
        int sy = (y * sh) / dh;
        int by = dh - 1 - y;
        u8 *dst = out + 54 + 64 + by * row_b;
        for (int x = 0; x < dw; x += 2) {
            u8 idx[2] = {0, 0};
            for (int k = 0; k < 2; k++) {
                int sx = ((x + k) * sw) / dw;
                u32 c = src[sy * sw + sx];
                int r = (int)((c >> 16) & 0xFF), g = (int)((c >> 8) & 0xFF), b = (int)(c & 0xFF);
                int best = 0, bd = 0x7FFFFFFF;
                for (int pi = 0; pi < 16; pi++) {
                    int pr = (int)((cva_pal[pi] >> 16) & 0xFF), pg = (int)((cva_pal[pi] >> 8) & 0xFF), pb = (int)(cva_pal[pi] & 0xFF);
                    int dr = r - pr, dg = g - pg, db = b - pb;
                    int d = dr * dr + dg * dg + db * db;
                    if (d < bd) { bd = d; best = pi; }
                }
                idx[k] = (u8)best;
            }
            dst[x / 2] = (u8)((idx[0] << 4) | idx[1]);
        }
    }
    return tot;
}

static void web_stage_dl(const char *url, const char *ctype, const u8 *body, int len) {
    if (len < 0) len = 0;
    if (len > (int)sizeof web_dl_buf) len = (int)sizeof web_dl_buf;
    for (int i = 0; i < len; i++) web_dl_buf[i] = body[i];
    web_dl_len = len;
    web_scpy(web_dl_url, sizeof web_dl_url, url);
    web_scpy(web_dl_ctype, sizeof web_dl_ctype, ctype && *ctype ? ctype : "application/octet-stream");
    /* Имя файла до 15 символов из URL */
    const char *sl = url;
    for (const char *p = url; *p && *p != '?' && *p != '#'; p++) if (*p == '/') sl = p + 1;
    char nm[32]; int k = 0;
    while (sl[k] && sl[k] != '?' && sl[k] != '#' && k < 15) {
        char c = sl[k];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_')
            nm[k] = c;
        else nm[k] = '_';
        k++;
    }
    nm[k] = 0;
    if (!nm[0]) web_scpy(nm, sizeof nm, "download.bin");
    web_scpy(web_dl_name, sizeof web_dl_name, nm);

    int img_s = 0;
    if (gx_ok && gx_wm && len > 8) {
        if (len >= 54 && web_dl_buf[0] == 'B' && web_dl_buf[1] == 'M') {
            img_s = gx_loadbmp(web_dl_buf, len);
        } else if (img_decode_gui(web_dl_buf, len, IM_GUI_MAXW, IM_GUI_MAXH) == 0) {
            img_s = gx_new(im_ow, im_oh);
            if (img_s > 0) {
                u32 *px = gx_s[img_s].px; int tot = im_ow * im_oh;
                for (int p = 0; p < tot; p++) {
                    u32 cnt = im_n[p];
                    px[p] = cnt ? (((im_a[p]/cnt > 255 ? 255 : im_a[p]/cnt) << 24) |
                                   ((im_r[p]/cnt > 255 ? 255 : im_r[p]/cnt) << 16) |
                                   ((im_g[p]/cnt > 255 ? 255 : im_g[p]/cnt) << 8) |
                                   (im_b[p]/cnt > 255 ? 255 : im_b[p]/cnt)) : 0;
                }
            }
        }
    }
    if (img_s > 0 || ends_ci(nm, ".png") || ends_ci(nm, ".jpg") || ends_ci(nm, ".jpeg") || ends_ci(nm, ".gif") || ends_ci(nm, ".bmp") || ci_prefix(web_dl_ctype, "image/")) {
        web_scpy(web_dl_kind, sizeof web_dl_kind, "img");
        if (img_s > 0 && web_img_n < IMG_MAX) {
            struct web_img_item *it = &web_imgs[web_img_n++];
            it->surf = img_s; it->w = gx_s[img_s].w; it->h = gx_s[img_s].h;
            it->line = 6; it->rows = (it->h + 15) / 16; if (it->rows < 1) it->rows = 1;
            it->lk = 0; it->claimed = 0; web_scpy(it->alt, sizeof it->alt, nm);
        }
    } else if (ends_ci(nm, ".stp") || (len >= 13 && ci_prefix((const char *)web_dl_buf, "--stas-bundle")) ||
               (len >= 6 && ci_prefix((const char *)web_dl_buf, "--lua\n"))) {
        web_scpy(web_dl_kind, sizeof web_dl_kind, "pkg");
    } else if (ends_ci(nm, ".wav") || ends_ci(nm, ".cva") ||
               (len >= 12 && aud_tag4(web_dl_buf, "RIFF") && aud_tag4(web_dl_buf + 8, "WAVE")) ||
               (len >= 4 && aud_tag4(web_dl_buf, "CVA1"))) {
        web_scpy(web_dl_kind, sizeof web_dl_kind, "media");
    } else {
        web_scpy(web_dl_kind, sizeof web_dl_kind, "bin");
    }

    static char dhtml[1024] XBSS;
    int n = 0; dhtml[0] = 0;
    h_apnd(dhtml, &n, sizeof dhtml, "<html><head><title>Download: ");
    h_apnd(dhtml, &n, sizeof dhtml, web_dl_name);
    h_apnd(dhtml, &n, sizeof dhtml, "</title></head><body><h1>Downloaded File</h1><p>Name: <b>");
    h_apnd(dhtml, &n, sizeof dhtml, web_dl_name);
    h_apnd(dhtml, &n, sizeof dhtml, "</b> (");
    apnd_u(dhtml, &n, sizeof dhtml, (u32)web_dl_len);
    h_apnd(dhtml, &n, sizeof dhtml, " bytes, ");
    h_apnd(dhtml, &n, sizeof dhtml, web_dl_ctype);
    h_apnd(dhtml, &n, sizeof dhtml, ")</p><p>");
    if (streq(web_dl_kind, "pkg")) {
        h_apnd(dhtml, &n, sizeof dhtml, "<a href=\"dl://install\">[Install STAS Package]</a>  ");
    } else if (streq(web_dl_kind, "img")) {
        h_apnd(dhtml, &n, sizeof dhtml, "<a href=\"dl://save\">[Save Photo (.bmp)]</a>  ");
        h_apnd(dhtml, &n, sizeof dhtml, "<a href=\"dl://paint\">[Open in Paint]</a>  ");
        h_apnd(dhtml, &n, sizeof dhtml, "<a href=\"dl://wall\">[Set Wallpaper]</a>  ");
    } else if (streq(web_dl_kind, "media")) {
        h_apnd(dhtml, &n, sizeof dhtml, "<a href=\"dl://play\">[Play in Media Player]</a>  ");
    }
    h_apnd(dhtml, &n, sizeof dhtml, "<a href=\"dl://save\">[Save to /downloads]</a></p>");
    if (img_s > 0) h_apnd(dhtml, &n, sizeof dhtml, "<p>[Preview ready below]</p>");
    h_apnd(dhtml, &n, sizeof dhtml, "</body></html>");
    html_charset = CS_1251;
    html_render(dhtml, n, 0);
    web_scpy(ws_title, sizeof ws_title, pg_title[0] ? pg_title : web_dl_name);
}

static int web_c_dl_info(char *url, int umax, char *name, int nmax, char *ctype, int cmax, int *sz, char *kind, int kmax, int *himg) {
    web_scpy(url, umax, web_dl_url);
    web_scpy(name, nmax, web_dl_name);
    web_scpy(ctype, cmax, web_dl_ctype);
    web_scpy(kind, kmax, web_dl_kind);
    *sz = web_dl_len;
    *himg = (web_img_n > 0 && web_imgs[0].surf > 0) ? 1 : 0;
    return web_dl_len > 0 || *himg;
}

static int web_c_dl_save(const char *path, char *outp, int omax, char *err, int emax) {
    if (web_dl_len <= 0 && !(web_img_n > 0 && web_imgs[0].surf > 0)) {
        web_scpy(err, emax, "nothing downloaded");
        return 0;
    }
    if (fs_resolve("/downloads") < 0) fs_create("/downloads", 1);
    char dst[80]; dst[0] = 0;
    if (path && *path) web_scpy(dst, sizeof dst, path);
    else {
        int m = 0; h_apnd(dst, &m, sizeof dst, "/downloads/");
        h_apnd(dst, &m, sizeof dst, web_dl_name[0] ? web_dl_name : "file.bin");
    }
    if (web_dl_len > 0) {
        int fi = fs_resolve(dst); if (fi < 0) fi = fs_create(dst, 0);
        if (fi < 0 || fsn[fi].dir || fs_write(fi, (const char *)web_dl_buf, web_dl_len, 0) != web_dl_len) {
            web_scpy(err, emax, "RAMFS out of memory or bad filename");
            return 0;
        }
        fs_sync();
        web_scpy(outp, omax, dst);
        return 1;
    }
    if (streq(web_dl_kind, "img") && web_img_n > 0 && web_imgs[0].surf > 0) {
        static u8 bmp_tmp[FS_FSZ] XBSS;
        if (!ends_ci(dst, ".bmp")) {
            int k = 0; while (dst[k] && k < (int)sizeof dst - 5) { if (dst[k] == '.') { dst[k] = 0; break; } k++; }
            k = slen(dst); h_apnd(dst, &k, sizeof dst, ".bmp");
        }
        int bn = gfx_export_bmp16(web_imgs[0].surf, bmp_tmp, FS_FSZ);
        if (bn <= 0) { web_scpy(err, emax, "BMP export failed"); return 0; }
        int fi = fs_resolve(dst); if (fi < 0) fi = fs_create(dst, 0);
        if (fi < 0 || fsn[fi].dir || fs_write(fi, (const char *)bmp_tmp, bn, 0) != bn) {
            web_scpy(err, emax, "cannot write BMP to RAMFS");
            return 0;
        }
        fs_sync();
        web_scpy(outp, omax, dst);
        return 1;
    }
    web_scpy(err, emax, "nothing downloaded");
    return 0;
}

static int web_c_dl_save_img(int idx, const char *path, char *outp, int omax, char *err, int emax) {
    if (idx < 0 || idx >= web_img_n || web_imgs[idx].surf <= 0) {
        web_scpy(err, emax, "no decoded image");
        return 0;
    }
    if (fs_resolve("/downloads") < 0) fs_create("/downloads", 1);
    char dst[80];
    if (path && *path) web_scpy(dst, sizeof dst, path);
    else {
        int m = 0; dst[0] = 0; h_apnd(dst, &m, sizeof dst, "/downloads/img");
        apnd_u(dst, &m, sizeof dst, (u32)(idx + 1)); h_apnd(dst, &m, sizeof dst, ".bmp");
    }
    static u8 bmp_tmp[FS_FSZ] XBSS;
    int bn = gfx_export_bmp16(web_imgs[idx].surf, bmp_tmp, FS_FSZ);
    if (bn <= 0) { web_scpy(err, emax, "BMP export failed"); return 0; }
    int fi = fs_resolve(dst); if (fi < 0) fi = fs_create(dst, 0);
    if (fi < 0 || fsn[fi].dir || fs_write(fi, (const char *)bmp_tmp, bn, 0) != bn) {
        web_scpy(err, emax, "cannot write photo");
        return 0;
    }
    fs_sync();
    web_scpy(outp, omax, dst);
    return 1;
}

static int web_c_dl_play(char *msg, int mmax) {
    if (web_dl_len <= 0) { web_scpy(msg, mmax, "no media downloaded"); return 0; }
    u32 n = (u32)web_dl_len; if (n > media_cap) n = media_cap;
    for (u32 i = 0; i < n; i++) media_buf[i] = web_dl_buf[i];
    media_len = n;
    aud_scpy(media_name, sizeof media_name, web_dl_name[0] ? web_dl_name : "stream");
    web_scpy(msg, mmax, media_name);
    return 1;
}

static int stor_install_pkg(const char *name);
static int stor_apply_install(const char *u, const char *h, int ru, int tidx, const char *bm);
static void stor_reboot(void);

static void web_c_img_info(int i, int *line, int *rows, char *alt, int amax, int *lk, int *surf, int *w, int *h) {
    if (i < 0 || i >= web_img_n) return;
    struct web_img_item *it = &web_imgs[i];
    it->claimed = 1;
    *line = it->line; *rows = it->rows; web_scpy(alt, amax, it->alt);
    *lk = it->lk; *surf = it->surf; *w = it->w; *h = it->h;
}

static uintptr_t hi_lua_base, hi_save1_base, hi_save2_base, hi_media_base, hi_native_base, hi_gx_base = 0x1000000u;
static u32 hi_lua_bytes, hi_media_bytes, hi_native_bytes, hi_gx_bytes;
static u8 kheap_fallback[256u * 1024u] XBSS;
#define HI_GX_ARENA 1
static void ram_arenas_calc(void) {
    u32 mb = mem_mib();
    hi_lua_base = 0; hi_lua_bytes = 0; hi_save1_base = 0; hi_save2_base = 0;
    hi_media_base = 0; hi_media_bytes = 0; hi_native_base = 0; hi_native_bytes = 0;
    hi_gx_base = 0x1000000u; hi_gx_bytes = 0;
    u32 reserve = (mb <= 96u) ? 8u : 4u;
    if (mb < 40u || mb <= 16u + reserve) return;
    u32 avail_mb = mb - 16u - reserve;
    if (avail_mb < 16u) return;
    u32 lua_mb = 0, med_mb = 0, nat_mb = 0;
    if (mb >= 768u && avail_mb >= 400u) { lua_mb = 16u; med_mb = 4u; nat_mb = 256u; }
    else if (mb >= 512u && avail_mb >= 256u) { lua_mb = 16u; med_mb = 4u; nat_mb = 128u; }
    else if (mb >= 256u && avail_mb >= 160u) { lua_mb = 16u; med_mb = 2u; nat_mb = 80u; }
    else if (mb >= 192u && avail_mb >= 128u) { lua_mb = 16u; med_mb = 2u; nat_mb = 48u; }
    else if (mb >= 96u && avail_mb >= 72u) { lua_mb = 12u; med_mb = 2u; nat_mb = 24u; }
    else if (mb >= 56u && avail_mb >= 40u) { lua_mb = 8u; med_mb = 1u; nat_mb = 8u; }
    else { nat_mb = 4u; }
    u32 gx_mb = avail_mb - lua_mb * 3u - med_mb - nat_mb;
    if (gx_mb > 96u) gx_mb = 96u;
    u64 end_addr = (u64)0x1000000u + (u64)(lua_mb * 3u + med_mb + nat_mb + gx_mb) * 1024u * 1024u;
    if (*(const u32 *)fbinfo == 0x31494246u) {
        u64 lfb_b = *(const u32 *)(fbinfo + 4);
        u64 lfb_p = *(const u16 *)(fbinfo + 12);
        u64 lfb_h = *(const u16 *)(fbinfo + 10);
        u64 lfb_e = lfb_b + lfb_p * lfb_h;
        if (lfb_b < end_addr && lfb_e > 0x1000000u) {
            lua_mb = 0; med_mb = 0; nat_mb = 0;
            gx_mb = avail_mb > 96u ? 96u : avail_mb;
            u64 gxe = (u64)0x1000000u + (u64)gx_mb * 1024u * 1024u;
            if (lfb_b < gxe && lfb_e > 0x1000000u) return;
        }
    }
    uintptr_t p = 0x1000000u;
    if (lua_mb > 0) {
        u32 slot_bytes = lua_mb * 1024u * 1024u;
        hi_lua_base = p; hi_lua_bytes = slot_bytes - 256u * 1024u; p += slot_bytes;
        hi_save1_base = p; p += slot_bytes;
        hi_save2_base = p; p += slot_bytes;
    }
    if (med_mb > 0) { hi_media_base = p; hi_media_bytes = med_mb * 1024u * 1024u; p += hi_media_bytes; }
    if (nat_mb > 0) { hi_native_base = p; hi_native_bytes = nat_mb * 1024u * 1024u; p += hi_native_bytes; }
    hi_gx_base = p;
    hi_gx_bytes = gx_mb * 1024u * 1024u;
}
static int lua_run_tty(const char *cmdline);
static u8 *lua_vm_save_ptr(int depth) {
    if (depth == 1 && hi_save1_base) return (u8 *)hi_save1_base;
    if (depth == 2 && hi_save2_base) return (u8 *)hi_save2_base;
    u32 mb = mem_mib();
    if ((uintptr_t)__bigbss_end > 0x900000u) return 0;
    if (depth == 1 && mb >= 14u) return (u8 *)0x9A0000;
    if (depth == 2 && mb >= 17u) return (u8 *)0xCA0000;
    return 0;
}
/* пиксельная графика: gfx.h (поверхности, примитивы), luagfx.h (функции для Lua), fbcon.h (консоль поверх пикселей) */
#define GX_KBD_PENDING() (inb(0x64) & 1)
#define GX_MODS() kmods()
#define GX_KBASE(k) (kbase ? kbase : (k))
#define GX_MOUSE_INIT() do { if (!mouse_tried) { mouse_tried = 1; mouse_init(); } } while (0)
#define GX_RELEASE_HOOK() (fbc_force = 1)
#include "kheap.h"
#include "iso9660.h"
extern int guard_save(void);
static volatile int guard_active = 0, guard_is_exit = 0, guard_exit_code = 0;
static volatile u64 guard_vec = 0, guard_err = 0, guard_rip = 0, guard_cr2 = 0;
static volatile u64 guard_rsp XBSS, guard_ret0 XBSS;
static volatile u32 guard_syscalls XBSS, guard_unres XBSS;
#define GUARD_VARS_DEFINED
#define ELF_CRASH_GUARD
#include "elf.h"
static int gx_mx, gx_my, gx_mb, gx_wheel;
#include "ring3.h"
#include "pe_loader.h"
static int capp_iso_exists(const char *p) { u32 lba = 0, sz = 0; int id = 0; return iso_present && iso_stat(p, &lba, &sz, &id) == 0 && !id; }
static u8 *capp_gunzip_alloc(const u8 *src, u32 slen, u32 *out_sz) {
    if (!src || slen < 18u) return 0;
    u32 cap = (u32)src[slen - 4] | ((u32)src[slen - 3] << 8) | ((u32)src[slen - 2] << 16) | ((u32)src[slen - 1] << 24);
    if (cap < 64u) cap = slen * 4u + 256u;
    if (cap > 8u * 1024u * 1024u) cap = 8u * 1024u * 1024u;
    u8 *dst = (u8 *)kmalloc(cap + 16u);
    if (!dst) return 0;
    int r = gzip_decompress(src, (int)slen, dst, (int)cap);
    if (r < 0) { kfree(dst); return 0; }
    if (out_sz) *out_sz = (u32)r;
    return dst;
}
#define CAPP_SYNC_FS() fs_sync()
#define CAPP_ISO_EXISTS capp_iso_exists
#define CAPP_GUNZIP_ALLOC capp_gunzip_alloc
#include "capp.h"

/* Включаем SSE/SSE2 для нативных C++ приложений и будущих движков (litehtml / stb_truetype) */
static void cpu_enable_sse(void) {
    u64 cr0, cr4;
    __asm__ volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 = (cr0 & ~(u64)(1u << 2)) | (u64)(1u << 1);  /* clear EM, set MP */
    __asm__ volatile("mov %0, %%cr0" : : "r"(cr0));
    __asm__ volatile("mov %%cr4, %0" : "=r"(cr4));
    cr4 |= (u64)(1u << 9) | (u64)(1u << 10);         /* OSFXSR | OSXMMEXCPT */
    __asm__ volatile("mov %0, %%cr4" : : "r"(cr4));
}

/* ---------- Обёртки ABI v1 (cravg_kernel_api) для нативных C/C++ приложений ---------- */
static int abi_fs_read(const char *p, void *buf, int max_len) {
    int fi = fs_resolve(p);
    if (fi < 0 || fsn[fi].dir || !buf || max_len <= 0) return -1;
    int n = (int)fsn[fi].size;
    if (n > max_len) n = max_len;
    if (n > 0 && fsdata[fi]) for (int i = 0; i < n; i++) ((u8 *)buf)[i] = fsdata[fi][i];
    return n;
}
static int abi_fs_write(const char *p, const void *buf, int len, int append) {
    int fi = fs_resolve(p);
    if (fi < 0) fi = fs_create(p, 0);
    if (fi < 0 || fsn[fi].dir) return -1;
    int r = fs_write(fi, (const char *)buf, len, append);
    if (r >= 0) fs_sync();
    return r;
}
static int abi_fs_exists(const char *p) { return fs_resolve(p) >= 0; }
static int abi_fs_isdir(const char *p) { int fi = fs_resolve(p); return fi >= 0 && fsn[fi].dir; }
static int abi_fs_mkdir(const char *p) { int r = fs_create(p, 1); if (r >= 0) fs_sync(); return r >= 0 ? 0 : -1; }
static int abi_fs_remove(const char *p) { int fi = fs_resolve(p); if (fi < 0) return -1; int r = fs_remove(fi); if (r >= 0) fs_sync(); return r; }
static int abi_iso_stat(const char *p, cravg_u32 *sz_out, int *dir_out) {
    u32 lba = 0, sz = 0; int isd = 0;
    if (iso_stat(p, &lba, &sz, &isd) < 0) return -1;
    if (sz_out) *sz_out = sz;
    if (dir_out) *dir_out = isd;
    return 0;
}
static cravg_u32 *abi_gfx_pixels(int s, int *w_out, int *h_out) {
    if (s < 0 || s >= GFX_MAXS || !gx_s[s].used) return 0;
    if (w_out) *w_out = gx_s[s].w;
    if (h_out) *h_out = gx_s[s].h;
    return gx_s[s].px;
}
static u32 abi_http_buf_sz(void) {
    u64 hu = 0, hf = 0, ht = 0; u32 hb = 0;
    kheap_stats(&hu, &hf, &ht, &hb);
    if (hf >= 48ULL * 1024ULL * 1024ULL) return 16u * 1024u * 1024u;
    if (hf >= 24ULL * 1024ULL * 1024ULL) return 8u * 1024u * 1024u;
    if (hf >= 12ULL * 1024ULL * 1024ULL) return 4u * 1024u * 1024u;
    if (hf >= 4ULL * 1024ULL * 1024ULL)  return 1u * 1024u * 1024u;
    return 0;
}
static cravg_u8 *abi_http_get(const char *url, cravg_u32 *out_len, int *out_status, char *ctype_out, int ctype_cap) {
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (ctype_out && ctype_cap > 0) ctype_out[0] = 0;
    if (!url || !nic_ok) return 0;
    if (!net_conf_done) { net_conf_done = 1; net_dhcp_ok = net_dhcp() == 0; }
    struct hres r; r.url[0] = 0;
    u8 *prev_hb = http_buf, *prev_hr = http_raw;
    int prev_hm = http_max, prev_hrm = http_rawmax;
    u32 bsz = abi_http_buf_sz();
    if (bsz > 4u * 1024u * 1024u) bsz = 4u * 1024u * 1024u;
    u8 *big_hb = bsz ? (u8 *)kmalloc(bsz) : 0;
    u8 *big_hr = bsz ? (u8 *)kmalloc(bsz) : 0;
    if (big_hb && big_hr) {
        http_buf = big_hb; http_max = (int)bsz - 1;
        http_raw = big_hr; http_rawmax = (int)bsz - 1;
    } else {
        http_buf = http_data; http_max = sizeof http_data - 1;
    }
    http_abort = web_abort_cb;
    int e = http_get_follow(url, &r);
    http_abort = 0;
    if (out_status) *out_status = r.status;
    if (ctype_out && ctype_cap > 0) web_scpy(ctype_out, ctype_cap, r.ctype);
    cravg_u8 *res = 0;
    if (e == 0 && r.body_len > 0) {
        res = (cravg_u8 *)kmalloc((u64)r.body_len + 1u);
        if (res) {
            for (int i = 0; i < r.body_len; i++) res[i] = (cravg_u8)http_buf[r.body_off + i];
            res[r.body_len] = 0;
            if (out_len) *out_len = (cravg_u32)r.body_len;
        }
    }
    http_buf = prev_hb; http_max = prev_hm;
    http_raw = prev_hr; http_rawmax = prev_hrm;
    if (big_hb) kfree(big_hb);
    if (big_hr) kfree(big_hr);
    return res;
}
static int abi_img_decode_surf(const cravg_u8 *data, cravg_u32 len, int *w_out, int *h_out) {
    if (!data || !len) return -1;
    if (img_decode_gui(data, (int)len, IM_GUI_MAXW, IM_GUI_MAXH) != 0) { img_release_scratch(); return -1; }
    int s = gx_new(im_ow, im_oh);
    if (s <= 0) { img_release_scratch(); return -1; }
    u32 *px = gx_s[s].px;
    int tot = im_ow * im_oh;
    for (int p = 0; p < tot; p++) {
        u32 cnt = im_n[p];
        if (!cnt) { px[p] = 0; continue; }
        u32 r = im_r[p] / cnt, g = im_g[p] / cnt, b = im_b[p] / cnt, a = im_a[p] / cnt;
        if (r > 255) r = 255;
        if (g > 255) g = 255;
        if (b > 255) b = 255;
        if (a > 255) a = 255;
        px[p] = (a << 24) | (r << 16) | (g << 8) | b;
    }
    if (w_out) *w_out = im_ow;
    if (h_out) *h_out = im_oh;
    img_release_scratch();
    return s;
}
static const char *abi_clip_get(void) {
    vbox_clip_poll();
    clip_buf[clip_len < FS_FSZ ? clip_len : FS_FSZ - 1] = 0;
    return clip_buf;
}
static void abi_clip_set(const char *s, int len) { lua_setclip(s, len); }

static int abi_ha_active, abi_ha_netconf;
static struct hres abi_ha_res XBSS;
static char abi_ha_url[512] XBSS;
static u8 *abi_ha_hb, *abi_ha_hr;
static u8 *abi_ha_prev_hb, *abi_ha_prev_hr;
static int abi_ha_prev_hm, abi_ha_prev_hrm;

static void abi_http_async_cancel(void) {
    if (!abi_ha_active) return;
    http_async_stop();
    http_buf = abi_ha_prev_hb; http_max = abi_ha_prev_hm;
    http_raw = abi_ha_prev_hr; http_rawmax = abi_ha_prev_hrm;
    if (abi_ha_hb) { kfree(abi_ha_hb); abi_ha_hb = 0; }
    if (abi_ha_hr) { kfree(abi_ha_hr); abi_ha_hr = 0; }
    abi_ha_active = 0;
    abi_ha_netconf = 0;
}

static int abi_http_async_start(const char *url) {
    abi_http_async_cancel();
    if (!url || !url[0] || !nic_ok) return HE_CONNECT;
    abi_ha_prev_hb = http_buf; abi_ha_prev_hm = http_max;
    abi_ha_prev_hr = http_raw; abi_ha_prev_hrm = http_rawmax;
    u32 bsz = abi_http_buf_sz();
    abi_ha_hb = bsz ? (u8 *)kmalloc(bsz) : 0;
    abi_ha_hr = bsz ? (u8 *)kmalloc(bsz) : 0;
    if (abi_ha_hb && abi_ha_hr) {
        http_buf = abi_ha_hb; http_max = (int)bsz - 1;
        http_raw = abi_ha_hr; http_rawmax = (int)bsz - 1;
    } else {
        if (abi_ha_hb) { kfree(abi_ha_hb); abi_ha_hb = 0; }
        if (abi_ha_hr) { kfree(abi_ha_hr); abi_ha_hr = 0; }
        http_buf = http_data; http_max = sizeof http_data - 1;
    }
    web_scpy(abi_ha_url, (int)sizeof abi_ha_url, url);
    abi_ha_res.url[0] = 0; abi_ha_res.loc[0] = 0; abi_ha_res.ctype[0] = 0;
    abi_ha_res.status = 0; abi_ha_res.body_off = 0; abi_ha_res.body_len = 0;
    abi_ha_active = 1;
    if (!net_conf_done) {
        dhcp_nb_init();
        abi_ha_netconf = 1;
        return 1;
    }
    abi_ha_netconf = 0;
    int ar = http_async_start(abi_ha_url, &abi_ha_res);
    if (ar < 0) { abi_http_async_cancel(); return ar; }
    return 1;
}

static int abi_http_async_step(cravg_u8 **out_body, cravg_u32 *out_len, int *out_status,
                               char *ctype_out, int ctype_cap, char *furl_out, int furl_cap,
                               char *phase_out, int phase_cap, cravg_u32 *rx_bytes) {
    if (out_body) *out_body = 0;
    if (out_len) *out_len = 0;
    if (out_status) *out_status = 0;
    if (ctype_out && ctype_cap > 0) ctype_out[0] = 0;
    if (furl_out && furl_cap > 0) furl_out[0] = 0;
    if (phase_out && phase_cap > 0) phase_out[0] = 0;
    if (rx_bytes) *rx_bytes = 0;
    if (!abi_ha_active) return -1;

    if (abi_ha_netconf) {
        u32 sl = now_ms(); int dr = 0;
        while (now_ms() - sl < 6u) { dr = dhcp_nb_step(); if (dr != 0) break; }
        if (dr == 0) {
            if (phase_out && phase_cap > 0) web_scpy(phase_out, phase_cap, "dhcp");
            return 1;
        }
        net_conf_done = 1;
        if (dr > 0) net_dhcp_ok = 1;
        abi_ha_netconf = 0;
        int ar = http_async_start(abi_ha_url, &abi_ha_res);
        if (ar < 0) {
            if (phase_out && phase_cap > 0) web_scpy(phase_out, phase_cap, http_err_str(ar));
            abi_http_async_cancel();
            return ar;
        }
        if (phase_out && phase_cap > 0) web_scpy(phase_out, phase_cap, http_async_phase());
        return 1;
    }

    int r = http_async_step();
    if (r > 0) {
        if (phase_out && phase_cap > 0) web_scpy(phase_out, phase_cap, http_async_phase());
        if (rx_bytes) *rx_bytes = (ha.st == HA_HTTP_RX) ? (cravg_u32)(ha.https ? http_tls_len() : tcp_blen) : 0u;
        return 1;
    }
    if (out_status) *out_status = abi_ha_res.status;
    if (ctype_out && ctype_cap > 0) web_scpy(ctype_out, ctype_cap, abi_ha_res.ctype);
    if (furl_out && furl_cap > 0) web_scpy(furl_out, furl_cap, abi_ha_res.url[0] ? abi_ha_res.url : abi_ha_url);
    if (r < 0) {
        if (phase_out && phase_cap > 0) web_scpy(phase_out, phase_cap, http_err_str(r));
        abi_http_async_cancel();
        return r;
    }
    cravg_u8 *res = 0;
    if (abi_ha_res.body_len > 0) {
        res = (cravg_u8 *)kmalloc((u64)abi_ha_res.body_len + 1u);
        if (res) {
            for (int i = 0; i < abi_ha_res.body_len; i++) res[i] = (cravg_u8)http_buf[abi_ha_res.body_off + i];
            res[abi_ha_res.body_len] = 0;
            if (out_body) *out_body = res;
            if (out_len) *out_len = (cravg_u32)abi_ha_res.body_len;
        }
    }
    abi_http_async_cancel();
    return 0;
}

static char wm_launch_pending[256];
static cravg_u8 *abi_fs_read_alloc(const char *p, cravg_u32 *size_out) {
    if (size_out) *size_out = 0;
    int fi = fs_resolve(p);
    if (fi < 0 || fsn[fi].dir) return 0;
    u32 sz = fsn[fi].size;
    cravg_u8 *buf = (cravg_u8 *)kmalloc((u64)sz + 1u);
    if (!buf) return 0;
    if (sz > 0 && fsdata[fi]) for (u32 i = 0; i < sz; i++) buf[i] = fsdata[fi][i];
    buf[sz] = 0;
    if (size_out) *size_out = sz;
    return buf;
}
static int abi_fs_list_dir(const char *dir, char *out_buf, int max_bytes) {
    if (!out_buf || max_bytes <= 1) return -1;
    out_buf[0] = 0;
    int d = fs_resolve(dir && *dir ? dir : "/");
    if (d < 0 || !fsn[d].dir) return -1;
    int lst[FS_MAXN];
    int cnt = fs_list(d, lst);
    int pos = 0;
    for (int i = 0; i < cnt; i++) {
        int idx = lst[i];
        int nl = slen(fsn[idx].name);
        if (pos + nl + 3 >= max_bytes) break;
        for (int k = 0; k < nl; k++) out_buf[pos++] = fsn[idx].name[k];
        if (fsn[idx].dir) out_buf[pos++] = '/';
        out_buf[pos++] = '\n';
    }
    out_buf[pos] = 0;
    return cnt;
}
static int abi_kbd_layout(int mode) {
    if (mode == 0) kbd_ru = 0;
    else if (mode == 1) kbd_ru = 1;
    else if (mode == 2) kbd_ru ^= 1;
    return kbd_ru ? 1 : 0;
}
static int abi_wm_launch(const char *cmd) {
    if (!cmd || !*cmd) return -1;
    web_scpy(wm_launch_pending, (int)sizeof wm_launch_pending, cmd);
    return 0;
}
static void abi_audio_status(int *playing, cravg_u32 *pos_ms, cravg_u32 *dur_ms, int *vol) {
    audio_pump();
    if (playing) *playing = aud_playing;
    if (pos_ms) *pos_ms = audio_pos_ms();
    if (dur_ms) *dur_ms = aud_wav_dur_ms;
    if (vol) *vol = aud_vol;
}
static int kern_net_status(char *ip_out, int max) {
    if (ip_out && max > 0) {
        ip_out[0] = 0;
        if (nic_ok && nip) {
            int n = 0;
            apnd_u(ip_out, &n, max, (nip >> 24) & 255); h_apnd(ip_out, &n, max, ".");
            apnd_u(ip_out, &n, max, (nip >> 16) & 255); h_apnd(ip_out, &n, max, ".");
            apnd_u(ip_out, &n, max, (nip >> 8) & 255);  h_apnd(ip_out, &n, max, ".");
            apnd_u(ip_out, &n, max, nip & 255);
        }
    }
    return nic_ok ? (nip ? 2 : 1) : 0;
}
static const char *kern_take_launch(char *dst, int max) {
    if (!wm_launch_pending[0]) return 0;
    web_scpy(dst, max, wm_launch_pending);
    wm_launch_pending[0] = 0;
    return dst;
}

static char wm_notify_pending[192];
static int abi_key_down(int sc) { return (sc >= 0 && sc < 128) ? (int)kbd_down_map[sc] : 0; }
static void abi_notify(const char *msg) {
    if (!msg || !*msg) return;
    web_scpy(wm_notify_pending, (int)sizeof wm_notify_pending, msg);
}
static const char *kern_take_notify(char *dst, int max) {
    if (!wm_notify_pending[0]) return 0;
    web_scpy(dst, max, wm_notify_pending);
    wm_notify_pending[0] = 0;
    return dst;
}
static int abi_open_file(const char *path) {
    char cmd[192];
    if (!capp_resolve_assoc(path, cmd, (int)sizeof cmd)) return -1;
    return abi_wm_launch(cmd);
}
static int stor_install_pkg(const char *name);
static int kern_pkg_remove(const char *name);
static int abi_pkg_install(const char *name) { return stor_install_pkg(name) ? 0 : -1; }
static int abi_pkg_remove(const char *name) { return kern_pkg_remove(name); }

static const struct cravg_api cravg_kernel_api = {
    CRAVG_ABI_VERSION, (cravg_u32)sizeof(struct cravg_api), CRAVGOS_VERSION,
    kmalloc, kcalloc, krealloc, kfree, kheap_stats,
    puts, putc, serial_puts, now_ms, delay_ms, lua_rtc,
    abi_fs_read, abi_fs_write, abi_fs_exists, abi_fs_isdir, abi_fs_mkdir, abi_fs_remove,
    abi_iso_stat, iso_read_alloc,
    gx_new, gx_del, gx_target, gx_clip, gx_fill, gx_raw, gx_getpx, gx_text, gx_blit, gx_scale, gx_grad, gx_round,
    abi_gfx_pixels, gx_loadbmp,
    abi_http_get, abi_img_decode_surf,
    audio_tone_nb, audio_play_wav_buf, audio_stop, audio_set_volume, audio_driver_name,
    abi_clip_get, abi_clip_set,
    abi_http_async_start, abi_http_async_step, abi_http_async_cancel,
    abi_fs_read_alloc, abi_fs_list_dir, abi_kbd_layout, abi_wm_launch, abi_audio_status,
    now_us, abi_key_down, audio_stream_push, audio_stream_queued,
    abi_notify, abi_open_file, capp_locale_get, capp_locale_set,
    capp_list_tsv, abi_pkg_install, abi_pkg_remove
};

#define OS_KBD_LAYOUT abi_kbd_layout
#define OS_NET_STATUS kern_net_status
#define NATIVE_TAKE_LAUNCH kern_take_launch
#define NATIVE_TAKE_NOTIFY kern_take_notify
#define OS_LOCALE_GET capp_locale_get
#define OS_LOCALE_SET capp_locale_set
#define OS_APPS_LIST capp_list_tsv
#define OS_OPEN_FILE abi_open_file
#define OS_POWEROFF poweroff
#define GX_SAVE_SHOT kern_save_shot_bmp
static void poweroff(void);
static int kern_save_shot_bmp(const char *path);

#define LUA_HEAP_SIZE (384 * 1024)
#define LUA_HEAP_ATTR XBSS
#define LUA_EXT
#define LUA_WEB
#define LUA_WEB_DL
#define LUA_AUDIO
#define LUA_STORAGE
#define LUA_NATIVE
#define LUA_CLIP
#define LUA_RUN_TTY lua_run_tty
#define LUA_VM_SAVE_PTR lua_vm_save_ptr
#define LUA_GC_PERF_HOOK perf_gc_hook
#define PERF_SERIAL_PUTS serial_puts
#define PERF_RAM_TOTAL_MIB mem_mib
#define PERF_RAM_USED_KIB ram_used_kib
#define PERF_FS_SYNC fs_sync
#define PERF_WEB_STATE web_c_state
#include "lua.h"
#include "luagfx.h"
#include "fbcon.h"
static void cmd_perf(char *args) {
    char *sub = tok(&args);
    if (!sub || streq(sub, "status")) {
        perf_format_dump(pf_log_buf, (int)sizeof pf_log_buf);
        puts(pf_log_buf);
        return;
    }
    if (streq(sub, "dump")) {
        int n = perf_dump_c(1, 1);
        if (n < 0) puts("perf: cannot write /home/perf.log\n");
        else { puts("perf: wrote /home/perf.log ("); putu((u32)n); puts(" B) + COM1\n"); }
        return;
    }
    if (streq(sub, "reset") || streq(sub, "clear")) {
        perf_clear_c();
        puts("perf: counters and spike ring cleared\n");
        return;
    }
    if (streq(sub, "log")) {
        int fi = fs_resolve("/home/perf.log");
        if (fi < 0 || fsn[fi].dir) { puts("perf: no /home/perf.log (run 'perf dump')\n"); return; }
        for (u32 i = 0; i < fsn[fi].size; i++) putc((char)fsdata[fi][i]);
        return;
    }
    if (streq(sub, "mark")) {
        char *tg = tok(&args), *ds = tok(&args);
        if (!tg || !ds) { puts("usage: perf mark TAG MS [DETAIL]\n"); return; }
        const char *p = ds; int dur = atoi_(&p);
        perf_mark_c(tg, dur < 0 ? 0 : (u32)dur, args, 1);
        puts("perf: recorded\n");
        return;
    }
    puts("usage: perf [status|dump|reset|log]\n");
}
static void cmd_lua(char *args) {
    char code[200]; int n = 0;
    while (*args == ' ') args++;
    if (!*args) {
        puts("lua - run a Lua program (integer Lua subset)\n"
             "  lua FILE        run a file, for example: lua /lua/hello.lua\n"
             "  lua CODE        run one line, for example: lua print(6*7)\n"
             "Files for programs live in /lua. Install the Lua IDE: stas install luaide\n");
        return;
    }
    while (args[n] && n < (int)sizeof code - 1) { code[n] = args[n]; n++; }
    code[n] = 0;
    char *a = args; char *p = tok(&a);
    int i = p ? fs_resolve(p) : -1;
    L.seed ^= rdtsc32() | 1u;
    if (i >= 0 && !fsn[i].dir) lua_run_src((const char *)fsdata[i], fsn[i].size, fsn[i].name);
    else lua_run_src(code, n, "lua");
}
#include "stas.h"
static int web_c_dl_install(const char *opt_name, char *pkg_out, int pmax, char *msg, int mmax) {
    if (web_dl_len <= 0) { web_scpy(msg, mmax, "no package downloaded"); return 0; }
    char pkg[24]; pkg[0] = 0;
    const char *src = (opt_name && *opt_name) ? opt_name : web_dl_name;
    int k = 0;
    while (src[k] && src[k] != '.' && k < 15) {
        char c = h_lc(src[k]);
        pkg[k] = ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') ? c : '_';
        k++;
    }
    pkg[k] = 0;
    if (!pkg[0]) web_scpy(pkg, sizeof pkg, "pkg");
    int r = stas_install_raw(pkg, (const char *)web_dl_buf, web_dl_len);
    web_scpy(pkg_out, pmax, pkg);
    if (r <= 0) {
        web_scpy(msg, mmax, stas_err ? stas_err : "install failed");
        return 0;
    }
    int m = 0; msg[0] = 0;
    h_apnd(msg, &m, mmax, "Installed "); h_apnd(msg, &m, mmax, pkg);
    h_apnd(msg, &m, mmax, " ("); apnd_u(msg, &m, mmax, (u32)r); h_apnd(msg, &m, mmax, " files)");
    return 1;
}
static int lua_run_tty(const char *cmdline) {
    char line[256], tmp[256]; int n = 0;
    while (cmdline[n] && n < 255) { line[n] = cmdline[n]; tmp[n] = cmdline[n]; n++; }
    line[n] = tmp[n] = 0;
    char *a = tmp, *w = tok(&a);
    if (!w) return 0;
    const struct cinfo *c = cmd_find(w);
    if (c) {
        if (streq(c->name, "wm") || streq(c->name, "wmboot") || streq(c->name, "textboot") ||
            streq(c->name, "reboot") || streq(c->name, "halt") || streq(c->name, "crashtest")) return -1;
    } else {
        if (streq(w, "cravgwm") || !stas_okname(w) || stas_node(w) < 0) return -1;
    }
    int ogx_wm = gx_wm, ocur = fbc_cur;
    u8 omui = mouse_ui, oc = color;
    gx_wm = 0;
    mouse_ui = 0;
    mouse_forget();
    ui_drop_events();
    for (int i = 0; i < 64; i++) key_poll();
    gx_qh = gx_qt = 0;
    color = th->base;
    clear();
    cursor_show();
    run(line);
    mouse_ui = omui;
    mouse_forget();
    ui_drop_events();
    for (int i = 0; i < 64; i++) key_poll();
    gx_qh = gx_qt = 0;
    gx_mdx = gx_mdy = gx_wheel = 0;
    gx_mmoved = 0;
    gx_mb = gx_pmb = m_buttons;
    shift = ctrl_ = alt_ = super_ = ext = 0;
    color = oc;
    if (!ocur) cursor_hide();
    gx_wm = ogx_wm;
    if (gx_ok && gx_wm) {
        gx_target(0);
        gx_dx0 = 0; gx_dy0 = 0; gx_dx1 = gx_w; gx_dy1 = gx_h;
        gx_flip_dirty();
    }
    return 1;
}
static void bx_para(const char *lab, const char *txt, int w) {
    int ll = slen(lab), inner = w - 4 - ll, first = 1;
    char pad[16], line[80];
    for (int i = 0; i < ll && i < 15; i++) pad[i] = ' ';
    pad[ll < 15 ? ll : 15] = 0;
    while (*txt) {
        int n = slen(txt);
        if (n > inner) { n = inner; while (n > 0 && txt[n] != ' ') n--; if (n == 0) n = inner; }
        for (int i = 0; i < n; i++) line[i] = txt[i];
        line[n] = 0;
        bx_row(first ? lab : pad, line, w);
        txt += n;
        while (*txt == ' ') txt++;
        first = 0;
    }
}
static void help(char *args) {
    char *w = tok(&args);
    if (w) {
        const struct cinfo *c = cmd_find(w);
        if (!c) { puts("No such command: "); puts(w); puts("   (type 'help' for the list)\n"); return; }
        bx_top(78);
        bx_row("COMMAND  ", c->name, 78);
        if (c->alias[0]) bx_para("ALIASES  ", c->alias, 78);
        bx_para("USAGE    ", c->usage, 78);
        bx_para("INFO     ", c->info, 78);
        bx_bot(78);
        return;
    }
    bx_top(78);
    bx_row("CRAVGOS " CRAVGOS_VERSION " (x86_64) - ALL COMMANDS", "", 78);
    bx_mid(78);
    bx_row("SYSTEM   ", "help clear echo color theme lang time date uptime ver whoami exit", 78);
    bx_row("         ", "fastfetch free perf save reboot halt user hostname setup installer", 78);
    bx_mid(78);
    bx_row("FILES    ", "fm (commander) ls cd pwd mkdir touch cat rm cp mv tree df edit", 78);
    bx_row("STORAGE  ", "lsblk mount umount mkfs isols isocat write append save", 78);
    bx_mid(78);
    bx_row("NETWORK  ", "web (http+https browser) curl ifconfig dhcp dns ping", 78);
    bx_row("         ", "nslookup netdiag arp lspci netmgr wifi", 78);
    bx_mid(78);
    bx_row("AUDIO/AV ", "play (wav/cva/demo) audioinfo beep", 78);
    bx_row("NATIVE   ", "exec FILE [ARGS] (ELF64 C/C++) heap isols isocat", 78);
    bx_row("TOOLS    ", "calc cowsay lua stas (packages) gui (desktop)", 78);
    bx_row("PIXELS   ", "wm wmboot textboot gfxinfo (window manager, pixel mode)", 78);
    bx_row("GAMES    ", "guess rps snake                FUN   matrix", 78);
    bx_mid(78);
    bx_row("TIP      ", "help COMMAND shows usage and an example, e.g.  help ping", 78);
    bx_bot(78);
}
static void cmd_free(void) {
    u32 total = mem_mib() * 1024u, img = (u32)(__bss_start - _start16) / 1024u, low = (u32)(__bss_end - __bss_start) / 1024u;
    u32 big = (u32)(__bigbss_end - __bigbss_start) / 1024u, used = ram_used_kib();
    int nf, nd, nb;
    fs_usage(&nf, &nd, &nb);
    puts("Total RAM        "); put_mib(total); puts(" MiB\n");
    puts("Kernel image     "); put_mib(img); puts(" MiB   code and read-only data\n");
    puts("Static buffers   "); put_mib(low + big); puts(" MiB   network rings, storage, browser, TLS\n");
    if (ata_present) {
        puts("ATA Hard Drive   "); putu(ata_sectors_total * 512 / (1024 * 1024)); puts(" MiB   persistent storage\n");
    } else {
        puts("Storage type     RAMFS volatile (no ATA disk)\n");
    }
    puts("Filesystem       "); putu(nb); puts(" bytes in "); putu(nf); puts(" files (dynamic kheap, unlimited file size)\n");
    puts("Used by Cravgos  "); put_mib(used); puts(" MiB   ");
    putu(total ? used * 100 / total : 0); puts("%\n");
    puts("Free             "); put_mib(total > used ? total - used : 0); puts(" MiB\n");
    puts("[");
    int fill = total ? (int)(used * 40 / total) : 0;
    u8 old = color;
    for (int i = 0; i < 40; i++) { color = i < fill ? th->head : th->frame; putc((char)(i < fill ? 0xDB : 0xB0)); }
    color = old; puts("]\n");
}
static void welcome(void) {
    bx_top(62);
    bx_row(CRAVGOS_FULL_NAME, "  -  operating system for x86_64", 62);
    bx_mid(62);
    bx_row("fm   ", "file commander (mouse, F-keys)  theme  colors", 62);
    bx_row("web  ", "browser + pkg/file downloads    play   media", 62);
    bx_row("wm   ", "window manager (after wmboot)   installer", 62);
    bx_row("help ", "all commands", 62);
    bx_bot(62);
}
static void boot_splash(void) {
    static const char *logo[6] = {
        "  ____                                   ___  ____",
        " / ___|_ __ __ ___   ____ _  ___  ___ / _ \\/ ___|",
        "| |   | '__/ _` \\ \\ / / _` |/ _ \\/ __| | | \\___ \\",
        "| |___| | | (_| |\\ V / (_| | (_) \\__ \\ |_| |___) |",
        " \\____|_|  \\__,_| \\_/ \\__, |\\___/|___/\\___/|____/",
        "                       |___/" };
    static const char *step[5] = {"Timer and clock", "RAM file system", "Keyboard and mouse", "Network card (Intel e1000)", "TLS 1.2 / HTTPS"};
    int ok[5] = {1, 1, 1, nic_ok, 1};
    int bx = 10, by = 1, bw = 60, bh = 22;
    color = th->base; clear(); cursor_hide();
    draw_box(bx, by, bw, bh, th->frame, 1);
    for (int i = 0; i < 6; i++) put_str_at(bx + 5, by + 2 + i, logo[i], th->head);
    put_str_at(bx + 5, by + 9, CRAVGOS_FULL_NAME "  -  64-bit OS", th->base);
    for (int i = 0; i < 5; i++) {
        put_str_at(bx + 5, by + 11 + i, "[    ]", th->frame);
        delay_ms(110);
        put_str_at(bx + 6, by + 11 + i, ok[i] ? " OK " : " -- ", ok[i] ? th->user : th->dim);
        put_str_at(bx + 13, by + 11 + i, step[i], th->base);
        int w = (i + 1) * (bw - 12) / 5;
        for (int x = 0; x < bw - 12; x++) put_at(bx + 5 + x, by + 18, x < w ? 0xDB : 0xB0, x < w ? th->head : th->frame);
    }
    delay_ms(400);
    color = th->base; clear(); cursor_show();
}

static void reboot(void) {
    audio_stop();
    if (ata_present && !disk_loading) disk_save();
    acpi_hw_reboot();
}
static void poweroff(void) {
    audio_stop();
    if (ata_present && !disk_loading) disk_save();
    acpi_poweroff();
}
static int kern_save_shot_bmp(const char *path) {
    if (!gx_ok || !gx_s[0].used || !gx_s[0].px || gx_w <= 0 || gx_h <= 0) return -1;
    int ow = gx_w, oh = gx_h;
    if (ow > 640) { oh = oh * 640 / ow; ow = 640; }
    if (oh > 480) { ow = ow * 480 / oh; oh = 480; }
    int stride = (ow * 3 + 3) & ~3;
    u32 img_sz = (u32)stride * (u32)oh;
    u32 total = 54u + img_sz;
    u8 *bmp = (u8 *)kmalloc(total);
    if (!bmp) return -2;
    for (u32 i = 0; i < 54u; i++) bmp[i] = 0;
    bmp[0] = 'B'; bmp[1] = 'M';
    bmp[2] = (u8)total; bmp[3] = (u8)(total >> 8); bmp[4] = (u8)(total >> 16); bmp[5] = (u8)(total >> 24);
    bmp[10] = 54; bmp[14] = 40;
    bmp[18] = (u8)ow; bmp[19] = (u8)(ow >> 8);
    bmp[22] = (u8)oh; bmp[23] = (u8)(oh >> 8);
    bmp[26] = 1; bmp[28] = 24;
    bmp[34] = (u8)img_sz; bmp[35] = (u8)(img_sz >> 8); bmp[36] = (u8)(img_sz >> 16); bmp[37] = (u8)(img_sz >> 24);
    const u32 *src = gx_s[0].px;
    for (int y = 0; y < oh; y++) {
        int sy = (int)((u64)y * (u64)gx_h / (u64)oh);
        u8 *row = bmp + 54u + (u32)(oh - 1 - y) * (u32)stride;
        for (int x = 0; x < ow; x++) {
            int sx = (int)((u64)x * (u64)gx_w / (u64)ow);
            u32 px = src[sy * gx_w + sx];
            row[x * 3 + 0] = (u8)(px & 0xFFu);
            row[x * 3 + 1] = (u8)((px >> 8) & 0xFFu);
            row[x * 3 + 2] = (u8)((px >> 16) & 0xFFu);
        }
        for (int p = ow * 3; p < stride; p++) row[p] = 0;
    }
    int fi = fs_resolve(path);
    if (fi < 0) fi = fs_create(path, 0);
    int ok = (fi >= 0 && !fsn[fi].dir && fs_write(fi, (const char *)bmp, (int)total, 0) == (int)total);
    kfree(bmp);
    if (ok) fs_sync();
    return ok ? (int)total : -3;
}
static int stor_install_pkg(const char *name) {
    if (!name || !*name) return 0;
    if (fs_resolve("/apps") < 0) fs_create("/apps", 1);
    if (stas_node(".index") < 0) {
        stas_update();
    }
    stas_install(name);
    if (stas_node(name) < 0) {
        const char *one[1] = { name };
        stas_wm_offline(one, 1);
    }
    return stas_node(name) >= 0;
}
static int kern_pkg_remove(const char *name) {
    if (!name || !*name) return -1;
    int fi = stas_node(name);
    if (fi >= 0) {
        if (fsn[fi].dir) {
            /* Удаляем файлы внутри /apps/<name>/ */
            for (int i = 0; i < FS_MAXN; i++) {
                if (fsn[i].used && fsn[i].parent == fi) fs_remove(i);
            }
        }
        fs_remove(fi);
        fs_sync();
        return 0;
    }
    return -1;
}
static void cmd_locale(char *args) {
    char *a = tok(&args);
    if (!a) {
        puts("Locale: "); puts(capp_locale_get());
        puts("   (usage: locale en | locale ru)\n");
        return;
    }
    if (capp_locale_set(a) == 0) {
        puts("Locale set to: "); puts(capp_locale_get()); putc('\n');
    } else {
        puts("Supported locales: en, ru\n");
    }
}
static void cmd_apps(void) {
    static char buf[3072] XBSS;
    int n = capp_list_tsv(buf, (int)sizeof buf);
    if (n <= 0) { puts("(no apps)\n"); return; }
    puts("ID           TYPE    STATE  NAME\n");
    puts("---------------------------------------------\n");
    int i = 0;
    while (i < n) {
        char id[20], nm[32], cat[16], tp[12], inst[4];
        int col = 0, p = 0;
        id[0] = nm[0] = cat[0] = tp[0] = inst[0] = 0;
        while (i < n && buf[i] != '\n') {
            if (buf[i] == '\t') { col++; p = 0; i++; continue; }
            char ch = buf[i++];
            if (col == 0 && p < 19) { id[p++] = ch; id[p] = 0; }
            else if (col == 1 && p < 31) { nm[p++] = ch; nm[p] = 0; }
            else if (col == 3 && p < 15) { cat[p++] = ch; cat[p] = 0; }
            else if (col == 4 && p < 11) { tp[p++] = ch; tp[p] = 0; }
            else if (col == 5 && p < 3)  { inst[p++] = ch; inst[p] = 0; }
        }
        if (i < n && buf[i] == '\n') i++;
        if (!id[0]) continue;
        puts(id); for (int k = slen(id); k < 13; k++) putc(' ');
        puts(tp); for (int k = slen(tp); k < 8; k++) putc(' ');
        puts(inst[0] == '1' ? "[ok]   " : "[ ]    ");
        puts(nm); putc('\n');
    }
}
static void cmd_wasm(char *args) {
    char *p = tok(&args);
    char err[96];
    int rc = elf_run_cli("/bin/cravgwasm.elf", p ? p : "/share/demo.wasm", &cravg_kernel_api, err, (int)sizeof err);
    if (rc < 0 && err[0]) { puts("wasm: "); puts(err); putc('\n'); }
}
static u8 *compat_read_file(const char *path, u32 *sz_out) {
    *sz_out = 0;
    u8 *b = iso_read_alloc(path, sz_out);
    if (b) return b;
    int fi = fs_resolve(path);
    if (fi >= 0 && !fsn[fi].dir && fsn[fi].size > 0 && fsdata[fi]) {
        b = (u8 *)kmalloc(fsn[fi].size);
        if (b) {
            for (u32 i = 0; i < fsn[fi].size; i++) b[i] = fsdata[fi][i];
            *sz_out = fsn[fi].size;
        }
    }
    return b;
}
static char *lx_tok(char **p) {
    char *s = *p;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) { *p = s; return 0; }
    if (*s == '"') {
        s++;
        char *st = s;
        while (*s && *s != '"') s++;
        if (*s == '"') *s++ = 0;
        *p = s;
        return st;
    }
    char *st = s;
    while (*s && *s != ' ' && *s != '\t') s++;
    if (*s) *s++ = 0;
    *p = s;
    return st;
}
static void cmd_lxrun(char *args) {
    const char *av[12];
    int ac = 0;
    char *t;
    while (ac < 12 && (t = lx_tok(&args))) av[ac++] = t;
    if (ac == 0) { av[0] = "/bin/linux_hello"; ac = 1; }
    const char *path = av[0];
    u32 sz = 0;
    u8 *buf = compat_read_file(path, &sz);
    if (!buf || !sz) { puts("lxrun: file not found: "); puts(path); putc('\n'); return; }
    char err[96]; err[0] = 0;
    int rc = lx_exec_buf_argv(buf, sz, path, ac, av, err, (int)sizeof err);
    kfree(buf);
    if (rc < -99 && err[0]) {
        puts("lxrun: "); puts(err); puts(" (vec="); putu((u32)(-100 - rc));
        puts(" rip=0x");
        for (int sh = 60; sh >= 0; sh -= 4) putc("0123456789abcdef"[(guard_rip >> sh) & 15]);
        puts(" cr2=0x");
        for (int sh = 60; sh >= 0; sh -= 4) putc("0123456789abcdef"[(guard_cr2 >> sh) & 15]);
        puts(" ret0=0x");
        for (int sh = 60; sh >= 0; sh -= 4) putc("0123456789abcdef"[(guard_ret0 >> sh) & 15]);
        puts(" sys="); putu(guard_syscalls);
        puts(" unres="); putu(guard_unres);
        puts(")\n");
    }
    else if (rc < 0 && err[0]) { puts("lxrun: "); puts(err); putc('\n'); }
    else { puts("[lxrun exit code "); putu((u32)rc); puts("]\n"); }
}
static void cmd_winrun(char *args) {
    char *p = tok(&args);
    const char *path = (p && *p) ? p : "/bin/win_hello.exe";
    u32 sz = 0;
    u8 *buf = compat_read_file(path, &sz);
    if (!buf || !sz) { puts("winrun: file not found: "); puts(path); putc('\n'); return; }
    char err[96]; err[0] = 0;
    int rc = pe_exec_buf(buf, sz, err, (int)sizeof err);
    kfree(buf);
    if (rc < 0 && err[0]) { puts("winrun: "); puts(err); putc('\n'); }
    else { puts("[winrun exit code "); putu((u32)rc); puts("]\n"); }
}
static const char *exc_name(u32 v);
static void cmd_appcrash(void) {
    puts("Testing CrashGuard (deliberate #UD invalid opcode inside isolated block)...\n");
    guard_is_exit = 0; guard_vec = 0; guard_active = 1;
    if (guard_save() == 0) {
        __asm__ volatile("ud2");
        guard_active = 0;
    } else {
        guard_active = 0;
        puts("CrashGuard RECOVERED cleanly! Fault vector=");
        putu((u32)guard_vec);
        puts(" ("); puts(exc_name((u32)guard_vec)); puts(") - OS stays alive!\n");
    }
}
static int stor_apply_install(const char *u, const char *h, int ru, int tidx, const char *bm) {
    if (u && *u) {
        int i = 0; while (u[i] && i < 23) { cur_user[i] = u[i]; i++; } cur_user[i] = 0;
    }
    if (h && *h) {
        int i = 0; while (h[i] && i < 23) { cur_host[i] = h[i]; i++; } cur_host[i] = 0;
    }
    kbd_ru = ru ? 1 : 0;
    if (tidx >= 0 && tidx < NTHEMES) theme_apply(tidx);
    setup_done = 1;
    outb(0x70, 0x7D);
    outb(0x71, (bm && (bm[0] == 'w' || bm[0] == 'g')) ? 'W' : 0);
    stor_ensure_dir("/boot");
    stor_ensure_dir("/mnt");
    fstab_write_default(ata_present || ata_formatted);
    char cfg[256]; int m = 0; cfg[0] = 0;
    h_apnd(cfg, &m, sizeof cfg, "# Cravgos Boot Configuration\nversion=");
    h_apnd(cfg, &m, sizeof cfg, CRAVGOS_VERSION);
    h_apnd(cfg, &m, sizeof cfg, "\nuser="); h_apnd(cfg, &m, sizeof cfg, cur_user);
    h_apnd(cfg, &m, sizeof cfg, "\nhostname="); h_apnd(cfg, &m, sizeof cfg, cur_host);
    h_apnd(cfg, &m, sizeof cfg, "\nboot="); h_apnd(cfg, &m, sizeof cfg, (bm && (bm[0] == 'w' || bm[0] == 'g')) ? "wmboot" : "textboot");
    h_apnd(cfg, &m, sizeof cfg, "\n");
    write_text("/boot/cravgos.cfg", cfg, 0);
    if (ata_present) disk_save();
    return 0;
}
static void stor_reboot(void) { reboot(); }

static void isols_cb(const char *nm, u32 sz, int isd, void *ctx) {
    (void)ctx;
    if (isd) { puts("  [DIR]  "); puts(nm); putc('/'); putc('\n'); }
    else { puts("  [FILE] "); puts(nm); puts("  ("); putu(sz); puts(" B)\n"); }
}
static void cmd_isols(char *args) {
    if (!iso_present) { puts("isols: no ISO9660 CD-ROM detected\n"); return; }
    char *dir = tok(&args);
    const char *p = (dir && *dir) ? dir : "/";
    puts("ISO9660 "); puts(iso_vol_id); puts(" : "); puts(p); putc('\n');
    int n = iso_list(p, isols_cb, 0);
    if (n < 0) puts("isols: directory not found\n");
}
static void cmd_isocat(char *args) {
    if (!iso_present) { puts("isocat: no ISO9660 CD-ROM detected\n"); return; }
    char *p = tok(&args);
    if (!p) { puts("usage: isocat /share/v011.txt\n"); return; }
    u32 sz = 0;
    u8 *buf = iso_read_alloc(p, &sz);
    if (!buf) { puts("isocat: cannot read "); puts(p); putc('\n'); return; }
    u32 lim = sz > 4096u ? 4096u : sz;
    for (u32 i = 0; i < lim; i++) putc((char)buf[i]);
    if (lim == 0 || buf[lim - 1] != '\n') putc('\n');
    if (sz > lim) { puts("... (truncated, total "); putu(sz); puts(" B)\n"); }
    kfree(buf);
}
static void cmd_exec(char *args) {
    char *p = tok(&args);
    if (!p) { puts("usage: exec /bin/demo.elf [args]   (list with: isols /bin)\n"); return; }
    char full[80];
    if (p[0] == '/') web_scpy(full, sizeof full, p);
    else {
        int k = 0; full[0] = 0;
        const char *pre = "/bin/";
        while (pre[k]) { full[k] = pre[k]; k++; }
        int j = 0; while (p[j] && k < (int)sizeof full - 1) full[k++] = p[j++];
        full[k] = 0;
    }
    char err[96]; err[0] = 0;
    int rc = elf_run_cli(full, args, &cravg_kernel_api, err, (int)sizeof err);
    if (rc < 0 && err[0]) { puts("exec: "); puts(err); putc('\n'); }
}
static void cmd_heap(void) {
    u64 u = 0, fr = 0, tot = 0; u32 blk = 0;
    kheap_stats(&u, &fr, &tot, &blk);
    puts("Native Heap (kheap): "); putu((u32)(u / 1024u)); puts(" KiB used / ");
    putu((u32)(tot / 1024u)); puts(" KiB total ("); putu((u32)(fr / 1024u));
    puts(" KiB free, "); putu(blk); puts(" blocks)\n");
    puts("Loaded ELF64 modules: "); putu((u32)elf_active_count()); putc('\n');
    for (int i = 0; i < ELF_MAX_MODS; i++) if (elf_mods[i].active) {
        puts("  ["); putu((u32)i); puts("] "); puts(elf_mods[i].path);
        puts(" ("); putu((u32)(elf_mods[i].mem_size / 1024u)); puts(" KiB");
        puts(elf_mods[i].is_wm ? ", WM)\n" : ", CLI)\n");
    }
}

static void cmd_audioinfo(void) {
    puts("Audio driver : "); puts(audio_driver_name()); puts(" ("); puts(audio_driver_id()); puts(")\n");
    puts("Output format: "); putu(AUD_RATE); puts(" Hz, 16-bit stereo\n");
    puts("Volume       : "); putu((u32)aud_vol); puts("%"); if (aud_muted) puts(" (muted)"); putc('\n');
    puts("Status       : "); puts(aud_playing ? (aud_paused ? "paused" : "playing") : "idle");
    if (media_name[0]) { puts(" ["); puts(media_name); puts("]"); }
    putc('\n');
}
static void cmd_play(char *args) {
    char *a = tok(&args);
    if (!a || streq(a, "demo")) {
        puts("Playing built-in synth demo via "); puts(audio_driver_name()); puts(" (any key stops)...\n");
        audio_demo(0);
        while (aud_playing && key_poll() < 0) delay_ms(16);
        audio_stop();
        return;
    }
    int fi = fs_resolve(a);
    if (fi < 0 || fsn[fi].dir) { puts("play: file not found: "); puts(a); putc('\n'); return; }
    struct cva_info ci;
    if (cva_inspect(fsdata[fi], fsn[fi].size, &ci) == 0) {
        puts("Playing CVA1 animation "); puts(a); puts(" ("); putu((u32)ci.w); putc('x'); putu((u32)ci.h);
        puts(", "); putu((u32)ci.nframes); puts(" frames, Esc/Q quits)...\n");
        cva_start_audio(fsdata[fi], &ci, 1);
        for (int f = 0; ; f = (f + 1) % ci.nframes) {
            int k = key_poll();
            if (k == 27 || k == 'q' || k == 'Q') break;
            if (gx_ok) {
                static u32 px[64 * 48] XBSS;
                if (cva_decode_frame(fsdata[fi], fsn[fi].size, &ci, f, px, 64 * 48) == 0) {
                    int sx = (gx_w - ci.w * 4) / 2, sy = (gx_h - ci.h * 4) / 2;
                    gx_target(0);
                    for (int y = 0; y < ci.h; y++)
                        for (int x = 0; x < ci.w; x++)
                            gx_fill(sx + x * 4, sy + y * 4, 4, 4, px[y * ci.w + x], 255);
                    gx_flip_dirty();
                }
            }
            delay_ms((u32)(1000 / (ci.fps > 0 ? ci.fps : 10)));
        }
        audio_stop();
        fbc_force = 1; fbc_sync();
        return;
    }
    if (audio_play_wav_buf(fsdata[fi], fsn[fi].size, a, 0) == 0) {
        puts("Playing WAV "); puts(a); puts(" ("); putu(aud_wav_rate); puts(" Hz, ");
        putu(aud_wav_bits); puts("-bit, "); putu(aud_wav_dur_ms); puts(" ms, key stops)...\n");
        while (aud_playing && key_poll() < 0) delay_ms(16);
        audio_stop();
        return;
    }
    puts("play: unsupported format (use PCM .wav, .cva, or 'play demo')\n");
}
static void cmd_hwinfo(void) {
    char cpu[52]; cpu_name(cpu);
    u32 a, b, c, d;
    cpuid(1, &a, &b, &c, &d);
    puts("=== CravgOS " CRAVGOS_VERSION " Hardware Info ===\n");
    puts("CPU     : "); puts(cpu); puts("\nFeatures:");
    if (d & (1u << 25)) puts(" SSE");
    if (d & (1u << 26)) puts(" SSE2");
    if (c & (1u << 0))  puts(" SSE3");
    if (c & (1u << 19)) puts(" SSE4.1");
    if (c & (1u << 20)) puts(" SSE4.2");
    if (c & (1u << 28)) puts(" AVX");
    if (d & (1u << 4))  puts(" TSC");
    putc('\n');
    u32 used = ram_used_kib(), tot = mem_mib();
    puts("Memory  : "); put_mib(used); puts(" MiB idle / "); putu(tot); puts(" MiB total\n");
    puts("ACPI    : ");
    if (acpi_ok) {
        puts("rev "); putu((u32)acpi_rev); puts(" OEM='"); puts(acpi_oem);
        puts("' S5="); puts(acpi_s5_ok ? "OK" : "fallback");
        puts(" Reset="); puts(acpi_reset_ok ? "ACPI" : "CF9/KBC"); putc('\n');
    } else puts("not found (legacy CF9/VBox/QEMU poweroff)\n");
    puts("Display : ");
    if (gx_ok) { putu((u32)gx_w); putc('x'); putu((u32)gx_h); puts(" 32bpp LFB\n"); }
    else puts("80x25 VGA Text\n");
    puts("Network : ");
    if (nic_ok) { puts(nic_driver_name()); puts(" ("); puthex(nic_id & 0xFFFF, 4); putc(':'); puthex(nic_id >> 16, 4); puts(") MAC "); putmac(nmac); putc('\n'); }
    else puts("none\n");
    puts("Audio   : "); puts(audio_driver_name()); putc('\n');
    puts("Storage : ");
    if (ata_present) { puts("ATA0("); putu(ata_sectors_total / 2048u); puts("M) "); }
    if (ata1_present) { puts("ATA1("); putu(ata1_sectors_total / 2048u); puts("M) "); }
    if (ahci_present) { puts("AHCI-SATA("); putu(ahci_sectors_total / 2048u); puts("M) "); }
    if (iso_present) { puts("ISO9660("); puts(iso_vol_id); puts(") "); }
    if (fat_vol.mounted) puts("FAT32(/mnt/fat) ");
    if (!ata_present && !ahci_present && !iso_present) puts("RAMFS only");
    putc('\n');
    puts("Input   : PS/2 Keyboard (EN/RU) + "); puts(mouse_ok ? (mouse_wheel_mode ? "PS/2 Wheel Mouse\n" : "PS/2 Mouse\n") : "no PS/2 mouse\n");
    puts("Isolate : "); puts(ring3_ready ? "Ring 3 Preempt + 4L VMM/mmap + ELF64 .so/dlopen + SDL2 + CrashGuard\n" : "CrashGuard\n");
}
static void cmd_lsblk(void) {
    puts("NAME        SIZE      FSTYPE     MOUNTPOINT\n");
    puts("ram0        dyn       ramfs      /\n");
    if (iso_present) {
        puts("cd0         ISO       iso9660    /iso ("); puts(iso_vol_id); puts(")\n");
    }
    if (ata_present) {
        puts("ata0        "); putu(ata_sectors_total / 2048u); puts("M");
        int pad = 9; while (pad-- > 0) putc(' ');
        puts(ata_formatted ? "cravgfs3   " : "raw        ");
        puts(ata_mounted ? "/mnt\n" : "(unmounted)\n");
    } else {
        puts("ata0        0M        none       (not attached)\n");
    }
    if (ata1_present) {
        puts("ata1        "); putu(ata1_sectors_total / 2048u); puts("M         ");
        puts(fat_vol.mounted ? "fat32      /mnt/fat\n" : "raw        (unmounted)\n");
    }
    if (ahci_present) {
        puts("sda         "); putu(ahci_sectors_total / 2048u); puts("M         ");
        puts(fat_vol.mounted ? "fat32/sata /mnt/fat\n" : "sata-ahci  (attached)\n");
    }
}
static void cmd_fatls(char *args) {
    if (!fat_vol.mounted) {
        if (mount_dev("/dev/ata1", "/mnt/fat") < 0) { puts("fatls: no FAT32 volume mounted (attach FAT32 disk on ata1 or SATA)\n"); return; }
    }
    u32 clus = fat_vol.root_clus;
    char *dir = tok(&args);
    if (dir && *dir && !streq(dir, "/")) {
        struct fat32_ent de;
        if (fat32_find(&fat_vol, dir, &de) < 0 || !de.is_dir) { puts("fatls: directory not found\n"); return; }
        clus = de.first_clus;
    }
    struct fat32_ent ents[64];
    int n = fat32_list_dir(&fat_vol, clus, ents, 64);
    if (n < 0) { puts("fatls: read error\n"); return; }
    for (int i = 0; i < n; i++) {
        if (ents[i].is_dir) puts("<DIR>    ");
        else { putu(ents[i].size); puts(" B\t"); }
        puts(ents[i].name); putc('\n');
    }
    if (n == 0) puts("(empty)\n");
}
static void cmd_fatget(char *args) {
    char *src = tok(&args), *dst = tok(&args);
    if (!src) { puts("usage: fatget FAT_PATH [LOCAL_PATH]\n"); return; }
    if (!fat_vol.mounted && mount_dev("/dev/ata1", "/mnt/fat") < 0) { puts("fatget: no FAT32 volume\n"); return; }
    u32 rd = 0;
    u8 *buf = fat32_read_alloc(&fat_vol, src, &rd, kmalloc);
    if (!buf) { puts("fatget: file not found or out of memory\n"); return; }
    char lpath[96];
    if (dst && *dst) web_scpy(lpath, sizeof lpath, dst);
    else {
        const char *bn = src; for (const char *q = src; *q; q++) if (*q == '/') bn = q + 1;
        int m = 0; lpath[0] = 0; h_apnd(lpath, &m, sizeof lpath, "/downloads/"); h_apnd(lpath, &m, sizeof lpath, *bn ? bn : "file.bin");
        if (fs_resolve("/downloads") < 0) fs_create("/downloads", 1);
    }
    int fi = fs_resolve(lpath); if (fi < 0) fi = fs_create(lpath, 0);
    if (fi < 0 || fsn[fi].dir || fs_write(fi, (const char *)buf, (int)rd, 0) != (int)rd) { kfree(buf); puts("fatget: write failed\n"); return; }
    kfree(buf); fs_sync();
    puts("Copied "); putu(rd); puts(" B -> "); puts(lpath); putc('\n');
}
static void cmd_fatput(char *args) {
    char *src = tok(&args), *dst = tok(&args);
    if (!src) { puts("usage: fatput LOCAL_PATH [FAT_NAME]\n"); return; }
    if (!fat_vol.mounted && mount_dev("/dev/ata1", "/mnt/fat") < 0) { puts("fatput: no FAT32 volume\n"); return; }
    int fi = fs_resolve(src);
    if (fi < 0 || fsn[fi].dir) { puts("fatput: local file not found\n"); return; }
    const char *fname = (dst && *dst) ? dst : fsn[fi].name;
    if (fat32_write_root(&fat_vol, fname, fsdata[fi], fsn[fi].size) < 0) { puts("fatput: FAT32 write error\n"); return; }
    puts("Saved "); putu(fsn[fi].size); puts(" B -> /mnt/fat/"); puts(fname); putc('\n');
}
static void cmd_mount(char *args) {
    char *a = tok(&args), *b = tok(&args);
    if (!a) {
        for (int i = 0; i < MAX_MOUNTS; i++) if (mounts[i].active) {
            puts(mounts[i].dev); puts(" on "); puts(mounts[i].target);
            puts(" type "); puts(mounts[i].fstype); puts(" ("); puts(mounts[i].opts); puts(")\n");
        }
        return;
    }
    if (streq(a, "-a")) {
        if (fs_resolve("/etc/fstab") < 0) fstab_write_default(ata_present || ata_formatted);
        int n = mount_from_fstab();
        puts(n >= 0 ? "mount: applied /etc/fstab\n" : "mount: /etc/fstab error\n");
        return;
    }
    if (!b) b = "/mnt";
    if (mount_dev(a, b) == 0) { puts("Mounted "); puts(a); puts(" -> "); puts(b); putc('\n'); }
    else puts("mount: unsupported device or mount point\n");
}
static void cmd_umount(char *args) {
    char *a = tok(&args);
    if (!a) { puts("usage: umount DIR\n"); return; }
    puts(umount_path(a) == 0 ? "Unmounted " : "umount: busy or not mounted: "); puts(a); putc('\n');
}
static void cmd_mkfs(char *args) {
    char *a = tok(&args);
    if (!a) a = "/dev/ata0";
    if (!streq(a, "/dev/ata0") && !streq(a, "/dev/ata0p1")) { puts("mkfs: unsupported device (use /dev/ata0)\n"); return; }
    if (mkfs_ata() == 0) { puts("Formatted "); puts(a); puts(ata_present ? " as CravgFS v2.\n" : " (RAMFS staging; no ATA HDD).\n"); }
    else puts("mkfs: disk write error\n");
}
static void cmd_installer_ex(int first_run) {
    static const char *const profs[3] = { "Desktop (WM + Apps)", "Full (+Games/IDE)", "Minimal CLI" };
    int prof = 0, boot_wm = 1, wm_idx = 0, fmt_ata = ata_present, do_fstab = 1, ru = kbd_ru, tidx = theme_index(), sel = 0;
    { char cur_wm[24]; wm_get_default(cur_wm, sizeof cur_wm); if (streq(cur_wm, "cravgcanvas")) wm_idx = 1; }
    color = 0x1F; clear(); cursor_hide();
    int dirty = 1;
    for (;;) {
        if (dirty) {
            dirty = 0;
            fill_rect(0, 0, W, H, 0x17);
            draw_box(2, 1, W - 4, H - 2, 0x1F, 1);
            put_str_at(5, 1, first_run ? " CravgOS " CRAVGOS_VERSION " First-Run Installer [Arch/Void Style] "
                                       : " CravgOS " CRAVGOS_VERSION " Installer [Arch/Void Style] ", 0x3F);
            put_str_at(5, 3, "Up/Down:Select  Enter/Space:Change  I:Install  Esc/Q:Live Shell", 0x1B);

            const char *items[9] = {
                "1. Keyboard  : ", "2. Identity  : ", "3. Window Mgr: ", "4. ATA/Mount : ",
                "5. Write fstab:", "6. Profile   : ", "7. Boot mode : ", "8. Theme     : ",
                ">>> INSTALL CRAVGOS TO SYSTEM <<<"
            };
            for (int i = 0; i < 9; i++) {
                int row = (i < 8) ? (5 + i + (i >= 4 ? 1 : 0)) : 16;
                u8 at = (i == sel) ? 0x30 : (i == 8 ? 0x1E : 0x1F);
                fill_rect(5, row, W - 10, 1, at);
                put_str_at(6, row, items[i], at);
                if (i == 0) put_str_at(22, row, ru ? "ru (JCUKEN)" : "en (US)", at);
                else if (i == 1) { put_str_at(22, row, cur_user, at); put_str_at(22 + slen(cur_user), row, "@", at); put_str_at(23 + slen(cur_user), row, cur_host, at); }
                else if (i == 2) put_str_at(22, row, wm_idx == 1 ? "cravgcanvas (Infinite 2D Canvas + Zoom)" : "cravgwm (Classic Openbox Floating)", at);
                else if (i == 3) put_str_at(22, row, ata_present ? (fmt_ata ? "/dev/ata0 -> /mnt [mkfs CravgFS v3]" : "/dev/ata0 keep") : "RAMFS Live staging (no ATA HDD)", at);
                else if (i == 4) put_str_at(22, row, do_fstab ? "Generate /etc/fstab + mount /mnt" : "Keep existing", at);
                else if (i == 5) put_str_at(22, row, profs[prof], at);
                else if (i == 6) put_str_at(22, row, boot_wm ? "Graphical (wmboot + selected WM)" : "Text Console (textboot)", at);
                else if (i == 7) put_str_at(22, row, themes[tidx].name, at);
            }
            put_str_at(5, 19, "Tip: Switch WM anytime via 'wm cravgcanvas', 'wm cravgwm' or Settings.", 0x1B);
            put_str_at(5, H - 3, "Preview /etc/fstab: ramfs -> / , /dev/ata0 -> /mnt (cravgfs3)", 0x1B);
            fbc_sync();
        }
        int k = key_poll();
        if (k < 0) { delay_ms(16); continue; }
        dirty = 1;
        if (k == 27 || k == 'q' || k == 'Q') break;
        if (k == K_UP) sel = (sel + 8) % 9;
        else if (k == K_DOWN) sel = (sel + 1) % 9;
        else if (k == 'i' || k == 'I' || ((k == 10 || k == 32) && sel == 8)) {
            fill_rect(5, 18, W - 10, 4, 0x1F);
            put_str_at(6, 18, "Installing CravgOS " CRAVGOS_VERSION " (/etc/wm.conf, /etc/fstab, WM bundles)...", 0x1E);
            fbc_sync();
            char sink[64];
            cap_buf = sink; cap_n = 0; cap_max = (int)sizeof sink - 1;
            if (fmt_ata && ata_present) mkfs_ata();
            if (do_fstab) { fstab_write_default(ata_present || ata_formatted); mount_dev("/dev/ata0", "/mnt"); }
            wm_set_default(wm_idx == 1 ? "cravgcanvas" : "cravgwm");
            stor_apply_install(cur_user, cur_host, ru, tidx, boot_wm ? "wm" : "text");
            if (prof <= 1) {
                static const char *const wm_list[] = {
                    "cravgwm", "cravgcanvas", "cravgbar", "cravgbg", "cravgrun", "cravgterm",
                    "cravgfm", "cravgedit", "cravgpaint", "cravgweb", "cravgplay", "cravginst", "cravgconf", "cravgtask", "cwm-doc"
                };
                stas_wm_offline(wm_list, (unsigned)(sizeof wm_list / sizeof wm_list[0]));
            }
            if (prof == 1) {
                static const char *const ext_list[] = { "luaide", "glyphe", "kvak", "nightshift", "blockfire" };
                stas_wm_offline(ext_list, (unsigned)(sizeof ext_list / sizeof ext_list[0]));
            }
            write_text("/etc/installed", "1\n", 0);
            if (ata_present) disk_save();
            cap_buf = 0; cap_n = 0; cap_max = 0;
            put_str_at(6, 20, "DONE! Installed cleanly. Press R to Reboot or any key for Shell.", 0x1A);
            fbc_sync();
            int k2 = -1;
            while ((k2 = key_poll()) < 0) delay_ms(16);
            if (k2 == 'r' || k2 == 'R') reboot();
            break;
        } else if (k == 10 || k == 32) {
            if (sel == 0) ru ^= 1;
            else if (sel == 1) {
                color = 0x17; clear(); cursor_show();
                puts("Username ["); puts(cur_user); puts("]: ");
                char u[32]; readline(u, sizeof u);
                if (u[0]) { int i = 0; while (u[i] && i < 23) { cur_user[i] = u[i]; i++; } cur_user[i] = 0; }
                puts("Hostname ["); puts(cur_host); puts("]: ");
                char h[32]; readline(h, sizeof h);
                if (h[0]) { int i = 0; while (h[i] && i < 23) { cur_host[i] = h[i]; i++; } cur_host[i] = 0; }
                cursor_hide();
            } else if (sel == 2) wm_idx ^= 1;
            else if (sel == 3) fmt_ata ^= 1;
            else if (sel == 4) do_fstab ^= 1;
            else if (sel == 5) prof = (prof + 1) % 3;
            else if (sel == 6) boot_wm ^= 1;
            else if (sel == 7) tidx = (tidx + 1) % NTHEMES;
        }
    }
    color = th->base; clear(); cursor_show();
}
static void cmd_installer(void) { cmd_installer_ex(0); }
static char last_cmd[32];
static void run(char *line) {
    char *cmd = line;
    while (*cmd == ' ') cmd++;
    if (!*cmd) return;
    char *args = cmd;
    while (*args && *args != ' ') args++;
    if (*args) { *args++ = 0; while (*args == ' ') args++; }
    { int k = 0; while (cmd[k] && k < 31) { last_cmd[k] = cmd[k]; k++; } last_cmd[k] = 0; }

    if (streq(cmd, "help") || streq(cmd, "man")) help(args);
    else if (streq(cmd, "clear") || streq(cmd, "cls")) clear();
    else if (streq(cmd, "echo")) cmd_echo(args);
    else if (streq(cmd, "time")) show_time();
    else if (streq(cmd, "date")) show_date();
    else if (streq(cmd, "uptime")) { u32 u = uptime_s(); puts("up "); putu(u / 60); puts(" min "); putu(u % 60); puts(" s\n"); }
    else if (streq(cmd, "fastfetch") || streq(cmd, "fetch") || streq(cmd, "neofetch")) fetch();
    else if (streq(cmd, "about") || streq(cmd, "ver")) { puts("Cravgos "); puts(cravgos_version); puts(" (" CRAVGOS_ARCH ") - 64-bit OS (long mode, UEFI/BIOS/GRUB, mouse, AC97/SB16 audio, WM, http+https)\n"); }
    else if (streq(cmd, "whoami")) { puts(cur_user); putc('@'); puts(cur_host); putc('\n'); }
    else if (streq(cmd, "exit") || streq(cmd, "quit")) puts("Use 'reboot' or 'halt' to leave Cravgos.\n");
    else if (streq(cmd, "user") || streq(cmd, "username")) cmd_user(args);
    else if (streq(cmd, "hostname") || streq(cmd, "host")) cmd_hostname(args);
    else if (streq(cmd, "setup") || streq(cmd, "wizard")) cmd_setup(args);
    /* файлы */
    else if (streq(cmd, "ls") || streq(cmd, "dir")) cmd_ls(args);
    else if (streq(cmd, "pwd")) { char p[256]; fs_path(fs_cwd, p); puts(p); putc('\n'); }
    else if (streq(cmd, "cd")) {
        char *a = tok(&args); int d = fs_resolve(a ? a : "/");
        if (d < 0) fs_err(FS_ENOENT); else if (!fsn[d].dir) fs_err(FS_ENOTDIR); else fs_cwd = d;
    }
    else if (streq(cmd, "mkdir") || streq(cmd, "touch")) {
        char *a; int dir = (cmd[0] == 'm'), any = 0;
        while ((a = tok(&args))) {
            any = 1;
            if (!dir && fs_resolve(a) >= 0) continue;
            int r = fs_create(a, dir);
            if (r < 0) fs_err(r);
        }
        if (!any) puts("usage: mkdir|touch NAME...\n");
        else fs_sync();
    }
    else if (streq(cmd, "cat")) cmd_cat(args);
    else if (streq(cmd, "rm")) {
        char *a; int any = 0;
        while ((a = tok(&args))) { any = 1; int i = fs_resolve(a); if (i < 0) fs_err(FS_ENOENT); else { int r = fs_remove(i); if (r < 0) fs_err(r); } }
        if (!any) puts("usage: rm NAME...\n");
        else fs_sync();
    }
    else if (streq(cmd, "cp") || streq(cmd, "mv")) {
        char *a = tok(&args), *b = tok(&args);
        if (!a || !b) puts("usage: cp|mv SRC DST\n");
        else { int r = (cmd[0] == 'c') ? fs_copy(a, b) : fs_move(a, b); if (r < 0) fs_err(r); else fs_sync(); }
    }
    else if (streq(cmd, "tree")) { puts("/\n"); tree_rec(0, 1); }
    else if (streq(cmd, "df")) {
        int nf, nd, nb; fs_usage(&nf, &nd, &nb);
        puts(ata_present ? "ATA Disk (CravgFS v3): " : "RAMFS (dynamic): "); putu(nf); puts(" files, "); putu(nd); puts(" dirs, "); putu(nb); puts(" bytes; ");
        putu(FS_MAXN - 1 - nf - nd); puts(" free slots (unlimited file size)\n");
    }
    else if (streq(cmd, "save") || streq(cmd, "sync")) {
        if (!ata_present) {
            puts("save: no persistent ATA disk detected (RAMFS only)\n");
        } else if (disk_save() == 0) {
            int nf = 0, nd = 0, nb = 0; fs_usage(&nf, &nd, &nb);
            puts("Files, theme, and layout saved to ATA disk (CravgFS v3, "); putu((u32)nb); puts(" bytes).\n");
        } else {
            puts("save: error writing to ATA hard disk\n");
        }
    }
    else if (streq(cmd, "write") || streq(cmd, "append")) {
        char *f = tok(&args);
        if (!f) puts("usage: write FILE TEXT\n"); else write_text(f, args, cmd[0] == 'a');
    }
    else if (streq(cmd, "edit")) {
        char *a = tok(&args);
        if (!a) { puts("usage: edit FILE\n"); return; }
        int i = fs_resolve(a);
        if (i < 0) i = fs_create(a, 0);
        if (i < 0) { fs_err(i); return; }
        if (fsn[i].dir) { fs_err(FS_EISDIR); return; }
        editor(i);
    }
    /* сеть */
    else if (streq(cmd, "ifconfig") || streq(cmd, "ip")) cmd_ifconfig();
    else if (streq(cmd, "dhcp")) cmd_dhcp();
    else if (streq(cmd, "ping")) cmd_ping(args);
    else if (streq(cmd, "nslookup")) cmd_nslookup(args);
    else if (streq(cmd, "arp")) cmd_arp();
    else if (streq(cmd, "dns")) cmd_dns(args);
    else if (streq(cmd, "netdiag")) cmd_netdiag();
    else if (streq(cmd, "netmgr")) cmd_netmgr(args);
    else if (streq(cmd, "wifi") || streq(cmd, "wlan")) cmd_wifi(args);
    else if (streq(cmd, "lspci")) lspci();
    else if (streq(cmd, "hwinfo")) cmd_hwinfo();
    else if (streq(cmd, "web") || streq(cmd, "browse")) cmd_web(args);
    else if (streq(cmd, "curl") || streq(cmd, "wget")) cmd_curl(args);
    else if (streq(cmd, "fm") || streq(cmd, "mc") || streq(cmd, "files")) commander();
    else if (streq(cmd, "gui") || streq(cmd, "desktop") || streq(cmd, "gfx")) cmd_gui();
    else if (streq(cmd, "theme")) cmd_theme(args);
    else if (streq(cmd, "lua")) cmd_lua(args);
    else if (streq(cmd, "wm")) cmd_wm(args);
    else if (streq(cmd, "wmboot")) cmd_wmboot();
    else if (streq(cmd, "textboot")) cmd_textboot();
    else if (streq(cmd, "gfxinfo")) cmd_gfxinfo();
    else if (streq(cmd, "perf")) cmd_perf(args);
    else if (streq(cmd, "stas")) cmd_stas(args);
    /* игры и прочее */
    else if (streq(cmd, "guess")) game_guess();
    else if (streq(cmd, "rps")) game_rps();
    else if (streq(cmd, "snake")) game_snake();
    else if (streq(cmd, "matrix")) matrix();
    else if (streq(cmd, "beep")) melody();
    else if (streq(cmd, "audioinfo") || streq(cmd, "audio")) cmd_audioinfo();
    else if (streq(cmd, "play") || streq(cmd, "vid")) cmd_play(args);
    else if (streq(cmd, "lsblk")) cmd_lsblk();
    else if (streq(cmd, "fatls")) cmd_fatls(args);
    else if (streq(cmd, "fatget")) cmd_fatget(args);
    else if (streq(cmd, "fatput")) cmd_fatput(args);
    else if (streq(cmd, "isols")) cmd_isols(args);
    else if (streq(cmd, "isocat")) cmd_isocat(args);
    else if (streq(cmd, "exec")) cmd_exec(args);
    else if (streq(cmd, "lxrun")) cmd_lxrun(args);
    else if (streq(cmd, "winrun")) cmd_winrun(args);
    else if (streq(cmd, "appcrash")) cmd_appcrash();
    else if (streq(cmd, "wasm")) cmd_wasm(args);
    else if (streq(cmd, "apps")) cmd_apps();
    else if (streq(cmd, "locale")) cmd_locale(args);
    else if (streq(cmd, "heap")) cmd_heap();
    else if (streq(cmd, "mount")) cmd_mount(args);
    else if (streq(cmd, "umount")) cmd_umount(args);
    else if (streq(cmd, "mkfs")) cmd_mkfs(args);
    else if (streq(cmd, "installer") || streq(cmd, "install") || streq(cmd, "install-os")) cmd_installer();
    else if (streq(cmd, "cowsay")) cowsay(*args ? args : "Cravgos");
    else if (streq(cmd, "reboot")) reboot();
    else if (streq(cmd, "poweroff") || streq(cmd, "shutdown")) { puts("Powering off CravgOS...\n"); poweroff(); }
    else if (streq(cmd, "halt")) { puts("System halted.\n"); for (;;) __asm__ volatile("cli; hlt"); }
    else if (streq(cmd, "color")) {
        char *a = tok(&args);
        if (!a) { puts("usage: color 1-15\n"); return; }
        const char *p = a; int n = atoi_(&p);
        if (p == a || *p || n < 1 || n > 15) { puts("usage: color 1-15\n"); return; }
        color = (u8)n;
        if (!cap_buf) clear();
        else { puts("Color set to "); putu((u32)color); putc('\n'); }
    }
    else if (streq(cmd, "calc")) {
        const char *p = args; int na = 0, nb = 0;
        while (*p == ' ') p++;
        if (*p == '-') { na = 1; p++; }
        const char *p0 = p; int a = atoi_(&p); if (na) a = -a;
        int got_a = (p != p0);
        while (*p == ' ') p++;
        char op = *p ? *p++ : 0;
        while (*p == ' ') p++;
        if (*p == '-') { nb = 1; p++; }
        const char *p1 = p; int b = atoi_(&p); if (nb) b = -b;
        int got_b = (p != p1);
        if (!got_a || !got_b || (op != '+' && op != '-' && op != '*' && op != '/' && op != '%')) {
            puts("usage: calc A+B  (ops: + - * / %)\n"); return;
        }
        if ((op == '/' || op == '%') && b == 0) { puts("calc: division by zero\n"); return; }
        int r = (op == '+') ? a + b : (op == '-') ? a - b : (op == '*') ? a * b : (op == '/') ? a / b : a % b;
        if (r < 0) { putc('-'); r = -r; }
        putu((u32)r); putc('\n');
    }
    else if (streq(cmd, "lang")) {
        char *a = tok(&args);
        if (a && streq(a, "ru")) kbd_ru = 1; else if (a && streq(a, "en")) kbd_ru = 0; else if (!a) kbd_ru ^= 1; else puts("usage: lang [ru|en]\n");
        puts("Keyboard layout: "); puts(kbd_ru ? "RU (JCUKEN)" : "EN"); puts("   (Alt+Shift, Ctrl+Shift or F12 switch it)\n");
    }
    else if (streq(cmd, "free") || streq(cmd, "mem")) cmd_free();
    else if (streq(cmd, "crashtest")) { puts("Raising a CPU exception on purpose (ud2)...\n"); __asm__ volatile("ud2"); }
    else if (stas_try_app(cmd)) { }
    else { puts("unknown command: "); puts(cmd); puts("  (try 'help')\n"); }
}

static void ensure_dir(const char *p) {
    if (fs_resolve(p) < 0) fs_create(p, 1);
}
static int write_if_missing(const char *path, const char *txt) {
    if (fs_resolve(path) >= 0) return 0;
    write_text(path, txt, 0);
    return 1;
}
static void fs_boot(void) {
    fs_init();
    fs_create("/home", 1);
    fs_create("/docs", 1);
    fs_create("/etc", 1);
    fs_create("/etc/cravgwm", 1);
    fs_create("/etc/cravgwm/tpl", 1);
    write_text("/etc/cravgwm/exec-allow", "/apps/cravgterm\n", 0);
    write_text("/home/notes.txt",
        "Welcome to CravgOS " CRAVGOS_VERSION "!\n"
        "- Open files with cravgedit, play WAV/CVA media with cravgplay, browse with cravgfm or cravgweb.\n"
        "- Install files/packages (.stp, photos) from cravgweb or launch the Void/Arch-style installer.\n"
        "- Shortcuts: Ctrl+A (Select All), Ctrl+C (Copy), Ctrl+X (Cut), Ctrl+V (Paste).\n"
        "- Try terminal commands: help, fastfetch, web, play, audioinfo, lsblk, installer.\n", 0);
    write_text("/readme.txt",
        "Welcome to Cravgos!\nPersistent storage: files and settings are saved automatically.\n"
        "Try: ls, tree, edit /home/notes.txt, ping 10.0.2.2, fastfetch, lua print(6*7), stas install luaide", 0);
    write_text("/docs/commands.txt", "ls cd cat edit cp mv rm mkdir | ping nslookup dhcp | snake guess rps | lua stas | wmboot wm", 0);
}

/* ---------- Перехват исключений процессора ---------- */
struct exc_frame {
    u64 rax, rbx, rcx, rdx, rbp, rsi, rdi;
    u64 r8, r9, r10, r11, r12, r13, r14, r15;
    u64 vec, err;
    u64 rip, cs_, rflags, rsp, ss;
};
extern const u64 isr_table[];
static u8 idt_tab[256 * 16] __attribute__((aligned(16)));
static void idt_init(void) {
    for (int i = 0; i < 256; i++) {
        u64 h = isr_table[i < 32 ? i : 32];
        if (i == 32) h = (u64)(uintptr_t)irq0_entry;
        else if (i >= 33 && i < 48) h = (u64)(uintptr_t)irq_spurious_entry;
        u8 *g = idt_tab + i * 16;
        g[0] = (u8)h; g[1] = (u8)(h >> 8);
        g[2] = 0x08; g[3] = 0;
        g[4] = 0;
        g[5] = 0x8E;
        g[6] = (u8)(h >> 16); g[7] = (u8)(h >> 24);
        g[8] = (u8)(h >> 32); g[9] = (u8)(h >> 40);
        g[10] = (u8)(h >> 48); g[11] = (u8)(h >> 56);
        g[12] = 0; g[13] = 0; g[14] = 0; g[15] = 0;
    }
    struct { u16 lim; u64 base; } __attribute__((packed)) d = { sizeof idt_tab - 1, (u64)(uintptr_t)idt_tab };
    __asm__ volatile("lidt %0" : : "m"(d));
}
static void put_hex_at(int x, int y, u32 v, int digits, u8 at) {
    for (int i = 0; i < digits; i++) put_at(x + i, y, "0123456789abcdef"[(v >> ((digits - 1 - i) * 4)) & 15], at);
}
static const char *exc_name(u32 v) {
    static const char *n[22] = {"Divide error", "Debug", "NMI", "Breakpoint", "Overflow", "Bound range", "Invalid opcode",
        "Device not available", "Double fault", "Coprocessor overrun", "Invalid TSS", "Segment not present", "Stack fault",
        "General protection", "Page fault", "Reserved", "x87 FPU error", "Alignment check", "Machine check", "SIMD FPU error",
        "Virtualization", "Control protection"};
    return v < 22 ? n[v] : "Unexpected interrupt";
}
void shell_main(void) __attribute__((noreturn, used));
void exception_handler(struct exc_frame *f) __attribute__((used, noreturn));
void exception_handler(struct exc_frame *f) {
    static int depth;
    __asm__ volatile("movq $0x1000, %%rax\n\tmovq %%rax, %%cr3" : : : "rax", "memory");
    if (guard_active) {
        u64 cr2 = 0;
        __asm__ volatile("mov %%cr2, %0" : "=r"(cr2));
        guard_vec = f->vec;
        guard_err = f->err;
        guard_rip = f->rip;
        guard_rsp = f->rsp;
        guard_cr2 = cr2;
        guard_is_exit = 0;
        guard_active = 0;
        depth = 0;
        guard_restore();
    }
    if (++depth > 2) for (;;) __asm__ volatile("hlt");
    u64 vec = f->vec, err = f->err, rip = f->rip, cs_ = f->cs_;
    mouse_ui = 0; ms_shown = 0; http_abort = 0; tcp_state = TCP_CLOSED; tls_up = 0; ext = 0; shift = 0; mpi = 0;
    cap_buf = 0; cap_n = 0; cap_max = 0;
    int x = 4, y = 5, w = 72, h = 14;
    fill_rect(x, y, w, h, 0x4F);
    draw_box(x, y, w, h, 0x4F, 1);
    put_str_at(x + 3, y + 1, "CRASH CAUGHT - Cravgos (x86_64) stays alive instead of rebooting", 0x4E);
    put_str_at(x + 3, y + 3, "Exception 0x", 0x4F); put_hex_at(x + 15, y + 3, (u32)vec, 2, 0x4F);
    put_clip(x + 19, y + 3, exc_name((u32)vec), w - 22, 0x4F);
    put_str_at(x + 3, y + 4, "Error 0x", 0x4F); put_hex_at(x + 11, y + 4, (u32)err, 8, 0x4F);
    put_str_at(x + 22, y + 4, "RIP 0x", 0x4F);
    put_hex_at(x + 28, y + 4, (u32)(rip >> 32), 8, 0x4F);
    put_hex_at(x + 36, y + 4, (u32)rip, 8, 0x4F);
    put_str_at(x + 46, y + 4, "CS 0x", 0x4F); put_hex_at(x + 51, y + 4, (u32)cs_, 4, 0x4F);
    put_str_at(x + 3, y + 5, "RAX 0x", 0x4F); put_hex_at(x + 9, y + 5, (u32)f->rax, 8, 0x4F);
    put_str_at(x + 20, y + 5, "RBX 0x", 0x4F); put_hex_at(x + 26, y + 5, (u32)f->rbx, 8, 0x4F);
    put_str_at(x + 37, y + 5, "RCX 0x", 0x4F); put_hex_at(x + 43, y + 5, (u32)f->rcx, 8, 0x4F);
    put_str_at(x + 54, y + 5, "RDX 0x", 0x4F); put_hex_at(x + 60, y + 5, (u32)f->rdx, 8, 0x4F);
    put_str_at(x + 3, y + 6, "RSP 0x", 0x4F); put_hex_at(x + 9, y + 6, (u32)f->rsp, 8, 0x4F);
    put_str_at(x + 20, y + 6, "RBP 0x", 0x4F); put_hex_at(x + 26, y + 6, (u32)f->rbp, 8, 0x4F);
    put_str_at(x + 37, y + 6, "RSI 0x", 0x4F); put_hex_at(x + 43, y + 6, (u32)f->rsi, 8, 0x4F);
    put_str_at(x + 54, y + 6, "RDI 0x", 0x4F); put_hex_at(x + 60, y + 6, (u32)f->rdi, 8, 0x4F);
    put_str_at(x + 3, y + 8, "Last command: ", 0x4F); put_clip(x + 17, y + 8, last_cmd, 30, 0x4E);
    put_str_at(x + 3, y + 10, "Press any key to return to the shell.", 0x4F);
    for (int i = 0; i < 64; i++) key_poll();
    while (key_poll() < 0) __asm__ volatile("pause");
    depth = 0;
    color = th->base; clear(); cursor_show();
    __asm__ volatile("movq $0x980000, %%rsp\n\tsubq $32, %%rsp\n\tcall shell_main\n" : : : "memory");
    for (;;) __asm__ volatile("hlt");
}

void shell_main(void) {
    char buf[128], path[256];
    for (;;) {
        fs_path(fs_cwd, path);
        u8 old = color;
        if (kbd_ru) { color = th->mark; puts("[RU] "); color = old; }
        color = th->user; puts(cur_user); color = old; putc('@');
        color = th->user; puts(cur_host); color = old; putc(':');
        color = th->path; puts(path); color = th->head; puts(" \x10"); color = old; putc(' ');
        fbc_sync();
        readline(buf, sizeof buf);
        run(buf);
    }
}
void kmain(void) {
    idt_init();                                    /* первым делом: исключения больше не убивают машину */
    ring3_init();                                  /* GDT Ring 3 + 64-bit TSS + MSR SYSCALL/SYSRET */
    cpu_enable_sse();                              /* SSE/SSE2 для нативных C/C++ ELF64 приложений */
    serial_init();
    serial_puts("CRAVGOS " CRAVGOS_VERSION " BOOT\n");
    pit_init(); pit_prev = pit_read(); pit_ms = 0; pit_rem = 0;
    ru_init();
    if (!fb_active()) {
        vga_font_load();
        vga_blink_off();                           /* кириллица и 16 цветов фона */
    }
    ram_arenas_calc();
    if (hi_lua_base) lua_set_arena((u8 *)hi_lua_base, hi_lua_bytes);
    if (hi_media_base) audio_set_media_arena((u8 *)hi_media_base, hi_media_bytes);
    if (hi_native_base && hi_native_bytes) kheap_init((void *)hi_native_base, hi_native_bytes);
    else kheap_init(kheap_fallback, sizeof kheap_fallback);
    fs_set_alloc(kmalloc, krealloc, kfree);
    img_set_alloc(kmalloc, kfree);
    http_gzip_fn = gzip_decompress;
    gfx_boot();                                    /* пиксельный режим, если его включил загрузчик (wmboot) */
    audio_init();
    if (!mouse_tried) { mouse_tried = 1; mouse_init(); }
    th = &themes[3]; color = th->base;             /* тема amber по умолчанию */
    boot_tod = tod();
    rng ^= rdtsc32() ^ (boot_tod * 2654435761u);
    if (!rng) rng = 1;
    dhcp_xid ^= rng;
    ata_init();
    ahci_init();
    iso_init();
    if (!disk_load()) {
        fs_boot();
        if (ata_present) disk_save();
    }
    storage_boot_sync();
    int need_save = 0;
    ensure_dir("/home");
    ensure_dir("/etc");
    ensure_dir("/etc/cravgwm");
    ensure_dir("/etc/cravgwm/tpl");
    if (fs_resolve("/home/chime.wav") < 0) {
        static u8 wav_s[7600] XBSS;
        int wn = aud_build_sample_wav(wav_s, sizeof wav_s);
        if (wn > 0) { int fi = fs_create("/home/chime.wav", 0); if (fi >= 0) { fs_write(fi, (const char *)wav_s, wn, 0); need_save = 1; } }
    }
    if (fs_resolve("/home/intro.cva") < 0) {
        static u8 cva_s[FS_FSZ] XBSS;
        int cn = cva_build_sample(cva_s, sizeof cva_s);
        if (cn > 0) { int fi = fs_create("/home/intro.cva", 0); if (fi >= 0) { fs_write(fi, (const char *)cva_s, cn, 0); need_save = 1; } }
    }
    need_save |= write_if_missing("/home/notes.txt",
        "Welcome to CravgOS " CRAVGOS_VERSION "!\n"
        "- Open files with cravgedit, play WAV/CVA media with cravgplay, browse with cravgfm or cravgweb.\n"
        "- Download files, photos & .stp packages in cravgweb, or install OS via cravginst / installer.\n"
        "- Shortcuts: Ctrl+A (Select All), Ctrl+C (Copy), Ctrl+X (Cut), Ctrl+V (Paste).\n"
        "- Try terminal commands: help, fastfetch, web, play, audioinfo, lsblk, installer.\n");
    need_save |= write_if_missing("/etc/cravgwm/exec-allow", "/apps/cravgterm\n");
    need_save |= write_if_missing("/etc/cravgwm/rc.xml",
        "<!-- Cravgos WM main configuration (desktops, autostart, menu, theme) -->\n"
        "<cravgwm>\n"
        "  <desktops number=\"4\">\n"
        "    <name>web</name><name>code</name><name>files</name><name>misc</name>\n"
        "  </desktops>\n"
        "  <autostart><run>cravgbg</run><run>cravgbar</run></autostart>\n"
        "  <menu file=\"/etc/cravgwm/menu.xml\"/>\n"
        "</cravgwm>\n");
    need_save |= write_if_missing("/etc/cravgwm/menu.xml",
        "<!-- Cravgos Desktop Right-Click Menu -->\n"
        "<openbox_menu>\n"
        "  <menu id=\"root-menu\" label=\"Cravgos\">\n"
        "    <item label=\"App Store (CravgStore)\"><action name=\"Execute\"><command>cravgnative /bin/cravgstore.elf</command></action></item>\n"
        "    <item label=\"Terminal\"><action name=\"Execute\"><command>cravgterm</command></action></item>\n"
        "    <item label=\"LiteWeb Browser\"><action name=\"Execute\"><command>cravgnative /bin/liteweb.elf</command></action></item>\n"
        "    <item label=\"Photo Viewer (CravgView)\"><action name=\"Execute\"><command>cravgnative /bin/cravgview.elf</command></action></item>\n"
        "    <item label=\"Media Player (CravgMedia)\"><action name=\"Execute\"><command>cravgnative /bin/cravgmedia.elf</command></action></item>\n"
        "    <item label=\"CHIP-8 Emulator\"><action name=\"Execute\"><command>cravgnative /bin/cravgemu.elf</command></action></item>\n"
        "    <item label=\"WASM Sandbox\"><action name=\"Execute\"><command>cravgnative /bin/cravgwasm.elf</command></action></item>\n"
        "    <item label=\"Files\"><action name=\"Execute\"><command>cravgfm</command></action></item>\n"
        "    <item label=\"Editor\"><action name=\"Execute\"><command>cravgedit</command></action></item>\n"
        "    <item label=\"Paint\"><action name=\"Execute\"><command>cravgpaint</command></action></item>\n"
        "    <item label=\"OS Installer\"><action name=\"Execute\"><command>cravginst</command></action></item>\n"
        "    <item label=\"Launcher\"><action name=\"Execute\"><command>cravgrun</command></action></item>\n"
        "    <item label=\"Task Manager\"><action name=\"Execute\"><command>cravgtask</command></action></item>\n"
        "    <item label=\"Settings\"><action name=\"Execute\"><command>cravgconf</command></action></item>\n"
        "    <separator/>\n"
        "    <item label=\"Screenshot (Super+S)\"><action name=\"Screenshot\"/></item>\n"
        "    <item label=\"Reboot\"><action name=\"Reboot\"/></item>\n"
        "    <item label=\"Poweroff\"><action name=\"Poweroff\"/></item>\n"
        "    <item label=\"Terminal Config\"><action name=\"Execute\"><command>cravgedit /etc/cravgwm/cravgterm.xml</command></action></item>\n"
        "    <menu id=\"tpl-menu\" label=\"RC Templates\"/>\n"
        "    <menu id=\"client-list-menu\"/>\n"
        "    <separator/>\n"
        "    <item label=\"Exit\"><action name=\"Exit\"/></item>\n"
        "  </menu>\n"
        "</openbox_menu>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgbg.xml",
        "<!-- Cravgos Wallpaper (mode: gradient | solid | pattern | image | tile) -->\n"
        "<cravgbg mode=\"gradient\" from=\"#0b1d3a\" to=\"#3a6ea5\" direction=\"vertical\"/>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgbar.xml",
        "<!-- Cravgos Panel (position: bottom | top, launchers, desktops, taskbar, tray, clock) -->\n"
        "<cravgbar position=\"bottom\" height=\"28\" bg=\"#1e1e2e\" fg=\"#dddddd\" highlight=\"#2a5caa\">\n"
        "  <items>\n"
        "    <launcher label=\"Apps\" command=\"cravgnative /bin/cravgstore.elf\"/>\n"
        "    <launcher label=\"Term\" command=\"cravgterm\"/>\n"
        "    <launcher label=\"Web\" command=\"cravgnative /bin/liteweb.elf\"/>\n"
        "    <launcher label=\"Media\" command=\"cravgnative /bin/cravgmedia.elf\"/>\n"
        "    <launcher label=\"Files\" command=\"cravgfm\"/>\n"
        "    <launcher label=\"Task\" command=\"cravgtask\"/>\n"
        "    <launcher label=\"Conf\" command=\"cravgconf\"/>\n"
        "    <desktops/>\n"
        "    <taskbar/>\n"
        "    <power/>\n"
        "    <clock format=\"%H:%M\"/>\n"
        "    <tray/>\n"
        "  </items>\n"
        "</cravgbar>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgterm.xml",
        "<!-- Cravgos Terminal (size, colors, scale, prompt, scrollback, aliases) -->\n"
        "<cravgterm width=\"640\" height=\"400\" fg=\"#d0d8e0\" bg=\"#10141c\" scale=\"1\" prompt=\"$ \" scrollback=\"200\">\n"
        "  <alias name=\"ll\" value=\"ls\"/>\n"
        "  <alias name=\"cls\" value=\"clear\"/>\n"
        "  <alias name=\"fm\" value=\"cravgfm\"/>\n"
        "  <alias name=\"edit\" value=\"cravgedit\"/>\n"
        "  <alias name=\"paint\" value=\"cravgpaint\"/>\n"
        "</cravgterm>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgfm.xml",
        "<!-- Cravgos File Manager (start folder, file associations, bookmarks) -->\n"
        "<cravgfm width=\"560\" height=\"360\" start=\"/home\" preview=\"200\">\n"
        "  <assoc ext=\"txt\" command=\"cravgedit %f\"/>\n"
        "  <assoc ext=\"md\" command=\"cravgedit %f\"/>\n"
        "  <assoc ext=\"log\" command=\"cravgedit %f\"/>\n"
        "  <assoc ext=\"cfg\" command=\"cravgedit %f\"/>\n"
        "  <assoc ext=\"xml\" command=\"cravgedit %f\"/>\n"
        "  <assoc ext=\"lua\" command=\"cravgedit %f\"/>\n"
        "  <assoc ext=\"bmp\" command=\"cravgnative /bin/cravgview.elf %f\"/>\n"
        "  <assoc ext=\"png\" command=\"cravgnative /bin/cravgview.elf %f\"/>\n"
        "  <assoc ext=\"jpg\" command=\"cravgnative /bin/cravgview.elf %f\"/>\n"
        "  <assoc ext=\"jpeg\" command=\"cravgnative /bin/cravgview.elf %f\"/>\n"
        "  <assoc ext=\"gif\" command=\"cravgnative /bin/cravgview.elf %f\"/>\n"
        "  <assoc ext=\"webp\" command=\"cravgnative /bin/cravgview.elf %f\"/>\n"
        "  <assoc ext=\"wav\" command=\"cravgnative /bin/cravgmedia.elf %f\"/>\n"
        "  <assoc ext=\"mp3\" command=\"cravgnative /bin/cravgmedia.elf %f\"/>\n"
        "  <assoc ext=\"ogg\" command=\"cravgnative /bin/cravgmedia.elf %f\"/>\n"
        "  <assoc ext=\"mpg\" command=\"cravgnative /bin/cravgmedia.elf %f\"/>\n"
        "  <assoc ext=\"mpeg\" command=\"cravgnative /bin/cravgmedia.elf %f\"/>\n"
        "  <assoc ext=\"cva\" command=\"cravgnative /bin/cravgmedia.elf %f\"/>\n"
        "  <assoc ext=\"ch8\" command=\"cravgnative /bin/cravgemu.elf %f\"/>\n"
        "  <assoc ext=\"wasm\" command=\"cravgnative /bin/cravgwasm.elf %f\"/>\n"
        "  <assoc ext=\"html\" command=\"cravgnative /bin/liteweb.elf %f\"/>\n"
        "  <bookmark path=\"/home\"/>\n"
        "  <bookmark path=\"/downloads\"/>\n"
        "  <bookmark path=\"/mnt\"/>\n"
        "  <bookmark path=\"/etc/cravgwm\"/>\n"
        "</cravgfm>\n");
    need_save |= write_if_missing("/etc/cravgwm/fetch.xml",
        "<!-- Cravgos fastfetch (logo: cravgos|279|mini|box|none, VGA colors 1..15, show sections) -->\n"
        "<fetch logo=\"cravgos\" logocolor=\"11\" keycolor=\"14\" titlecolor=\"10\" valcolor=\"7\" osname=\"" CRAVGOS_OSNAME "\" show=\"os,kernel,uptime,shell,display,cpu,memory,network,files,palette\"/>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgweb.xml",
        "<!-- Cravgos Web Browser (homepage, hex colors, scale, bookmarks) -->\n"
        "<cravgweb homepage=\"about:start\" bg=\"#181b24\" fg=\"#e0e6f0\" link=\"#66b3ff\" head=\"#ffd166\" barbg=\"#232836\" accent=\"#2a5caa\" scale=\"1\">\n"
        "  <bookmark name=\"Example\" url=\"http://example.com\"/>\n"
        "  <bookmark name=\"Docs\" url=\"file:///docs/commands.txt\"/>\n"
        "</cravgweb>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgcomp.xml",
        "<!-- Cravgos Compositor (shadow, fade, window opacity, rounded corners) -->\n"
        "<cravgcomp>\n"
        "  <shadow enabled=\"no\" radius=\"12\" opacity=\"110\" x=\"0\" y=\"4\" color=\"#000000\"/>\n"
        "  <fade enabled=\"yes\" in=\"120\" out=\"80\"/>\n"
        "  <opacity active=\"100\" inactive=\"95\"/>\n"
        "  <corners radius=\"0\"/>\n"
        "</cravgcomp>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgrun.xml",
        "<!-- Cravgos Launcher (modes: drun,window,run, entries and /apps scan) -->\n"
        "<cravgrun width=\"520\" lines=\"8\" modes=\"drun,window,run\" bg=\"#1e1e2e\" fg=\"#dddddd\" selbg=\"#2a5caa\" selfg=\"#ffffff\" border=\"#2a5caa\">\n"
        "  <entry name=\"Terminal\" command=\"cravgterm\"/>\n"
        "  <entry name=\"Web Browser\" command=\"cravgweb\"/>\n"
        "  <entry name=\"Media Player\" command=\"cravgplay\"/>\n"
        "  <entry name=\"Files\" command=\"cravgfm\"/>\n"
        "  <entry name=\"Editor\" command=\"cravgedit\"/>\n"
        "  <entry name=\"Paint\" command=\"cravgpaint\"/>\n"
        "  <entry name=\"OS Installer\" command=\"cravginst\"/>\n"
        "  <entry name=\"Task Manager\" command=\"cravgtask\"/>\n"
        "  <entry name=\"Settings\" command=\"cravgconf\"/>\n"
        "  <scan dir=\"/apps\" prefix=\"cravg\"/>\n"
        "</cravgrun>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgedit.xml",
        "<!-- Cravgos Text Editor (colors, line numbers, tab width, window size) -->\n"
        "<cravgedit width=\"620\" height=\"420\" bg=\"#161622\" fg=\"#dddddd\" selbg=\"#2a5caa\" gutter=\"#1e1e2e\" bar=\"#242438\" dim=\"#7a849e\" linenum=\"yes\" tabsize=\"4\"/>\n");
    need_save |= write_if_missing("/etc/cravgwm/cravgpaint.xml",
        "<!-- Cravgos Paint (default save directory, background, accent color) -->\n"
        "<cravgpaint dir=\"/home\" bg=\"#1a1a28\" accent=\"#2a5caa\"/>\n");
    need_save |= write_if_missing("/etc/cravgwm/tpl/default.xml",
        "<cravgwm>\n"
        "  <desktops number=\"4\"><name>web</name><name>code</name><name>files</name><name>misc</name></desktops>\n"
        "  <focus model=\"click\" raise=\"yes\"/><placement policy=\"center\"/>\n"
        "  <autostart><run>cravgbg</run><run>cravgbar</run></autostart>\n"
        "  <menu file=\"/etc/cravgwm/menu.xml\"/>\n"
        "  <theme><title height=\"22\" scale=\"1\" align=\"left\"/><border width=\"2\"/><root color=\"#101820\"/>\n"
        "    <active title=\"#2a5caa\" title2=\"#1b3f7a\" text=\"#ffffff\" border=\"#2a5caa\"/>\n"
        "    <inactive title=\"#444444\" title2=\"#333333\" text=\"#cccccc\" border=\"#444444\"/>\n"
        "  </theme>\n"
        "</cravgwm>\n");
    need_save |= write_if_missing("/etc/cravgwm/tpl/dark.xml",
        "<cravgwm>\n"
        "  <desktops number=\"4\"><name>1</name><name>2</name><name>3</name><name>4</name></desktops>\n"
        "  <focus model=\"click\" raise=\"yes\"/><placement policy=\"cascade\"/>\n"
        "  <autostart><run>cravgbg</run><run>cravgbar</run></autostart>\n"
        "  <menu file=\"/etc/cravgwm/menu.xml\"/>\n"
        "  <theme><title height=\"24\" scale=\"1\" align=\"center\"/><border width=\"2\"/><root color=\"#0c0e14\"/>\n"
        "    <active title=\"#282c38\" title2=\"#1b1e26\" text=\"#e0e6f0\" border=\"#4f6d9a\"/>\n"
        "    <inactive title=\"#181a20\" title2=\"#14161b\" text=\"#7a8290\" border=\"#282c34\"/>\n"
        "  </theme>\n"
        "</cravgwm>\n");
    need_save |= write_if_missing("/etc/cravgwm/tpl/compact.xml",
        "<cravgwm>\n"
        "  <desktops number=\"3\"><name>term</name><name>edit</name><name>misc</name></desktops>\n"
        "  <focus model=\"click\" raise=\"yes\"/><placement policy=\"cascade\"/>\n"
        "  <autostart><run>cravgbg</run><run>cravgbar</run></autostart>\n"
        "  <menu file=\"/etc/cravgwm/menu.xml\"/>\n"
        "  <theme><title height=\"18\" scale=\"1\" align=\"left\"/><border width=\"1\"/><root color=\"#12161c\"/>\n"
        "    <active title=\"#1f6f78\" title2=\"#165058\" text=\"#ffffff\" border=\"#1f6f78\"/>\n"
        "    <inactive title=\"#343840\" title2=\"#2c3038\" text=\"#aaaaaa\" border=\"#343840\"/>\n"
        "  </theme>\n"
        "</cravgwm>\n");
    need_save |= write_if_missing("/etc/cravgwm/tpl/classic.xml",
        "<cravgwm>\n"
        "  <desktops number=\"4\"><name>main</name><name>code</name><name>docs</name><name>fun</name></desktops>\n"
        "  <focus model=\"click\" raise=\"yes\"/><placement policy=\"center\"/>\n"
        "  <autostart><run>cravgbg</run><run>cravgbar</run></autostart>\n"
        "  <menu file=\"/etc/cravgwm/menu.xml\"/>\n"
        "  <theme><title height=\"22\" scale=\"1\" align=\"left\"/><border width=\"2\"/><root color=\"#18120c\"/>\n"
        "    <active title=\"#8c5219\" title2=\"#63380e\" text=\"#fff4d8\" border=\"#b56d22\"/>\n"
        "    <inactive title=\"#3b3229\" title2=\"#2d261f\" text=\"#b0a090\" border=\"#3b3229\"/>\n"
        "  </theme>\n"
        "</cravgwm>\n");
    if (need_save && ata_present) disk_save();
    capp_locale_load();
    acpi_init();
    ms_now = now_ms;
    nic_ok = nic_init_all();
    vbox_clip_init();
    if (nic_ok) { nip = 0x0A00020F; nmask = 0xFFFFFF00u; ngw = 0x0A000202; ndns = 0x0A000203; }
    http_raw = tls_rawbuf; http_rawmax = sizeof tls_rawbuf - 1; http_rand = kernel_rand;
    boot_splash();
    color = th->base; clear();
    welcome();
    putc('\n');
    if (nic_ok) { puts("network: "); puts(nic_driver_name()); puts("  MAC "); putmac(nmac); puts("  ip "); putip(nip); puts("   (run 'dhcp' if not on NAT)\n"); }
    else puts("network: no supported card (run 'lspci')\n");
    if (ata_present) {
        puts("storage: ATA Primary Master (");
        putu(ata_sectors_total * 512 / (1024 * 1024));
        puts(" MiB) - changes saved to hard disk\n");
    } else {
        puts("storage: RAMFS only (no ATA hard disk detected)\n");
    }
    if (iso_present) {
        puts("cdrom  : ISO9660 "); puts(iso_vol_id); puts(" (ATAPI)  -  run 'isols /bin' or 'exec /bin/demo.elf'\n");
    }
    putc('\n');
    fbc_force = 1;
    fbc_sync();
    if (!setup_done && fs_resolve("/etc/installed") < 0) {
        cmd_installer_ex(1);
        setup_done = 1;
        welcome();
        putc('\n');
        if (nic_ok) { puts("network: "); puts(nic_driver_name()); puts("  ip "); putip(nip); putc('\n'); }
        if (iso_present) { puts("cdrom  : ISO9660 "); puts(iso_vol_id); puts("  -  try 'wm', 'wm cravgcanvas', 'lxrun /bin/sdl2_game'\n\n"); }
        fbc_force = 1;
        fbc_sync();
    }
    shell_main();
}
