/* apps/lx_rt_sys.h - Ring 3 Linux x86_64 syscalls, per-thread errno, spinlock & mmap-backed allocator */
#ifndef LX_RT_SYS_H
#define LX_RT_SYS_H

/* Pure freestanding 64-bit Linux x86_64 LP64 types (never include MinGW LLP64 headers!) */
typedef signed char        int8_t;
typedef unsigned char      uint8_t;
typedef short              int16_t;
typedef unsigned short     uint16_t;
typedef int                int32_t;
typedef unsigned int       uint32_t;
typedef long long          int64_t;
typedef unsigned long long uint64_t;
typedef uint64_t           size_t;
typedef int64_t            ssize_t;
typedef uint64_t           uintptr_t;
typedef int64_t            intptr_t;
#define NULL ((void *)0)
typedef __builtin_va_list  va_list;
#define va_start(ap, last) __builtin_va_start(ap, last)
#define va_arg(ap, type)   __builtin_va_arg(ap, type)
#define va_end(ap)         __builtin_va_end(ap)
#define va_copy(dst, src)  __builtin_va_copy(dst, src)

_Static_assert(sizeof(void *) == 8, "ptr64");
_Static_assert(sizeof(size_t) == 8, "size64");
_Static_assert(sizeof(uintptr_t) == 8, "uptr64");
_Static_assert(sizeof(int64_t) == 8, "i64");
_Static_assert(sizeof(uint64_t) == 8, "u64");

#define EXP __declspec(dllexport)

typedef int64_t  lx_ssize_t;
typedef uint64_t lx_size_t;
typedef int64_t  lx_off_t;

/* Linux x86_64 syscall numbers */
#define NR_read            0
#define NR_write           1
#define NR_open            2
#define NR_close           3
#define NR_stat            4
#define NR_fstat           5
#define NR_lstat           6
#define NR_poll            7
#define NR_lseek           8
#define NR_mmap            9
#define NR_mprotect        10
#define NR_munmap          11
#define NR_brk             12
#define NR_rt_sigaction    13
#define NR_rt_sigprocmask  14
#define NR_ioctl           16
#define NR_pread64         17
#define NR_pwrite64        18
#define NR_readv           19
#define NR_writev          20
#define NR_access          21
#define NR_pipe            22
#define NR_select          23
#define NR_sched_yield     24
#define NR_mremap          25
#define NR_dup             32
#define NR_dup2            33
#define NR_nanosleep       35
#define NR_getpid          39
#define NR_socket          41
#define NR_connect         42
#define NR_accept          43
#define NR_sendto          44
#define NR_recvfrom        45
#define NR_sendmsg         46
#define NR_recvmsg         47
#define NR_shutdown        48
#define NR_bind            49
#define NR_listen          50
#define NR_getsockname     51
#define NR_getpeername     52
#define NR_socketpair      53
#define NR_setsockopt      54
#define NR_getsockopt      55
#define NR_clone           56
#define NR_exit            60
#define NR_kill            62
#define NR_uname           63
#define NR_fcntl           72
#define NR_flock           73
#define NR_fsync           74
#define NR_fdatasync       75
#define NR_ftruncate       77
#define NR_getcwd          79
#define NR_chdir           80
#define NR_rename          82
#define NR_mkdir           83
#define NR_rmdir           84
#define NR_unlink          87
#define NR_readlink        89
#define NR_chmod           90
#define NR_fchmod          91
#define NR_chown           92
#define NR_fchown          93
#define NR_lchown          94
#define NR_umask           95
#define NR_gettimeofday    96
#define NR_getrlimit       97
#define NR_sysinfo         99
#define NR_getuid          102
#define NR_getgid          104
#define NR_geteuid         107
#define NR_getegid         108
#define NR_setpgid         109
#define NR_getppid         110
#define NR_setsid          112
#define NR_sigaltstack     131
#define NR_prctl           157
#define NR_arch_prctl      158
#define NR_gettid          186
#define NR_tkill           200
#define NR_futex           202
#define NR_sched_getaff    204
#define NR_getdents64      217
#define NR_set_tid_address 218
#define NR_fadvise64       221
#define NR_clock_gettime   228
#define NR_clock_getres    229
#define NR_clock_nanosleep 230
#define NR_exit_group      231
#define NR_tgkill          234
#define NR_openat          257
#define NR_mkdirat         258
#define NR_newfstatat      262
#define NR_unlinkat        263
#define NR_readlinkat      267
#define NR_faccessat       269
#define NR_ppoll           271
#define NR_utimensat       280
#define NR_fallocate       285
#define NR_accept4         288
#define NR_dup3            292
#define NR_pipe2           293
#define NR_prlimit64       302
#define NR_getrandom       318

/* Raw x86_64 Linux syscall wrappers */
static inline int64_t lx_sc0(int64_t n) {
    int64_t r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n) : "rcx", "r11", "memory");
    return r;
}
static inline int64_t lx_sc1(int64_t n, int64_t a1) {
    int64_t r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1) : "rcx", "r11", "memory");
    return r;
}
static inline int64_t lx_sc2(int64_t n, int64_t a1, int64_t a2) {
    int64_t r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2) : "rcx", "r11", "memory");
    return r;
}
static inline int64_t lx_sc3(int64_t n, int64_t a1, int64_t a2, int64_t a3) {
    int64_t r;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2), "d"(a3) : "rcx", "r11", "memory");
    return r;
}
static inline int64_t lx_sc4(int64_t n, int64_t a1, int64_t a2, int64_t a3, int64_t a4) {
    int64_t r;
    register int64_t r10 __asm__("r10") = a4;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2), "d"(a3), "r"(r10) : "rcx", "r11", "memory");
    return r;
}
static inline int64_t lx_sc5(int64_t n, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5) {
    int64_t r;
    register int64_t r10 __asm__("r10") = a4;
    register int64_t r8  __asm__("r8")  = a5;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8) : "rcx", "r11", "memory");
    return r;
}
static inline int64_t lx_sc6(int64_t n, int64_t a1, int64_t a2, int64_t a3, int64_t a4, int64_t a5, int64_t a6) {
    int64_t r;
    register int64_t r10 __asm__("r10") = a4;
    register int64_t r8  __asm__("r8")  = a5;
    register int64_t r9  __asm__("r9")  = a6;
    __asm__ volatile("syscall" : "=a"(r) : "a"(n), "D"(a1), "S"(a2), "d"(a3), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
    return r;
}

static int g_fallback_errno = 0;

static inline uint64_t lx_get_fs_base(void) {
    uint64_t v = 0;
    __asm__ volatile("movq %%fs:0, %0" : "=r"(v));
    return v;
}

EXP int *__errno_location(void) {
    uint64_t fs = lx_get_fs_base();
    if (fs >= 0x400000ULL) return (int *)(uintptr_t)(fs + 0x40ULL);
    return &g_fallback_errno;
}

static inline int64_t lx_ret(int64_t r) {
    if (r < 0 && r >= -4095) {
        *__errno_location() = (int)(-r);
        return -1;
    }
    return r;
}

EXP int64_t syscall(int64_t num, ...) {
    va_list ap;
    va_start(ap, num);
    int64_t a1 = va_arg(ap, int64_t), a2 = va_arg(ap, int64_t), a3 = va_arg(ap, int64_t);
    int64_t a4 = va_arg(ap, int64_t), a5 = va_arg(ap, int64_t), a6 = va_arg(ap, int64_t);
    va_end(ap);
    return lx_ret(lx_sc6(num, a1, a2, a3, a4, a5, a6));
}

/* Simple spinlock for thread-safe allocator & stdio */
static inline void lx_spin_lock(volatile int *lk) {
    while (__sync_lock_test_and_set(lk, 1)) {
        __asm__ volatile("pause");
    }
}
static inline void lx_spin_unlock(volatile int *lk) {
    __sync_lock_release(lk);
}

/* Basic mem primitives needed by allocator & compiler */
EXP void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n >= 8) { *(uint64_t *)d = *(const uint64_t *)s; d += 8; s += 8; n -= 8; }
    while (n--) *d++ = *s++;
    return dst;
}
EXP void *__memcpy_chk(void *dst, const void *src, size_t n, size_t dstlen) {
    (void)dstlen;
    return memcpy(dst, src, n);
}
EXP void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d == s || n == 0) return dst;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        d += n; s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}
EXP void *memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    uint8_t b = (uint8_t)c;
    uint64_t w = 0x0101010101010101ULL * b;
    while (n >= 8) { *(uint64_t *)d = w; d += 8; n -= 8; }
    while (n--) *d++ = b;
    return dst;
}
EXP int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *p = (const uint8_t *)a, *q = (const uint8_t *)b;
    for (size_t i = 0; i < n; i++) if (p[i] != q[i]) return (int)p[i] - (int)q[i];
    return 0;
}
EXP int bcmp(const void *a, const void *b, size_t n) { return memcmp(a, b, n); }
EXP void *memchr(const void *s, int c, size_t n) {
    const uint8_t *p = (const uint8_t *)s;
    for (size_t i = 0; i < n; i++) if (p[i] == (uint8_t)c) return (void *)(p + i);
    return NULL;
}

/* ---------- mmap / munmap / mprotect / mremap ---------- */
EXP void *mmap64(void *addr, size_t len, int prot, int flags, int fd, int64_t off) {
    int64_t r = lx_sc6(NR_mmap, (int64_t)(uintptr_t)addr, (int64_t)len, prot, flags, fd, (int64_t)off);
    if (r < 0 && r >= -4095) { *__errno_location() = (int)(-r); return (void *)-1; }
    return (void *)(uintptr_t)r;
}
EXP int munmap(void *addr, size_t len) {
    return (int)lx_ret(lx_sc2(NR_munmap, (int64_t)(uintptr_t)addr, (int64_t)len));
}
EXP int mprotect(void *addr, size_t len, int prot) {
    return (int)lx_ret(lx_sc3(NR_mprotect, (int64_t)(uintptr_t)addr, (int64_t)len, prot));
}
EXP void *mremap(void *old_addr, size_t old_sz, size_t new_sz, int flags, ...) {
    int64_t r = lx_sc4(NR_mremap, (int64_t)(uintptr_t)old_addr, (int64_t)old_sz, (int64_t)new_sz, flags);
    if (r < 0 && r >= -4095) { *__errno_location() = (int)(-r); return (void *)-1; }
    return (void *)(uintptr_t)r;
}

/* ---------- Thread-safe slab + segregated free-list allocator backed by mmap ---------- */
#define LX_ALLOC_MAGIC 0x43524156474D454DULL
#define LX_ALLOC_MMAP  1ULL
#define LX_ALLOC_SLAB  0ULL
#define LX_NBUCKETS    12 /* 32, 64, 128, 256, 512, 1K, 2K, 4K, 8K, 16K, 32K, 64K */

struct lx_hdr {
    uint64_t magic;
    uint64_t usable;   /* usable bytes for user */
    uint64_t kind;     /* 0 = bucket slab, 1 = direct mmap (total_sz in aux) */
    uint64_t aux;      /* bucket index or mmap total length */
}; /* 32 bytes -> guarantees 16-byte alignment */

struct lx_free_node {
    struct lx_hdr h;
    struct lx_free_node *next;
};

static volatile int g_alloc_lock = 0;
static struct lx_free_node *g_buckets[LX_NBUCKETS];
static uint8_t *g_slab_cur = NULL;
static size_t   g_slab_rem = 0;

static int lx_size_to_bucket(size_t sz, size_t *out_cap) {
    size_t cap = 32;
    for (int i = 0; i < LX_NBUCKETS; i++) {
        if (sz <= cap) { *out_cap = cap; return i; }
        cap <<= 1;
    }
    return -1;
}

static void *lx_alloc_internal(size_t sz) {
    if (sz == 0) sz = 16;
    size_t cap = 0;
    int bi = lx_size_to_bucket(sz, &cap);
    if (bi >= 0) {
        lx_spin_lock(&g_alloc_lock);
        if (g_buckets[bi]) {
            struct lx_free_node *fn = g_buckets[bi];
            g_buckets[bi] = fn->next;
            lx_spin_unlock(&g_alloc_lock);
            fn->h.magic = LX_ALLOC_MAGIC;
            fn->h.usable = cap;
            fn->h.kind = LX_ALLOC_SLAB;
            fn->h.aux = (uint64_t)bi;
            return (void *)(&fn->h + 1);
        }
        size_t need = sizeof(struct lx_hdr) + cap;
        if (g_slab_rem < need) {
            size_t slab_sz = 1024 * 1024; /* 1 MiB slab */
            int64_t r = lx_sc6(NR_mmap, 0, (int64_t)slab_sz, 3, 0x22, -1, 0);
            if (r < 0 && r >= -4095) {
                lx_spin_unlock(&g_alloc_lock);
                *__errno_location() = 12;
                return NULL;
            }
            g_slab_cur = (uint8_t *)(uintptr_t)r;
            g_slab_rem = slab_sz;
        }
        struct lx_hdr *h = (struct lx_hdr *)g_slab_cur;
        g_slab_cur += need;
        g_slab_rem -= need;
        lx_spin_unlock(&g_alloc_lock);
        h->magic = LX_ALLOC_MAGIC;
        h->usable = cap;
        h->kind = LX_ALLOC_SLAB;
        h->aux = (uint64_t)bi;
        return (void *)(h + 1);
    }
    /* Large allocation -> direct mmap */
    size_t total = (sizeof(struct lx_hdr) + sz + 4095ULL) & ~4095ULL;
    int64_t r = lx_sc6(NR_mmap, 0, (int64_t)total, 3, 0x22, -1, 0);
    if (r < 0 && r >= -4095) { *__errno_location() = 12; return NULL; }
    struct lx_hdr *h = (struct lx_hdr *)(uintptr_t)r;
    h->magic = LX_ALLOC_MAGIC;
    h->usable = total - sizeof(struct lx_hdr);
    h->kind = LX_ALLOC_MMAP;
    h->aux = total;
    return (void *)(h + 1);
}

EXP void *malloc(size_t sz) {
    return lx_alloc_internal(sz);
}

EXP void free(void *p) {
    if (!p) return;
    struct lx_hdr *h = ((struct lx_hdr *)p) - 1;
    if (h->magic != LX_ALLOC_MAGIC) {
        /* Aligned allocation indirection */
        uint64_t *tag = ((uint64_t *)p) - 2;
        if (tag[1] == 0xA119A119A119A119ULL) {
            free((void *)(uintptr_t)tag[0]);
        }
        return;
    }
    if (h->kind == LX_ALLOC_MMAP) {
        size_t total = (size_t)h->aux;
        h->magic = 0;
        lx_sc2(NR_munmap, (int64_t)(uintptr_t)h, (int64_t)total);
        return;
    }
    int bi = (int)h->aux;
    if (bi >= 0 && bi < LX_NBUCKETS) {
        struct lx_free_node *fn = (struct lx_free_node *)h;
        lx_spin_lock(&g_alloc_lock);
        fn->next = g_buckets[bi];
        g_buckets[bi] = fn;
        lx_spin_unlock(&g_alloc_lock);
    }
}

EXP void *calloc(size_t nmemb, size_t size) {
    if (nmemb && size > ((size_t)-1) / nmemb) { *__errno_location() = 12; return NULL; }
    size_t tot = nmemb * size;
    void *p = lx_alloc_internal(tot);
    if (p) memset(p, 0, tot);
    return p;
}

EXP void *realloc(void *p, size_t sz) {
    if (!p) return malloc(sz);
    if (sz == 0) { free(p); return NULL; }
    struct lx_hdr *h = ((struct lx_hdr *)p) - 1;
    if (h->magic == LX_ALLOC_MAGIC && h->usable >= sz) return p;
    void *np = malloc(sz);
    if (!np) return NULL;
    size_t old_sz = (h->magic == LX_ALLOC_MAGIC) ? (size_t)h->usable : sz;
    if (old_sz > sz) old_sz = sz;
    memcpy(np, p, old_sz);
    free(p);
    return np;
}

EXP int posix_memalign(void **memptr, size_t alignment, size_t size) {
    if (!memptr || alignment < sizeof(void *) || (alignment & (alignment - 1)) != 0) return 22;
    if (alignment <= 16) {
        void *p = malloc(size);
        if (!p) return 12;
        *memptr = p;
        return 0;
    }
    void *raw = malloc(size + alignment + 16);
    if (!raw) return 12;
    uintptr_t a = ((uintptr_t)raw + 16 + alignment - 1) & ~(alignment - 1);
    uint64_t *tag = ((uint64_t *)a) - 2;
    tag[0] = (uint64_t)(uintptr_t)raw;
    tag[1] = 0xA119A119A119A119ULL;
    *memptr = (void *)a;
    return 0;
}

#endif
