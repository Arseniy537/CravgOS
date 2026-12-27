/* fs.h - безлимитная динамическая файловая система в памяти (RAMFS v3).
 * Чистый C. Файлы растут динамически через kheap (или malloc в хост-тестах) — лимита 8192 Б больше нет. */
#ifndef FS_H
#define FS_H

#ifndef FS_NO_STDLIB
#include <stdlib.h>
#endif

#define FS_MAXN 256
#define FS_FSZ  8192        /* оставлен только для буферов буфера обмена/редактора; размер файлов не ограничен */
#ifndef FS_ATTR
#define FS_ATTR
#endif
#define FS_NAME 48

#define FS_EBAD      -1
#define FS_EEXIST    -2
#define FS_EFULL     -3
#define FS_ENOENT    -4
#define FS_ENOTDIR   -5
#define FS_EISDIR    -6
#define FS_ENOTEMPTY -7
#define FS_EBUSY     -8

struct fsnode {
    char name[FS_NAME];
    u8   used, dir;
    u16  parent;
    u32  size;
    u32  cap;
};

static struct fsnode fsn[FS_MAXN] FS_ATTR;
static u8 *fsdata[FS_MAXN] FS_ATTR;
static int fs_cwd;

static void *(*fs_alloc_fn)(unsigned long long);
static void *(*fs_realloc_fn)(void *, unsigned long long);
static void  (*fs_free_fn)(void *);

static void fs_set_alloc(void *(*al)(unsigned long long), void *(*re)(void *, unsigned long long), void (*fr)(void *)) {
    fs_alloc_fn = al;
    fs_realloc_fn = re;
    fs_free_fn = fr;
}

static void *fs_mem_alloc(unsigned long long sz) {
    if (fs_alloc_fn) return fs_alloc_fn(sz);
#ifndef FS_NO_STDLIB
    return malloc((size_t)sz);
#else
    (void)sz; return 0;
#endif
}

static void *fs_mem_realloc(void *p, unsigned long long sz) {
    if (fs_realloc_fn) return fs_realloc_fn(p, sz);
#ifndef FS_NO_STDLIB
    return realloc(p, (size_t)sz);
#else
    (void)p; (void)sz; return 0;
#endif
}

static void fs_mem_free(void *p) {
    if (!p) return;
    if (fs_free_fn) { fs_free_fn(p); return; }
#ifndef FS_NO_STDLIB
    free(p);
#endif
}

static void fs_free_node_data(int idx) {
    if (idx > 0 && idx < FS_MAXN) {
        if (fsdata[idx]) { fs_mem_free(fsdata[idx]); fsdata[idx] = 0; }
        fsn[idx].size = 0;
        fsn[idx].cap = 0;
    }
}

static int fs_scmp(const char *a, int alen, const char *b) {
    for (int i = 0; i < alen; i++) if (b[i] != a[i]) return 0;
    return b[alen] == 0;
}

static void fs_init(void) {
    for (int i = 0; i < FS_MAXN; i++) {
        if (fsdata[i]) { fs_mem_free(fsdata[i]); fsdata[i] = 0; }
        fsn[i].used = 0; fsn[i].dir = 0; fsn[i].parent = 0;
        fsn[i].size = 0; fsn[i].cap = 0; fsn[i].name[0] = 0;
    }
    fsn[0].used = 1; fsn[0].dir = 1; fsn[0].parent = 0; fsn[0].name[0] = 0; fsn[0].size = 0;
    fs_cwd = 0;
}

static int fs_find(int dir, const char *name, int len) {
    for (int i = 1; i < FS_MAXN; i++)
        if (fsn[i].used && fsn[i].parent == (u16)dir && fs_scmp(name, len, fsn[i].name)) return i;
    return -1;
}

static int fs_resolve(const char *p) {
    if (!p || !*p) return -1;
    int cur = (*p == '/') ? 0 : fs_cwd;
    for (;;) {
        while (*p == '/') p++;
        if (!*p) return cur;
        if (!fsn[cur].dir) return -1;
        const char *s = p;
        while (*p && *p != '/') p++;
        int n = (int)(p - s);
        if (n == 1 && s[0] == '.') {
            if (*p == '/' && !fsn[cur].dir) return -1;
            continue;
        }
        if (n == 2 && s[0] == '.' && s[1] == '.') { cur = (int)fsn[cur].parent; continue; }
        int c = fs_find(cur, s, n);
        if (c < 0) return -1;
        cur = c;
        if (*p == '/' && !fsn[cur].dir) return -1;
    }
}

static int fs_is_anc(int a, int b) {      /* a - предок b или сам b */
    for (;;) { if (b == a) return 1; if (b == 0) return 0; b = (int)fsn[b].parent; }
}

static int fs_split(const char *path, int *par, char *name) {
    if (!path) return FS_EBAD;
    int n = 0, ls = -1;
    while (path[n]) n++;
    if (n == 0 || n >= 192) return FS_EBAD;
    for (int i = 0; i < n; i++) if (path[i] == '/') ls = i;
    const char *base = path + ls + 1;
    int bl = n - (ls + 1);
    if (bl <= 0 || bl >= FS_NAME) return FS_EBAD;
    if ((bl == 1 && base[0] == '.') || (bl == 2 && base[0] == '.' && base[1] == '.')) return FS_EBAD;
    if (ls < 0) *par = fs_cwd;
    else if (ls == 0) *par = 0;
    else {
        char tmp[192];
        for (int i = 0; i < ls; i++) tmp[i] = path[i];
        tmp[ls] = 0;
        int pi = fs_resolve(tmp);
        if (pi < 0) return FS_ENOENT;
        *par = pi;
    }
    if (!fsn[*par].dir) return FS_ENOTDIR;
    for (int i = 0; i < bl; i++) name[i] = base[i];
    name[bl] = 0;
    return 0;
}

static int fs_newnode(int par, const char *name, int isdir) {
    for (int i = 1; i < FS_MAXN; i++)
        if (!fsn[i].used) {
            if (fsdata[i]) { fs_mem_free(fsdata[i]); fsdata[i] = 0; }
            fsn[i].used = 1; fsn[i].dir = (u8)isdir; fsn[i].parent = (u16)par;
            fsn[i].size = 0; fsn[i].cap = 0;
            int k = 0;
            while (name[k] && k < FS_NAME - 1) { fsn[i].name[k] = name[k]; k++; }
            fsn[i].name[k] = 0;
            return i;
        }
    return FS_EFULL;
}

static int slen_(const char *s) { int n = 0; while (s[n]) n++; return n; }

static int fs_create(const char *path, int isdir) {
    int par; char nm[FS_NAME];
    int r = fs_split(path, &par, nm);
    if (r < 0) return r;
    if (fs_find(par, nm, slen_(nm)) >= 0) return FS_EEXIST;
    return fs_newnode(par, nm, isdir);
}

static int fs_ensure_cap(int idx, u32 need) {
    if (need + 1u <= fsn[idx].cap && fsdata[idx]) return 0;
    u32 ncap = fsn[idx].cap ? fsn[idx].cap : 64u;
    while (ncap < need + 1u) {
        if (ncap >= 0x40000000u) { ncap = need + 1u; break; }
        ncap *= 2u;
    }
    if (need + 1u > 65536u && ncap > need + 16384u) ncap = (need + 4096u) & ~4095u;
    u8 *nb = fsdata[idx] ? (u8 *)fs_mem_realloc(fsdata[idx], (unsigned long long)ncap)
                         : (u8 *)fs_mem_alloc((unsigned long long)ncap);
    if (!nb) return FS_EFULL;
    fsdata[idx] = nb;
    fsn[idx].cap = ncap;
    return 0;
}

static int fs_write(int idx, const char *data, int len, int append) {
    if (idx <= 0 || idx >= FS_MAXN || !fsn[idx].used) return FS_ENOENT;
    if (fsn[idx].dir) return FS_EISDIR;
    if (len < 0) return FS_EBAD;
    u32 start = append ? fsn[idx].size : 0u;
    u32 end = start + (u32)len;
    if (end > 0) {
        if (fs_ensure_cap(idx, end) < 0) return FS_EFULL;
        for (int i = 0; i < len; i++) fsdata[idx][start + (u32)i] = (u8)data[i];
        fsdata[idx][end] = 0;
    } else if (!append) {
        fs_free_node_data(idx);
    }
    fsn[idx].size = end;
    return len;
}

static int fs_remove(int idx) {
    if (idx <= 0 || idx >= FS_MAXN) return FS_EBUSY;
    if (fs_is_anc(idx, fs_cwd)) return FS_EBUSY;
    if (fsn[idx].dir)
        for (int i = 1; i < FS_MAXN; i++) if (fsn[i].used && fsn[i].parent == (u16)idx) return FS_ENOTEMPTY;
    fs_free_node_data(idx);
    fsn[idx].used = 0; fsn[idx].name[0] = 0;
    return 0;
}

static int fs_dest(const char *dst, const char *srcname, int *par, char *name) {
    int d = fs_resolve(dst);
    if (d >= 0 && fsn[d].dir) {
        *par = d;
        int k = 0; while (srcname[k] && k < FS_NAME - 1) { name[k] = srcname[k]; k++; }
        name[k] = 0;
        return 0;
    }
    return fs_split(dst, par, name);
}

static int fs_move(const char *src, const char *dst) {
    int s = fs_resolve(src);
    if (s < 0) return FS_ENOENT;
    if (s == 0) return FS_EBUSY;
    int par; char nm[FS_NAME];
    int r = fs_dest(dst, fsn[s].name, &par, nm);
    if (r < 0) return r;
    if (fs_is_anc(s, par)) return FS_EBAD;
    if (fs_find(par, nm, slen_(nm)) >= 0) return FS_EEXIST;
    fsn[s].parent = (u16)par;
    int k = 0; while (nm[k] && k < FS_NAME - 1) { fsn[s].name[k] = nm[k]; k++; }
    fsn[s].name[k] = 0;
    return 0;
}

static void fs_rm_rec(int idx);
static int fs_copy_tree(int s, int par, const char *name, int depth) {
    if (depth > 12) return FS_EBAD;
    if (fs_find(par, name, slen_(name)) >= 0) return FS_EEXIST;
    int n = fs_newnode(par, name, fsn[s].dir);
    if (n < 0) return n;
    if (!fsn[s].dir) {
        if (fsn[s].size > 0 && fsdata[s]) {
            if (fs_write(n, (const char *)fsdata[s], (int)fsn[s].size, 0) < 0) {
                fs_rm_rec(n);
                return FS_EFULL;
            }
        }
        return n;
    }
    for (int i = 1; i < FS_MAXN; i++)
        if (fsn[i].used && fsn[i].parent == (u16)s && i != n) {
            int r = fs_copy_tree(i, n, fsn[i].name, depth + 1);
            if (r < 0) { fs_rm_rec(n); return r; }
        }
    return n;
}

static int fs_copy(const char *src, const char *dst) {
    int s = fs_resolve(src);
    if (s < 0) return FS_ENOENT;
    if (s == 0) return FS_EBUSY;
    int par; char nm[FS_NAME];
    int r = fs_dest(dst, fsn[s].name, &par, nm);
    if (r < 0) return r;
    if (fs_is_anc(s, par)) return FS_EBAD;           /* папку внутрь себя нельзя */
    return fs_copy_tree(s, par, nm, 0);
}

static void fs_rm_rec(int idx) {
    if (fsn[idx].dir)
        for (int i = 1; i < FS_MAXN; i++) if (fsn[i].used && fsn[i].parent == (u16)idx) fs_rm_rec(i);
    fs_free_node_data(idx);
    fsn[idx].used = 0; fsn[idx].name[0] = 0;
}

static int fs_remove_tree(int idx) {
    if (idx <= 0 || idx >= FS_MAXN) return FS_EBUSY;
    if (fs_is_anc(idx, fs_cwd)) return FS_EBUSY;
    fs_rm_rec(idx);
    return 0;
}

static int fs_cmp(const char *a, const char *b) {
    for (;;) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x += 32;
        if (y >= 'A' && y <= 'Z') y += 32;
        if (x != y) return x < y ? -1 : 1;
        if (!x) return 0;
        a++; b++;
    }
}

static int fs_before(int a, int b) {
    if (fsn[a].dir != fsn[b].dir) return fsn[a].dir > fsn[b].dir;
    return fs_cmp(fsn[a].name, fsn[b].name) < 0;
}

static int fs_list(int dir, int *out) {            /* папки сверху, затем по имени */
    if (dir < 0 || dir >= FS_MAXN || !fsn[dir].used || !fsn[dir].dir) return 0;
    int n = 0;
    for (int i = 1; i < FS_MAXN; i++) if (fsn[i].used && fsn[i].parent == (u16)dir) out[n++] = i;
    for (int i = 1; i < n; i++) {
        int v = out[i], j = i - 1;
        while (j >= 0 && fs_before(v, out[j])) { out[j + 1] = out[j]; j--; }
        out[j + 1] = v;
    }
    return n;
}

static void fs_path(int idx, char *out) {
    int st[16], n = 0, o = 0;
    while (idx != 0 && n < 16) { st[n++] = idx; idx = (int)fsn[idx].parent; }
    if (n == 0) { out[0] = '/'; out[1] = 0; return; }
    while (n--) {
        out[o++] = '/';
        for (int k = 0; fsn[st[n]].name[k]; k++) out[o++] = fsn[st[n]].name[k];
    }
    out[o] = 0;
}

static void fs_usage(int *files, int *dirs, int *bytes) {
    *files = *dirs = *bytes = 0;
    for (int i = 1; i < FS_MAXN; i++)
        if (fsn[i].used) { if (fsn[i].dir) (*dirs)++; else { (*files)++; *bytes += (int)fsn[i].size; } }
}

#endif
