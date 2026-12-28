/* apps/lx_rt_stdio.h - Ring 3 FILE*, vsnprintf/fprintf/sscanf, dirent64, and glibc *stat64 */
#ifndef LX_RT_STDIO_H
#define LX_RT_STDIO_H

#include "lx_rt_sys.h"

typedef struct lx_FILE {
    int fd;
    int err;
    int eof;
    int flags;
    volatile int lock;
} lx_FILE;

static lx_FILE g_lx_stdin  = { 0, 0, 0, 1, 0 };
static lx_FILE g_lx_stdout = { 1, 0, 0, 2, 0 };
static lx_FILE g_lx_stderr = { 2, 0, 0, 2, 0 };

EXP lx_FILE *stdin  = &g_lx_stdin;
EXP lx_FILE *stdout = &g_lx_stdout;
EXP lx_FILE *stderr = &g_lx_stderr;

static int lx_mode_to_oflags(const char *m) {
    if (!m || !m[0]) return 0;
    int plus = 0;
    for (int i = 0; m[i]; i++) if (m[i] == '+') plus = 1;
    if (m[0] == 'r') return plus ? 2 : 0;              /* O_RDWR : O_RDONLY */
    if (m[0] == 'w') return (plus ? 2 : 1) | 0x40 | 0x200; /* O_CREAT | O_TRUNC */
    if (m[0] == 'a') return (plus ? 2 : 1) | 0x40 | 0x400; /* O_CREAT | O_APPEND */
    return 0;
}

EXP lx_FILE *fopen64(const char *path, const char *mode) {
    if (!path || !mode) { *__errno_location() = 22; return NULL; }
    int of = lx_mode_to_oflags(mode);
    int64_t fd = lx_ret(lx_sc3(NR_open, (int64_t)(uintptr_t)path, of, 0644));
    if (fd < 0) return NULL;
    lx_FILE *f = (lx_FILE *)calloc(1, sizeof(lx_FILE));
    if (!f) { lx_sc1(NR_close, fd); *__errno_location() = 12; return NULL; }
    f->fd = (int)fd;
    return f;
}

EXP int fclose(lx_FILE *f) {
    if (!f) return -1;
    int fd = f->fd;
    int is_std = (f == &g_lx_stdin || f == &g_lx_stdout || f == &g_lx_stderr);
    int64_t r = (fd >= 0) ? lx_ret(lx_sc1(NR_close, fd)) : 0;
    if (!is_std) free(f);
    return (int)r;
}

EXP size_t fread(void *ptr, size_t size, size_t nmemb, lx_FILE *f) {
    if (!f || !ptr || size == 0 || nmemb == 0) return 0;
    size_t want = size * nmemb;
    size_t done = 0;
    uint8_t *dst = (uint8_t *)ptr;
    while (done < want) {
        int64_t r = lx_sc3(NR_read, f->fd, (int64_t)(uintptr_t)(dst + done), (int64_t)(want - done));
        if (r < 0) { f->err = 1; *__errno_location() = (int)(-r); break; }
        if (r == 0) { f->eof = 1; break; }
        done += (size_t)r;
    }
    return done / size;
}

EXP size_t fwrite(const void *ptr, size_t size, size_t nmemb, lx_FILE *f) {
    if (!f || !ptr || size == 0 || nmemb == 0) return 0;
    size_t want = size * nmemb;
    size_t done = 0;
    const uint8_t *src = (const uint8_t *)ptr;
    while (done < want) {
        int64_t r = lx_sc3(NR_write, f->fd, (int64_t)(uintptr_t)(src + done), (int64_t)(want - done));
        if (r < 0) { f->err = 1; *__errno_location() = (int)(-r); break; }
        if (r == 0) break;
        done += (size_t)r;
    }
    return done / size;
}

EXP int fseeko64(lx_FILE *f, int64_t off, int whence) {
    if (!f) return -1;
    int64_t r = lx_ret(lx_sc3(NR_lseek, f->fd, (int64_t)off, whence));
    if (r < 0) return -1;
    f->eof = 0;
    return 0;
}

EXP int64_t ftello64(lx_FILE *f) {
    if (!f) return -1;
    return (int64_t)lx_ret(lx_sc3(NR_lseek, f->fd, 0, 1));
}

EXP int fflush(lx_FILE *f) { (void)f; return 0; }
EXP int ferror(lx_FILE *f) { return f ? f->err : 0; }
EXP int fileno(lx_FILE *f) { return f ? f->fd : -1; }

EXP int fputc(int c, lx_FILE *f) {
    uint8_t ch = (uint8_t)c;
    return (fwrite(&ch, 1, 1, f) == 1) ? (int)ch : -1;
}

EXP int fputs(const char *s, lx_FILE *f) {
    if (!s || !f) return -1;
    size_t n = 0;
    while (s[n]) n++;
    return (fwrite(s, 1, n, f) == n) ? 0 : -1;
}

/* ---------- Complete vsnprintf / sprintf / fprintf ---------- */
struct lx_fmt_out {
    char *buf;
    size_t cap;
    size_t pos;
};

static inline void lx_fo_putc(struct lx_fmt_out *o, char c) {
    if (o->buf && o->pos + 1 < o->cap) o->buf[o->pos] = c;
    o->pos++;
}

static void lx_fo_pad(struct lx_fmt_out *o, char c, int n) {
    while (n-- > 0) lx_fo_putc(o, c);
}

static void lx_fo_uint(struct lx_fmt_out *o, uint64_t v, int base, int upper, int neg, int plus, int space, int alt, int left, int zero, int width, int prec) {
    const char *digs = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    char tmp[64];
    int len = 0;
    if (v == 0) {
        if (prec != 0) tmp[len++] = '0';
    } else {
        while (v > 0 && len < 63) { tmp[len++] = digs[v % (uint64_t)base]; v /= (uint64_t)base; }
    }
    int zpad = (prec > len) ? (prec - len) : 0;
    const char *pfx = "";
    int pfx_len = 0;
    if (neg) { pfx = "-"; pfx_len = 1; }
    else if (plus) { pfx = "+"; pfx_len = 1; }
    else if (space) { pfx = " "; pfx_len = 1; }
    else if (alt && base == 16) { pfx = upper ? "0X" : "0x"; pfx_len = 2; }

    int total = pfx_len + zpad + len;
    int pad = (width > total) ? (width - total) : 0;
    if (!left && (!zero || prec >= 0)) lx_fo_pad(o, ' ', pad);
    for (int i = 0; i < pfx_len; i++) lx_fo_putc(o, pfx[i]);
    if (!left && zero && prec < 0) lx_fo_pad(o, '0', pad);
    lx_fo_pad(o, '0', zpad);
    for (int i = len - 1; i >= 0; i--) lx_fo_putc(o, tmp[i]);
    if (left) lx_fo_pad(o, ' ', pad);
}

static void lx_fo_float(struct lx_fmt_out *o, double v, char spec, int left, int zero, int width, int prec) {
    if (v != v) {
        const char *s = "nan";
        for (int i = 0; s[i]; i++) lx_fo_putc(o, s[i]);
        return;
    }
    int neg = 0;
    if (v < 0.0) { neg = 1; v = -v; }
    if (v > 1e18) {
        if (neg) lx_fo_putc(o, '-');
        const char *s = "inf";
        for (int i = 0; s[i]; i++) lx_fo_putc(o, s[i]);
        return;
    }
    if (prec < 0) prec = 6;
    if (prec > 9) prec = 9;
    double scale = 1.0;
    for (int i = 0; i < prec; i++) scale *= 10.0;
    uint64_t scaled = (uint64_t)(v * scale + 0.5);
    uint64_t sc_int = (uint64_t)scale;
    uint64_t ip = scaled / sc_int;
    uint64_t fp = scaled % sc_int;

    char num[96];
    int np = 0;
    if (neg) num[np++] = '-';
    char ib[32]; int il = 0;
    if (ip == 0) ib[il++] = '0';
    else while (ip > 0 && il < 31) { ib[il++] = (char)('0' + (ip % 10)); ip /= 10; }
    for (int i = il - 1; i >= 0; i--) num[np++] = ib[i];
    if (prec > 0) {
        num[np++] = '.';
        char fb[16];
        for (int i = prec - 1; i >= 0; i--) { fb[i] = (char)('0' + (fp % 10)); fp /= 10; }
        int fl = prec;
        if (spec == 'g' || spec == 'G') {
            while (fl > 0 && fb[fl - 1] == '0') fl--;
            if (fl == 0) np--; /* remove trailing '.' */
        }
        for (int i = 0; i < fl; i++) num[np++] = fb[i];
    }
    int pad = (width > np) ? (width - np) : 0;
    if (!left) lx_fo_pad(o, zero ? '0' : ' ', pad);
    for (int i = 0; i < np; i++) lx_fo_putc(o, num[i]);
    if (left) lx_fo_pad(o, ' ', pad);
}

EXP int vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    struct lx_fmt_out o = { buf, cap, 0 };
    if (!fmt) { if (buf && cap) buf[0] = 0; return 0; }
    while (*fmt) {
        if (*fmt != '%') { lx_fo_putc(&o, *fmt++); continue; }
        fmt++;
        if (*fmt == '%') { lx_fo_putc(&o, '%'); fmt++; continue; }
        int left = 0, plus = 0, space = 0, alt = 0, zero = 0;
        for (;;) {
            if (*fmt == '-') left = 1;
            else if (*fmt == '+') plus = 1;
            else if (*fmt == ' ') space = 1;
            else if (*fmt == '#') alt = 1;
            else if (*fmt == '0') zero = 1;
            else break;
            fmt++;
        }
        int width = 0;
        if (*fmt == '*') { width = va_arg(ap, int); fmt++; if (width < 0) { left = 1; width = -width; } }
        else while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt++ - '0'); }
        int prec = -1;
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            else while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt++ - '0'); }
        }
        int lmod = 0; /* 0=int, 1=int64_t, 2=ll, 3=size_t/ptrdiff, -1=short, -2=char */
        if (*fmt == 'l') { fmt++; lmod = 1; if (*fmt == 'l') { fmt++; lmod = 2; } }
        else if (*fmt == 'z' || *fmt == 't' || *fmt == 'j') { fmt++; lmod = 3; }
        else if (*fmt == 'h') { fmt++; lmod = -1; if (*fmt == 'h') { fmt++; lmod = -2; } }
        else if (*fmt == 'L') { fmt++; }

        char sp = *fmt++;
        if (!sp) break;
        switch (sp) {
            case 's': {
                const char *s = va_arg(ap, const char *);
                if (!s) s = "(null)";
                int len = 0;
                while (s[len] && (prec < 0 || len < prec)) len++;
                int pad = (width > len) ? (width - len) : 0;
                if (!left) lx_fo_pad(&o, ' ', pad);
                for (int i = 0; i < len; i++) lx_fo_putc(&o, s[i]);
                if (left) lx_fo_pad(&o, ' ', pad);
                break;
            }
            case 'c': {
                char c = (char)va_arg(ap, int);
                int pad = (width > 1) ? (width - 1) : 0;
                if (!left) lx_fo_pad(&o, ' ', pad);
                lx_fo_putc(&o, c);
                if (left) lx_fo_pad(&o, ' ', pad);
                break;
            }
            case 'd': case 'i': {
                int64_t v = (lmod >= 1) ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int);
                if (lmod == -1) v = (int16_t)v;
                else if (lmod == -2) v = (int8_t)v;
                uint64_t uv = (v < 0) ? (uint64_t)(-(v + 1)) + 1ULL : (uint64_t)v;
                lx_fo_uint(&o, uv, 10, 0, v < 0, plus, space, 0, left, zero, width, prec);
                break;
            }
            case 'u': case 'x': case 'X': case 'o': {
                uint64_t v = (lmod >= 1) ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
                if (lmod == -1) v = (uint16_t)v;
                else if (lmod == -2) v = (uint8_t)v;
                int base = (sp == 'u') ? 10 : (sp == 'o') ? 8 : 16;
                lx_fo_uint(&o, v, base, sp == 'X', 0, 0, 0, alt, left, zero, width, prec);
                break;
            }
            case 'p': {
                uint64_t v = (uint64_t)(uintptr_t)va_arg(ap, void *);
                lx_fo_uint(&o, v, 16, 0, 0, 0, 0, 1, left, zero, width, prec);
                break;
            }
            case 'f': case 'F': case 'g': case 'G': case 'e': case 'E': {
                double v = va_arg(ap, double);
                lx_fo_float(&o, v, sp, left, zero, width, prec);
                break;
            }
            case 'n': {
                int *np = va_arg(ap, int *);
                if (np) *np = (int)o.pos;
                break;
            }
            default:
                lx_fo_putc(&o, '%');
                lx_fo_putc(&o, sp);
                break;
        }
    }
    if (buf && cap > 0) buf[(o.pos < cap) ? o.pos : (cap - 1)] = 0;
    return (int)o.pos;
}

EXP int __vsnprintf_chk(char *s, size_t maxlen, int flag, size_t slen, const char *fmt, va_list ap) {
    (void)flag; (void)slen;
    return vsnprintf(s, maxlen, fmt, ap);
}

EXP int sprintf(char *buf, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, 65536, fmt, ap);
    va_end(ap);
    return r;
}

EXP int __sprintf_chk(char *buf, int flag, size_t slen, const char *fmt, ...) {
    (void)flag;
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, slen ? slen : 65536, fmt, ap);
    va_end(ap);
    return r;
}

EXP int fprintf(lx_FILE *f, const char *fmt, ...) {
    char stack_buf[1024];
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(stack_buf, sizeof stack_buf, fmt, ap);
    va_end(ap);
    if (n < 0) { va_end(ap2); return -1; }
    if ((size_t)n < sizeof stack_buf) {
        va_end(ap2);
        fwrite(stack_buf, 1, (size_t)n, f);
        return n;
    }
    char *dyn = (char *)malloc((size_t)n + 1);
    if (!dyn) { va_end(ap2); return -1; }
    vsnprintf(dyn, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    fwrite(dyn, 1, (size_t)n, f);
    free(dyn);
    return n;
}

/* Minimal __isoc99_sscanf supporting %d, %i, %u, %x, %ld, %lld, %s, %c, %f, %lf, width & %* */
EXP int __isoc99_sscanf(const char *str, const char *fmt, ...) {
    if (!str || !fmt) return 0;
    va_list ap;
    va_start(ap, fmt);
    int assigned = 0;
    const char *s = str, *f = fmt;
    while (*f) {
        if (*f == ' ' || *f == '\t' || *f == '\n' || *f == '\r') {
            while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
            f++;
            continue;
        }
        if (*f != '%') {
            if (*s != *f) break;
            s++; f++;
            continue;
        }
        f++;
        if (*f == '%') { if (*s != '%') break; s++; f++; continue; }
        int suppress = 0;
        if (*f == '*') { suppress = 1; f++; }
        int width = 0;
        while (*f >= '0' && *f <= '9') { width = width * 10 + (*f++ - '0'); }
        int lmod = 0;
        if (*f == 'l') { f++; lmod = 1; if (*f == 'l') { f++; lmod = 2; } }
        else if (*f == 'h') { f++; lmod = -1; if (*f == 'h') { f++; lmod = -2; } }
        char sp = *f++;
        if (!sp) break;
        if (sp == 'c') {
            if (!*s) break;
            if (!suppress) { *va_arg(ap, char *) = *s; assigned++; }
            s++;
            continue;
        }
        while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
        if (!*s && sp != 'n') break;
        if (sp == 's') {
            char *dst = suppress ? NULL : va_arg(ap, char *);
            int k = 0;
            while (*s && *s != ' ' && *s != '\t' && *s != '\n' && *s != '\r' && (!width || k < width)) {
                if (dst) dst[k] = *s;
                s++; k++;
            }
            if (k == 0) break;
            if (dst) { dst[k] = 0; assigned++; }
        } else if (sp == 'd' || sp == 'i' || sp == 'u' || sp == 'x' || sp == 'X') {
            int neg = 0, base = (sp == 'x' || sp == 'X') ? 16 : 10;
            int k = 0;
            if (*s == '-' || *s == '+') { neg = (*s == '-'); s++; k++; }
            if ((sp == 'i' || sp == 'x' || sp == 'X') && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
                base = 16; s += 2; k += 2;
            }
            uint64_t v = 0; int got = 0;
            while (*s && (!width || k < width)) {
                int d = -1;
                if (*s >= '0' && *s <= '9') d = *s - '0';
                else if (*s >= 'a' && *s <= 'f') d = 10 + (*s - 'a');
                else if (*s >= 'A' && *s <= 'F') d = 10 + (*s - 'A');
                if (d < 0 || d >= base) break;
                v = v * (uint64_t)base + (uint64_t)d;
                s++; k++; got = 1;
            }
            if (!got) break;
            int64_t sv = neg ? -(int64_t)v : (int64_t)v;
            if (!suppress) {
                if (lmod >= 1) *va_arg(ap, int64_t *) = sv;
                else if (lmod == -1) *va_arg(ap, int16_t *) = (int16_t)sv;
                else if (lmod == -2) *va_arg(ap, int8_t *) = (int8_t)sv;
                else *va_arg(ap, int *) = (int)sv;
                assigned++;
            }
        } else if (sp == 'f' || sp == 'g' || sp == 'e') {
            int neg = 0;
            if (*s == '-' || *s == '+') { neg = (*s == '-'); s++; }
            double v = 0.0; int got = 0;
            while (*s >= '0' && *s <= '9') { v = v * 10.0 + (*s++ - '0'); got = 1; }
            if (*s == '.') {
                s++;
                double mul = 0.1;
                while (*s >= '0' && *s <= '9') { v += (*s++ - '0') * mul; mul *= 0.1; got = 1; }
            }
            if (!got) break;
            if (neg) v = -v;
            if (!suppress) {
                if (lmod >= 1) *va_arg(ap, double *) = v;
                else *va_arg(ap, float *) = (float)v;
                assigned++;
            }
        } else if (sp == 'n') {
            if (!suppress) *va_arg(ap, int *) = (int)(s - str);
        } else break;
    }
    va_end(ap);
    return assigned;
}

/* ---------- Directory iteration: opendir / fdopendir / readdir64 / closedir / dirfd ---------- */
typedef struct lx_DIR {
    int fd;
    int pos;
    int len;
    uint8_t buf[2048];
} lx_DIR;

EXP lx_DIR *fdopendir(int fd) {
    if (fd < 0) { *__errno_location() = 9; return NULL; }
    lx_DIR *d = (lx_DIR *)calloc(1, sizeof(lx_DIR));
    if (!d) { *__errno_location() = 12; return NULL; }
    d->fd = fd;
    return d;
}

EXP lx_DIR *opendir(const char *path) {
    if (!path) { *__errno_location() = 22; return NULL; }
    int64_t fd = lx_ret(lx_sc3(NR_open, (int64_t)(uintptr_t)path, 0x10000 /* O_DIRECTORY */, 0));
    if (fd < 0) return NULL;
    lx_DIR *d = fdopendir((int)fd);
    if (!d) lx_sc1(NR_close, fd);
    return d;
}

EXP void *readdir64(lx_DIR *d) {
    if (!d) return NULL;
    if (d->pos >= d->len) {
        int64_t r = lx_sc3(NR_getdents64, d->fd, (int64_t)(uintptr_t)d->buf, (int64_t)sizeof(d->buf));
        if (r <= 0) return NULL;
        d->pos = 0;
        d->len = (int)r;
    }
    uint8_t *ent = d->buf + d->pos;
    uint16_t reclen = *(uint16_t *)(ent + 16);
    if (reclen < 19 || d->pos + reclen > d->len) { d->pos = d->len; return NULL; }
    d->pos += reclen;
    return (void *)ent;
}

EXP int closedir(lx_DIR *d) {
    if (!d) return -1;
    int fd = d->fd;
    free(d);
    return (int)lx_ret(lx_sc1(NR_close, fd));
}

EXP int dirfd(lx_DIR *d) { return d ? d->fd : -1; }

/* ---------- glibc versioned *stat64 wrappers ---------- */
EXP int __xstat64(int ver, const char *path, void *buf) {
    (void)ver;
    return (int)lx_ret(lx_sc2(NR_stat, (int64_t)(uintptr_t)path, (int64_t)(uintptr_t)buf));
}
EXP int __lxstat64(int ver, const char *path, void *buf) {
    (void)ver;
    return (int)lx_ret(lx_sc2(NR_lstat, (int64_t)(uintptr_t)path, (int64_t)(uintptr_t)buf));
}
EXP int __fxstat64(int ver, int fd, void *buf) {
    (void)ver;
    return (int)lx_ret(lx_sc2(NR_fstat, fd, (int64_t)(uintptr_t)buf));
}
EXP int __fxstatat64(int ver, int dirfd_v, const char *path, void *buf, int flags) {
    (void)ver;
    return (int)lx_ret(lx_sc4(NR_newfstatat, dirfd_v, (int64_t)(uintptr_t)path, (int64_t)(uintptr_t)buf, flags));
}
EXP int statx(int dirfd_v, const char *path, int flags, unsigned int mask, void *stx) {
    (void)dirfd_v; (void)path; (void)flags; (void)mask; (void)stx;
    *__errno_location() = 38; /* ENOSYS -> Rust/glibc falls back to fstatat64 cleanly */
    return -1;
}

#endif
