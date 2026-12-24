/* kheap.h - быстрая O(1) динамическая куча в верхней памяти (сегрегированный free-list + coalescing).
 * Блоки выровнены по 16 байт, свободные соседние блоки автоматически объединяются (coalescing). */
#ifndef KHEAP_H
#define KHEAP_H

#define KH_MAGIC 0x4B485031u /* "KHP1" */
#define KH_BINS  10

struct kh_hdr {
    u64 size;            /* размер полезной области (без заголовка), кратен 16, >= 16 */
    u32 used;            /* 1 = занят, 0 = свободен */
    u32 magic;           /* KH_MAGIC */
    struct kh_hdr *next;
    struct kh_hdr *prev;
};

struct kh_fnode {
    struct kh_hdr *fprev;
    struct kh_hdr *fnext;
};

static struct kh_hdr *kh_head;
static struct kh_hdr *kh_bins[KH_BINS];
static u64 kh_total_bytes;
static u64 kh_used_bytes;
static u32 kh_block_count;

static int kh_bin_idx(u64 sz) {
    if (sz <= 32u) return 0;
    if (sz <= 64u) return 1;
    if (sz <= 128u) return 2;
    if (sz <= 256u) return 3;
    if (sz <= 512u) return 4;
    if (sz <= 1024u) return 5;
    if (sz <= 4096u) return 6;
    if (sz <= 16384u) return 7;
    if (sz <= 65536u) return 8;
    return 9;
}

static void kh_fl_add(struct kh_hdr *h) {
    int b = kh_bin_idx(h->size);
    struct kh_fnode *fn = (struct kh_fnode *)(h + 1);
    struct kh_hdr *old = kh_bins[b];
    fn->fprev = 0;
    fn->fnext = old;
    if (old) ((struct kh_fnode *)(old + 1))->fprev = h;
    kh_bins[b] = h;
}

static void kh_fl_rem(struct kh_hdr *h) {
    int b = kh_bin_idx(h->size);
    struct kh_fnode *fn = (struct kh_fnode *)(h + 1);
    if (fn->fprev) ((struct kh_fnode *)(fn->fprev + 1))->fnext = fn->fnext;
    else kh_bins[b] = fn->fnext;
    if (fn->fnext) ((struct kh_fnode *)(fn->fnext + 1))->fprev = fn->fprev;
    fn->fprev = 0;
    fn->fnext = 0;
}

static void kheap_init(void *base, u64 size) {
    kh_head = 0; kh_total_bytes = 0; kh_used_bytes = 0; kh_block_count = 0;
    for (int i = 0; i < KH_BINS; i++) kh_bins[i] = 0;
    if (!base || size < 4096u) return;
    uintptr_t p = ((uintptr_t)base + 15u) & ~(uintptr_t)15u;
    uintptr_t end = ((uintptr_t)base + (uintptr_t)size) & ~(uintptr_t)15u;
    if (end <= p + sizeof(struct kh_hdr) + 64u) return;
    struct kh_hdr *h = (struct kh_hdr *)p;
    h->size = (u64)(end - p - sizeof(struct kh_hdr));
    h->used = 0;
    h->magic = KH_MAGIC;
    h->next = 0;
    h->prev = 0;
    kh_head = h;
    kh_total_bytes = h->size;
    kh_block_count = 1;
    kh_fl_add(h);
}

static void *kmalloc(u64 size) {
    if (!kh_head || size == 0) return 0;
    u64 need = (size + 15u) & ~(u64)15u;
    if (need < 16u) need = 16u;
    int b0 = kh_bin_idx(need);
    struct kh_hdr *h = 0;
    for (int b = b0; b < KH_BINS && !h; b++) {
        for (struct kh_hdr *c = kh_bins[b]; c; c = ((struct kh_fnode *)(c + 1))->fnext) {
            if (c->magic != KH_MAGIC) return 0;
            if (c->size >= need) { h = c; break; }
        }
    }
    if (!h) return 0;
    kh_fl_rem(h);
    if (h->size >= need + sizeof(struct kh_hdr) + 32u) {
        struct kh_hdr *n = (struct kh_hdr *)((u8 *)(h + 1) + need);
        n->size = h->size - need - sizeof(struct kh_hdr);
        n->used = 0;
        n->magic = KH_MAGIC;
        n->next = h->next;
        n->prev = h;
        if (h->next) h->next->prev = n;
        h->next = n;
        h->size = need;
        kh_block_count++;
        kh_fl_add(n);
    }
    h->used = 1;
    kh_used_bytes += h->size;
    return (void *)(h + 1);
}

static void kfree(void *ptr) {
    if (!ptr || !kh_head) return;
    struct kh_hdr *h = ((struct kh_hdr *)ptr) - 1;
    if (h->magic != KH_MAGIC || !h->used) return;
    h->used = 0;
    if (kh_used_bytes >= h->size) kh_used_bytes -= h->size;
    else kh_used_bytes = 0;
    if (h->next && h->next->magic == KH_MAGIC && !h->next->used) {
        struct kh_hdr *n = h->next;
        kh_fl_rem(n);
        h->size += sizeof(struct kh_hdr) + n->size;
        h->next = n->next;
        if (n->next) n->next->prev = h;
        n->magic = 0;
        if (kh_block_count > 1) kh_block_count--;
    }
    if (h->prev && h->prev->magic == KH_MAGIC && !h->prev->used) {
        struct kh_hdr *p = h->prev;
        kh_fl_rem(p);
        p->size += sizeof(struct kh_hdr) + h->size;
        p->next = h->next;
        if (h->next) h->next->prev = p;
        h->magic = 0;
        if (kh_block_count > 1) kh_block_count--;
        h = p;
    }
    kh_fl_add(h);
}

static void *kcalloc(u64 nmemb, u64 size) {
    if (!nmemb || !size) return 0;
    if (nmemb > (~(u64)0) / size) return 0;
    u64 tot = nmemb * size;
    u8 *p = (u8 *)kmalloc(tot);
    if (!p) return 0;
    for (u64 i = 0; i < tot; i++) p[i] = 0;
    return p;
}

static void *krealloc(void *ptr, u64 size) {
    if (!ptr) return kmalloc(size);
    if (size == 0) { kfree(ptr); return 0; }
    struct kh_hdr *h = ((struct kh_hdr *)ptr) - 1;
    if (h->magic != KH_MAGIC || !h->used) return 0;
    u64 need = (size + 15u) & ~(u64)15u;
    if (need < 16u) need = 16u;
    if (h->size >= need) return ptr;
    /* пробуем расширить на месте за счёт следующего свободного блока */
    if (h->next && h->next->magic == KH_MAGIC && !h->next->used &&
        h->size + sizeof(struct kh_hdr) + h->next->size >= need) {
        struct kh_hdr *n = h->next;
        kh_fl_rem(n);
        u64 old_sz = h->size;
        h->size += sizeof(struct kh_hdr) + n->size;
        h->next = n->next;
        if (n->next) n->next->prev = h;
        n->magic = 0;
        if (kh_block_count > 1) kh_block_count--;
        kh_used_bytes += (h->size - old_sz);
        if (h->size >= need + sizeof(struct kh_hdr) + 32u) {
            struct kh_hdr *r = (struct kh_hdr *)((u8 *)(h + 1) + need);
            r->size = h->size - need - sizeof(struct kh_hdr);
            r->used = 0;
            r->magic = KH_MAGIC;
            r->next = h->next;
            r->prev = h;
            if (h->next) h->next->prev = r;
            h->next = r;
            kh_used_bytes -= (h->size - need);
            h->size = need;
            kh_block_count++;
            kh_fl_add(r);
        }
        return ptr;
    }
    void *np = kmalloc(size);
    if (!np) return 0;
    u64 cp = h->size < size ? h->size : size;
    const u8 *s = (const u8 *)ptr;
    u8 *d = (u8 *)np;
    for (u64 i = 0; i < cp; i++) d[i] = s[i];
    kfree(ptr);
    return np;
}

static void *kmalloc_aligned(u64 size, u64 align) {
    if (align < 16u) align = 16u;
    void *raw = kmalloc(size + align + sizeof(void *));
    if (!raw) return 0;
    uintptr_t a = ((uintptr_t)raw + sizeof(void *) + (uintptr_t)(align - 1u)) & ~(uintptr_t)(align - 1u);
    ((void **)a)[-1] = raw;
    return (void *)a;
}

static void kfree_aligned(void *ptr) {
    if (!ptr) return;
    kfree(((void **)ptr)[-1]);
}

static void kheap_stats(u64 *used_out, u64 *free_out, u64 *total_out, u32 *blocks_out) {
    u64 fr = (kh_total_bytes > kh_used_bytes) ? (kh_total_bytes - kh_used_bytes) : 0;
    if (used_out) *used_out = kh_used_bytes;
    if (free_out) *free_out = fr;
    if (total_out) *total_out = kh_total_bytes;
    if (blocks_out) *blocks_out = kh_block_count;
}

#endif
