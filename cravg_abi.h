/* cravg_abi.h - единый двоичный интерфейс (ABI v1) между ядром CravgOS и нативными C/C++ ELF64-приложениями.
 * Подключается как ядром (kernel.c), так и нативными программами (sdk/ и apps/). */
#ifndef CRAVG_ABI_H
#define CRAVG_ABI_H

#ifndef CRAVG_TYPES_DEFINED
#define CRAVG_TYPES_DEFINED
#ifndef _STDINT_H
typedef unsigned char      cravg_u8;
typedef unsigned short     cravg_u16;
typedef unsigned int       cravg_u32;
typedef unsigned long long cravg_u64;
typedef long long          cravg_i64;
#else
typedef uint8_t  cravg_u8;
typedef uint16_t cravg_u16;
typedef uint32_t cravg_u32;
typedef uint64_t cravg_u64;
typedef int64_t  cravg_i64;
#endif
#endif

#ifdef __cplusplus
extern "C" {
#endif

#define CRAVG_ABI_VERSION 2u

enum {
    CRAVG_MODE_CLI = 0,
    CRAVG_MODE_WM  = 1
};

enum {
    CRAVG_MEV_MOVE  = 0,
    CRAVG_MEV_DOWN  = 1,
    CRAVG_MEV_UP    = 2,
    CRAVG_MEV_WHEEL = 3
};

/* Специальные клавиши (совпадают с кодами kernel.c / term.*) */
enum {
    CRAVG_KEY_UP    = 0x101,
    CRAVG_KEY_DOWN  = 0x102,
    CRAVG_KEY_LEFT  = 0x103,
    CRAVG_KEY_RIGHT = 0x104,
    CRAVG_KEY_HOME  = 0x105,
    CRAVG_KEY_END   = 0x106,
    CRAVG_KEY_PGUP  = 0x107,
    CRAVG_KEY_PGDN  = 0x108,
    CRAVG_KEY_DEL   = 0x109,
    CRAVG_KEY_INS   = 0x10A
};

struct cravg_app_desc {
    char title[64];
    char class_name[32];
    int init_w, init_h;
    int min_w, min_h;
    void *state;
    void (*on_draw)(void *state, int surf, int w, int h);
    int  (*on_tick)(void *state, cravg_u32 dt_ms);
    int  (*on_key)(void *state, int key, int mods, int base);
    int  (*on_mouse)(void *state, int ev_type, int x, int y, int btn, int wheel, int mods);
    void (*on_resize)(void *state, int w, int h);
    void (*on_close)(void *state);
};

struct cravg_api {
    cravg_u32 abi_version;
    cravg_u32 struct_size;
    const char *os_version;

    /* Память (динамическая куча kheap в верхней ОЗУ) */
    void *(*malloc)(cravg_u64 size);
    void *(*calloc)(cravg_u64 nmemb, cravg_u64 size);
    void *(*realloc)(void *ptr, cravg_u64 size);
    void  (*free)(void *ptr);
    void  (*heap_stats)(cravg_u64 *used, cravg_u64 *free_b, cravg_u64 *total, cravg_u32 *blocks);

    /* Консоль, отладка, время */
    void (*puts)(const char *s);
    void (*putc)(char c);
    void (*serial_puts)(const char *s);
    cravg_u32 (*now_ms)(void);
    void (*delay_ms)(cravg_u32 ms);
    void (*rtc_get)(int *y, int *mo, int *d, int *h, int *mi, int *s);

    /* Файловая система RAMFS и чтение крупных файлов с ISO9660 */
    int (*fs_read)(const char *path, void *buf, int max_len);
    int (*fs_write)(const char *path, const void *buf, int len, int append);
    int (*fs_exists)(const char *path);
    int (*fs_isdir)(const char *path);
    int (*fs_mkdir)(const char *path);
    int (*fs_remove)(const char *path);
    int (*iso_stat)(const char *path, cravg_u32 *size_out, int *is_dir_out);
    cravg_u8 *(*iso_read_alloc)(const char *path, cravg_u32 *size_out);

    /* Графика (gfx.h) + прямой доступ к буферу ARGB пикселей */
    int  (*gfx_surface)(int w, int h);
    void (*gfx_free)(int surf);
    void (*gfx_target)(int surf);
    void (*gfx_clip)(int x, int y, int w, int h);
    void (*gfx_fill)(int x, int y, int w, int h, cravg_u32 rgb, cravg_u32 alpha);
    void (*gfx_raw)(int x, int y, int w, int h, cravg_u32 argb);
    cravg_u32 (*gfx_px)(int x, int y);
    int  (*gfx_text)(int x, int y, const char *s, int len, cravg_u32 rgb, int scale);
    void (*gfx_blit)(int src, int x, int y, int sx, int sy, int w, int h, int alpha);
    void (*gfx_scale)(int src, int x, int y, int w, int h, int alpha);
    void (*gfx_grad)(int x, int y, int w, int h, cravg_u32 c1, cravg_u32 c2, int vert);
    void (*gfx_round)(int x, int y, int w, int h, int r, cravg_u32 rgb, cravg_u32 alpha);
    cravg_u32 *(*gfx_pixels)(int surf, int *w_out, int *h_out);
    int  (*gfx_load_bmp)(const cravg_u8 *data, int len);

    /* Сеть HTTP/HTTPS и декодеры изображений PNG/JPEG/GIF */
    cravg_u8 *(*http_get)(const char *url, cravg_u32 *out_len, int *out_status, char *ctype_out, int ctype_cap);
    int (*img_decode_surf)(const cravg_u8 *data, cravg_u32 len, int *w_out, int *h_out);

    /* Аудио (audio.h) */
    void (*audio_tone)(cravg_u32 hz, cravg_u32 ms);
    int  (*audio_play_wav)(const cravg_u8 *data, cravg_u32 len, const char *name, int loop);
    void (*audio_stop)(void);
    void (*audio_volume)(int v);
    const char *(*audio_driver)(void);

    /* Буфер обмена */
    const char *(*clip_get)(void);
    void (*clip_set)(const char *s, int len);

    /* Неблокирующий асинхронный HTTP/HTTPS (пошаговый <= 8 мс на кадр, без фризов WM) */
    int  (*http_async_start)(const char *url);
    int  (*http_async_step)(cravg_u8 **out_body, cravg_u32 *out_len, int *out_status,
                            char *ctype_out, int ctype_cap, char *furl_out, int furl_cap,
                            char *phase_out, int phase_cap, cravg_u32 *rx_bytes);
    void (*http_async_cancel)(void);

    /* v0.13.0: безлимитное чтение/листинг RAMFS, RU/EN раскладка, запуск WM-приложений, статус аудио */
    cravg_u8 *(*fs_read_alloc)(const char *path, cravg_u32 *size_out);
    int  (*fs_list_dir)(const char *dir, char *out_buf, int max_bytes);
    int  (*kbd_layout)(int mode); /* -1=get (0=EN, 1=RU), 0=EN, 1=RU, 2=toggle */
    int  (*wm_launch)(const char *cmd);
    void (*audio_status)(int *playing, cravg_u32 *pos_ms, cravg_u32 *dur_ms, int *vol);

    /* v0.15.0 (ABI v2): таймер мкс, матрица нажатых клавиш, потоковое PCM-аудио, система приложений, EN/RU локаль */
    cravg_u64 (*now_us)(void);
    int  (*key_down)(int scancode); /* 1 если PS/2 Set-1 scancode (0..127) сейчас удерживается */
    int  (*audio_stream_push)(const short *pcm, int frames, int rate);
    int  (*audio_stream_queued)(void);
    void (*notify)(const char *msg);
    int  (*open_file)(const char *path);
    const char *(*locale_get)(void);
    int  (*locale_set)(const char *lang);
    int  (*apps_list)(char *out_buf, int max_bytes);
    int  (*pkg_install)(const char *name);
    int  (*pkg_remove)(const char *name);
};

typedef int (*cravg_entry_fn)(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out_desc);

#ifdef __cplusplus
}
#endif

#endif
