/* sdk/cravg_sdk.h - минимальный SDK для нативных C/C++ ELF64-приложений CravgOS (0.11.0+). */
#ifndef CRAVG_SDK_H
#define CRAVG_SDK_H

#include <stddef.h>
#include <stdarg.h>
#include "../cravg_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

extern const struct cravg_api *cravg_g_api;

#ifndef CRAVG_NO_LIBC_DECLS
void *malloc(size_t size);
void *calloc(size_t nmemb, size_t size);
void *realloc(void *ptr, size_t size);
void  free(void *ptr);

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int   memcmp(const void *a, const void *b, size_t n);

size_t strlen(const char *s);
int    strcmp(const char *a, const char *b);
int    strncmp(const char *a, const char *b, size_t n);
char  *strcpy(char *dst, const char *src);
char  *strncpy(char *dst, const char *src, size_t n);
char  *strchr(const char *s, int c);
char  *strstr(const char *hay, const char *needle);
int    vsnprintf(char *buf, size_t cap, const char *fmt, va_list ap);
int    snprintf(char *buf, size_t cap, const char *fmt, ...);
int    atoi(const char *s);

int isspace(int c);
int isdigit(int c);
int isalpha(int c);
int tolower(int c);
int toupper(int c);
#endif

/* Главная точка входа пользовательского приложения (реализуется в apps/) */
int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out_desc);
void cravg_run_dtors(void);

#ifdef __cplusplus
}

namespace cravg {

template <typename T>
class Vector {
    T *data_;
    size_t len_;
    size_t cap_;
public:
    Vector() : data_(nullptr), len_(0), cap_(0) {}
    ~Vector() { clear(); if (data_) free(data_); }
    Vector(const Vector &) = delete;
    Vector &operator=(const Vector &) = delete;

    size_t size() const { return len_; }
    bool empty() const { return len_ == 0; }
    T &operator[](size_t i) { return data_[i]; }
    const T &operator[](size_t i) const { return data_[i]; }
    T *data() { return data_; }
    const T *data() const { return data_; }

    void clear() { len_ = 0; }

    bool reserve(size_t nc) {
        if (nc <= cap_) return true;
        T *nd = static_cast<T *>(realloc(data_, nc * sizeof(T)));
        if (!nd) return false;
        data_ = nd; cap_ = nc;
        return true;
    }

    bool push_back(const T &v) {
        if (len_ >= cap_) {
            size_t nc = cap_ ? cap_ * 2 : 8;
            if (!reserve(nc)) return false;
        }
        data_[len_++] = v;
        return true;
    }

    void pop_back() { if (len_ > 0) len_--; }
};

class String {
    char *buf_;
    size_t len_;
    size_t cap_;
    void ensure(size_t need) {
        if (need + 1 <= cap_) return;
        size_t nc = cap_ ? cap_ * 2 : 32;
        while (nc < need + 1) nc *= 2;
        char *nb = static_cast<char *>(realloc(buf_, nc));
        if (!nb) return;
        buf_ = nb; cap_ = nc;
    }
public:
    String() : buf_(nullptr), len_(0), cap_(0) {}
    String(const char *s) : buf_(nullptr), len_(0), cap_(0) { assign(s); }
    ~String() { if (buf_) free(buf_); }
    String(const String &o) : buf_(nullptr), len_(0), cap_(0) { assign(o.c_str()); }
    String &operator=(const String &o) { if (this != &o) assign(o.c_str()); return *this; }

    const char *c_str() const { return buf_ ? buf_ : ""; }
    size_t size() const { return len_; }
    bool empty() const { return len_ == 0; }

    void assign(const char *s) {
        if (!s) s = "";
        size_t n = strlen(s);
        ensure(n);
        if (buf_) { memcpy(buf_, s, n + 1); len_ = n; }
    }

    void append(const char *s) {
        if (!s || !*s) return;
        size_t n = strlen(s);
        ensure(len_ + n);
        if (buf_) { memcpy(buf_ + len_, s, n + 1); len_ += n; }
    }
};

} // namespace cravg
#endif

#endif
