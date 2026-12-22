/* storage.h - ATA PIO (Primary Master), CravgFS v2, /etc/fstab, /mnt, lsblk/mount/umount/mkfs */
#ifndef STORAGE_H
#define STORAGE_H

#ifndef XBSS
#define XBSS
#endif

#define ATA_PORT_DATA       0x1F0
#define ATA_PORT_ERROR      0x1F1
#define ATA_PORT_SEC_COUNT  0x1F2
#define ATA_PORT_LBA_LO     0x1F3
#define ATA_PORT_LBA_MID    0x1F4
#define ATA_PORT_LBA_HI     0x1F5
#define ATA_PORT_DRIVE      0x1F6
#define ATA_PORT_STATUS     0x1F7
#define ATA_PORT_CMD        0x1F7
#define ATA_PORT_CONTROL    0x3F6

#define ATA_SR_BSY  0x80
#define ATA_SR_DRDY 0x40
#define ATA_SR_DF   0x20
#define ATA_SR_DRQ  0x08
#define ATA_SR_ERR  0x01

#define ATA_CMD_READ_PIO    0x20
#define ATA_CMD_WRITE_PIO   0x30
#define ATA_CMD_CACHE_FLUSH 0xE7
#define ATA_CMD_IDENTIFY    0xEC

#define CRAVG_DISK_MAGIC 0x31534F4756415243ULL /* "CRAVGOS1" */

static int ata_present;
static u32 ata_sectors_total;
static int ata_formatted;
static int ata_mounted;

#ifndef STOR_NO_HW
static void ata_delay(void) {
    inb(ATA_PORT_CONTROL); inb(ATA_PORT_CONTROL);
    inb(ATA_PORT_CONTROL); inb(ATA_PORT_CONTROL);
}

static int ata_wait_bsy(void) {
    for (int i = 0; i < 2000000; i++) {
        u8 s = inb(ATA_PORT_STATUS);
        if (!(s & ATA_SR_BSY)) return 0;
        __asm__ volatile("pause");
    }
    return -1;
}

static int ata_wait_drq(void) {
    for (int i = 0; i < 2000000; i++) {
        u8 s = inb(ATA_PORT_STATUS);
        if (s & (ATA_SR_ERR | ATA_SR_DF)) return -1;
        if (!(s & ATA_SR_BSY) && (s & ATA_SR_DRQ)) return 0;
        __asm__ volatile("pause");
    }
    return -1;
}

static int ata_init(void) {
    ata_present = 0;
    ata_sectors_total = 0;
    ata_formatted = 0;
    ata_mounted = 0;
    u8 s = inb(ATA_PORT_STATUS);
    if (s == 0xFF) return 0;

    outb(ATA_PORT_DRIVE, 0xA0);
    ata_delay();
    outb(ATA_PORT_SEC_COUNT, 0);
    outb(ATA_PORT_LBA_LO, 0);
    outb(ATA_PORT_LBA_MID, 0);
    outb(ATA_PORT_LBA_HI, 0);
    outb(ATA_PORT_CMD, ATA_CMD_IDENTIFY);
    ata_delay();

    s = inb(ATA_PORT_STATUS);
    if (!s) return 0;
    if (ata_wait_bsy() < 0) return 0;

    u8 mid = inb(ATA_PORT_LBA_MID);
    u8 hi  = inb(ATA_PORT_LBA_HI);
    if (mid != 0 || hi != 0) return 0;

    if (ata_wait_drq() < 0) return 0;

    u16 id[256];
    for (int i = 0; i < 256; i++) id[i] = inw(ATA_PORT_DATA);

    ata_sectors_total = id[60] | ((u32)id[61] << 16);
    ata_present = 1;
    return 1;
}

static int ata_read_sectors(u32 lba, u32 count, void *buf) {
    if (!ata_present) return -1;
    u16 *ptr = (u16 *)buf;
    while (count > 0) {
        u32 batch = count > 128 ? 128 : count;
        if (ata_wait_bsy() < 0) return -1;
        outb(ATA_PORT_DRIVE, 0xE0 | ((lba >> 24) & 0x0F));
        outb(ATA_PORT_SEC_COUNT, (u8)batch);
        outb(ATA_PORT_LBA_LO, (u8)(lba & 0xFF));
        outb(ATA_PORT_LBA_MID, (u8)((lba >> 8) & 0xFF));
        outb(ATA_PORT_LBA_HI, (u8)((lba >> 16) & 0xFF));
        outb(ATA_PORT_CMD, ATA_CMD_READ_PIO);

        for (u32 i = 0; i < batch; i++) {
            ata_delay();
            if (ata_wait_drq() < 0) return -1;
            for (int w = 0; w < 256; w++) *ptr++ = inw(ATA_PORT_DATA);
        }
        lba += batch;
        count -= batch;
    }
    return 0;
}

static int ata_write_sectors(u32 lba, u32 count, const void *buf) {
    if (!ata_present) return -1;
    const u16 *ptr = (const u16 *)buf;
    while (count > 0) {
        u32 batch = count > 128 ? 128 : count;
        if (ata_wait_bsy() < 0) return -1;
        outb(ATA_PORT_DRIVE, 0xE0 | ((lba >> 24) & 0x0F));
        outb(ATA_PORT_SEC_COUNT, (u8)batch);
        outb(ATA_PORT_LBA_LO, (u8)(lba & 0xFF));
        outb(ATA_PORT_LBA_MID, (u8)((lba >> 8) & 0xFF));
        outb(ATA_PORT_LBA_HI, (u8)((lba >> 16) & 0xFF));
        outb(ATA_PORT_CMD, ATA_CMD_WRITE_PIO);

        for (u32 i = 0; i < batch; i++) {
            ata_delay();
            if (ata_wait_drq() < 0) return -1;
            for (int w = 0; w < 256; w++) outw(ATA_PORT_DATA, *ptr++);
        }
        lba += batch;
        count -= batch;
    }
    if (ata_wait_bsy() == 0) {
        outb(ATA_PORT_CMD, ATA_CMD_CACHE_FLUSH);
        ata_wait_bsy();
    }
    return 0;
}
#else
static int ata_init(void) { ata_present = 0; ata_sectors_total = 0; return 0; }
static int ata_read_sectors(u32 lba, u32 count, void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ata_write_sectors(u32 lba, u32 count, const void *buf) { (void)lba; (void)count; (void)buf; return -1; }
#endif

static u32 calc_checksum(const void *p, u32 len) {
    const u8 *b = (const u8 *)p;
    u32 sum = 0x5A5AA5A5;
    for (u32 i = 0; i < len; i++) sum = ((sum << 5) | (sum >> 27)) + b[i] + 1;
    return sum;
}

static char cur_user[24] = "user";
static char cur_host[24] = "cravgos";
static int setup_done = 0;

struct net_profile {
    char ssid[32];
    char pass[32];
    u8 connected;
};
static struct net_profile net_prof = { "CravgOS-Net", "", 1 };

struct disk_super {
    u64 magic;
    u32 version;
    u32 fsn_crc;
    u32 data_crc;
    u32 theme_idx;
    u32 kbd_ru;
    u32 fsn_bytes;
    u32 data_bytes;
    u32 setup_done;
    char username[24];
    char hostname[24];
    char wifi_ssid[32];
    char wifi_pass[32];
    u8  pad[360];
};

#define DISK_FSN_LBA 2          /* таблица узлов: 8 секторов */
#define DISK_FSN_SECS 8
#define DISK_DATA_LBA 16        /* данные файлов (формат 2) */
static struct disk_super disk_sp;
static u8 disk_sec_buf[512 * DISK_FSN_SECS] XBSS;

static int disk_save(void) {
    if (!ata_present) return -1;
    struct disk_super *sp = &disk_sp;
    for (unsigned i = 0; i < sizeof(*sp); i++) ((u8 *)sp)[i] = 0;
    sp->magic = CRAVG_DISK_MAGIC;
    sp->version = 2;
    sp->theme_idx = (u32)theme_index();
    sp->kbd_ru = (u32)kbd_ru;
    sp->fsn_bytes = (u32)sizeof fsn;
    sp->data_bytes = (u32)sizeof fsdata;
    sp->fsn_crc = calc_checksum(fsn, sizeof fsn);
    sp->data_crc = calc_checksum(fsdata, sizeof fsdata);
    sp->setup_done = (u32)setup_done;
    for (int i = 0; i < 24; i++) {
        sp->username[i] = cur_user[i];
        sp->hostname[i] = cur_host[i];
    }
    for (int i = 0; i < 32; i++) {
        sp->wifi_ssid[i] = net_prof.ssid[i];
        sp->wifi_pass[i] = net_prof.pass[i];
    }
    u8 *sec_buf = disk_sec_buf;
    for (unsigned i = 0; i < sizeof(disk_sec_buf); i++) sec_buf[i] = 0;
    for (unsigned i = 0; i < sizeof fsn; i++) sec_buf[i] = ((u8 *)fsn)[i];
    if (ata_write_sectors(DISK_FSN_LBA, DISK_FSN_SECS, sec_buf) < 0) return -1;
    if (ata_write_sectors(DISK_DATA_LBA, (u32)(sizeof fsdata / 512), fsdata) < 0) return -1;
    if (ata_write_sectors(1, 1, sp) < 0) return -1;
    ata_formatted = 1;
    return 0;
}

static int disk_load(void) {
    if (!ata_present) return 0;
    struct disk_super *sp = &disk_sp;
    if (ata_read_sectors(1, 1, sp) < 0) return 0;
    if (sp->magic != CRAVG_DISK_MAGIC) return 0;
    u8 *sec_buf = disk_sec_buf;
    int migrated = 0;
    if (sp->version == 1) {                              /* старый формат: 64 узла по 2048 байт - переносим */
        if (sp->fsn_bytes != 64 * (u32)sizeof(struct fsnode) || sp->data_bytes != 64 * 2048) return 0;
        for (unsigned i = 0; i < sizeof(disk_sec_buf); i++) sec_buf[i] = 0;
        if (ata_read_sectors(2, 3, sec_buf) < 0) return 0;
        if (calc_checksum(sec_buf, sp->fsn_bytes) != sp->fsn_crc) return 0;
        for (int i = 0; i < 64; i++) if (ata_read_sectors(5 + 4u * (u32)i, 4, fsdata[i]) < 0) return 0;
        for (int i = 64; i < FS_MAXN; i++) for (int k = 0; k < FS_FSZ; k++) fsdata[i][k] = 0;
        for (unsigned i = sp->fsn_bytes; i < sizeof fsn; i++) sec_buf[i] = 0;
        migrated = 1;
    } else if (sp->version == 2) {
        if (sp->fsn_bytes != sizeof fsn || sp->data_bytes != sizeof fsdata) return 0;
        if (ata_read_sectors(DISK_FSN_LBA, DISK_FSN_SECS, sec_buf) < 0) return 0;
        if (calc_checksum(sec_buf, sizeof fsn) != sp->fsn_crc) return 0;
        if (ata_read_sectors(DISK_DATA_LBA, (u32)(sizeof fsdata / 512), fsdata) < 0) return 0;
        if (calc_checksum(fsdata, sizeof fsdata) != sp->data_crc) return 0;
    } else return 0;

    if (((const struct fsnode *)sec_buf)[0].used != 1 || ((const struct fsnode *)sec_buf)[0].dir != 1 || ((const struct fsnode *)sec_buf)[0].parent != 0) return 0;

    disk_loading = 1;
    for (unsigned i = 0; i < sizeof fsn; i++) ((u8 *)fsn)[i] = sec_buf[i];
    fs_cwd = 0;
    if (sp->theme_idx < (u32)NTHEMES) theme_apply((int)sp->theme_idx);
    kbd_ru = sp->kbd_ru ? 1 : 0;
    setup_done = sp->setup_done ? 1 : 0;
    if ((sp->username[0] >= 'a' && sp->username[0] <= 'z') || (sp->username[0] >= 'A' && sp->username[0] <= 'Z')) {
        int i = 0;
        while (i < 23 && sp->username[i]) { cur_user[i] = sp->username[i]; i++; }
        cur_user[i] = 0;
    }
    if ((sp->hostname[0] >= 'a' && sp->hostname[0] <= 'z') || (sp->hostname[0] >= 'A' && sp->hostname[0] <= 'Z')) {
        int i = 0;
        while (i < 23 && sp->hostname[i]) { cur_host[i] = sp->hostname[i]; i++; }
        cur_host[i] = 0;
    }
    if (sp->wifi_ssid[0]) {
        int i = 0;
        while (i < 31 && sp->wifi_ssid[i]) { net_prof.ssid[i] = sp->wifi_ssid[i]; i++; }
        net_prof.ssid[i] = 0;
        i = 0;
        while (i < 31 && sp->wifi_pass[i]) { net_prof.pass[i] = sp->wifi_pass[i]; i++; }
        net_prof.pass[i] = 0;
        net_prof.connected = 1;
    }
    disk_loading = 0;
    ata_formatted = 1;
    ata_mounted = 1;
    if (migrated) disk_save();
    return 1;
}

/* ---------- Таблица монтирования, /etc/fstab и /mnt ---------- */
#define MAX_MOUNTS 4
struct mount_ent {
    char dev[24];
    char target[24];
    char fstype[16];
    char opts[24];
    int active;
};
static struct mount_ent mounts[MAX_MOUNTS] = {
    { "ramfs", "/", "ramfs", "rw,relatime", 1 }
};

static int stor_eq(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return *a == 0 && *b == 0;
}
static void stor_cpy(char *d, int max, const char *s) {
    int i = 0; while (s && s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0;
}
static int stor_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }

static void stor_ensure_dir(const char *p) {
    if (fs_resolve(p) < 0) fs_create(p, 1);
}
static void stor_write_file(const char *p, const char *s) {
    int i = fs_resolve(p);
    if (i < 0) i = fs_create(p, 0);
    if (i >= 0 && !fsn[i].dir) fs_write(i, s, stor_len(s), 0);
}

static void fstab_write_default(int with_ata) {
    stor_ensure_dir("/etc");
    stor_ensure_dir("/mnt");
    const char *txt = with_ata
        ? "# /etc/fstab: static file system information for Cravgos\n"
          "# <file system>  <mount point>  <type>     <options>       <dump> <pass>\n"
          "ramfs            /              ramfs      rw,relatime     0      0\n"
          "/dev/ata0        /mnt           cravgfs2   rw,sync         0      1\n"
        : "# /etc/fstab: static file system information for Cravgos\n"
          "# <file system>  <mount point>  <type>     <options>       <dump> <pass>\n"
          "ramfs            /              ramfs      rw,relatime     0      0\n"
          "# /dev/ata0      /mnt           cravgfs2   rw,sync         0      1\n";
    stor_write_file("/etc/fstab", txt);
}

static int mount_add(const char *dev, const char *target, const char *fstype, const char *opts) {
    stor_ensure_dir(target);
    for (int i = 0; i < MAX_MOUNTS; i++) {
        if (mounts[i].active && stor_eq(mounts[i].target, target)) {
            stor_cpy(mounts[i].dev, 24, dev);
            stor_cpy(mounts[i].fstype, 16, fstype);
            stor_cpy(mounts[i].opts, 24, opts);
            return 0;
        }
    }
    for (int i = 1; i < MAX_MOUNTS; i++) {
        if (!mounts[i].active) {
            stor_cpy(mounts[i].dev, 24, dev);
            stor_cpy(mounts[i].target, 24, target);
            stor_cpy(mounts[i].fstype, 16, fstype);
            stor_cpy(mounts[i].opts, 24, opts);
            mounts[i].active = 1;
            return 0;
        }
    }
    return -1;
}

static int mount_dev(const char *dev, const char *target) {
    if (!dev || !target || target[0] != '/') return -1;
    if (stor_eq(dev, "/dev/ata0") || stor_eq(dev, "/dev/ata0p1")) {
        if (!ata_present && !ata_formatted) {
            /* В RAMFS-режиме (без физического диска) разрешаем условное монтирование staging */
            ata_mounted = 1;
            return mount_add(dev, target, "ramfs", "rw,staging");
        }
        ata_mounted = 1;
        return mount_add(dev, target, "cravgfs2", "rw,sync");
    }
    if (stor_eq(dev, "ramfs") || stor_eq(dev, "/dev/ram0")) {
        return mount_add(dev, target, "ramfs", "rw,relatime");
    }
    return -2;
}

static int umount_path(const char *target) {
    if (!target || stor_eq(target, "/")) return -1;
    for (int i = 1; i < MAX_MOUNTS; i++) {
        if (mounts[i].active && stor_eq(mounts[i].target, target)) {
            mounts[i].active = 0;
            if (stor_eq(mounts[i].dev, "/dev/ata0") || stor_eq(mounts[i].dev, "/dev/ata0p1")) ata_mounted = 0;
            return 0;
        }
    }
    return -2;
}

static int mount_from_fstab(void) {
    int fi = fs_resolve("/etc/fstab");
    if (fi < 0 || fsn[fi].dir) return -1;
    const u8 *d = fsdata[fi]; int sz = fsn[fi].size, p = 0, cnt = 0;
    while (p < sz) {
        int e = p; while (e < sz && d[e] != '\n' && d[e] != '\r') e++;
        while (p < e && (d[p] == ' ' || d[p] == '\t')) p++;
        if (p < e && d[p] != '#') {
            char dev[24], tgt[24];
            int k = 0; while (p < e && d[p] != ' ' && d[p] != '\t' && k < 23) dev[k++] = (char)d[p++]; dev[k] = 0;
            while (p < e && (d[p] == ' ' || d[p] == '\t')) p++;
            k = 0; while (p < e && d[p] != ' ' && d[p] != '\t' && k < 23) tgt[k++] = (char)d[p++]; tgt[k] = 0;
            if (dev[0] && tgt[0] && !stor_eq(tgt, "/")) {
                if (mount_dev(dev, tgt) == 0) cnt++;
            }
        }
        p = e + 1;
    }
    return cnt;
}

static int mkfs_ata(void) {
    ata_formatted = 1;
    if (!ata_present) return 0;
    return disk_save();
}

static void storage_boot_sync(void) {
    stor_ensure_dir("/mnt");
    stor_ensure_dir("/boot");
    stor_ensure_dir("/downloads");
    if (ata_formatted) mount_add("/dev/ata0", "/mnt", "cravgfs2", "rw,sync");
    if (fs_resolve("/etc/fstab") < 0) fstab_write_default(ata_present || ata_formatted);
    else mount_from_fstab();
}

#endif
