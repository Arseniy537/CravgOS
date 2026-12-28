/* iso9660.h - драйвер ATAPI CD-ROM (PIO, SCSI READ(12)) и парсер файловой системы ISO9660.
 * Позволяет читать файлы произвольного размера (ELF-программы, шрифты, ресурсы > 8 КБ) прямо с ISO-образа. */
#ifndef ISO9660_H
#define ISO9660_H

#ifndef XBSS
#define XBSS
#endif

#define ISO_SEC_SZ 2048u

static int iso_present;
static u16 iso_io_base;
static u16 iso_ctrl_port;
static u8  iso_drive_sel; /* 0xA0 = master, 0xB0 = slave */
static u32 iso_root_lba;
static u32 iso_root_size;
static char iso_vol_id[33];
static u8 iso_sec_buf[ISO_SEC_SZ] XBSS;

#ifndef ISO_NO_HW
static void iso_io_delay(u16 ctrl) {
    inb(ctrl); inb(ctrl); inb(ctrl); inb(ctrl);
}

static int iso_wait_bsy(u16 io) {
    for (int i = 0; i < 2000000; i++) {
        if (!(inb(io + 7) & 0x80)) return 0;
        __asm__ volatile("pause");
    }
    return -1;
}

static int iso_wait_drq(u16 io) {
    for (int i = 0; i < 2000000; i++) {
        u8 s = inb(io + 7);
        if (s & 0x21) return -1; /* ERR | DF */
        if (!(s & 0x80) && (s & 0x08)) return 0;
        __asm__ volatile("pause");
    }
    return -1;
}

static int atapi_probe_slot(u16 io, u16 ctrl, u8 sel) {
    if (inb(io + 7) == 0xFF) return 0;
    outb(io + 6, sel);
    iso_io_delay(ctrl);
    outb(io + 2, 0); outb(io + 3, 0); outb(io + 4, 0); outb(io + 5, 0);
    outb(io + 7, 0xEC); /* ATA IDENTIFY -> ATAPI выставляет сигнатуру 0x14 / 0xEB */
    iso_io_delay(ctrl);
    u8 s = inb(io + 7);
    if (!s || s == 0xFF) return 0;
    iso_wait_bsy(io);
    u8 mid = inb(io + 4), hi = inb(io + 5);
    if (mid != 0x14 || hi != 0xEB) return 0;

    outb(io + 6, sel);
    iso_io_delay(ctrl);
    outb(io + 7, 0xA1); /* IDENTIFY PACKET DEVICE */
    iso_io_delay(ctrl);
    if (iso_wait_drq(io) < 0) return 0;
    for (int i = 0; i < 256; i++) (void)inw(io);
    iso_io_base = io;
    iso_ctrl_port = ctrl;
    iso_drive_sel = sel;
    return 1;
}

static int atapi_send_pkt(const u8 pkt[12], u8 *buf, u32 max_bytes) {
    u16 io = iso_io_base, ctrl = iso_ctrl_port;
    if (iso_wait_bsy(io) < 0) return -1;
    outb(io + 6, iso_drive_sel);
    iso_io_delay(ctrl);
    outb(io + 1, 0);                              /* PIO mode (no DMA) */
    outb(io + 4, (u8)(max_bytes & 0xFF));
    outb(io + 5, (u8)((max_bytes >> 8) & 0xFF));
    outb(io + 7, 0xA0);                           /* ATAPI PACKET */
    iso_io_delay(ctrl);
    if (iso_wait_drq(io) < 0) return -2;
    for (int i = 0; i < 6; i++) {
        u16 w = (u16)pkt[i * 2] | ((u16)pkt[i * 2 + 1] << 8);
        outw(io, w);
    }
    if (iso_wait_bsy(io) < 0) return -3;
    u8 st = inb(io + 7);
    if (st & 0x01) return -4; /* CHECK CONDITION */
    if (!buf || max_bytes == 0) return 0;
    u32 got = 0;
    while (got < max_bytes) {
        if (iso_wait_drq(io) < 0) {
            if (got > 0) break;
            return -5;
        }
        u32 chunk = (u32)inb(io + 4) | ((u32)inb(io + 5) << 8);
        if (!chunk) break;
        u32 words = (chunk + 1u) / 2u;
        for (u32 i = 0; i < words; i++) {
            u16 w = inw(io);
            if (got < max_bytes) buf[got++] = (u8)(w & 0xFF);
            if (got < max_bytes) buf[got++] = (u8)(w >> 8);
        }
        if (iso_wait_bsy(io) < 0) break;
        if (!(inb(io + 7) & 0x08)) break;
    }
    return (int)got;
}

static int iso_read_sector(u32 lba, u8 *buf) {
    if (!iso_io_base) return -1;
    u8 pkt[12] = {
        0xA8, 0,                                  /* SCSI READ(12) */
        (u8)(lba >> 24), (u8)(lba >> 16), (u8)(lba >> 8), (u8)lba,
        0, 0, 0, 1,                               /* 1 sector = 2048 bytes */
        0, 0
    };
    for (int attempt = 0; attempt < 4; attempt++) {
        int r = atapi_send_pkt(pkt, buf, ISO_SEC_SZ);
        if (r == (int)ISO_SEC_SZ) return 0;
        /* Unit Attention после сброса привода: читаем REQUEST SENSE и повторяем */
        u8 sense_pkt[12] = { 0x03, 0, 0, 0, 18, 0, 0, 0, 0, 0, 0, 0 };
        u8 sense[18];
        atapi_send_pkt(sense_pkt, sense, 18);
    }
    return -1;
}
#else
static int (*iso_read_sec_fn)(u32 lba, u8 *buf);
static int iso_read_sector(u32 lba, u8 *buf) {
    return iso_read_sec_fn ? iso_read_sec_fn(lba, buf) : -1;
}
#endif

static u32 iso_u32le(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static char iso_up(char c) {
    if (c == '-') return '_';
    return (c >= 'a' && c <= 'z') ? (char)(c - 32) : c;
}

/* сравнение имени ISO9660 (без ";1" и без завершающей точки) с обычным именем без учёта регистра */
static int iso_name_eq(const char *iso_nm, int iso_len, const char *want, int want_len) {
    for (int i = 0; i < iso_len; i++) {
        if (iso_nm[i] == ';') { iso_len = i; break; }
    }
    if (iso_len > 0 && iso_nm[iso_len - 1] == '.') iso_len--;
    if (iso_len != want_len) return 0;
    for (int i = 0; i < iso_len; i++) {
        if (iso_up(iso_nm[i]) != iso_up(want[i])) return 0;
    }
    return 1;
}

static void iso_clean_name(const char *iso_nm, int iso_len, char *out, int cap) {
    for (int i = 0; i < iso_len; i++) if (iso_nm[i] == ';') { iso_len = i; break; }
    if (iso_len > 0 && iso_nm[iso_len - 1] == '.') iso_len--;
    int k = 0;
    for (int i = 0; i < iso_len && k < cap - 1; i++) {
        char c = iso_nm[i];
        out[k++] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    out[k] = 0;
}

static int iso_init(void) {
    iso_present = 0; iso_root_lba = 0; iso_root_size = 0; iso_vol_id[0] = 0;
#ifndef ISO_NO_HW
    iso_io_base = 0;
    static const struct { u16 io, ctrl; u8 sel; } slots[4] = {
        { 0x170, 0x376, 0xA0 }, /* Secondary Master (обычный CD-ROM в VirtualBox/QEMU) */
        { 0x170, 0x376, 0xB0 }, /* Secondary Slave */
        { 0x1F0, 0x3F6, 0xB0 }, /* Primary Slave */
        { 0x1F0, 0x3F6, 0xA0 }  /* Primary Master */
    };
    int found = 0;
    for (int i = 0; i < 4; i++) {
        if (atapi_probe_slot(slots[i].io, slots[i].ctrl, slots[i].sel)) { found = 1; break; }
    }
    if (!found) return 0;
#endif
    /* Primary Volume Descriptor находится на LBA 16..31 */
    for (u32 lba = 16; lba < 32; lba++) {
        if (iso_read_sector(lba, iso_sec_buf) < 0) return 0;
        if (iso_sec_buf[1] != 'C' || iso_sec_buf[2] != 'D' || iso_sec_buf[3] != '0' ||
            iso_sec_buf[4] != '0' || iso_sec_buf[5] != '1') continue;
        if (iso_sec_buf[0] == 1) {
            iso_root_lba = iso_u32le(iso_sec_buf + 156 + 2);
            iso_root_size = iso_u32le(iso_sec_buf + 156 + 10);
            int k = 0;
            for (int i = 0; i < 32; i++) iso_vol_id[k++] = (char)iso_sec_buf[40 + i];
            while (k > 0 && iso_vol_id[k - 1] == ' ') k--;
            iso_vol_id[k] = 0;
            iso_present = 1;
            return 1;
        }
        if (iso_sec_buf[0] == 255) break;
    }
    return 0;
}

static int iso_find_in_dir(u32 dir_lba, u32 dir_size, const char *comp, int clen,
                           u32 *out_lba, u32 *out_size, int *out_dir) {
    u32 nsecs = (dir_size + ISO_SEC_SZ - 1u) / ISO_SEC_SZ;
    for (u32 s = 0; s < nsecs; s++) {
        if (iso_read_sector(dir_lba + s, iso_sec_buf) < 0) return -1;
        u32 off = 0;
        while (off < ISO_SEC_SZ) {
            u8 rlen = iso_sec_buf[off];
            if (rlen == 0) break;
            if (off + rlen > ISO_SEC_SZ) break;
            u8 nlen = iso_sec_buf[off + 32];
            const char *nm = (const char *)(iso_sec_buf + off + 33);
            if (!(nlen == 1 && (nm[0] == 0 || nm[0] == 1))) {
                if (iso_name_eq(nm, nlen, comp, clen)) {
                    if (out_lba) *out_lba = iso_u32le(iso_sec_buf + off + 2);
                    if (out_size) *out_size = iso_u32le(iso_sec_buf + off + 10);
                    if (out_dir) *out_dir = (iso_sec_buf[off + 25] & 2) ? 1 : 0;
                    return 0;
                }
            }
            off += rlen;
        }
    }
    return -1;
}

static int iso_stat(const char *path, u32 *out_lba, u32 *out_size, int *out_dir) {
    if (!iso_present || !path) return -1;
    u32 cur_lba = iso_root_lba, cur_sz = iso_root_size;
    int cur_dir = 1;
    const char *p = path;
    while (*p == '/') p++;
    if (!*p) {
        if (out_lba) *out_lba = cur_lba;
        if (out_size) *out_size = cur_sz;
        if (out_dir) *out_dir = 1;
        return 0;
    }
    while (*p) {
        if (!cur_dir) return -1;
        const char *st = p;
        while (*p && *p != '/') p++;
        int clen = (int)(p - st);
        while (*p == '/') p++;
        if (clen == 1 && st[0] == '.') continue;
        if (iso_find_in_dir(cur_lba, cur_sz, st, clen, &cur_lba, &cur_sz, &cur_dir) < 0) return -1;
    }
    if (out_lba) *out_lba = cur_lba;
    if (out_size) *out_size = cur_sz;
    if (out_dir) *out_dir = cur_dir;
    return 0;
}

typedef void (*iso_list_cb)(const char *name, u32 size, int is_dir, void *ctx);

static int iso_list(const char *dir_path, iso_list_cb cb, void *ctx) {
    u32 dlba = 0, dsz = 0; int isd = 0;
    if (iso_stat(dir_path && dir_path[0] ? dir_path : "/", &dlba, &dsz, &isd) < 0 || !isd) return -1;
    u32 nsecs = (dsz + ISO_SEC_SZ - 1u) / ISO_SEC_SZ;
    int count = 0;
    for (u32 s = 0; s < nsecs; s++) {
        if (iso_read_sector(dlba + s, iso_sec_buf) < 0) return -1;
        u32 off = 0;
        while (off < ISO_SEC_SZ) {
            u8 rlen = iso_sec_buf[off];
            if (rlen == 0) break;
            if (off + rlen > ISO_SEC_SZ) break;
            u8 nlen = iso_sec_buf[off + 32];
            const char *nm = (const char *)(iso_sec_buf + off + 33);
            if (!(nlen == 1 && (nm[0] == 0 || nm[0] == 1))) {
                char clean[64];
                iso_clean_name(nm, nlen, clean, (int)sizeof clean);
                u32 fsz = iso_u32le(iso_sec_buf + off + 10);
                int fd = (iso_sec_buf[off + 25] & 2) ? 1 : 0;
                if (cb) cb(clean, fsz, fd, ctx);
                count++;
            }
            off += rlen;
        }
    }
    return count;
}

static u8 *iso_read_alloc(const char *path, u32 *out_size) {
    if (out_size) *out_size = 0;
    u32 lba = 0, sz = 0; int isd = 0;
    if (iso_stat(path, &lba, &sz, &isd) < 0 || isd) return 0;
    u8 *buf = (u8 *)kmalloc((u64)sz + 1u);
    if (!buf) return 0;
    u32 pos = 0, sec = lba;
    while (pos < sz) {
        if (iso_read_sector(sec++, iso_sec_buf) < 0) { kfree(buf); return 0; }
        u32 cp = sz - pos;
        if (cp > ISO_SEC_SZ) cp = ISO_SEC_SZ;
        for (u32 i = 0; i < cp; i++) buf[pos + i] = iso_sec_buf[i];
        pos += cp;
    }
    buf[sz] = 0;
    if (out_size) *out_size = sz;
    return buf;
}

#endif
