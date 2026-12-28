/* apps/lx_rt_pthread.h - Ring 3 pthreads (clone+futex+TLS), semaphores, and libcurl.so.4 shim */
#ifndef LX_RT_PTHREAD_H
#define LX_RT_PTHREAD_H

#include "lx_rt_sys.h"

#define LX_MAX_KEYS 64
#define LX_CLONE_THREAD_FLAGS (0x00000100 | 0x00000200 | 0x00000400 | 0x00000800 | 0x00010000 | 0x00080000 | 0x00200000 | 0x01000000)
/* CLONE_VM|CLONE_FS|CLONE_FILES|CLONE_SIGHAND|CLONE_THREAD|CLONE_SETTLS|CLONE_CHILD_CLEARTID|CLONE_CHILD_SETTID */

struct lx_thread_desc {
    uint64_t self_ptr;   /* +0x00 (%fs:0) */
    uint64_t dtv_ptr;    /* +0x08 (%fs:8) */
    uint64_t self_ptr2;  /* +0x10 (%fs:16) */
    uint64_t multi;      /* +0x18 */
    uint64_t sysinfo;    /* +0x20 */
    uint64_t canary;     /* +0x28 (%fs:0x28) */
    uint64_t ptr_guard;  /* +0x30 */
    uint64_t pad38;      /* +0x38 */
    int      err_val;    /* +0x40 (errno) */
    int      tid_val;    /* +0x44 (cleared by kernel on SYS_exit via CLONE_CHILD_CLEARTID!) */
    int      detached;   /* +0x48 */
    int      pad4c;      /* +0x4c */
    void    *stack_base; /* +0x50 */
    size_t   stack_size; /* +0x58 */
    void    *retval;     /* +0x60 */
    void    *mmap_base;  /* +0x68 */
    size_t   mmap_size;  /* +0x70 */
};

static volatile int g_key_lock = 0;
static uint8_t g_key_used[LX_MAX_KEYS];
static void (*g_key_dtor[LX_MAX_KEYS])(void *);

typedef struct {
    size_t stack_size;
    void  *stack_addr;
    size_t guard_size;
    int    detach_state;
} lx_pthread_attr_t;

static void lx_thread_run_trampoline(void *(*fn)(void *), void *arg, struct lx_thread_desc *td) {
    void *ret = fn(arg);
    td->retval = ret;
    /* Call pthread_key destructors if any */
    void **tsd = (void **)((uint8_t *)td + 0x200);
    for (int i = 0; i < LX_MAX_KEYS; i++) {
        if (g_key_used[i] && g_key_dtor[i] && tsd[i]) {
            void *val = tsd[i];
            tsd[i] = NULL;
            g_key_dtor[i](val);
        }
    }
    lx_sc1(NR_exit, 0);
    for (;;) __asm__ volatile("pause");
}

/* Inline asm SYS_clone wrapper that switches cleanly to child_sp and calls lx_thread_run_trampoline */
static int64_t lx_clone_spawn(uint64_t flags, void *child_sp, int *ptid, int *ctid, void *tls,
                           void *(*fn)(void *), void *arg, struct lx_thread_desc *td) {
    uint64_t *sp = (uint64_t *)((uintptr_t)child_sp & ~15ULL);
    *--sp = (uint64_t)(uintptr_t)lx_thread_run_trampoline;
    *--sp = (uint64_t)(uintptr_t)td;
    *--sp = (uint64_t)(uintptr_t)arg;
    *--sp = (uint64_t)(uintptr_t)fn;
    int64_t ret;
    register int64_t r10 __asm__("r10") = (int64_t)(uintptr_t)ctid;
    register int64_t r8  __asm__("r8")  = (int64_t)(uintptr_t)tls;
    __asm__ volatile(
        "movq $56, %%rax\n\t"
        "syscall\n\t"
        "testq %%rax, %%rax\n\t"
        "jnz 1f\n\t"
        "popq %%rdi\n\t"
        "popq %%rsi\n\t"
        "popq %%rdx\n\t"
        "popq %%rcx\n\t"
        "andq $-16, %%rsp\n\t"
        "call *%%rcx\n\t"
        "1:\n\t"
        : "=a"(ret)
        : "D"(flags), "S"(sp), "d"(ptid), "r"(r10), "r"(r8)
        : "rcx", "r11", "memory"
    );
    return ret;
}

EXP uint64_t pthread_self(void) {
    uint64_t fs = lx_get_fs_base();
    return fs ? fs : 1ULL;
}

EXP int pthread_attr_init(void *attr_p) {
    if (!attr_p) return 22;
    lx_pthread_attr_t *a = (lx_pthread_attr_t *)attr_p;
    a->stack_size = 256 * 1024;
    a->stack_addr = NULL;
    a->guard_size = 4096;
    a->detach_state = 0;
    return 0;
}
EXP int pthread_attr_destroy(void *attr_p) { (void)attr_p; return 0; }
EXP int pthread_attr_setstacksize(void *attr_p, size_t sz) {
    if (!attr_p) return 22;
    lx_pthread_attr_t *a = (lx_pthread_attr_t *)attr_p;
    if (sz < 65536) sz = 65536;
    if (sz > 2 * 1024 * 1024) sz = 2 * 1024 * 1024;
    a->stack_size = sz;
    return 0;
}
EXP int pthread_attr_getstack(const void *attr_p, void **stackaddr, size_t *stacksize) {
    if (!attr_p) return 22;
    const lx_pthread_attr_t *a = (const lx_pthread_attr_t *)attr_p;
    if (stackaddr) *stackaddr = a->stack_addr;
    if (stacksize) *stacksize = a->stack_size;
    return 0;
}
EXP int pthread_attr_getguardsize(const void *attr_p, size_t *guardsize) {
    if (!attr_p) return 22;
    const lx_pthread_attr_t *a = (const lx_pthread_attr_t *)attr_p;
    if (guardsize) *guardsize = a->guard_size;
    return 0;
}
EXP int pthread_getattr_np(uint64_t thr, void *attr_p) {
    if (!attr_p) return 22;
    lx_pthread_attr_t *a = (lx_pthread_attr_t *)attr_p;
    a->guard_size = 4096;
    a->detach_state = 0;
    if (thr >= 0x400000ULL) {
        struct lx_thread_desc *td = (struct lx_thread_desc *)(uintptr_t)thr;
        if (td->stack_base && td->stack_size) {
            a->stack_addr = td->stack_base;
            a->stack_size = td->stack_size;
            return 0;
        }
    }
    /* Fallback: report main stack */
    a->stack_addr = (void *)(0x00007FFFFFF00000ULL - 512ULL * 1024ULL);
    a->stack_size = 512ULL * 1024ULL;
    return 0;
}

EXP int pthread_create(uint64_t *out_thr, const void *attr_p, void *(*start_routine)(void *), void *arg) {
    if (!out_thr || !start_routine) return 22;
    size_t st_sz = 256 * 1024;
    if (attr_p) {
        const lx_pthread_attr_t *a = (const lx_pthread_attr_t *)attr_p;
        if (a->stack_size >= 65536 && a->stack_size <= 2 * 1024 * 1024) st_sz = a->stack_size;
    }
    st_sz = (st_sz + 4095ULL) & ~4095ULL;

    /* Query main PT_TLS from kernel */
    uint64_t tls_info[4] = { 0, 0, 0, 0 };
    lx_sc2(NR_arch_prctl, 0x2001, (int64_t)(uintptr_t)tls_info);
    size_t tls_sz = (size_t)((tls_info[2] + 15ULL) & ~15ULL);
    if (tls_sz < 64) tls_sz = 64;
    size_t tls_pre = (tls_sz + 4095ULL) & ~4095ULL;
    size_t total_sz = st_sz + tls_pre + 8192;

    int64_t r = lx_sc6(NR_mmap, 0, (int64_t)total_sz, 3, 0x22, -1, 0);
    if (r < 0 && r >= -4095) return 11; /* EAGAIN */
    uint8_t *base = (uint8_t *)(uintptr_t)r;
    uint8_t *stack_top = base + st_sz;
    uint8_t *fs_ptr = stack_top + tls_pre;

    if (tls_info[0] && tls_info[1] > 0 && tls_info[1] <= tls_sz) {
        memcpy(fs_ptr - tls_sz, (const void *)(uintptr_t)tls_info[0], (size_t)tls_info[1]);
    }
    struct lx_thread_desc *td = (struct lx_thread_desc *)fs_ptr;
    td->self_ptr = (uint64_t)(uintptr_t)fs_ptr;
    td->dtv_ptr = (uint64_t)(uintptr_t)(fs_ptr + 0x100);
    td->self_ptr2 = td->self_ptr;
    td->multi = 1;
    td->canary = 0x5A17C0DE1234AB00ULL;
    td->ptr_guard = 0xC0FFEE1928374655ULL;
    td->stack_base = base;
    td->stack_size = st_sz;
    td->mmap_base = base;
    td->mmap_size = total_sz;
    td->tid_val = 1;

    uint64_t *dtv = (uint64_t *)(fs_ptr + 0x100);
    dtv[0] = 1;
    dtv[1] = (uint64_t)(uintptr_t)(fs_ptr - tls_sz);
    dtv[2] = 0;

    int64_t ctid = lx_clone_spawn(LX_CLONE_THREAD_FLAGS, stack_top, &td->tid_val, &td->tid_val, fs_ptr, start_routine, arg, td);
    if (ctid < 0) {
        lx_sc2(NR_munmap, (int64_t)(uintptr_t)base, (int64_t)total_sz);
        return 11;
    }
    *out_thr = (uint64_t)(uintptr_t)td;
    return 0;
}

EXP int pthread_join(uint64_t thr, void **retval) {
    if (thr < 0x400000ULL) return 22;
    struct lx_thread_desc *td = (struct lx_thread_desc *)(uintptr_t)thr;
    for (;;) {
        int v = __sync_val_compare_and_swap(&td->tid_val, 0, 0);
        if (v == 0) break;
        lx_sc6(NR_futex, (int64_t)(uintptr_t)&td->tid_val, 0 /* FUTEX_WAIT */, v, 0, 0, 0);
    }
    if (retval) *retval = td->retval;
    void *mb = td->mmap_base;
    size_t ms = td->mmap_size;
    if (mb && ms) lx_sc2(NR_munmap, (int64_t)(uintptr_t)mb, (int64_t)ms);
    return 0;
}

EXP int pthread_detach(uint64_t thr) {
    if (thr >= 0x400000ULL) {
        struct lx_thread_desc *td = (struct lx_thread_desc *)(uintptr_t)thr;
        td->detached = 1;
    }
    return 0;
}

EXP int pthread_setname_np(uint64_t thr, const char *name) { (void)thr; (void)name; return 0; }

/* ---------- pthread_once ---------- */
EXP int pthread_once(volatile int *once_ctrl, void (*init_routine)(void)) {
    if (!once_ctrl || !init_routine) return 22;
    if (__sync_val_compare_and_swap(once_ctrl, 0, 1) == 0) {
        init_routine();
        __sync_lock_release(once_ctrl);
        *once_ctrl = 2;
        lx_sc6(NR_futex, (int64_t)(uintptr_t)once_ctrl, 1 /* FUTEX_WAKE */, 0x7FFFFFFF, 0, 0, 0);
        return 0;
    }
    while (*once_ctrl != 2) {
        lx_sc6(NR_futex, (int64_t)(uintptr_t)once_ctrl, 0, 1, 0, 0, 0);
    }
    return 0;
}

/* ---------- pthread_mutex (normal + recursive, futex-backed, fits inside 40-byte Linux pthread_mutex_t) ---------- */
struct lx_mutex {
    volatile int lock;   /* 0 = free, 1 = locked */
    int          kind;   /* 1 = PTHREAD_MUTEX_RECURSIVE */
    uint64_t     owner;
    int          count;
};

EXP int pthread_mutexattr_init(void *a) { if (a) *(int *)a = 0; return 0; }
EXP int pthread_mutexattr_destroy(void *a) { (void)a; return 0; }
EXP int pthread_mutexattr_settype(void *a, int type) { if (a) *(int *)a = type; return 0; }

EXP int pthread_mutex_init(void *mp, const void *ap) {
    if (!mp) return 22;
    struct lx_mutex *m = (struct lx_mutex *)mp;
    m->lock = 0;
    m->kind = ap ? *(const int *)ap : 0;
    m->owner = 0;
    m->count = 0;
    return 0;
}
EXP int pthread_mutex_destroy(void *mp) { (void)mp; return 0; }

EXP int pthread_mutex_trylock(void *mp) {
    if (!mp) return 22;
    struct lx_mutex *m = (struct lx_mutex *)mp;
    uint64_t me = pthread_self();
    if (m->kind == 1 && m->lock && m->owner == me) {
        m->count++;
        return 0;
    }
    if (__sync_val_compare_and_swap(&m->lock, 0, 1) == 0) {
        m->owner = me;
        m->count = 1;
        return 0;
    }
    return 16; /* EBUSY */
}

EXP int pthread_mutex_lock(void *mp) {
    if (!mp) return 22;
    struct lx_mutex *m = (struct lx_mutex *)mp;
    uint64_t me = pthread_self();
    if (m->kind == 1 && m->lock && m->owner == me) {
        m->count++;
        return 0;
    }
    while (__sync_val_compare_and_swap(&m->lock, 0, 1) != 0) {
        lx_sc6(NR_futex, (int64_t)(uintptr_t)&m->lock, 0 /* FUTEX_WAIT */, 1, 0, 0, 0);
    }
    m->owner = me;
    m->count = 1;
    return 0;
}

EXP int pthread_mutex_unlock(void *mp) {
    if (!mp) return 22;
    struct lx_mutex *m = (struct lx_mutex *)mp;
    if (m->kind == 1 && m->count > 1) {
        m->count--;
        return 0;
    }
    m->owner = 0;
    m->count = 0;
    __sync_lock_release(&m->lock);
    lx_sc6(NR_futex, (int64_t)(uintptr_t)&m->lock, 1 /* FUTEX_WAKE */, 1, 0, 0, 0);
    return 0;
}

/* ---------- pthread_cond (futex-backed, fits inside 48-byte Linux pthread_cond_t) ---------- */
struct lx_cond {
    volatile int seq;
};

EXP int pthread_cond_init(void *cp, const void *ap) {
    (void)ap;
    if (cp) ((struct lx_cond *)cp)->seq = 0;
    return 0;
}
EXP int pthread_cond_destroy(void *cp) { (void)cp; return 0; }
EXP int pthread_cond_wait(void *cp, void *mp) {
    if (!cp || !mp) return 22;
    struct lx_cond *c = (struct lx_cond *)cp;
    int s = c->seq;
    pthread_mutex_unlock(mp);
    lx_sc6(NR_futex, (int64_t)(uintptr_t)&c->seq, 0 /* FUTEX_WAIT */, s, 0, 0, 0);
    pthread_mutex_lock(mp);
    return 0;
}
EXP int pthread_cond_signal(void *cp) {
    if (!cp) return 22;
    struct lx_cond *c = (struct lx_cond *)cp;
    __sync_fetch_and_add(&c->seq, 1);
    lx_sc6(NR_futex, (int64_t)(uintptr_t)&c->seq, 1 /* FUTEX_WAKE */, 1, 0, 0, 0);
    return 0;
}
EXP int pthread_cond_broadcast(void *cp) {
    if (!cp) return 22;
    struct lx_cond *c = (struct lx_cond *)cp;
    __sync_fetch_and_add(&c->seq, 1);
    lx_sc6(NR_futex, (int64_t)(uintptr_t)&c->seq, 1 /* FUTEX_WAKE */, 0x7FFFFFFF, 0, 0, 0);
    return 0;
}

/* ---------- pthread_key (per-thread TSD stored at fs_base + 0x200) ---------- */
static void *g_fallback_tsd[LX_MAX_KEYS];

static void **lx_tsd_array(void) {
    uint64_t fs = lx_get_fs_base();
    if (fs >= 0x400000ULL) return (void **)(uintptr_t)(fs + 0x200ULL);
    return g_fallback_tsd;
}

EXP int pthread_key_create(uint32_t *key, void (*dtor)(void *)) {
    if (!key) return 22;
    lx_spin_lock(&g_key_lock);
    for (uint32_t i = 0; i < LX_MAX_KEYS; i++) {
        if (!g_key_used[i]) {
            g_key_used[i] = 1;
            g_key_dtor[i] = dtor;
            *key = i;
            lx_spin_unlock(&g_key_lock);
            return 0;
        }
    }
    lx_spin_unlock(&g_key_lock);
    return 11;
}
EXP int __pthread_key_create(uint32_t *key, void (*dtor)(void *)) {
    return pthread_key_create(key, dtor);
}
EXP int pthread_key_delete(uint32_t key) {
    if (key >= LX_MAX_KEYS) return 22;
    lx_spin_lock(&g_key_lock);
    g_key_used[key] = 0;
    g_key_dtor[key] = NULL;
    lx_spin_unlock(&g_key_lock);
    return 0;
}
EXP void *pthread_getspecific(uint32_t key) {
    if (key >= LX_MAX_KEYS) return NULL;
    return lx_tsd_array()[key];
}
EXP int pthread_setspecific(uint32_t key, const void *val) {
    if (key >= LX_MAX_KEYS) return 22;
    lx_tsd_array()[key] = (void *)val;
    return 0;
}

/* ---------- POSIX semaphores (sem_init / destroy / wait / post) ---------- */
struct lx_sem {
    volatile int val;
};
EXP int sem_init(void *sp, int pshared, unsigned int value) {
    (void)pshared;
    if (!sp) return -1;
    ((struct lx_sem *)sp)->val = (int)value;
    return 0;
}
EXP int sem_destroy(void *sp) { (void)sp; return 0; }
EXP int sem_wait(void *sp) {
    if (!sp) return -1;
    struct lx_sem *s = (struct lx_sem *)sp;
    for (;;) {
        int v = s->val;
        if (v > 0) {
            if (__sync_val_compare_and_swap(&s->val, v, v - 1) == v) return 0;
        } else {
            lx_sc6(NR_futex, (int64_t)(uintptr_t)&s->val, 0 /* FUTEX_WAIT */, 0, 0, 0, 0);
        }
    }
}
EXP int sem_post(void *sp) {
    if (!sp) return -1;
    struct lx_sem *s = (struct lx_sem *)sp;
    __sync_fetch_and_add(&s->val, 1);
    lx_sc6(NR_futex, (int64_t)(uintptr_t)&s->val, 1 /* FUTEX_WAKE */, 1, 0, 0, 0);
    return 0;
}

/* ---------- libcurl.so.4 clean easy/multi shim (22 functions for DDNet-Server) ---------- */
struct lx_curl_slist {
    char *data;
    struct lx_curl_slist *next;
};
struct lx_curl_easy {
    int magic;
    int64_t http_code;
    void *priv;
};
struct lx_curl_multi {
    int magic;
    int wake_flag;
};
struct lx_curl_ver_info {
    int age;
    const char *version;
    unsigned int version_num;
    const char *host;
    int features;
    const char *ssl_version;
    int64_t ssl_version_num;
    const char *libz_version;
    const char *const *protocols;
};

static const char *const g_curl_protos[] = { "http", "https", NULL };
static struct lx_curl_ver_info g_curl_vinfo = {
    3, "8.4.0-cravgos", 0x080400, "x86_64-pc-linux-gnu", 0, "OpenSSL/3.0", 0, "1.3", g_curl_protos
};

EXP int curl_global_init(int64_t flags) { (void)flags; return 0; }
EXP void curl_global_cleanup(void) {}
EXP void *curl_easy_init(void) {
    struct lx_curl_easy *e = (struct lx_curl_easy *)calloc(1, sizeof(*e));
    if (e) e->magic = 0x4355524C;
    return e;
}
EXP void curl_easy_cleanup(void *h) { if (h) free(h); }
EXP int curl_easy_setopt(void *h, int opt, ...) {
    if (!h) return 43;
    va_list ap; va_start(ap, opt);
    if (opt == 10103) ((struct lx_curl_easy *)h)->priv = va_arg(ap, void *); /* CURLOPT_PRIVATE */
    va_end(ap);
    return 0;
}
EXP int curl_easy_getinfo(void *h, int info, ...) {
    if (!h) return 43;
    va_list ap; va_start(ap, info);
    int type = info & 0xF00000;
    if (type == 0x200000) { int64_t *p = va_arg(ap, int64_t *); if (p) *p = 0; }
    else if (type == 0x300000) { double *p = va_arg(ap, double *); if (p) *p = 0.0; }
    else if (type == 0x100000) {
        void **p = va_arg(ap, void **);
        if (p) *p = (info == (0x100000 + 21)) ? ((struct lx_curl_easy *)h)->priv : (void *)"";
    }
    va_end(ap);
    return 0;
}
EXP char *curl_easy_escape(void *h, const char *str, int len) {
    (void)h;
    if (!str) return NULL;
    if (len <= 0) { len = 0; while (str[len]) len++; }
    char *out = (char *)malloc((size_t)len * 3 + 1);
    if (!out) return NULL;
    static const char hx[] = "0123456789ABCDEF";
    int o = 0;
    for (int i = 0; i < len; i++) {
        uint8_t c = (uint8_t)str[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~') {
            out[o++] = (char)c;
        } else {
            out[o++] = '%'; out[o++] = hx[c >> 4]; out[o++] = hx[c & 15];
        }
    }
    out[o] = 0;
    return out;
}
EXP void curl_free(void *p) { free(p); }
EXP const char *curl_easy_strerror(int code) { return (code == 0) ? "No error" : "Curl offline stub"; }
EXP int64_t curl_getdate(const char *p, const int64_t *unused) { (void)p; (void)unused; return 0; }
EXP struct lx_curl_slist *curl_slist_append(struct lx_curl_slist *list, const char *s) {
    struct lx_curl_slist *n = (struct lx_curl_slist *)calloc(1, sizeof(*n));
    if (!n) return NULL;
    size_t l = 0; if (s) while (s[l]) l++;
    n->data = (char *)malloc(l + 1);
    if (n->data) { if (s) memcpy(n->data, s, l); n->data[l] = 0; }
    if (!list) return n;
    struct lx_curl_slist *cur = list;
    while (cur->next) cur = cur->next;
    cur->next = n;
    return list;
}
EXP void curl_slist_free_all(struct lx_curl_slist *list) {
    while (list) { struct lx_curl_slist *nx = list->next; free(list->data); free(list); list = nx; }
}
EXP void *curl_version_info(int age) { (void)age; return &g_curl_vinfo; }
EXP void *curl_multi_init(void) { return calloc(1, sizeof(struct lx_curl_multi)); }
EXP int curl_multi_cleanup(void *m) { free(m); return 0; }
EXP int curl_multi_add_handle(void *m, void *e) { (void)m; (void)e; return 0; }
EXP int curl_multi_remove_handle(void *m, void *e) { (void)m; (void)e; return 0; }
EXP int curl_multi_perform(void *m, int *running) { (void)m; if (running) *running = 0; return 0; }
EXP int curl_multi_poll(void *m, void *extra, unsigned int nextra, int timeout_ms, int *numfds) {
    (void)extra; (void)nextra;
    if (numfds) *numfds = 0;
    struct lx_curl_multi *cm = (struct lx_curl_multi *)m;
    if (cm && __sync_lock_test_and_set(&cm->wake_flag, 0)) return 0;
    if (timeout_ms > 0) {
        int ms = (timeout_ms > 50) ? 50 : timeout_ms;
        int64_t ts[2] = { ms / 1000, (ms % 1000) * 1000000LL };
        lx_sc2(NR_nanosleep, (int64_t)(uintptr_t)ts, 0);
    }
    return 0;
}
EXP int curl_multi_wakeup(void *m) {
    struct lx_curl_multi *cm = (struct lx_curl_multi *)m;
    if (cm) cm->wake_flag = 1;
    return 0;
}
EXP void *curl_multi_info_read(void *m, int *msgs_in_queue) {
    (void)m;
    if (msgs_in_queue) *msgs_in_queue = 0;
    return NULL;
}
EXP const char *curl_multi_strerror(int code) { return (code == 0) ? "No error" : "Curl multi error"; }

#endif
