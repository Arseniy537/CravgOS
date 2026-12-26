/* fat32.h - компактный драйвер чтения/записи FAT32 для CravgOS 0.13.0.
 * Поддерживает MBR-разделы (0x0B/0x0C) и superfloppy, 8.3 и длинные имена (LFN),
 * чтение и запись файлов произвольного размера на второй диск / флешку / SATA. */
#ifndef FAT32_H
#define FAT32_H

typedef int (*fat_rw_fn)(u32 lba, u32 count, void *buf);
typedef int (*fat_wr_fn)(u32 lba, u32 count, const void *buf);

struct fat32_vol {
    int mounted;
    u32 part_lba;
    u32 bytes_per_sec;
    u32 sec_per_clus;
    u32 rsvd_secs;
    u32 num_fats;
    u32 fat_sz;
    u32 root_clus;
    u32 fat_lba;
    u32 data_lba;
    u32 total_clus;
    fat_rw_fn read_sec;
    fat_wr_fn write_sec;
};

struct fat32_ent {
    char name[64];
    u32  first_clus;
    u32  size;
    u8   attr;
    int  is_dir;
};

static struct fat32_vol fat_vol;

static u16 f32_le16(const u8 *p) { return (u16)(p[0] | ((u16)p[1] << 8)); }
static u32 f32_le32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static void f32_put16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void f32_put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

static u32 f32_clus_lba(const struct fat32_vol *v, u32 clus) {
    return v->data_lba + (clus - 2u) * v->sec_per_clus;
}

static int f32_ci_eq(const char *a, const char *b) {
    while (*a && *b) {
        char x = (*a >= 'A' && *a <= 'Z') ? (char)(*a + 32) : *a;
        char y = (*b >= 'A' && *b <= 'Z') ? (char)(*b + 32) : *b;
        if (x != y) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static int fat32_mount(struct fat32_vol *v, fat_rw_fn rd, fat_wr_fn wr) {
    if (!v || !rd) return -1;
    for (unsigned i = 0; i < sizeof(*v); i++) ((u8 *)v)[i] = 0;
    v->read_sec = rd; v->write_sec = wr;
    u8 sec[512];
    if (rd(0, 1, sec) < 0) return -1;
    if (sec[510] != 0x55 || sec[511] != 0xAA) return -2;

    u32 part_lba = 0;
    /* Проверяем, это BPB FAT32 или MBR с таблицей разделов */
    if (sec[82] == 'F' && sec[83] == 'A' && sec[84] == 'T' && sec[85] == '3' && sec[86] == '2') {
        part_lba = 0;
    } else {
        int found = 0;
        for (int p = 0; p < 4; p++) {
            const u8 *pe = sec + 446 + p * 16;
            u8 ptype = pe[4];
            if (ptype == 0x0B || ptype == 0x0C) {
                part_lba = f32_le32(pe + 8);
                found = 1;
                break;
            }
        }
        if (!found) return -3;
        if (rd(part_lba, 1, sec) < 0) return -1;
        if (sec[510] != 0x55 || sec[511] != 0xAA) return -2;
    }

    u32 bps = f32_le16(sec + 11);
    u32 spc = sec[13];
    u32 rsvd = f32_le16(sec + 14);
    u32 nfats = sec[16];
    u32 fsz = f32_le32(sec + 36);
    u32 rclus = f32_le32(sec + 44);
    u32 tot_sec = f32_le32(sec + 32);
    if (!tot_sec) tot_sec = f32_le16(sec + 19);
    if (bps != 512 || spc == 0 || spc > 128 || nfats == 0 || fsz == 0 || rclus < 2) return -4;

    v->part_lba = part_lba;
    v->bytes_per_sec = bps;
    v->sec_per_clus = spc;
    v->rsvd_secs = rsvd;
    v->num_fats = nfats;
    v->fat_sz = fsz;
    v->root_clus = rclus;
    v->fat_lba = part_lba + rsvd;
    v->data_lba = v->fat_lba + nfats * fsz;
    u32 data_secs = (tot_sec > rsvd + nfats * fsz) ? (tot_sec - rsvd - nfats * fsz) : 0;
    v->total_clus = data_secs / spc;
    v->mounted = 1;
    return 0;
}

static u32 fat32_next_clus(const struct fat32_vol *v, u32 clus) {
    u32 off = clus * 4u;
    u32 sec_idx = off / 512u;
    u32 sec_off = off % 512u;
    u8 sec[512];
    if (v->read_sec(v->fat_lba + sec_idx, 1, sec) < 0) return 0x0FFFFFFFu;
    return f32_le32(sec + sec_off) & 0x0FFFFFFFu;
}

static int fat32_set_clus(const struct fat32_vol *v, u32 clus, u32 val) {
    if (!v->write_sec) return -1;
    u32 off = clus * 4u;
    u32 sec_idx = off / 512u;
    u32 sec_off = off % 512u;
    u8 sec[512];
    if (v->read_sec(v->fat_lba + sec_idx, 1, sec) < 0) return -1;
    u32 cur = f32_le32(sec + sec_off);
    f32_put32(sec + sec_off, (cur & 0xF0000000u) | (val & 0x0FFFFFFFu));
    for (u32 f = 0; f < v->num_fats; f++) {
        if (v->write_sec(v->fat_lba + f * v->fat_sz + sec_idx, 1, sec) < 0) return -1;
    }
    return 0;
}

static u32 fat32_alloc_clus(const struct fat32_vol *v) {
    u8 sec[512];
    u32 max_c = v->total_clus + 2u;
    for (u32 s = 0; s < v->fat_sz; s++) {
        if (v->read_sec(v->fat_lba + s, 1, sec) < 0) return 0;
        for (u32 i = 0; i < 128u; i++) {
            u32 c = s * 128u + i;
            if (c < 2u || c >= max_c) continue;
            if ((f32_le32(sec + i * 4u) & 0x0FFFFFFFu) == 0) {
                if (fat32_set_clus(v, c, 0x0FFFFFFFu) == 0) return c;
                return 0;
            }
        }
    }
    return 0;
}

static void f32_fmt_83(const u8 *d, char *out) {
    int n = 0;
    for (int i = 0; i < 8; i++) if (d[i] != ' ') out[n++] = (char)d[i];
    int has_ext = 0;
    for (int i = 8; i < 11; i++) if (d[i] != ' ') has_ext = 1;
    if (has_ext) {
        out[n++] = '.';
        for (int i = 8; i < 11; i++) if (d[i] != ' ') out[n++] = (char)d[i];
    }
    out[n] = 0;
}

static int fat32_list_dir(const struct fat32_vol *v, u32 dir_clus, struct fat32_ent *out, int max_out) {
    if (!v || !v->mounted || !out || max_out <= 0) return -1;
    u32 clus = dir_clus ? dir_clus : v->root_clus;
    int cnt = 0;
    char lfn[64]; int has_lfn = 0;
    u8 sec[512];
    for (int guard = 0; guard < 1024 && clus >= 2u && clus < 0x0FFFFFF8u; guard++) {
        u32 base_lba = f32_clus_lba(v, clus);
        for (u32 s = 0; s < v->sec_per_clus; s++) {
            if (v->read_sec(base_lba + s, 1, sec) < 0) return cnt;
            for (int e = 0; e < 16; e++) {
                const u8 *d = sec + e * 32;
                if (d[0] == 0x00) return cnt;
                if (d[0] == 0xE5) { has_lfn = 0; continue; }
                u8 attr = d[11];
                if (attr == 0x0F) {
                    /* LFN запись (13 UTF-16LE символов) */
                    int seq = (d[0] & 0x1F) - 1;
                    if (d[0] & 0x40) { for (int k = 0; k < 64; k++) lfn[k] = 0; has_lfn = 1; }
                    if (seq >= 0 && seq < 4) {
                        static const u8 offs[13] = {1,3,5,7,9,14,16,18,20,22,24,28,30};
                        for (int k = 0; k < 13; k++) {
                            int pos = seq * 13 + k;
                            if (pos < 63) {
                                u16 ch = f32_le16(d + offs[k]);
                                if (ch == 0 || ch == 0xFFFF) lfn[pos] = 0;
                                else lfn[pos] = (ch < 128) ? (char)ch : '_';
                            }
                        }
                    }
                    continue;
                }
                if (attr & 0x08) { has_lfn = 0; continue; } /* Volume label */
                if (cnt < max_out) {
                    struct fat32_ent *fe = &out[cnt++];
                    if (has_lfn && lfn[0]) {
                        int k = 0; while (lfn[k] && k < 63) { fe->name[k] = lfn[k]; k++; } fe->name[k] = 0;
                    } else {
                        f32_fmt_83(d, fe->name);
                    }
                    fe->first_clus = ((u32)f32_le16(d + 20) << 16) | (u32)f32_le16(d + 26);
                    fe->size = f32_le32(d + 28);
                    fe->attr = attr;
                    fe->is_dir = (attr & 0x10) ? 1 : 0;
                }
                has_lfn = 0;
            }
        }
        clus = fat32_next_clus(v, clus);
    }
    return cnt;
}

static int fat32_find(const struct fat32_vol *v, const char *path, struct fat32_ent *out) {
    if (!v || !v->mounted || !path || !out) return -1;
    while (*path == '/') path++;
    if (!*path) {
        out->name[0] = '/'; out->name[1] = 0;
        out->first_clus = v->root_clus; out->size = 0; out->attr = 0x10; out->is_dir = 1;
        return 0;
    }
    u32 cur = v->root_clus;
    struct fat32_ent ents[64];
    while (*path) {
        char comp[64]; int k = 0;
        while (*path && *path != '/' && k < 63) comp[k++] = *path++;
        comp[k] = 0;
        while (*path == '/') path++;
        int n = fat32_list_dir(v, cur, ents, 64);
        int found = -1;
        for (int i = 0; i < n; i++) if (f32_ci_eq(ents[i].name, comp)) { found = i; break; }
        if (found < 0) return -1;
        if (!*path) { *out = ents[found]; return 0; }
        if (!ents[found].is_dir) return -1;
        cur = ents[found].first_clus;
    }
    return -1;
}

static u8 *fat32_read_alloc(const struct fat32_vol *v, const char *path, u32 *out_size, void *(*al)(u64)) {
    if (out_size) *out_size = 0;
    struct fat32_ent fe;
    if (fat32_find(v, path, &fe) < 0 || fe.is_dir || !al) return 0;
    u8 *buf = (u8 *)al((u64)fe.size + 1u);
    if (!buf) return 0;
    u32 rem = fe.size, pos = 0, clus = fe.first_clus;
    u8 sec[512];
    while (rem > 0 && clus >= 2u && clus < 0x0FFFFFF8u) {
        u32 base = f32_clus_lba(v, clus);
        for (u32 s = 0; s < v->sec_per_clus && rem > 0; s++) {
            if (v->read_sec(base + s, 1, sec) < 0) { buf[pos] = 0; if (out_size) *out_size = pos; return buf; }
            u32 take = rem < 512u ? rem : 512u;
            for (u32 i = 0; i < take; i++) buf[pos + i] = sec[i];
            pos += take; rem -= take;
        }
        clus = fat32_next_clus(v, clus);
    }
    buf[pos] = 0;
    if (out_size) *out_size = pos;
    return buf;
}

static void f32_make_83(const char *name, u8 out[11]) {
    for (int i = 0; i < 11; i++) out[i] = ' ';
    const char *dot = 0;
    for (const char *p = name; *p; p++) if (*p == '.') dot = p;
    int bi = 0;
    for (const char *p = name; *p && p != dot && bi < 8; p++) {
        char c = *p;
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-') out[bi++] = (u8)c;
    }
    if (dot) {
        int ei = 8;
        for (const char *p = dot + 1; *p && ei < 11; p++) {
            char c = *p;
            if (c >= 'a' && c <= 'z') c -= 32;
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) out[ei++] = (u8)c;
        }
    }
}

/* Запись файла в корень FAT32 (перезапись или создание новой 8.3-записи) */
static int fat32_write_root(const struct fat32_vol *v, const char *name, const u8 *data, u32 len) {
    if (!v || !v->mounted || !v->write_sec || !name || !name[0]) return -1;
    while (*name == '/') name++;
    u8 sfn[11];
    f32_make_83(name, sfn);

    /* Выделяем цепочку кластеров */
    u32 clus_bytes = v->sec_per_clus * 512u;
    u32 need_clus = len ? ((len + clus_bytes - 1u) / clus_bytes) : 0u;
    u32 first_c = 0, prev_c = 0;
    u32 off = 0;
    u8 sec[512];
    for (u32 ci = 0; ci < need_clus; ci++) {
        u32 nc = fat32_alloc_clus(v);
        if (!nc) return -2;
        if (!first_c) first_c = nc;
        if (prev_c) fat32_set_clus(v, prev_c, nc);
        prev_c = nc;
        u32 base = f32_clus_lba(v, nc);
        for (u32 s = 0; s < v->sec_per_clus; s++) {
            for (int i = 0; i < 512; i++) sec[i] = (off < len) ? data[off++] : 0;
            if (v->write_sec(base + s, 1, sec) < 0) return -3;
        }
    }

    /* Ищем существующую запись или свободный слот в корневом каталоге */
    u32 rclus = v->root_clus;
    u32 free_lba = 0; int free_e = -1;
    for (int guard = 0; guard < 128 && rclus >= 2u && rclus < 0x0FFFFFF8u; guard++) {
        u32 base = f32_clus_lba(v, rclus);
        for (u32 s = 0; s < v->sec_per_clus; s++) {
            if (v->read_sec(base + s, 1, sec) < 0) return -4;
            for (int e = 0; e < 16; e++) {
                u8 *d = sec + e * 32;
                int match = (d[0] != 0x00 && d[0] != 0xE5 && d[11] != 0x0F);
                if (match) {
                    for (int k = 0; k < 11; k++) if (d[k] != sfn[k]) { match = 0; break; }
                }
                if (match) {
                    f32_put16(d + 20, (u16)(first_c >> 16));
                    f32_put16(d + 26, (u16)(first_c & 0xFFFFu));
                    f32_put32(d + 28, len);
                    return v->write_sec(base + s, 1, sec);
                }
                if (free_e < 0 && (d[0] == 0x00 || d[0] == 0xE5)) {
                    free_lba = base + s; free_e = e;
                }
                if (d[0] == 0x00) goto write_new;
            }
        }
        rclus = fat32_next_clus(v, rclus);
    }
write_new:
    if (free_e < 0) return -5;
    if (v->read_sec(free_lba, 1, sec) < 0) return -4;
    u8 *d = sec + free_e * 32;
    for (int k = 0; k < 32; k++) d[k] = 0;
    for (int k = 0; k < 11; k++) d[k] = sfn[k];
    d[11] = 0x20; /* Archive */
    f32_put16(d + 20, (u16)(first_c >> 16));
    f32_put16(d + 26, (u16)(first_c & 0xFFFFu));
    f32_put32(d + 28, len);
    return v->write_sec(free_lba, 1, sec);
}

#endif
