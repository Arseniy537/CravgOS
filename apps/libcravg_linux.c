/* apps/libcravg_linux.c - Unified Ring 3 Linux x86_64 runtime (/lib/libcravg_linux.so)
 * Provides libc.so.6, libm.so.6, libpthread.so.0, libcurl.so.4, and ld-linux-x86-64.so.2
 * symbols for unmodified Linux x86_64 ELF64 binaries (DDNet-Server 20.3, CLI tools, games). */

#include "lx_rt_sys.h"
#include "lx_rt_math.h"
#include "lx_rt_stdio.h"
#include "lx_rt_pthread.h"

/* ---------- Process startup, environ, auxv, atexit, TLS, C++ runtime ---------- */
EXP char **environ = NULL;
static uint64_t *g_auxv = NULL;

#define LX_MAX_ATEXIT 128
struct lx_atexit_ent {
    void (*fn)(void *);
    void *arg;
    void *dso;
};
static struct lx_atexit_ent g_atexit[LX_MAX_ATEXIT];
static int g_atexit_cnt = 0;
static volatile int g_atexit_lock = 0;

EXP int __cxa_atexit(void (*fn)(void *), void *arg, void *dso) {
    if (!fn) return 0;
    lx_spin_lock(&g_atexit_lock);
    if (g_atexit_cnt < LX_MAX_ATEXIT) {
        g_atexit[g_atexit_cnt].fn = fn;
        g_atexit[g_atexit_cnt].arg = arg;
        g_atexit[g_atexit_cnt].dso = dso;
        g_atexit_cnt++;
    }
    lx_spin_unlock(&g_atexit_lock);
    return 0;
}

EXP void __cxa_finalize(void *dso) {
    for (int i = g_atexit_cnt - 1; i >= 0; i--) {
        if (g_atexit[i].fn && (!dso || g_atexit[i].dso == dso)) {
            void (*fn)(void *) = g_atexit[i].fn;
            void *arg = g_atexit[i].arg;
            g_atexit[i].fn = NULL;
            fn(arg);
        }
    }
}

EXP int __cxa_thread_atexit_impl(void (*fn)(void *), void *arg, void *dso) {
    return __cxa_atexit(fn, arg, dso);
}

EXP void _exit(int status) {
    lx_sc1(NR_exit_group, status);
    for (;;) __asm__ volatile("pause");
}

EXP void exit(int status) {
    __cxa_finalize(NULL);
    fflush(stdout);
    fflush(stderr);
    _exit(status);
}

EXP void abort(void) {
    fputs("[libcravg_linux] abort() called\n", stderr);
    _exit(134);
}

EXP void __stack_chk_fail(void) {
    fputs("[libcravg_linux] stack smashing detected\n", stderr);
    _exit(134);
}

EXP uint64_t getauxval(uint64_t type) {
    if (!g_auxv) { *__errno_location() = 2; return 0; }
    for (size_t i = 0; g_auxv[i] != 0; i += 2) {
        if (g_auxv[i] == type) return (uint64_t)g_auxv[i + 1];
    }
    *__errno_location() = 2;
    return 0;
}

EXP const char *gnu_get_libc_version(void) { return "2.38"; }

EXP int dl_iterate_phdr(int (*cb)(void *, size_t, void *), void *data) {
    (void)cb; (void)data;
    return 0;
}

struct lx_tls_index { uint64_t ti_module; uint64_t ti_offset; };
EXP void *__tls_get_addr(struct lx_tls_index *ti) {
    uint64_t fs = lx_get_fs_base();
    if (!fs || !ti) return NULL;
    uint64_t *dtv = *(uint64_t **)(uintptr_t)(fs + 8ULL);
    if (dtv && dtv[1]) return (void *)(uintptr_t)(dtv[1] + ti->ti_offset);
    return (void *)(uintptr_t)(fs + ti->ti_offset);
}

static uint16_t g_ctype_b_tbl[384];
static const uint16_t *g_ctype_b_ptr = &g_ctype_b_tbl[128];
static void lx_init_ctype_tbl(void) {
    for (int i = 0; i < 384; i++) g_ctype_b_tbl[i] = 0;
    for (int c = 0; c < 128; c++) {
        uint16_t f = 0;
        if (c >= 'A' && c <= 'Z') f |= 0x0100 | 0x0400 | 0x0008 | 0x4000 | 0x8000;
        if (c >= 'a' && c <= 'z') f |= 0x0200 | 0x0400 | 0x0008 | 0x4000 | 0x8000;
        if (c >= '0' && c <= '9') f |= 0x0800 | 0x1000 | 0x0008 | 0x4000 | 0x8000;
        if ((c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f')) f |= 0x1000;
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f') f |= 0x2000;
        if (c == ' ' || c == '\t') f |= 0x0001;
        if (c < 0x20 || c == 0x7F) f |= 0x0002;
        if (c == ' ') f |= 0x4000;
        if (c > 0x20 && c < 0x7F && !(f & 0x0008)) f |= 0x0004 | 0x4000 | 0x8000;
        g_ctype_b_tbl[128 + c] = f;
    }
}

EXP int __libc_start_main(int (*main_fn)(int, char **, char **), int argc, char **argv,
                          void (*init_fn)(int, char **, char **), void (*fini_fn)(void),
                          void (*rtld_fini)(void), void *stack_end) {
    lx_init_ctype_tbl();
    char **envp = argv + argc + 1;
    environ = envp;
    char **p = envp;
    while (*p) p++;
    g_auxv = (uint64_t *)(p + 1);

    /* Store main thread stack bounds in TCB so pthread_getattr_np works */
    uint64_t fs = lx_get_fs_base();
    if (fs >= 0x400000ULL) {
        struct lx_thread_desc *td = (struct lx_thread_desc *)(uintptr_t)fs;
        uint64_t top = ((uint64_t)(uintptr_t)stack_end + 4095ULL) & ~4095ULL;
        td->stack_size = 512ULL * 1024ULL;
        td->stack_base = (void *)(uintptr_t)(top - td->stack_size);
        td->tid_val = (int)lx_sc0(NR_gettid);
    }

    if (init_fn) init_fn(argc, argv, envp);
    int rc = main_fn ? main_fn(argc, argv, envp) : 0;
    __cxa_finalize(NULL);
    if (fini_fn) fini_fn();
    if (rtld_fini) rtld_fini();
    fflush(stdout);
    fflush(stderr);
    _exit(rc);
    return rc;
}

/* ---------- Strings & conversions ---------- */
EXP size_t strlen(const char *s) {
    size_t n = 0;
    if (s) while (s[n]) n++;
    return n;
}
EXP int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (int)(uint8_t)*a - (int)(uint8_t)*b;
}
EXP int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i] || !a[i]) return (int)(uint8_t)a[i] - (int)(uint8_t)b[i];
    }
    return 0;
}
EXP int tolower(int c) { return (c >= 'A' && c <= 'Z') ? (c + 32) : c; }
static int lx_toupper(int c) { return (c >= 'a' && c <= 'z') ? (c - 32) : c; }

EXP int strcasecmp(const char *a, const char *b) {
    while (*a && tolower((uint8_t)*a) == tolower((uint8_t)*b)) { a++; b++; }
    return tolower((uint8_t)*a) - tolower((uint8_t)*b);
}
EXP int strncasecmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int ca = tolower((uint8_t)a[i]), cb = tolower((uint8_t)b[i]);
        if (ca != cb || !ca) return ca - cb;
    }
    return 0;
}
EXP char *strchr(const char *s, int c) {
    while (*s) { if (*s == (char)c) return (char *)s; s++; }
    return (c == 0) ? (char *)s : NULL;
}
EXP char *strrchr(const char *s, int c) {
    const char *last = NULL;
    while (*s) { if (*s == (char)c) last = s; s++; }
    return (c == 0) ? (char *)s : (char *)last;
}
EXP size_t strcspn(const char *s, const char *rej) {
    size_t i = 0;
    while (s[i]) {
        for (size_t j = 0; rej[j]; j++) if (s[i] == rej[j]) return i;
        i++;
    }
    return i;
}
EXP size_t strspn(const char *s, const char *acc) {
    size_t i = 0;
    while (s[i]) {
        int ok = 0;
        for (size_t j = 0; acc[j]; j++) if (s[i] == acc[j]) { ok = 1; break; }
        if (!ok) break;
        i++;
    }
    return i;
}
EXP char *strdup(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *d = (char *)malloc(n + 1);
    if (d) { memcpy(d, s, n); d[n] = 0; }
    return d;
}
EXP char *strncat(char *dst, const char *src, size_t n) {
    size_t dlen = strlen(dst), i = 0;
    while (i < n && src[i]) { dst[dlen + i] = src[i]; i++; }
    dst[dlen + i] = 0;
    return dst;
}
EXP char *__strncat_chk(char *dst, const char *src, size_t n, size_t dstlen) {
    (void)dstlen;
    return strncat(dst, src, n);
}
EXP char *__strcat_chk(char *dst, const char *src, size_t dstlen) {
    (void)dstlen;
    size_t dlen = strlen(dst), i = 0;
    while (src[i]) { dst[dlen + i] = src[i]; i++; }
    dst[dlen + i] = 0;
    return dst;
}

EXP int64_t strtol(const char *s, char **endptr, int base) {
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    int neg = 0;
    if (*p == '-' || *p == '+') { neg = (*p == '-'); p++; }
    if (base == 0) {
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
        else if (p[0] == '0') { base = 8; p++; }
        else base = 10;
    } else if (base == 16 && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
    uint64_t v = 0;
    const char *st = p;
    while (*p) {
        int d = -1;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'z') d = 10 + (*p - 'a');
        else if (*p >= 'A' && *p <= 'Z') d = 10 + (*p - 'A');
        if (d < 0 || d >= base) break;
        v = v * (uint64_t)base + (uint64_t)d;
        p++;
    }
    if (endptr) *endptr = (char *)(p == st ? s : p);
    return neg ? -(int64_t)v : (int64_t)v;
}

EXP uint64_t strtoul(const char *s, char **endptr, int base) {
    return (uint64_t)strtol(s, endptr, base);
}

EXP double strtod(const char *s, char **endptr) {
    const char *p = s;
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    int neg = 0;
    if (*p == '-' || *p == '+') { neg = (*p == '-'); p++; }
    double v = 0.0;
    const char *st = p;
    while (*p >= '0' && *p <= '9') { v = v * 10.0 + (*p++ - '0'); }
    if (*p == '.') {
        p++;
        double mul = 0.1;
        while (*p >= '0' && *p <= '9') { v += (*p++ - '0') * mul; mul *= 0.1; }
    }
    if (p > st && (*p == 'e' || *p == 'E')) {
        p++;
        int eneg = 0;
        if (*p == '-' || *p == '+') { eneg = (*p == '-'); p++; }
        int ev = 0;
        while (*p >= '0' && *p <= '9') { ev = ev * 10 + (*p++ - '0'); }
        double p10 = 1.0;
        for (int i = 0; i < ev && i < 308; i++) p10 *= 10.0;
        v = eneg ? (v / p10) : (v * p10);
    }
    if (endptr) *endptr = (char *)(p == st ? s : p);
    return neg ? -v : v;
}
EXP double __strtod_l(const char *s, char **e, void *loc) { (void)loc; return strtod(s, e); }
EXP float  __strtof_l(const char *s, char **e, void *loc) { (void)loc; return (float)strtod(s, e); }
EXP long double strtold_l(const char *s, char **e, void *loc) { (void)loc; return (long double)strtod(s, e); }

/* ---------- ctype / locale / wchar / iconv / gettext ---------- */
EXP const uint16_t **__ctype_b_loc(void) { return &g_ctype_b_ptr; }
EXP size_t __ctype_get_mb_cur_max(void) { return 4; }
EXP void *__newlocale(int mask, const char *loc, void *base) { (void)mask; (void)loc; (void)base; return (void *)1; }
EXP void *__duplocale(void *loc) { return loc ? loc : (void *)1; }
EXP void  __freelocale(void *loc) { (void)loc; }
EXP void *__uselocale(void *loc) { (void)loc; return (void *)1; }
EXP char *setlocale(int cat, const char *loc) { (void)cat; (void)loc; return "C.UTF-8"; }
EXP uint64_t __wctype_l(const char *prop, void *loc) {
    (void)loc;
    if (!prop) return 0;
    if (strcmp(prop, "upper") == 0) return 0x0100;
    if (strcmp(prop, "lower") == 0) return 0x0200;
    if (strcmp(prop, "alpha") == 0) return 0x0400;
    if (strcmp(prop, "digit") == 0) return 0x0800;
    if (strcmp(prop, "xdigit") == 0) return 0x1000;
    if (strcmp(prop, "space") == 0) return 0x2000;
    if (strcmp(prop, "print") == 0) return 0x4000;
    if (strcmp(prop, "graph") == 0) return 0x8000;
    if (strcmp(prop, "blank") == 0) return 0x0001;
    if (strcmp(prop, "cntrl") == 0) return 0x0002;
    if (strcmp(prop, "punct") == 0) return 0x0004;
    if (strcmp(prop, "alnum") == 0) return 0x0008;
    return 0;
}
EXP int __iswctype_l(uint32_t wc, uint64_t desc, void *loc) {
    (void)loc;
    if (wc < 128) return (g_ctype_b_tbl[128 + wc] & (uint16_t)desc) != 0;
    return (desc & (0x4000 | 0x8000 | 0x0400)) != 0;
}
EXP uint32_t __towlower_l(uint32_t wc, void *loc) { (void)loc; return (wc < 128) ? (uint32_t)tolower((int)wc) : wc; }
EXP uint32_t __towupper_l(uint32_t wc, void *loc) { (void)loc; return (wc < 128) ? (uint32_t)lx_toupper((int)wc) : wc; }
EXP int __strcoll_l(const char *a, const char *b, void *loc) { (void)loc; return strcmp(a, b); }
EXP size_t __strxfrm_l(char *d, const char *s, size_t n, void *loc) {
    (void)loc;
    size_t l = strlen(s);
    if (d && n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; }
    return l;
}
EXP int wcscmp(const int32_t *a, const int32_t *b) {
    while (*a && *a == *b) { a++; b++; }
    return (*a < *b) ? -1 : (*a > *b) ? 1 : 0;
}
EXP size_t wcslen(const int32_t *s) { size_t n = 0; if (s) while (s[n]) n++; return n; }
EXP int __wcscoll_l(const int32_t *a, const int32_t *b, void *loc) { (void)loc; return wcscmp(a, b); }
EXP size_t __wcsxfrm_l(int32_t *d, const int32_t *s, size_t n, void *loc) {
    (void)loc;
    size_t l = wcslen(s);
    if (d && n) { size_t c = l < n - 1 ? l : n - 1; for (size_t i = 0; i < c; i++) d[i] = s[i]; d[c] = 0; }
    return l;
}
EXP int32_t *wmemchr(const int32_t *s, int32_t c, size_t n) {
    for (size_t i = 0; i < n; i++) if (s[i] == c) return (int32_t *)(s + i);
    return NULL;
}
EXP int wmemcmp(const int32_t *a, const int32_t *b, size_t n) {
    for (size_t i = 0; i < n; i++) if (a[i] != b[i]) return (a[i] < b[i]) ? -1 : 1;
    return 0;
}
EXP int32_t *wmemcpy(int32_t *d, const int32_t *s, size_t n) { memcpy(d, s, n * 4); return d; }
EXP int32_t *wmemmove(int32_t *d, const int32_t *s, size_t n) { memmove(d, s, n * 4); return d; }
EXP int32_t *wmemset(int32_t *d, int32_t c, size_t n) { for (size_t i = 0; i < n; i++) d[i] = c; return d; }
EXP uint32_t btowc(int c) { return (c >= 0 && c < 128) ? (uint32_t)c : 0xFFFFFFFFu; }
EXP int wctob(uint32_t wc) { return (wc < 128) ? (int)wc : -1; }
EXP size_t mbrtowc(int32_t *pwc, const char *s, size_t n, void *ps) {
    (void)ps;
    if (!s) return 0;
    if (n == 0) return (size_t)-2;
    uint8_t c = (uint8_t)s[0];
    if (c == 0) { if (pwc) *pwc = 0; return 0; }
    if (c < 0x80) { if (pwc) *pwc = c; return 1; }
    if ((c & 0xE0) == 0xC0 && n >= 2) { if (pwc) *pwc = ((c & 0x1F) << 6) | (s[1] & 0x3F); return 2; }
    if ((c & 0xF0) == 0xE0 && n >= 3) { if (pwc) *pwc = ((c & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F); return 3; }
    if ((c & 0xF8) == 0xF0 && n >= 4) { if (pwc) *pwc = ((c & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F); return 4; }
    if (pwc) *pwc = c;
    return 1;
}
EXP size_t wcrtomb(char *s, int32_t wc, void *ps) {
    (void)ps;
    if (!s) return 1;
    uint32_t u = (uint32_t)wc;
    if (u < 0x80) { s[0] = (char)u; return 1; }
    if (u < 0x800) { s[0] = (char)(0xC0 | (u >> 6)); s[1] = (char)(0x80 | (u & 0x3F)); return 2; }
    if (u < 0x10000) { s[0] = (char)(0xE0 | (u >> 12)); s[1] = (char)(0x80 | ((u >> 6) & 0x3F)); s[2] = (char)(0x80 | (u & 0x3F)); return 3; }
    s[0] = (char)(0xF0 | (u >> 18)); s[1] = (char)(0x80 | ((u >> 12) & 0x3F)); s[2] = (char)(0x80 | ((u >> 6) & 0x3F)); s[3] = (char)(0x80 | (u & 0x3F)); return 4;
}
EXP size_t mbsnrtowcs(int32_t *dst, const char **src, size_t nms, size_t len, void *ps) {
    const char *s = *src; size_t cnt = 0;
    while (nms > 0 && (!dst || cnt < len)) {
        int32_t wc = 0;
        size_t r = mbrtowc(&wc, s, nms, ps);
        if (r == 0) { if (dst) dst[cnt] = 0; *src = NULL; return cnt; }
        if (r > nms) break;
        if (dst) dst[cnt] = wc;
        s += r; nms -= r; cnt++;
    }
    *src = s;
    return cnt;
}
EXP size_t mbsrtowcs(int32_t *dst, const char **src, size_t len, void *ps) {
    return mbsnrtowcs(dst, src, strlen(*src) + 1, len, ps);
}
EXP size_t wcsnrtombs(char *dst, const int32_t **src, size_t nwc, size_t len, void *ps) {
    const int32_t *s = *src; size_t cnt = 0;
    while (nwc > 0) {
        char tmp[4];
        if (*s == 0) { if (dst && cnt < len) dst[cnt] = 0; *src = NULL; return cnt; }
        size_t r = wcrtomb(tmp, *s, ps);
        if (dst && cnt + r > len) break;
        if (dst) memcpy(dst + cnt, tmp, r);
        cnt += r; s++; nwc--;
    }
    *src = s;
    return cnt;
}
EXP const char *__nl_langinfo_l(int item, void *loc) {
    (void)loc;
    if (item == 14) return "UTF-8"; /* CODESET */
    return "";
}
EXP char *dgettext(const char *dom, const char *msg) { (void)dom; return (char *)msg; }
EXP char *bindtextdomain(const char *dom, const char *dir) { (void)dom; return (char *)(dir ? dir : "/"); }
EXP char *bind_textdomain_codeset(const char *dom, const char *cs) { (void)dom; return (char *)(cs ? cs : "UTF-8"); }

EXP void *iconv_open(const char *tocode, const char *fromcode) { (void)tocode; (void)fromcode; return (void *)1; }
EXP size_t iconv(void *cd, char **inbuf, size_t *inleft, char **outbuf, size_t *outleft) {
    (void)cd;
    if (!inbuf || !*inbuf || !inleft || !outbuf || !*outbuf || !outleft) return 0;
    size_t n = (*inleft < *outleft) ? *inleft : *outleft;
    memcpy(*outbuf, *inbuf, n);
    *inbuf += n; *inleft -= n;
    *outbuf += n; *outleft -= n;
    return 0;
}
EXP int iconv_close(void *cd) { (void)cd; return 0; }

/* ---------- strerror / qsort / rand ---------- */
EXP char *strerror(int err) {
    switch (err) {
        case 0: return "Success";
        case 2: return "No such file or directory";
        case 9: return "Bad file descriptor";
        case 11: return "Resource temporarily unavailable";
        case 12: return "Cannot allocate memory";
        case 13: return "Permission denied";
        case 17: return "File exists";
        case 20: return "Not a directory";
        case 21: return "Is a directory";
        case 22: return "Invalid argument";
        case 38: return "Function not implemented";
        case 98: return "Address already in use";
        case 110: return "Connection timed out";
        case 111: return "Connection refused";
        default: return "Error";
    }
}
EXP char *strerror_r(int err, char *buf, size_t len) {
    const char *s = strerror(err);
    if (buf && len) { size_t n = strlen(s); if (n >= len) n = len - 1; memcpy(buf, s, n); buf[n] = 0; }
    return buf;
}
EXP int __xpg_strerror_r(int err, char *buf, size_t len) {
    strerror_r(err, buf, len);
    return 0;
}

static void lx_swap(uint8_t *a, uint8_t *b, size_t sz) {
    for (size_t i = 0; i < sz; i++) { uint8_t t = a[i]; a[i] = b[i]; b[i] = t; }
}
static void lx_qsort_rec(uint8_t *base, size_t lo, size_t hi, size_t sz, int (*cmp)(const void *, const void *)) {
    while (lo < hi) {
        size_t i = lo, j = hi;
        size_t mid = lo + (hi - lo) / 2;
        lx_swap(base + lo * sz, base + mid * sz, sz);
        uint8_t *piv = base + lo * sz;
        for (;;) {
            while (i < hi && cmp(base + (++i) * sz, piv) < 0) {}
            while (j > lo && cmp(base + j * sz, piv) > 0) j--;
            if (i >= j) break;
            lx_swap(base + i * sz, base + j * sz, sz);
            j--;
        }
        lx_swap(base + lo * sz, base + j * sz, sz);
        if (j > lo && j - lo < hi - j) {
            lx_qsort_rec(base, lo, j - 1, sz, cmp);
            lo = j + 1;
        } else {
            if (j + 1 < hi) lx_qsort_rec(base, j + 1, hi, sz, cmp);
            if (j == 0) break;
            hi = j - 1;
        }
    }
}
EXP void qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *)) {
    if (!base || nmemb < 2 || size == 0 || !cmp) return;
    lx_qsort_rec((uint8_t *)base, 0, nmemb - 1, size, cmp);
}

static uint32_t g_rand_state = 123456789u;
EXP int rand(void) {
    g_rand_state = g_rand_state * 1103515245u + 12345u;
    return (int)((g_rand_state >> 16) & 0x7FFF);
}

/* ---------- Time & date ---------- */
struct lx_tm {
    int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst;
    int64_t tm_gmtoff;
    const char *tm_zone;
};

EXP int gettimeofday(void *tv, void *tz) {
    (void)tz;
    return (int)lx_ret(lx_sc2(NR_gettimeofday, (int64_t)(uintptr_t)tv, 0));
}
EXP int64_t time(int64_t *tloc) {
    int64_t tv[2] = { 0, 0 };
    lx_sc2(NR_gettimeofday, (int64_t)(uintptr_t)tv, 0);
    if (tloc) *tloc = tv[0];
    return tv[0];
}
EXP int clock_gettime(int clk_id, void *tp) {
    return (int)lx_ret(lx_sc2(NR_clock_gettime, clk_id, (int64_t)(uintptr_t)tp));
}
EXP int nanosleep(const void *req, void *rem) {
    return (int)lx_ret(lx_sc2(NR_nanosleep, (int64_t)(uintptr_t)req, (int64_t)(uintptr_t)rem));
}
EXP int pause(void) {
    int64_t ts[2] = { 1, 0 };
    lx_sc2(NR_nanosleep, (int64_t)(uintptr_t)ts, 0);
    *__errno_location() = 4; /* EINTR */
    return -1;
}

static int lx_is_leap(int y) { return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)); }

EXP struct lx_tm *localtime_r(const int64_t *timep, struct lx_tm *res) {
    if (!res) return NULL;
    int64_t t = timep ? *timep : 0;
    if (t < 0) t = 0;
    int64_t days = t / 86400;
    int64_t rem  = t % 86400;
    res->tm_hour = (int)(rem / 3600);
    res->tm_min  = (int)((rem % 3600) / 60);
    res->tm_sec  = (int)(rem % 60);
    res->tm_wday = (int)((days + 4) % 7);
    int y = 1970;
    for (;;) {
        int dy = lx_is_leap(y) ? 366 : 365;
        if (days < dy) break;
        days -= dy; y++;
    }
    res->tm_year = y - 1900;
    res->tm_yday = (int)days;
    static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    int m = 0;
    for (; m < 12; m++) {
        int dm = mdays[m] + (m == 1 && lx_is_leap(y) ? 1 : 0);
        if (days < dm) break;
        days -= dm;
    }
    res->tm_mon = m;
    res->tm_mday = (int)days + 1;
    res->tm_isdst = 0;
    res->tm_gmtoff = 0;
    res->tm_zone = "UTC";
    return res;
}

EXP int64_t mktime(struct lx_tm *tm) {
    if (!tm) return -1;
    int y = tm->tm_year + 1900;
    int64_t days = 0;
    for (int yr = 1970; yr < y; yr++) days += lx_is_leap(yr) ? 366 : 365;
    static const int mdays[12] = { 31,28,31,30,31,30,31,31,30,31,30,31 };
    for (int m = 0; m < tm->tm_mon && m < 12; m++) days += mdays[m] + (m == 1 && lx_is_leap(y) ? 1 : 0);
    days += tm->tm_mday - 1;
    return days * 86400 + tm->tm_hour * 3600 + tm->tm_min * 60 + tm->tm_sec;
}

EXP size_t strftime(char *s, size_t max, const char *fmt, const struct lx_tm *tm) {
    if (!s || !max || !fmt || !tm) return 0;
    size_t pos = 0;
    while (*fmt && pos + 1 < max) {
        if (*fmt != '%') { s[pos++] = *fmt++; continue; }
        fmt++;
        char tmp[32]; tmp[0] = 0;
        switch (*fmt++) {
            case 'Y': sprintf(tmp, "%04d", tm->tm_year + 1900); break;
            case 'm': sprintf(tmp, "%02d", tm->tm_mon + 1); break;
            case 'd': sprintf(tmp, "%02d", tm->tm_mday); break;
            case 'H': sprintf(tmp, "%02d", tm->tm_hour); break;
            case 'M': sprintf(tmp, "%02d", tm->tm_min); break;
            case 'S': sprintf(tmp, "%02d", tm->tm_sec); break;
            case 'F': sprintf(tmp, "%04d-%02d-%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday); break;
            case 'T': sprintf(tmp, "%02d:%02d:%02d", tm->tm_hour, tm->tm_min, tm->tm_sec); break;
            case '%': tmp[0] = '%'; tmp[1] = 0; break;
            default: tmp[0] = '?'; tmp[1] = 0; break;
        }
        for (int i = 0; tmp[i] && pos + 1 < max; i++) s[pos++] = tmp[i];
    }
    s[pos] = 0;
    return pos;
}
EXP size_t __strftime_l(char *s, size_t max, const char *fmt, const struct lx_tm *tm, void *loc) {
    (void)loc;
    return strftime(s, max, fmt, tm);
}
EXP size_t __wcsftime_l(int32_t *s, size_t max, const int32_t *fmt, const struct lx_tm *tm, void *loc) {
    (void)loc;
    if (!s || !max || !fmt || !tm) return 0;
    char cfmt[128], out[128];
    size_t i = 0;
    while (fmt[i] && i < sizeof(cfmt) - 1) { cfmt[i] = (char)fmt[i]; i++; }
    cfmt[i] = 0;
    size_t n = strftime(out, sizeof out, cfmt, tm);
    size_t k = 0;
    for (; k < n && k + 1 < max; k++) s[k] = (uint8_t)out[k];
    s[k] = 0;
    return k;
}

/* ---------- Environment variables ---------- */
static char *g_extra_env[64];
static int   g_extra_env_cnt = 0;

EXP char *getenv(const char *name) {
    if (!name || !name[0]) return NULL;
    size_t nl = strlen(name);
    for (int i = g_extra_env_cnt - 1; i >= 0; i--) {
        if (g_extra_env[i] && strncmp(g_extra_env[i], name, nl) == 0 && g_extra_env[i][nl] == '=')
            return g_extra_env[i] + nl + 1;
    }
    if (environ) {
        for (int i = 0; environ[i]; i++) {
            if (strncmp(environ[i], name, nl) == 0 && environ[i][nl] == '=')
                return environ[i] + nl + 1;
        }
    }
    return NULL;
}
EXP char *secure_getenv(const char *name) { return getenv(name); }
EXP int setenv(const char *name, const char *val, int overwrite) {
    if (!name || !name[0] || strchr(name, '=')) { *__errno_location() = 22; return -1; }
    if (!overwrite && getenv(name)) return 0;
    size_t nl = strlen(name), vl = val ? strlen(val) : 0;
    char *ent = (char *)malloc(nl + vl + 2);
    if (!ent) return -1;
    memcpy(ent, name, nl); ent[nl] = '=';
    if (val) memcpy(ent + nl + 1, val, vl);
    ent[nl + 1 + vl] = 0;
    for (int i = 0; i < g_extra_env_cnt; i++) {
        if (g_extra_env[i] && strncmp(g_extra_env[i], name, nl) == 0 && g_extra_env[i][nl] == '=') {
            free(g_extra_env[i]); g_extra_env[i] = ent; return 0;
        }
    }
    if (g_extra_env_cnt < 64) g_extra_env[g_extra_env_cnt++] = ent;
    return 0;
}
EXP int unsetenv(const char *name) {
    if (!name) return -1;
    size_t nl = strlen(name);
    for (int i = 0; i < g_extra_env_cnt; i++) {
        if (g_extra_env[i] && strncmp(g_extra_env[i], name, nl) == 0 && g_extra_env[i][nl] == '=') {
            free(g_extra_env[i]); g_extra_env[i] = NULL;
        }
    }
    return 0;
}

/* ---------- POSIX Files, FDs, Process, Signals, Random ---------- */
EXP int open(const char *p, int flags, ...) {
    int mode = 0644;
    if (flags & 0x40) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    return (int)lx_ret(lx_sc3(NR_open, (int64_t)(uintptr_t)p, flags, mode));
}
EXP int open64(const char *p, int flags, ...) {
    int mode = 0644;
    if (flags & 0x40) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    return (int)lx_ret(lx_sc3(NR_open, (int64_t)(uintptr_t)p, flags, mode));
}
EXP int openat64(int dfd, const char *p, int flags, ...) {
    int mode = 0644;
    if (flags & 0x40) { va_list ap; va_start(ap, flags); mode = va_arg(ap, int); va_end(ap); }
    return (int)lx_ret(lx_sc4(NR_openat, dfd, (int64_t)(uintptr_t)p, flags, mode));
}
EXP int close(int fd) { return (int)lx_ret(lx_sc1(NR_close, fd)); }
EXP lx_ssize_t read(int fd, void *buf, size_t cnt) { return lx_ret(lx_sc3(NR_read, fd, (int64_t)(uintptr_t)buf, (int64_t)cnt)); }
EXP lx_ssize_t write(int fd, const void *buf, size_t cnt) { return lx_ret(lx_sc3(NR_write, fd, (int64_t)(uintptr_t)buf, (int64_t)cnt)); }
EXP lx_ssize_t pread64(int fd, void *buf, size_t cnt, int64_t off) { return lx_ret(lx_sc4(NR_pread64, fd, (int64_t)(uintptr_t)buf, (int64_t)cnt, (int64_t)off)); }
EXP lx_ssize_t pwrite64(int fd, const void *buf, size_t cnt, int64_t off) { return lx_ret(lx_sc4(NR_pwrite64, fd, (int64_t)(uintptr_t)buf, (int64_t)cnt, (int64_t)off)); }
EXP lx_ssize_t readv(int fd, const void *iov, int iovcnt) { return lx_ret(lx_sc3(NR_readv, fd, (int64_t)(uintptr_t)iov, iovcnt)); }
EXP lx_ssize_t writev(int fd, const void *iov, int iovcnt) { return lx_ret(lx_sc3(NR_writev, fd, (int64_t)(uintptr_t)iov, iovcnt)); }
EXP lx_ssize_t preadv(int fd, const void *iov, int iovcnt, int64_t off) {
    struct { void *base; size_t len; } *v = (void *)iov;
    lx_ssize_t tot = 0;
    for (int i = 0; i < iovcnt; i++) {
        lx_ssize_t r = pread64(fd, v[i].base, v[i].len, off + tot);
        if (r < 0) return tot ? tot : r;
        tot += r; if ((size_t)r < v[i].len) break;
    }
    return tot;
}
EXP lx_ssize_t pwritev(int fd, const void *iov, int iovcnt, int64_t off) {
    struct { void *base; size_t len; } *v = (void *)iov;
    lx_ssize_t tot = 0;
    for (int i = 0; i < iovcnt; i++) {
        lx_ssize_t r = pwrite64(fd, v[i].base, v[i].len, off + tot);
        if (r < 0) return tot ? tot : r;
        tot += r; if ((size_t)r < v[i].len) break;
    }
    return tot;
}
EXP int64_t lseek64(int fd, int64_t off, int w) { return lx_ret(lx_sc3(NR_lseek, fd, (int64_t)off, w)); }
EXP int fsync(int fd) { return (int)lx_ret(lx_sc1(NR_fsync, fd)); }
EXP int fdatasync(int fd) { return (int)lx_ret(lx_sc1(NR_fdatasync, fd)); }
EXP int ftruncate64(int fd, int64_t len) { return (int)lx_ret(lx_sc2(NR_ftruncate, fd, (int64_t)len)); }
EXP int posix_fallocate64(int fd, int64_t off, int64_t len) {
    int64_t r = lx_sc4(NR_fallocate, fd, 0, (int64_t)off, (int64_t)len);
    return (r < 0) ? (int)(-r) : 0;
}
EXP int flock(int fd, int op) { return (int)lx_ret(lx_sc2(NR_flock, fd, op)); }
EXP int ioctl(int fd, uint64_t req, ...) {
    va_list ap; va_start(ap, req); int64_t a = va_arg(ap, int64_t); va_end(ap);
    return (int)lx_ret(lx_sc3(NR_ioctl, fd, (int64_t)req, a));
}
EXP int fcntl(int fd, int cmd, ...) {
    va_list ap; va_start(ap, cmd); int64_t a = va_arg(ap, int64_t); va_end(ap);
    return (int)lx_ret(lx_sc3(NR_fcntl, fd, cmd, a));
}
EXP int fcntl64(int fd, int cmd, ...) {
    va_list ap; va_start(ap, cmd); int64_t a = va_arg(ap, int64_t); va_end(ap);
    return (int)lx_ret(lx_sc3(NR_fcntl, fd, cmd, a));
}
EXP int dup2(int o, int n) { return (int)lx_ret(lx_sc2(NR_dup2, o, n)); }
EXP int pipe2(int fds[2], int flags) { return (int)lx_ret(lx_sc2(NR_pipe2, (int64_t)(uintptr_t)fds, flags)); }
EXP int isatty(int fd) { return (fd >= 0 && fd <= 2) ? 1 : 0; }
EXP int access(const char *p, int m) { return (int)lx_ret(lx_sc2(NR_access, (int64_t)(uintptr_t)p, m)); }
EXP int chmod(const char *p, uint32_t m) { return (int)lx_ret(lx_sc2(NR_chmod, (int64_t)(uintptr_t)p, m)); }
EXP int fchmod(int fd, uint32_t m) { return (int)lx_ret(lx_sc2(NR_fchmod, fd, m)); }
EXP int chown(const char *p, uint32_t u, uint32_t g) { return (int)lx_ret(lx_sc3(NR_chown, (int64_t)(uintptr_t)p, u, g)); }
EXP int fchown(int fd, uint32_t u, uint32_t g) { return (int)lx_ret(lx_sc3(NR_fchown, fd, u, g)); }
EXP int lchown(const char *p, uint32_t u, uint32_t g) { return (int)lx_ret(lx_sc3(NR_lchown, (int64_t)(uintptr_t)p, u, g)); }
EXP int mkdir(const char *p, uint32_t m) { return (int)lx_ret(lx_sc2(NR_mkdir, (int64_t)(uintptr_t)p, m)); }
EXP int rmdir(const char *p) { return (int)lx_ret(lx_sc1(NR_rmdir, (int64_t)(uintptr_t)p)); }
EXP int unlink(const char *p) { return (int)lx_ret(lx_sc1(NR_unlink, (int64_t)(uintptr_t)p)); }
EXP int unlinkat(int dfd, const char *p, int fl) { return (int)lx_ret(lx_sc3(NR_unlinkat, dfd, (int64_t)(uintptr_t)p, fl)); }
EXP int rename(const char *o, const char *n) { return (int)lx_ret(lx_sc2(NR_rename, (int64_t)(uintptr_t)o, (int64_t)(uintptr_t)n)); }
EXP int linkat(int d1, const char *o, int d2, const char *n, int fl) { (void)d1; (void)o; (void)d2; (void)n; (void)fl; *__errno_location() = 38; return -1; }
EXP int symlink(const char *t, const char *l) { (void)t; (void)l; *__errno_location() = 38; return -1; }
EXP lx_ssize_t readlink(const char *p, char *b, size_t sz) { return lx_ret(lx_sc3(NR_readlink, (int64_t)(uintptr_t)p, (int64_t)(uintptr_t)b, (int64_t)sz)); }
EXP char *getcwd(char *buf, size_t sz) {
    char *out = buf ? buf : (char *)malloc(sz ? sz : 256);
    if (!out) return NULL;
    int64_t r = lx_ret(lx_sc2(NR_getcwd, (int64_t)(uintptr_t)out, (int64_t)(sz ? sz : 256)));
    if (r < 0) { if (!buf) free(out); return NULL; }
    return out;
}
EXP char *realpath(const char *path, char *resolved) {
    if (!path) { *__errno_location() = 22; return NULL; }
    char *out = resolved ? resolved : (char *)malloc(256);
    if (!out) return NULL;
    if (path[0] == '/') {
        size_t n = strlen(path); if (n > 255) n = 255;
        memcpy(out, path, n); out[n] = 0;
    } else {
        char cwd[128];
        if (!getcwd(cwd, sizeof cwd)) { cwd[0] = '/'; cwd[1] = 0; }
        sprintf(out, "%s%s%s", cwd, (cwd[strlen(cwd) - 1] == '/') ? "" : "/", path);
    }
    return out;
}
EXP int chdir(const char *p) { return (int)lx_ret(lx_sc1(NR_chdir, (int64_t)(uintptr_t)p)); }
EXP int chroot(const char *p) { (void)p; *__errno_location() = 1; return -1; }
EXP int mkfifo(const char *p, uint32_t m) { (void)p; (void)m; *__errno_location() = 38; return -1; }
EXP int utimes(const char *p, const void *tv) { (void)p; (void)tv; return 0; }
EXP int futimens(int fd, const void *ts) { (void)fd; (void)ts; return 0; }
EXP lx_ssize_t sendfile64(int out_fd, int in_fd, int64_t *off, size_t cnt) {
    uint8_t buf[1024]; size_t done = 0;
    while (done < cnt) {
        size_t ch = cnt - done; if (ch > sizeof buf) ch = sizeof buf;
        lx_ssize_t r = off ? pread64(in_fd, buf, ch, *off) : read(in_fd, buf, ch);
        if (r <= 0) break;
        if (off) *off += r;
        lx_ssize_t w = write(out_fd, buf, (size_t)r);
        if (w <= 0) break;
        done += (size_t)w;
    }
    return (lx_ssize_t)done;
}
EXP lx_ssize_t splice(int fd_in, int64_t *off_in, int fd_out, int64_t *off_out, size_t len, unsigned int fl) {
    (void)off_out; (void)fl;
    return sendfile64(fd_out, fd_in, off_in, len);
}
EXP lx_ssize_t copy_file_range(int fd_in, int64_t *off_in, int fd_out, int64_t *off_out, size_t len, unsigned int fl) {
    (void)off_out; (void)fl;
    return sendfile64(fd_out, fd_in, off_in, len);
}

EXP int uname(void *buf) { return (int)lx_ret(lx_sc1(NR_uname, (int64_t)(uintptr_t)buf)); }
EXP int prctl(int opt, ...) {
    va_list ap; va_start(ap, opt);
    int64_t a2 = va_arg(ap, int64_t), a3 = va_arg(ap, int64_t), a4 = va_arg(ap, int64_t), a5 = va_arg(ap, int64_t);
    va_end(ap);
    return (int)lx_ret(lx_sc5(NR_prctl, opt, a2, a3, a4, a5));
}
EXP int64_t sysconf(int name) {
    switch (name) {
        case 30: return 4096;  /* _SC_PAGESIZE */
        case 83: case 84: return 1; /* _SC_NPROCESSORS_CONF / _ONLN */
        case 4:  return 64;    /* _SC_OPEN_MAX */
        case 2:  return 100;   /* _SC_CLK_TCK */
        default: return -1;
    }
}
EXP int get_nprocs(void) { return 1; }
EXP int getpid(void) { return (int)lx_sc0(NR_getpid); }
EXP int getppid(void) { return (int)lx_sc0(NR_getppid); }
EXP uint32_t getuid(void) { return (uint32_t)lx_sc0(NR_getuid); }
EXP uint32_t geteuid(void) { return (uint32_t)lx_sc0(NR_geteuid); }
EXP int setuid(uint32_t u) { (void)u; return 0; }
EXP int setgid(uint32_t g) { (void)g; return 0; }
EXP int setgroups(size_t n, const uint32_t *list) { (void)n; (void)list; return 0; }
EXP int setpgid(int pid, int pgid) { return (int)lx_ret(lx_sc2(NR_setpgid, pid, pgid)); }
EXP int getpwuid_r(uint32_t uid, void *pwd_p, char *buf, size_t buflen, void **res) {
    struct lx_passwd { char *name, *pw; uint32_t uid, gid; char *gecos, *dir, *shell; } *pw = (void *)pwd_p;
    if (!pw || !buf || buflen < 32) { if (res) *res = NULL; return 34; }
    strcpy_s:;
    memcpy(buf, "root\0x\0/home\0/bin/sh\0", 21);
    pw->name = buf; pw->pw = buf + 5; pw->uid = uid; pw->gid = 0;
    pw->gecos = buf; pw->dir = buf + 7; pw->shell = buf + 13;
    if (res) *res = pw;
    (void)&&strcpy_s;
    return 0;
}
EXP lx_ssize_t getrandom(void *buf, size_t len, unsigned int flags) {
    return lx_ret(lx_sc3(NR_getrandom, (int64_t)(uintptr_t)buf, (int64_t)len, flags));
}
EXP int getentropy(void *buf, size_t len) {
    if (len > 256) { *__errno_location() = 5; return -1; }
    return (getrandom(buf, len, 0) == (lx_ssize_t)len) ? 0 : -1;
}
EXP int kill(int pid, int sig) { return (int)lx_ret(lx_sc2(NR_kill, pid, sig)); }
EXP int fork(void) { *__errno_location() = 38; return -1; }
EXP int execvp(const char *f, char *const argv[]) { (void)f; (void)argv; *__errno_location() = 38; return -1; }
EXP int waitpid(int pid, int *st, int opt) { (void)pid; (void)st; (void)opt; *__errno_location() = 10; return -1; }
EXP int waitid(int idtype, uint32_t id, void *infop, int opt) { (void)idtype; (void)id; (void)infop; (void)opt; *__errno_location() = 10; return -1; }
EXP int posix_spawn_file_actions_init(void *a) { (void)a; return 0; }
EXP int posix_spawn_file_actions_destroy(void *a) { (void)a; return 0; }
EXP int posix_spawn_file_actions_adddup2(void *a, int f, int n) { (void)a; (void)f; (void)n; return 0; }
EXP int posix_spawnattr_init(void *a) { (void)a; return 0; }
EXP int posix_spawnattr_destroy(void *a) { (void)a; return 0; }
EXP int posix_spawnattr_setflags(void *a, short f) { (void)a; (void)f; return 0; }
EXP int posix_spawnattr_setpgroup(void *a, int p) { (void)a; (void)p; return 0; }
EXP int posix_spawnattr_setsigdefault(void *a, const void *s) { (void)a; (void)s; return 0; }
EXP int posix_spawnp(int *pid, const char *f, const void *fa, const void *at, char *const av[], char *const ev[]) {
    (void)pid; (void)f; (void)fa; (void)at; (void)av; (void)ev; return 38;
}
EXP int sigaction(int sig, const void *act, void *old) {
    return (int)lx_ret(lx_sc4(NR_rt_sigaction, sig, (int64_t)(uintptr_t)act, (int64_t)(uintptr_t)old, 8));
}
EXP int sigemptyset(void *set) { if (set) memset(set, 0, 128); return 0; }
EXP int sigaddset(void *set, int sig) { (void)set; (void)sig; return 0; }
EXP int sigaltstack(const void *ss, void *old) { return (int)lx_ret(lx_sc2(NR_sigaltstack, (int64_t)(uintptr_t)ss, (int64_t)(uintptr_t)old)); }
EXP void *signal(int sig, void *handler) { (void)sig; (void)handler; return NULL; }
EXP int sched_getaffinity(int pid, size_t sz, void *mask) {
    return (int)lx_ret(lx_sc3(NR_sched_getaff, pid, (int64_t)sz, (int64_t)(uintptr_t)mask));
}
EXP int sched_yield(void) { return (int)lx_ret(lx_sc0(NR_sched_yield)); }

/* ---------- BSD Sockets, poll/select, getaddrinfo, inet_pton ---------- */
EXP int socket(int dom, int type, int proto) { return (int)lx_ret(lx_sc3(NR_socket, dom, type, proto)); }
EXP int socketpair(int dom, int type, int proto, int sv[2]) { return (int)lx_ret(lx_sc4(NR_socketpair, dom, type, proto, (int64_t)(uintptr_t)sv)); }
EXP int bind(int fd, const void *sa, uint32_t slen) { return (int)lx_ret(lx_sc3(NR_bind, fd, (int64_t)(uintptr_t)sa, slen)); }
EXP int listen(int fd, int backlog) { return (int)lx_ret(lx_sc2(NR_listen, fd, backlog)); }
EXP int accept(int fd, void *sa, uint32_t *slen) { return (int)lx_ret(lx_sc3(NR_accept, fd, (int64_t)(uintptr_t)sa, (int64_t)(uintptr_t)slen)); }
EXP int accept4(int fd, void *sa, uint32_t *slen, int fl) { return (int)lx_ret(lx_sc4(NR_accept4, fd, (int64_t)(uintptr_t)sa, (int64_t)(uintptr_t)slen, fl)); }
EXP int connect(int fd, const void *sa, uint32_t slen) { return (int)lx_ret(lx_sc3(NR_connect, fd, (int64_t)(uintptr_t)sa, slen)); }
EXP int shutdown(int fd, int how) { return (int)lx_ret(lx_sc2(NR_shutdown, fd, how)); }
EXP lx_ssize_t sendto(int fd, const void *b, size_t l, int fl, const void *sa, uint32_t sl) {
    return lx_ret(lx_sc6(NR_sendto, fd, (int64_t)(uintptr_t)b, (int64_t)l, fl, (int64_t)(uintptr_t)sa, sl));
}
EXP lx_ssize_t send(int fd, const void *b, size_t l, int fl) { return sendto(fd, b, l, fl, NULL, 0); }
EXP lx_ssize_t sendmsg(int fd, const void *msg, int fl) { return lx_ret(lx_sc3(NR_sendmsg, fd, (int64_t)(uintptr_t)msg, fl)); }
EXP lx_ssize_t recvfrom(int fd, void *b, size_t l, int fl, void *sa, uint32_t *sl) {
    return lx_ret(lx_sc6(NR_recvfrom, fd, (int64_t)(uintptr_t)b, (int64_t)l, fl, (int64_t)(uintptr_t)sa, (int64_t)(uintptr_t)sl));
}
EXP lx_ssize_t recv(int fd, void *b, size_t l, int fl) { return recvfrom(fd, b, l, fl, NULL, NULL); }
EXP lx_ssize_t recvmsg(int fd, void *msg, int fl) { return lx_ret(lx_sc3(NR_recvmsg, fd, (int64_t)(uintptr_t)msg, fl)); }
EXP int recvmmsg(int fd, void *msgvec, unsigned int vlen, int flags, void *timeout) {
    (void)timeout;
    if (!msgvec || vlen == 0) return 0;
    /* struct mmsghdr = { struct msghdr msg_hdr (56 bytes); unsigned int msg_len (4); pad (4); } = 64 bytes */
    uint8_t *p = (uint8_t *)msgvec;
    int got = 0;
    for (unsigned int i = 0; i < vlen; i++) {
        lx_ssize_t r = recvmsg(fd, p + i * 64, flags | (i > 0 ? 0x40 : 0));
        if (r < 0) { if (got == 0) return -1; break; }
        *(uint32_t *)(p + i * 64 + 56) = (uint32_t)r;
        got++;
    }
    return got;
}
EXP int getsockname(int fd, void *sa, uint32_t *sl) { return (int)lx_ret(lx_sc3(NR_getsockname, fd, (int64_t)(uintptr_t)sa, (int64_t)(uintptr_t)sl)); }
EXP int getpeername(int fd, void *sa, uint32_t *sl) { return (int)lx_ret(lx_sc3(NR_getpeername, fd, (int64_t)(uintptr_t)sa, (int64_t)(uintptr_t)sl)); }
EXP int getsockopt(int fd, int lvl, int opt, void *v, uint32_t *l) { return (int)lx_ret(lx_sc5(NR_getsockopt, fd, lvl, opt, (int64_t)(uintptr_t)v, (int64_t)(uintptr_t)l)); }
EXP int setsockopt(int fd, int lvl, int opt, const void *v, uint32_t l) { return (int)lx_ret(lx_sc5(NR_setsockopt, fd, lvl, opt, (int64_t)(uintptr_t)v, l)); }
EXP int poll(void *fds, uint64_t nfds, int timeout) { return (int)lx_ret(lx_sc3(NR_poll, (int64_t)(uintptr_t)fds, (int64_t)nfds, timeout)); }
EXP int select(int nfds, void *rf, void *wf, void *ef, void *tv) {
    return (int)lx_ret(lx_sc5(NR_select, nfds, (int64_t)(uintptr_t)rf, (int64_t)(uintptr_t)wf, (int64_t)(uintptr_t)ef, (int64_t)(uintptr_t)tv));
}
EXP int64_t __fdelt_chk(int64_t d) { return d / 64; }

EXP int inet_pton(int af, const char *src, void *dst) {
    if (af != 2 || !src || !dst) return 0; /* AF_INET */
    uint8_t out[4];
    const char *p = src;
    for (int i = 0; i < 4; i++) {
        if (*p < '0' || *p > '9') return 0;
        int v = 0;
        while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); if (v > 255) return 0; }
        out[i] = (uint8_t)v;
        if (i < 3) { if (*p != '.') return 0; p++; }
    }
    if (*p != 0) return 0;
    memcpy(dst, out, 4);
    return 1;
}

struct lx_addrinfo {
    int ai_flags, ai_family, ai_socktype, ai_protocol;
    uint32_t ai_addrlen;
    void *ai_addr;
    char *ai_canonname;
    struct lx_addrinfo *ai_next;
};

EXP int getaddrinfo(const char *node, const char *service, const struct lx_addrinfo *hints, struct lx_addrinfo **res) {
    if (!res) return -1;
    *res = NULL;
    uint8_t ip[4] = { 0, 0, 0, 0 };
    if (!node || !node[0] || strcmp(node, "0.0.0.0") == 0 || strcmp(node, "*") == 0) {
        ip[0] = ip[1] = ip[2] = ip[3] = 0;
    } else if (strcmp(node, "localhost") == 0 || strcmp(node, "127.0.0.1") == 0) {
        ip[0] = 127; ip[1] = 0; ip[2] = 0; ip[3] = 1;
    } else if (!inet_pton(2, node, ip)) {
        return -2; /* EAI_NONAME */
    }
    uint16_t port = 0;
    if (service && service[0]) port = (uint16_t)strtol(service, NULL, 10);
    struct lx_addrinfo *ai = (struct lx_addrinfo *)calloc(1, sizeof(struct lx_addrinfo) + 16);
    if (!ai) return -10;
    uint8_t *sa = (uint8_t *)(ai + 1);
    sa[0] = 2; sa[1] = 0; /* AF_INET */
    sa[2] = (uint8_t)(port >> 8); sa[3] = (uint8_t)(port & 0xFF);
    memcpy(sa + 4, ip, 4);
    ai->ai_family = 2;
    ai->ai_socktype = (hints && hints->ai_socktype) ? hints->ai_socktype : 2;
    ai->ai_protocol = hints ? hints->ai_protocol : 0;
    ai->ai_addrlen = 16;
    ai->ai_addr = sa;
    *res = ai;
    return 0;
}
EXP void freeaddrinfo(struct lx_addrinfo *res) {
    while (res) { struct lx_addrinfo *nx = res->ai_next; free(res); res = nx; }
}
EXP const char *gai_strerror(int code) { return (code == 0) ? "Success" : "Name resolution error"; }
EXP int __res_init(void) { return 0; }
