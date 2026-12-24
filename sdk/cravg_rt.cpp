/* sdk/cravg_rt.cpp - минимальный C/C++ runtime (libc + new/delete + глобальные конструкторы + _cravg_start). */
#include "cravg_sdk.h"

extern "C" {

const struct cravg_api *cravg_g_api = nullptr;

typedef void (*ctor_fn)(void);
extern ctor_fn __cravg_ctors_start[];
extern ctor_fn __cravg_ctors_end[];

static int cravg_rt_inited = 0;

int _cravg_start(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out_desc) {
    cravg_g_api = api;
    if (!cravg_rt_inited) {
        cravg_rt_inited = 1;
        for (ctor_fn *p = __cravg_ctors_start; p < __cravg_ctors_end; p++) {
            cravg_u64 v = (cravg_u64)(uintptr_t)(*p);
            if (v != 0 && v != ~(cravg_u64)0) (*p)();
        }
    }
    return cravg_main(api, mode, args ? args : "", out_desc);
}

void *malloc(size_t size) { return cravg_g_api ? cravg_g_api->malloc((cravg_u64)size) : nullptr; }
void *calloc(size_t n, size_t sz) { return cravg_g_api ? cravg_g_api->calloc((cravg_u64)n, (cravg_u64)sz) : nullptr; }
void *realloc(void *p, size_t sz) { return cravg_g_api ? cravg_g_api->realloc(p, (cravg_u64)sz) : nullptr; }
void  free(void *p) { if (cravg_g_api) cravg_g_api->free(p); }

void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    if (d < s) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    } else if (d > s) {
        for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    }
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    for (size_t i = 0; i < n; i++) d[i] = (unsigned char)c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = (const unsigned char *)a;
    const unsigned char *y = (const unsigned char *)b;
    for (size_t i = 0; i < n; i++) {
        if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    }
    return 0;
}

void *memchr(const void *s, int c, size_t n) {
    const unsigned char *p = (const unsigned char *)s;
    for (size_t i = 0; i < n; i++) if (p[i] == (unsigned char)c) return (void *)(p + i);
    return nullptr;
}

size_t strlen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }

int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i] || !a[i]) return (int)(unsigned char)a[i] - (int)(unsigned char)b[i];
    }
    return 0;
}

char *strcpy(char *dst, const char *src) {
    char *r = dst;
    while ((*dst++ = *src++)) ;
    return r;
}

char *strncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n && src[i]; i++) dst[i] = src[i];
    for (; i < n; i++) dst[i] = 0;
    return dst;
}

char *strchr(const char *s, int c) {
    while (*s) { if (*s == (char)c) return (char *)s; s++; }
    return c == 0 ? (char *)s : nullptr;
}

char *strstr(const char *hay, const char *needle) {
    if (!*needle) return (char *)hay;
    size_t nl = strlen(needle);
    for (; *hay; hay++) {
        if (*hay == *needle && strncmp(hay, needle, nl) == 0) return (char *)hay;
    }
    return nullptr;
}

int isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f' || c == '\v'; }
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int tolower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
int toupper(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }

int atoi(const char *s) {
    while (isspace(*s)) s++;
    int neg = 0, v = 0;
    if (*s == '-') { neg = 1; s++; } else if (*s == '+') s++;
    while (isdigit(*s)) { v = v * 10 + (*s - '0'); s++; }
    return neg ? -v : v;
}

static void fmt_put(char *buf, size_t cap, size_t *pos, char c) {
    if (*pos + 1 < cap) buf[*pos] = c;
    (*pos)++;
}

static void fmt_str(char *buf, size_t cap, size_t *pos, const char *s) {
    if (!s) s = "(null)";
    while (*s) fmt_put(buf, cap, pos, *s++);
}

static void fmt_u64(char *buf, size_t cap, size_t *pos, cravg_u64 v, unsigned base, int upper, int pad, char padc) {
    char tmp[32]; int n = 0;
    const char *dg = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    if (v == 0) tmp[n++] = '0';
    while (v > 0 && n < 31) { tmp[n++] = dg[v % base]; v /= base; }
    while (n < pad) fmt_put(buf, cap, pos, padc), pad--;
    while (n > 0) fmt_put(buf, cap, pos, tmp[--n]);
}

static void fmt_float(char *buf, size_t cap, size_t *pos, double v, int prec, int strip_zeros) {
    if (v != v) { fmt_str(buf, cap, pos, "nan"); return; }
    if (v < 0.0) { fmt_put(buf, cap, pos, '-'); v = -v; }
    if (v > 1e18) { fmt_str(buf, cap, pos, "inf"); return; }
    if (prec < 0) prec = 6;
    if (prec > 9) prec = 9;
    double scale = 1.0;
    for (int i = 0; i < prec; i++) scale *= 10.0;
    cravg_u64 rounded = (cravg_u64)(v * scale + 0.5);
    cravg_u64 iscale = (cravg_u64)(scale + 0.5);
    cravg_u64 ip = iscale ? (rounded / iscale) : rounded;
    cravg_u64 fp = iscale ? (rounded % iscale) : 0;
    fmt_u64(buf, cap, pos, ip, 10, 0, 0, ' ');
    if (prec > 0) {
        char fbuf[16];
        for (int i = prec - 1; i >= 0; i--) { fbuf[i] = (char)('0' + (fp % 10)); fp /= 10; }
        int flen = prec;
        if (strip_zeros) { while (flen > 0 && fbuf[flen - 1] == '0') flen--; }
        if (flen > 0) {
            fmt_put(buf, cap, pos, '.');
            for (int i = 0; i < flen; i++) fmt_put(buf, cap, pos, fbuf[i]);
        }
    }
}

int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    size_t pos = 0;
    for (const char *p = fmt; p && *p; p++) {
        if (*p != '%') { fmt_put(buf, cap, &pos, *p); continue; }
        p++;
        char padc = ' '; int pad = 0; int prec = -1; int lng = 0;
        if (*p == '-' || *p == '+' || *p == ' ' || *p == '#') p++;
        if (*p == '0') { padc = '0'; p++; }
        while (isdigit(*p)) { pad = pad * 10 + (*p - '0'); p++; }
        if (*p == '.') {
            p++; prec = 0;
            while (isdigit(*p)) { prec = prec * 10 + (*p - '0'); p++; }
        }
        while (*p == 'l' || *p == 'z' || *p == 'h') {
            if (*p == 'l') lng++;
            else if (*p == 'z') lng = 2;
            p++;
        }
        if (*p == '%') fmt_put(buf, cap, &pos, '%');
        else if (*p == 'c') fmt_put(buf, cap, &pos, (char)va_arg(ap, int));
        else if (*p == 's') fmt_str(buf, cap, &pos, va_arg(ap, const char *));
        else if (*p == 'd' || *p == 'i') {
            cravg_i64 v = lng >= 2 ? va_arg(ap, long long) : (lng == 1 ? (cravg_i64)va_arg(ap, long) : (cravg_i64)va_arg(ap, int));
            if (v < 0) { fmt_put(buf, cap, &pos, '-'); v = -v; }
            fmt_u64(buf, cap, &pos, (cravg_u64)v, 10, 0, pad, padc);
        } else if (*p == 'u') {
            cravg_u64 v = lng >= 2 ? va_arg(ap, unsigned long long) : (lng == 1 ? (cravg_u64)va_arg(ap, unsigned long) : (cravg_u64)va_arg(ap, unsigned));
            fmt_u64(buf, cap, &pos, v, 10, 0, pad, padc);
        } else if (*p == 'x' || *p == 'X' || *p == 'p') {
            cravg_u64 v = (*p == 'p') ? (cravg_u64)(uintptr_t)va_arg(ap, void *) :
                          (lng >= 2 ? va_arg(ap, unsigned long long) : (lng == 1 ? (cravg_u64)va_arg(ap, unsigned long) : (cravg_u64)va_arg(ap, unsigned)));
            if (*p == 'p') { fmt_put(buf, cap, &pos, '0'); fmt_put(buf, cap, &pos, 'x'); }
            fmt_u64(buf, cap, &pos, v, 16, *p == 'X', pad, padc);
        } else if (*p == 'f' || *p == 'F' || *p == 'g' || *p == 'G') {
            double v = va_arg(ap, double);
            fmt_float(buf, cap, &pos, v, prec, (*p == 'g' || *p == 'G'));
        } else if (*p) {
            fmt_put(buf, cap, &pos, *p);
        }
    }
    if (cap > 0) buf[pos < cap ? pos : cap - 1] = 0;
    return (int)pos;
}

int cravg_vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    return vsnprintf(buf, cap, fmt, ap);
}

int printf(const char *fmt, ...) {
    char buf[256];
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (cravg_g_api && cravg_g_api->serial_puts) cravg_g_api->serial_puts(buf);
    return r;
}

int snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    return r;
}

static struct { void (*fn)(void *); void *arg; } g_atexit_list[256];
static int g_atexit_cnt = 0;

void __cxa_pure_virtual(void) {
    if (cravg_g_api && cravg_g_api->serial_puts) cravg_g_api->serial_puts("ERR: pure virtual call\n");
}
int __cxa_atexit(void (*f)(void *), void *a, void *d) {
    (void)d;
    if (f && g_atexit_cnt < 256) {
        g_atexit_list[g_atexit_cnt].fn = f;
        g_atexit_list[g_atexit_cnt].arg = a;
        g_atexit_cnt++;
    }
    return 0;
}
void cravg_run_dtors(void) {
    while (g_atexit_cnt > 0) {
        g_atexit_cnt--;
        g_atexit_list[g_atexit_cnt].fn(g_atexit_list[g_atexit_cnt].arg);
    }
}
int atexit(void (*f)(void)) {
    return __cxa_atexit((void (*)(void *))(void *)f, nullptr, nullptr);
}
int __cxa_guard_acquire(cravg_u64 *g) { return !*(unsigned char *)g; }
void __cxa_guard_release(cravg_u64 *g) { *(unsigned char *)g = 1; }
void __cxa_guard_abort(cravg_u64 *g) { (void)g; }
void *__dso_handle = nullptr;

} // extern "C"

void *operator new(size_t sz) { return malloc(sz ? sz : 1); }
void *operator new[](size_t sz) { return malloc(sz ? sz : 1); }
void operator delete(void *p) noexcept { free(p); }
void operator delete[](void *p) noexcept { free(p); }
void operator delete(void *p, size_t) noexcept { free(p); }
void operator delete[](void *p, size_t) noexcept { free(p); }
