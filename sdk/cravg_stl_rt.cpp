/* sdk/cravg_stl_rt.cpp - поддержка C++17 STL (libstdc++ RB-tree, list, throw-заглушки) и C math/stdlib
 * для нативных C++ приложений CravgOS (включая litehtml 0.10 + gumbo) без внешних libc/libstdc++. */
#define CRAVG_NO_LIBC_DECLS
#include <cstring>
#include <cstdlib>
#include <cctype>
#include <new>
#include <string>
#include <bits/stl_tree.h>
#include <bits/stl_list.h>
#include <memory>
#include "cravg_sdk.h"

extern "C" {
int cravg_vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
}

extern "C" {

static int g_errno_val = 0;
int *_errno(void) { return &g_errno_val; }
int *__errno_location(void) { return &g_errno_val; }

int isalnum(int c) { return isalpha(c) || isdigit(c); }
int isxdigit(int c) { return isdigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
int isupper(int c) { return c >= 'A' && c <= 'Z'; }
int islower(int c) { return c >= 'a' && c <= 'z'; }
int isprint(int c) { return c >= 0x20 && c <= 0x7E; }
int iscntrl(int c) { return (c >= 0 && c < 0x20) || c == 0x7F; }

int strcasecmp(const char *a, const char *b) {
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int strncasecmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        int x = tolower((unsigned char)a[i]), y = tolower((unsigned char)b[i]);
        if (x != y || !a[i]) return x - y;
    }
    return 0;
}

char *strrchr(const char *s, int c) {
    const char *last = nullptr;
    for (; *s; s++) if (*s == (char)c) last = s;
    return c == 0 ? (char *)s : (char *)last;
}

long strtol(const char *s, char **endp, int base) {
    const char *p = s;
    while (isspace((unsigned char)*p)) p++;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    if (base == 0) {
        if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) { base = 16; p += 2; }
        else if (p[0] == '0') { base = 8; p++; }
        else base = 10;
    } else if (base == 16 && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2;
    }
    unsigned long acc = 0;
    int any = 0;
    while (*p) {
        int d = -1;
        if (*p >= '0' && *p <= '9') d = *p - '0';
        else if (*p >= 'a' && *p <= 'z') d = *p - 'a' + 10;
        else if (*p >= 'A' && *p <= 'Z') d = *p - 'A' + 10;
        if (d < 0 || d >= base) break;
        acc = acc * (unsigned long)base + (unsigned long)d;
        any = 1; p++;
    }
    if (endp) *endp = (char *)(any ? p : s);
    return neg ? -(long)acc : (long)acc;
}

unsigned long strtoul(const char *s, char **endp, int base) {
    return (unsigned long)strtol(s, endp, base);
}

int __mingw_vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap) {
    return cravg_vsnprintf(buf, cap, fmt, ap);
}

int __mingw_snprintf(char *buf, size_t cap, const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = cravg_vsnprintf(buf, cap, fmt, ap);
    va_end(ap);
    return r;
}

int __mingw_vprintf(const char *fmt, va_list ap) {
    char buf[256];
    int r = cravg_vsnprintf(buf, sizeof buf, fmt, ap);
    if (cravg_g_api && cravg_g_api->serial_puts) cravg_g_api->serial_puts(buf);
    return r;
}

int __mingw_printf(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = __mingw_vprintf(fmt, ap);
    va_end(ap);
    return r;
}

#ifndef _WIN32
int printf(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    int r = __mingw_vprintf(fmt, ap);
    va_end(ap);
    return r;
}
#endif

void abort(void) {
    if (cravg_g_api && cravg_g_api->serial_puts) cravg_g_api->serial_puts("CRAVG APP ABORT\n");
    for (;;) __asm__ volatile("pause");
}

/* ---------- Математика с плавающей точкой (SSE2) ---------- */
double fabs(double x) { return x < 0.0 ? -x : x; }
float  fabsf(float x) { return x < 0.0f ? -x : x; }

double floor(double x) {
    long long i = (long long)x;
    return (double)i > x ? (double)(i - 1) : (double)i;
}
float floorf(float x) {
    long long i = (long long)x;
    return (float)i > x ? (float)(i - 1) : (float)i;
}
double ceil(double x) {
    long long i = (long long)x;
    return (double)i < x ? (double)(i + 1) : (double)i;
}
float ceilf(float x) {
    long long i = (long long)x;
    return (float)i < x ? (float)(i + 1) : (float)i;
}
double round(double x) { return x >= 0.0 ? floor(x + 0.5) : ceil(x - 0.5); }
float  roundf(float x) { return x >= 0.0f ? floorf(x + 0.5f) : ceilf(x - 0.5f); }
double nearbyint(double x) { return round(x); }

double sqrt(double x) {
    if (x <= 0.0) return 0.0;
    double r;
    __asm__("sqrtsd %1, %0" : "=x"(r) : "x"(x));
    return r;
}
float sqrtf(float x) {
    if (x <= 0.0f) return 0.0f;
    float r;
    __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x));
    return r;
}

double fmod(double x, double y) {
    if (y == 0.0) return 0.0;
    long long q = (long long)(x / y);
    return x - (double)q * y;
}
float fmodf(float x, float y) {
    if (y == 0.0f) return 0.0f;
    long long q = (long long)(x / y);
    return x - (float)q * y;
}

static const double M_PI_D = 3.14159265358979323846;

double sin(double x) {
    x = fmod(x, 2.0 * M_PI_D);
    if (x > M_PI_D) x -= 2.0 * M_PI_D;
    if (x < -M_PI_D) x += 2.0 * M_PI_D;
    if (x > M_PI_D * 0.5) x = M_PI_D - x;
    if (x < -M_PI_D * 0.5) x = -M_PI_D - x;
    double x2 = x * x;
    return x * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0 * (1.0 - x2 / 72.0))));
}

double cos(double x) { return sin(x + M_PI_D * 0.5); }

double tan(double x) {
    double c = cos(x);
    if (fabs(c) < 1e-12) return c >= 0.0 ? 1e12 : -1e12;
    return sin(x) / c;
}

static double atan_approx(double z) {
    int inv = 0;
    if (z < 0.0) return -atan_approx(-z);
    if (z > 1.0) { z = 1.0 / z; inv = 1; }
    double z2 = z * z;
    double r = z * (0.99997726 + z2 * (-0.33262347 + z2 * (0.19354346 + z2 * (-0.11643287 + z2 * (0.05265332 - 0.01172120 * z2)))));
    return inv ? (M_PI_D * 0.5 - r) : r;
}

double atan2(double y, double x) {
    if (x > 0.0) return atan_approx(y / x);
    if (x < 0.0) return y >= 0.0 ? atan_approx(y / x) + M_PI_D : atan_approx(y / x) - M_PI_D;
    if (y > 0.0) return M_PI_D * 0.5;
    if (y < 0.0) return -M_PI_D * 0.5;
    return 0.0;
}

static double ln_approx(double x) {
    if (x <= 0.0) return -1e30;
    int e = 0;
    while (x >= 2.0) { x *= 0.5; e++; }
    while (x < 0.5)  { x *= 2.0; e--; }
    double t = (x - 1.0) / (x + 1.0), t2 = t * t;
    double r = 2.0 * t * (1.0 + t2 * (1.0/3.0 + t2 * (1.0/5.0 + t2 * (1.0/7.0 + t2 * (1.0/9.0 + t2 / 11.0)))));
    return r + (double)e * 0.69314718055994530942;
}

static double exp_approx(double x) {
    if (x > 700.0) return 1e300;
    if (x < -700.0) return 0.0;
    double k_d = round(x / 0.69314718055994530942);
    int k = (int)k_d;
    double r = x - k_d * 0.69314718055994530942;
    double p = 1.0 + r * (1.0 + r * (0.5 + r * (1.0/6.0 + r * (1.0/24.0 + r * (1.0/120.0 + r / 720.0)))));
    while (k > 0) { p *= 2.0; k--; }
    while (k < 0) { p *= 0.5; k++; }
    return p;
}

double pow(double b, double e) {
    if (e == 0.0) return 1.0;
    if (b == 0.0) return e > 0.0 ? 0.0 : 1e300;
    long long ei = (long long)e;
    if ((double)ei == e && ei >= -64 && ei <= 64) {
        double res = 1.0, cur = b;
        long long n = ei < 0 ? -ei : ei;
        while (n > 0) { if (n & 1) res *= cur; cur *= cur; n >>= 1; }
        return ei < 0 ? 1.0 / res : res;
    }
    if (b < 0.0) return 0.0;
    return exp_approx(e * ln_approx(b));
}

double log(double x) { return ln_approx(x); }
float  logf(float x) { return (float)ln_approx((double)x); }
double exp(double x) { return exp_approx(x); }
float  expf(float x) { return (float)exp_approx((double)x); }
float  sinf(float x) { return (float)sin((double)x); }
float  cosf(float x) { return (float)cos((double)x); }
float  powf(float b, float e) { return (float)pow((double)b, (double)e); }
double ldexp(double x, int e) {
    while (e > 0) { x *= 2.0; e--; }
    while (e < 0) { x *= 0.5; e++; }
    return x;
}
float ldexpf(float x, int e) { return (float)ldexp((double)x, e); }
double frexp(double x, int *exp_out) {
    int e = 0;
    if (x != 0.0) {
        int neg = x < 0.0; if (neg) x = -x;
        while (x >= 1.0) { x *= 0.5; e++; }
        while (x < 0.5)  { x *= 2.0; e--; }
        if (neg) x = -x;
    }
    if (exp_out) *exp_out = e;
    return x;
}
int abs(int x) { return x < 0 ? -x : x; }
long labs(long x) { return x < 0 ? -x : x; }
void _assert(const char *, const char *, unsigned) { abort(); }
void __assert_fail(const char *, const char *, unsigned, const char *) { abort(); }

static void qsort_swap(unsigned char *a, unsigned char *b, size_t sz) {
    while (sz--) { unsigned char t = *a; *a++ = *b; *b++ = t; }
}
void qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *)) {
    unsigned char *arr = (unsigned char *)base;
    if (!arr || nmemb < 2 || size == 0 || !cmp) return;
    /* Shell sort — O(n log^2 n), нулевая рекурсия (безопасно для стека) */
    for (size_t gap = nmemb / 2; gap > 0; gap /= 2) {
        for (size_t i = gap; i < nmemb; i++) {
            for (size_t j = i; j >= gap; j -= gap) {
                unsigned char *p1 = arr + (j - gap) * size;
                unsigned char *p2 = arr + j * size;
                if (cmp(p1, p2) > 0) qsort_swap(p1, p2, size);
                else break;
            }
        }
    }
}

} // extern "C"

void *operator new(size_t sz, const std::nothrow_t &) noexcept { return malloc(sz ? sz : 1); }

/* ---------- Реализация базовых узлов libstdc++ (std::map/set RB-Tree, std::list, __throw_*) ---------- */
namespace std {

void __throw_bad_alloc() { abort(); }
void __throw_bad_array_new_length() { abort(); }
void __throw_logic_error(const char *) { abort(); }
void __throw_length_error(const char *) { abort(); }
void __throw_out_of_range(const char *) { abort(); }
void __throw_out_of_range_fmt(const char *, ...) { abort(); }
void __throw_bad_function_call() { abort(); }
void __throw_bad_optional_access() { abort(); }
void __throw_bad_variant_access(const char *) { abort(); }
void __throw_runtime_error(const char *) { abort(); }

bool _Sp_make_shared_tag::_S_eq(const type_info &) noexcept { return false; }

/* std::list базовые операции */
namespace __detail {

void _List_node_base::swap(_List_node_base &__x, _List_node_base &__y) noexcept {
    if (__x._M_next != &__x) {
        if (__y._M_next != &__y) {
            _List_node_base *tn = __x._M_next, *tp = __x._M_prev;
            __x._M_next = __y._M_next; __x._M_prev = __y._M_prev;
            __y._M_next = tn;          __y._M_prev = tp;
            __x._M_next->_M_prev = __x._M_prev->_M_next = &__x;
            __y._M_next->_M_prev = __y._M_prev->_M_next = &__y;
        } else {
            __y._M_next = __x._M_next; __y._M_prev = __x._M_prev;
            __y._M_next->_M_prev = __y._M_prev->_M_next = &__y;
            __x._M_next = __x._M_prev = &__x;
        }
    } else if (__y._M_next != &__y) {
        __x._M_next = __y._M_next; __x._M_prev = __y._M_prev;
        __x._M_next->_M_prev = __x._M_prev->_M_next = &__x;
        __y._M_next = __y._M_prev = &__y;
    }
}

void _List_node_base::_M_transfer(_List_node_base *const __first, _List_node_base *const __last) noexcept {
    if (this != __last) {
        __last->_M_prev->_M_next = this;
        __first->_M_prev->_M_next = __last;
        this->_M_prev->_M_next = __first;
        _List_node_base *const __tmp = this->_M_prev;
        this->_M_prev = __last->_M_prev;
        __last->_M_prev = __first->_M_prev;
        __first->_M_prev = __tmp;
    }
}

void _List_node_base::_M_reverse() noexcept {
    _List_node_base *__tmp = this;
    do {
        _List_node_base *n = __tmp->_M_next;
        __tmp->_M_next = __tmp->_M_prev;
        __tmp->_M_prev = n;
        __tmp = __tmp->_M_prev;
    } while (__tmp != this);
}

void _List_node_base::_M_hook(_List_node_base *const __position) noexcept {
    this->_M_next = __position;
    this->_M_prev = __position->_M_prev;
    __position->_M_prev->_M_next = this;
    __position->_M_prev = this;
}

void _List_node_base::_M_unhook() noexcept {
    _List_node_base *const __next_node = this->_M_next;
    _List_node_base *const __prev_node = this->_M_prev;
    __prev_node->_M_next = __next_node;
    __next_node->_M_prev = __prev_node;
}

} // namespace __detail

/* std::map / std::set Red-Black Tree операции */
static _Rb_tree_node_base *local_rb_increment(_Rb_tree_node_base *__x) noexcept {
    if (__x->_M_right != 0) {
        __x = __x->_M_right;
        while (__x->_M_left != 0) __x = __x->_M_left;
    } else {
        _Rb_tree_node_base *__y = __x->_M_parent;
        while (__x == __y->_M_right) { __x = __y; __y = __y->_M_parent; }
        if (__x->_M_right != __y) __x = __y;
    }
    return __x;
}

_Rb_tree_node_base *_Rb_tree_increment(_Rb_tree_node_base *__x) throw() { return local_rb_increment(__x); }
const _Rb_tree_node_base *_Rb_tree_increment(const _Rb_tree_node_base *__x) throw() {
    return local_rb_increment(const_cast<_Rb_tree_node_base *>(__x));
}

static _Rb_tree_node_base *local_rb_decrement(_Rb_tree_node_base *__x) noexcept {
    if (__x->_M_color == _S_red && __x->_M_parent->_M_parent == __x) {
        __x = __x->_M_right;
    } else if (__x->_M_left != 0) {
        _Rb_tree_node_base *__y = __x->_M_left;
        while (__y->_M_right != 0) __y = __y->_M_right;
        __x = __y;
    } else {
        _Rb_tree_node_base *__y = __x->_M_parent;
        while (__x == __y->_M_left) { __x = __y; __y = __y->_M_parent; }
        __x = __y;
    }
    return __x;
}

_Rb_tree_node_base *_Rb_tree_decrement(_Rb_tree_node_base *__x) throw() { return local_rb_decrement(__x); }
const _Rb_tree_node_base *_Rb_tree_decrement(const _Rb_tree_node_base *__x) throw() {
    return local_rb_decrement(const_cast<_Rb_tree_node_base *>(__x));
}

static void local_rb_rotate_left(_Rb_tree_node_base *const __x, _Rb_tree_node_base *&__root) {
    _Rb_tree_node_base *const __y = __x->_M_right;
    __x->_M_right = __y->_M_left;
    if (__y->_M_left != 0) __y->_M_left->_M_parent = __x;
    __y->_M_parent = __x->_M_parent;
    if (__x == __root) __root = __y;
    else if (__x == __x->_M_parent->_M_left) __x->_M_parent->_M_left = __y;
    else __x->_M_parent->_M_right = __y;
    __y->_M_left = __x;
    __x->_M_parent = __y;
}

static void local_rb_rotate_right(_Rb_tree_node_base *const __x, _Rb_tree_node_base *&__root) {
    _Rb_tree_node_base *const __y = __x->_M_left;
    __x->_M_left = __y->_M_right;
    if (__y->_M_right != 0) __y->_M_right->_M_parent = __x;
    __y->_M_parent = __x->_M_parent;
    if (__x == __root) __root = __y;
    else if (__x == __x->_M_parent->_M_right) __x->_M_parent->_M_right = __y;
    else __x->_M_parent->_M_left = __y;
    __y->_M_right = __x;
    __x->_M_parent = __y;
}

void _Rb_tree_insert_and_rebalance(const bool __insert_left, _Rb_tree_node_base *__x,
                                   _Rb_tree_node_base *__p, _Rb_tree_node_base &__header) throw() {
    _Rb_tree_node_base *&__root = __header._M_parent;
    __x->_M_parent = __p; __x->_M_left = 0; __x->_M_right = 0; __x->_M_color = _S_red;
    if (__insert_left) {
        __p->_M_left = __x;
        if (__p == &__header) { __header._M_parent = __x; __header._M_right = __x; }
        else if (__p == __header._M_left) __header._M_left = __x;
    } else {
        __p->_M_right = __x;
        if (__p == __header._M_right) __header._M_right = __x;
    }
    while (__x != __root && __x->_M_parent->_M_color == _S_red) {
        _Rb_tree_node_base *const __xpp = __x->_M_parent->_M_parent;
        if (__x->_M_parent == __xpp->_M_left) {
            _Rb_tree_node_base *const __y = __xpp->_M_right;
            if (__y && __y->_M_color == _S_red) {
                __x->_M_parent->_M_color = _S_black; __y->_M_color = _S_black;
                __xpp->_M_color = _S_red; __x = __xpp;
            } else {
                if (__x == __x->_M_parent->_M_right) { __x = __x->_M_parent; local_rb_rotate_left(__x, __root); }
                __x->_M_parent->_M_color = _S_black; __xpp->_M_color = _S_red;
                local_rb_rotate_right(__xpp, __root);
            }
        } else {
            _Rb_tree_node_base *const __y = __xpp->_M_left;
            if (__y && __y->_M_color == _S_red) {
                __x->_M_parent->_M_color = _S_black; __y->_M_color = _S_black;
                __xpp->_M_color = _S_red; __x = __xpp;
            } else {
                if (__x == __x->_M_parent->_M_left) { __x = __x->_M_parent; local_rb_rotate_right(__x, __root); }
                __x->_M_parent->_M_color = _S_black; __xpp->_M_color = _S_red;
                local_rb_rotate_left(__xpp, __root);
            }
        }
    }
    __root->_M_color = _S_black;
}

_Rb_tree_node_base *_Rb_tree_rebalance_for_erase(_Rb_tree_node_base *const __z, _Rb_tree_node_base &__header) throw() {
    _Rb_tree_node_base *&__root = __header._M_parent;
    _Rb_tree_node_base *&__leftmost = __header._M_left;
    _Rb_tree_node_base *&__rightmost = __header._M_right;
    _Rb_tree_node_base *__y = __z, *__x = 0, *__x_parent = 0;

    if (__y->_M_left == 0) __x = __y->_M_right;
    else if (__y->_M_right == 0) __x = __y->_M_left;
    else { __y = __y->_M_right; while (__y->_M_left != 0) __y = __y->_M_left; __x = __y->_M_right; }

    if (__y != __z) {
        __z->_M_left->_M_parent = __y;
        __y->_M_left = __z->_M_left;
        if (__y != __z->_M_right) {
            __x_parent = __y->_M_parent;
            if (__x) __x->_M_parent = __y->_M_parent;
            __y->_M_parent->_M_left = __x;
            __y->_M_right = __z->_M_right;
            __z->_M_right->_M_parent = __y;
        } else __x_parent = __y;
        if (__root == __z) __root = __y;
        else if (__z->_M_parent->_M_left == __z) __z->_M_parent->_M_left = __y;
        else __z->_M_parent->_M_right = __y;
        __y->_M_parent = __z->_M_parent;
        _Rb_tree_color tc = __y->_M_color; __y->_M_color = __z->_M_color; __z->_M_color = tc;
        __y = __z;
    } else {
        __x_parent = __y->_M_parent;
        if (__x) __x->_M_parent = __y->_M_parent;
        if (__root == __z) __root = __x;
        else if (__z->_M_parent->_M_left == __z) __z->_M_parent->_M_left = __x;
        else __z->_M_parent->_M_right = __x;
        if (__leftmost == __z) __leftmost = __z->_M_right == 0 ? __z->_M_parent : _Rb_tree_node_base::_S_minimum(__x);
        if (__rightmost == __z) __rightmost = __z->_M_left == 0 ? __z->_M_parent : _Rb_tree_node_base::_S_maximum(__x);
    }

    if (__y->_M_color != _S_red) {
        while (__x != __root && (__x == 0 || __x->_M_color == _S_black)) {
            if (__x == __x_parent->_M_left) {
                _Rb_tree_node_base *__w = __x_parent->_M_right;
                if (__w->_M_color == _S_red) {
                    __w->_M_color = _S_black; __x_parent->_M_color = _S_red;
                    local_rb_rotate_left(__x_parent, __root); __w = __x_parent->_M_right;
                }
                if ((__w->_M_left == 0 || __w->_M_left->_M_color == _S_black) &&
                    (__w->_M_right == 0 || __w->_M_right->_M_color == _S_black)) {
                    __w->_M_color = _S_red; __x = __x_parent; __x_parent = __x_parent->_M_parent;
                } else {
                    if (__w->_M_right == 0 || __w->_M_right->_M_color == _S_black) {
                        __w->_M_left->_M_color = _S_black; __w->_M_color = _S_red;
                        local_rb_rotate_right(__w, __root); __w = __x_parent->_M_right;
                    }
                    __w->_M_color = __x_parent->_M_color; __x_parent->_M_color = _S_black;
                    if (__w->_M_right) __w->_M_right->_M_color = _S_black;
                    local_rb_rotate_left(__x_parent, __root); break;
                }
            } else {
                _Rb_tree_node_base *__w = __x_parent->_M_left;
                if (__w->_M_color == _S_red) {
                    __w->_M_color = _S_black; __x_parent->_M_color = _S_red;
                    local_rb_rotate_right(__x_parent, __root); __w = __x_parent->_M_left;
                }
                if ((__w->_M_right == 0 || __w->_M_right->_M_color == _S_black) &&
                    (__w->_M_left == 0 || __w->_M_left->_M_color == _S_black)) {
                    __w->_M_color = _S_red; __x = __x_parent; __x_parent = __x_parent->_M_parent;
                } else {
                    if (__w->_M_left == 0 || __w->_M_left->_M_color == _S_black) {
                        __w->_M_right->_M_color = _S_black; __w->_M_color = _S_red;
                        local_rb_rotate_left(__w, __root); __w = __x_parent->_M_left;
                    }
                    __w->_M_color = __x_parent->_M_color; __x_parent->_M_color = _S_black;
                    if (__w->_M_left) __w->_M_left->_M_color = _S_black;
                    local_rb_rotate_right(__x_parent, __root); break;
                }
            }
        }
        if (__x) __x->_M_color = _S_black;
    }
    return __y;
}

template class basic_string<char>;

} // namespace std
