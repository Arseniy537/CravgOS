/* storage.h - ATA PIO (Primary Master/Slave) + AHCI SATA DMA + CravgFS v3 (безлимитные файлы) + FAT32 + /etc/fstab */
#ifndef STORAGE_H
#define STORAGE_H

#ifndef XBSS
#define XBSS
#endif

#include "fat32.h"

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

/* Второй IDE-диск (Primary Slave) для FAT32 / данных */
static int ata1_present;
static u32 ata1_sectors_total;

/* AHCI SATA контроллер (PCI class 0x01, subclass 0x06, prog-if 0x01) */
static int ahci_present;
static int ahci_port = -1;
static u32 ahci_sectors_total;
static volatile u32 *ahci_abar;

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

static int ata_probe_drive(int slave, u32 *secs_out) {
    if (secs_out) *secs_out = 0;
    u8 s = inb(ATA_PORT_STATUS);
    if (s == 0xFF) return 0;
    outb(ATA_PORT_DRIVE, slave ? 0xB0 : 0xA0);
    ata_delay();
    outb(ATA_PORT_SEC_COUNT, 0);
    outb(ATA_PORT_LBA_LO, 0);
    outb(ATA_PORT_LBA_MID, 0);
    outb(ATA_PORT_LBA_HI, 0);
    outb(ATA_PORT_CMD, ATA_CMD_IDENTIFY);
    ata_delay();
    s = inb(ATA_PORT_STATUS);
    if (!s || s == 0xFF) return 0;
    if (ata_wait_bsy() < 0) return 0;
    u8 mid = inb(ATA_PORT_LBA_MID), hi = inb(ATA_PORT_LBA_HI);
    if (mid != 0 || hi != 0) return 0; /* ATAPI или не ATA */
    if (ata_wait_drq() < 0) return 0;
    u16 id[256];
    for (int i = 0; i < 256; i++) id[i] = inw(ATA_PORT_DATA);
    u32 tot = id[60] | ((u32)id[61] << 16);
    if (!tot) return 0;
    if (secs_out) *secs_out = tot;
    return 1;
}

static int ata_rw_pio(int slave, u32 lba, u32 count, void *buf, int is_write) {
    u16 *ptr = (u16 *)buf;
    u8 drv = slave ? 0xF0 : 0xE0;
    while (count > 0) {
        u32 batch = count > 128 ? 128 : count;
        if (ata_wait_bsy() < 0) return -1;
        outb(ATA_PORT_DRIVE, drv | ((lba >> 24) & 0x0F));
        outb(ATA_PORT_SEC_COUNT, (u8)batch);
        outb(ATA_PORT_LBA_LO, (u8)(lba & 0xFF));
        outb(ATA_PORT_LBA_MID, (u8)((lba >> 8) & 0xFF));
        outb(ATA_PORT_LBA_HI, (u8)((lba >> 16) & 0xFF));
        outb(ATA_PORT_CMD, is_write ? ATA_CMD_WRITE_PIO : ATA_CMD_READ_PIO);
        for (u32 i = 0; i < batch; i++) {
            ata_delay();
            if (ata_wait_drq() < 0) return -1;
            if (is_write) { for (int w = 0; w < 256; w++) outw(ATA_PORT_DATA, *ptr++); }
            else          { for (int w = 0; w < 256; w++) *ptr++ = inw(ATA_PORT_DATA); }
        }
        lba += batch;
        count -= batch;
    }
    if (is_write && ata_wait_bsy() == 0) {
        outb(ATA_PORT_CMD, ATA_CMD_CACHE_FLUSH);
        ata_wait_bsy();
    }
    return 0;
}

/* ---------- AHCI SATA DMA драйвер (1-слот, 48-bit LBA) ---------- */
static u8 ahci_clb[1024]  XBSS __attribute__((aligned(1024)));
static u8 ahci_fb[256]    XBSS __attribute__((aligned(256)));
static u8 ahci_ctba[256]  XBSS __attribute__((aligned(128)));
static u8 ahci_dma[8192]  XBSS __attribute__((aligned(4096)));

static volatile u32 *ahci_port_base(int p) {
    return (volatile u32 *)((uintptr_t)ahci_abar + 0x100u + (uintptr_t)p * 0x80u);
}

static int ahci_exec(u8 cmd, u32 lba, u32 count, void *buf, int is_write) {
    if (!ahci_present || ahci_port < 0 || !ahci_abar) return -1;
    volatile u32 *pr = ahci_port_base(ahci_port);
    u32 bytes = count * 512u;
    if (bytes > sizeof ahci_dma) return -1;
    if (is_write && buf) {
        const u8 *s = (const u8 *)buf;
        for (u32 i = 0; i < bytes; i++) ahci_dma[i] = s[i];
    }
    pr[4] = 0xFFFFFFFFu; /* PxIS clear */
    for (int i = 0; i < 32; i++) ahci_clb[i] = 0;
    for (int i = 0; i < 256; i++) ahci_ctba[i] = 0;

    /* Command header slot 0: CFL=5 (20 bytes H2D FIS), W bit, PRDTL=1 */
    u32 *ch = (u32 *)ahci_clb;
    ch[0] = 5u | (is_write ? (1u << 6) : 0u) | (1u << 16);
    ch[1] = 0;
    ch[2] = (u32)(uintptr_t)ahci_ctba;
    ch[3] = (u32)((u64)(uintptr_t)ahci_ctba >> 32);

    /* H2D Register FIS */
    u8 *fis = ahci_ctba;
    fis[0] = 0x27; /* Reg H2D */
    fis[1] = 0x80; /* C=1 (Command) */
    fis[2] = cmd;
    fis[4] = (u8)(lba & 0xFF);
    fis[5] = (u8)((lba >> 8) & 0xFF);
    fis[6] = (u8)((lba >> 16) & 0xFF);
    fis[7] = (cmd == 0xEC) ? 0 : 0x40; /* LBA mode */
    fis[8] = (u8)((lba >> 24) & 0xFF);
    fis[12] = (u8)(count & 0xFF);
    fis[13] = (u8)((count >> 8) & 0xFF);

    /* PRDT entry 0 at offset 0x80 */
    u32 *prdt = (u32 *)(ahci_ctba + 0x80);
    prdt[0] = (u32)(uintptr_t)ahci_dma;
    prdt[1] = (u32)((u64)(uintptr_t)ahci_dma >> 32);
    prdt[2] = 0;
    prdt[3] = (bytes - 1u) | (1u << 31);

    for (int w = 0; w < 200000; w++) {
        if ((pr[8] & 0x88u) == 0) break; /* PxTFD: BSY=0, DRQ=0 */
        __asm__ volatile("pause");
    }
    pr[14] = 1u; /* PxCI slot 0 */
    for (int w = 0; w < 4000000; w++) {
        if ((pr[14] & 1u) == 0) {
            if (pr[4] & (1u << 30)) return -1; /* TFES */
            if (!is_write && buf) {
                u8 *d = (u8 *)buf;
                for (u32 i = 0; i < bytes; i++) d[i] = ahci_dma[i];
            }
            return 0;
        }
        if (pr[4] & (1u << 30)) return -1;
        __asm__ volatile("pause");
    }
    return -1;
}

static int ahci_rw(u32 lba, u32 count, void *buf, int is_write) {
    u8 *p = (u8 *)buf;
    while (count > 0) {
        u32 chunk = count > 16u ? 16u : count; /* 8 KiB DMA window */
        if (ahci_exec(is_write ? 0x35 : 0x25, lba, chunk, p, is_write) < 0) return -1;
        p += chunk * 512u;
        lba += chunk;
        count -= chunk;
    }
    return 0;
}

static int ahci_read_sectors(u32 lba, u32 count, void *buf) { return ahci_rw(lba, count, buf, 0); }
static int ahci_write_sectors(u32 lba, u32 count, const void *buf) { return ahci_rw(lba, count, (void *)buf, 1); }

static int ahci_init(void) {
    ahci_present = 0; ahci_port = -1; ahci_sectors_total = 0; ahci_abar = 0;
    for (u32 b = 0; b < 32; b++) {
        if (b > 0 && (pci_read(b, 0, 0, 0) & 0xFFFFu) == 0xFFFFu) continue;
        for (u32 d = 0; d < 32; d++) {
            u32 id = pci_read(b, d, 0, 0);
            if ((id & 0xFFFFu) == 0xFFFFu) continue;
            int nfn = ((pci_read(b, d, 0, 0x0C) >> 16) & 0x80u) ? 8 : 1;
            for (u32 f = 0; f < (u32)nfn; f++) {
                if ((pci_read(b, d, f, 0) & 0xFFFFu) == 0xFFFFu) continue;
                u32 cls = pci_read(b, d, f, 0x08);
                if (((cls >> 24) & 0xFFu) == 0x01u && ((cls >> 16) & 0xFFu) == 0x06u && ((cls >> 8) & 0xFFu) == 0x01u) {
                    u32 cmd = pci_read(b, d, f, 0x04);
                    pci_write(b, d, f, 0x04, cmd | 0x06u); /* Mem Space + Bus Master */
                    u32 bar5 = pci_read(b, d, f, 0x24) & ~0xFu;
                    if (!bar5 || bar5 >= 0xFFFF0000u) continue;
                    volatile u32 *ab = (volatile u32 *)(uintptr_t)bar5;
                    ab[1] |= (1u << 31); /* GHC.AE */
                    u32 pi = ab[3];      /* PI: ports implemented */
                    for (int p = 0; p < 32; p++) {
                        if (!(pi & (1u << p))) continue;
                        volatile u32 *pr = (volatile u32 *)((uintptr_t)ab + 0x100u + (uintptr_t)p * 0x80u);
                        u32 ssts = pr[10];
                        if ((ssts & 0xFu) != 3u || ((ssts >> 8) & 0xFu) != 1u) continue;
                        if (pr[9] != 0x00000101u) continue; /* только SATA диск, не ATAPI */
                        /* Останавливаем порт, настраиваем CLB/FB, запускаем */
                        pr[6] &= ~((1u << 0) | (1u << 4));
                        for (int w = 0; w < 500000 && (pr[6] & ((1u << 15) | (1u << 14))); w++) __asm__ volatile("pause");
                        pr[0] = (u32)(uintptr_t)ahci_clb; pr[1] = (u32)((u64)(uintptr_t)ahci_clb >> 32);
                        pr[2] = (u32)(uintptr_t)ahci_fb;  pr[3] = (u32)((u64)(uintptr_t)ahci_fb >> 32);
                        pr[4] = 0xFFFFFFFFu; pr[12] = 0xFFFFFFFFu;
                        pr[6] |= (1u << 4);
                        pr[6] |= (1u << 0);
                        ahci_abar = ab; ahci_port = p; ahci_present = 1;
                        u16 idbuf[256];
                        if (ahci_exec(0xEC, 0, 1, idbuf, 0) == 0) {
                            u32 s28 = idbuf[60] | ((u32)idbuf[61] << 16);
                            u64 s48 = (u64)idbuf[100] | ((u64)idbuf[101] << 16) | ((u64)idbuf[102] << 32);
                            ahci_sectors_total = (s48 > 0 && s48 < 0xFFFFFFFFULL) ? (u32)s48 : s28;
                            return 1;
                        }
                        ahci_present = 0; ahci_port = -1; ahci_abar = 0;
                    }
                }
            }
        }
    }
    return 0;
}

static int ata1_read_sectors(u32 lba, u32 count, void *buf) { return ata1_present ? ata_rw_pio(1, lba, count, buf, 0) : -1; }
static int ata1_write_sectors(u32 lba, u32 count, const void *buf) { return ata1_present ? ata_rw_pio(1, lba, count, (void *)buf, 1) : -1; }

static int ata_read_sectors(u32 lba, u32 count, void *buf) {
    if (ata_present) return ata_rw_pio(0, lba, count, buf, 0);
    if (ahci_present) return ahci_read_sectors(lba, count, buf);
    return -1;
}

static int ata_write_sectors(u32 lba, u32 count, const void *buf) {
    if (ata_present) return ata_rw_pio(0, lba, count, (void *)buf, 1);
    if (ahci_present) return ahci_write_sectors(lba, count, buf);
    return -1;
}

static int ata_init(void) {
    ata_present = 0; ata_sectors_total = 0; ata_formatted = 0; ata_mounted = 0;
    ata1_present = 0; ata1_sectors_total = 0;
    if (ata_probe_drive(0, &ata_sectors_total)) ata_present = 1;
    if (ata_probe_drive(1, &ata1_sectors_total)) ata1_present = 1;
    ahci_init();
    if (!ata_present && ahci_present) {
        ata_sectors_total = ahci_sectors_total;
    }
    /* Пробуем авто-монтировать FAT32 со второго диска (ata1 или sda/ahci) */
    if (ata1_present && fat32_mount(&fat_vol, ata1_read_sectors, ata1_write_sectors) == 0) {
        /* ok */
    } else if (ahci_present && ata_present && fat32_mount(&fat_vol, ahci_read_sectors, ahci_write_sectors) == 0) {
        /* ok */
    }
    return (ata_present || ahci_present) ? 1 : 0;
}
#else
#ifndef STOR_CUSTOM_IO
static int ata_init(void) { ata_present = 0; ata_sectors_total = 0; ahci_present = 0; ata1_present = 0; return 0; }
static int ata_read_sectors(u32 lba, u32 count, void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ata_write_sectors(u32 lba, u32 count, const void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ata1_read_sectors(u32 lba, u32 count, void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ata1_write_sectors(u32 lba, u32 count, const void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ahci_read_sectors(u32 lba, u32 count, void *buf) { (void)lba; (void)count; (void)buf; return -1; }
static int ahci_write_sectors(u32 lba, u32 count, const void *buf) { (void)lba; (void)count; (void)buf; return -1; }
#endif
#endif

static int stor_has_root_disk(void) { return ata_present || ahci_present; }

static u32 calc_checksum(const void *p, u32 len) {
    const u8 *b = (const u8 *)p;
    u32 sum = 0x5A5AA5A5;
    for (u32 i = 0; i < len; i++) sum = ((sum << 5) | (sum >> 27)) + b[i] + 1;
    return sum;
}

static u32 crc_update(u32 sum, const void *p, u32 len) {
    const u8 *b = (const u8 *)p;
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

/* Старая структура узла для миграции CravgFS v2 -> v3 */
struct fsnode_v2 { char name[16]; u8 used, dir, parent; u16 size; };

#define DISK_FSN_LBA  2
#define DISK_FSN_SECS ((u32)((sizeof(fsn) + 511u) / 512u))
#define DISK_DATA_LBA (DISK_FSN_LBA + DISK_FSN_SECS)
static struct disk_super disk_sp;
static u32 disk_last_data_secs;

static int disk_save(void) {
    if (!stor_has_root_disk()) return -1;
    /* Подсчитываем реальный объём данных и контрольную сумму потоково (без лимита 8192 Б!) */
    u32 total_data = 0;
    u32 dcrc = 0x5A5AA5A5u;
    for (int i = 1; i < FS_MAXN; i++) {
        if (fsn[i].used && !fsn[i].dir && fsn[i].size > 0 && fsdata[i]) {
            total_data += fsn[i].size;
            dcrc = crc_update(dcrc, fsdata[i], fsn[i].size);
        }
    }
    u32 data_secs = (total_data + 511u) / 512u;
    if (ata_sectors_total && DISK_DATA_LBA + data_secs + 4u > ata_sectors_total) return -1;

    struct disk_super *sp = &disk_sp;
    for (unsigned i = 0; i < sizeof(*sp); i++) ((u8 *)sp)[i] = 0;
    sp->magic = CRAVG_DISK_MAGIC;
    sp->version = 3;
    sp->theme_idx = (u32)theme_index();
    sp->kbd_ru = (u32)kbd_ru;
    sp->fsn_bytes = (u32)sizeof fsn;
    sp->data_bytes = total_data;
    sp->fsn_crc = calc_checksum(fsn, (u32)sizeof fsn);
    sp->data_crc = dcrc;
    sp->setup_done = (u32)setup_done;
    for (int i = 0; i < 24; i++) {
        sp->username[i] = cur_user[i];
        sp->hostname[i] = cur_host[i];
    }
    for (int i = 0; i < 32; i++) {
        sp->wifi_ssid[i] = net_prof.ssid[i];
        sp->wifi_pass[i] = net_prof.pass[i];
    }

    /* Пишем таблицу узлов по секторам */
    u8 sec[512];
    const u8 *fsrc = (const u8 *)fsn;
    for (u32 s = 0; s < DISK_FSN_SECS; s++) {
        u32 off = s * 512u;
        for (u32 k = 0; k < 512u; k++) sec[k] = (off + k < (u32)sizeof fsn) ? fsrc[off + k] : 0;
        if (ata_write_sectors(DISK_FSN_LBA + s, 1, sec) < 0) return -1;
    }

    /* Пишем поток данных всех файлов по 4 КиБ (8 секторов) без лишних копий в ОЗУ */
    u8 blk[4096];
    u32 bp = 0, cur_lba = DISK_DATA_LBA;
    for (int i = 1; i < FS_MAXN; i++) {
        if (!fsn[i].used || fsn[i].dir || fsn[i].size == 0 || !fsdata[i]) continue;
        const u8 *src = fsdata[i];
        u32 rem = fsn[i].size, pos = 0;
        while (rem > 0) {
            u32 room = (u32)sizeof(blk) - bp;
            u32 take = rem < room ? rem : room;
            for (u32 k = 0; k < take; k++) blk[bp + k] = src[pos + k];
            bp += take; pos += take; rem -= take;
            if (bp == sizeof blk) {
                if (ata_write_sectors(cur_lba, 8, blk) < 0) return -1;
                cur_lba += 8; bp = 0;
            }
        }
    }
    if (bp > 0) {
        u32 pad_secs = (bp + 511u) / 512u;
        for (u32 k = bp; k < pad_secs * 512u; k++) blk[k] = 0;
        if (ata_write_sectors(cur_lba, pad_secs, blk) < 0) return -1;
    }
    if (ata_write_sectors(1, 1, sp) < 0) return -1;
    disk_last_data_secs = data_secs;
    ata_formatted = 1;
    return 0;
}

static int disk_load(void) {
    if (!stor_has_root_disk()) return 0;
    struct disk_super *sp = &disk_sp;
    if (ata_read_sectors(1, 1, sp) < 0) return 0;
    if (sp->magic != CRAVG_DISK_MAGIC) return 0;

    int migrated = 0;
    u8 sec[512];

    if (sp->version == 3) {
        if (sp->fsn_bytes != (u32)sizeof fsn) return 0;
        u8 *ntab = (u8 *)fs_mem_alloc((u64)DISK_FSN_SECS * 512u);
        if (!ntab) return 0;
        if (ata_read_sectors(DISK_FSN_LBA, DISK_FSN_SECS, ntab) < 0) { fs_mem_free(ntab); return 0; }
        if (calc_checksum(ntab, (u32)sizeof fsn) != sp->fsn_crc) { fs_mem_free(ntab); return 0; }
        const struct fsnode *nn = (const struct fsnode *)ntab;
        if (nn[0].used != 1 || nn[0].dir != 1 || nn[0].parent != 0) { fs_mem_free(ntab); return 0; }

        disk_loading = 1;
        fs_init();
        for (int i = 0; i < FS_MAXN; i++) {
            fsn[i] = nn[i];
            fsn[i].cap = 0;
            fsdata[i] = 0;
        }
        fs_mem_free(ntab);

        u8 blk[4096];
        u32 bp = sizeof blk, cur_lba = DISK_DATA_LBA;
        u32 dcrc = 0x5A5AA5A5u;
        for (int i = 1; i < FS_MAXN; i++) {
            if (!fsn[i].used || fsn[i].dir || fsn[i].size == 0) continue;
            u32 sz = fsn[i].size;
            u8 *buf = (u8 *)fs_mem_alloc((u64)sz + 1u);
            if (!buf) { fs_init(); disk_loading = 0; return 0; }
            fsdata[i] = buf; fsn[i].cap = sz + 1u;
            u32 pos = 0;
            while (pos < sz) {
                if (bp >= sizeof blk) {
                    if (ata_read_sectors(cur_lba, 8, blk) < 0) { fs_init(); disk_loading = 0; return 0; }
                    cur_lba += 8; bp = 0;
                }
                u32 avail = (u32)sizeof(blk) - bp;
                u32 take = (sz - pos) < avail ? (sz - pos) : avail;
                for (u32 k = 0; k < take; k++) buf[pos + k] = blk[bp + k];
                bp += take; pos += take;
            }
            buf[sz] = 0;
            dcrc = crc_update(dcrc, buf, sz);
        }
        if (dcrc != sp->data_crc) { fs_init(); disk_loading = 0; return 0; }
        disk_last_data_secs = (sp->data_bytes + 511u) / 512u;
    } else if (sp->version == 2) {
        /* Миграция со старого CravgFS v2 (128 узлов x 8192 Б) на безлимитный v3 */
        if (sp->fsn_bytes != 128u * (u32)sizeof(struct fsnode_v2) || sp->data_bytes != 128u * 8192u) return 0;
        u8 *v2n = (u8 *)fs_mem_alloc(8u * 512u);
        if (!v2n) return 0;
        if (ata_read_sectors(2, 8, v2n) < 0 || calc_checksum(v2n, sp->fsn_bytes) != sp->fsn_crc) {
            fs_mem_free(v2n); return 0;
        }
        const struct fsnode_v2 *old = (const struct fsnode_v2 *)v2n;
        if (old[0].used != 1 || old[0].dir != 1 || old[0].parent != 0) { fs_mem_free(v2n); return 0; }
        disk_loading = 1;
        fs_init();
        u8 slot_buf[8192];
        for (int i = 1; i < 128; i++) {
            if (!old[i].used) continue;
            fsn[i].used = 1; fsn[i].dir = old[i].dir; fsn[i].parent = old[i].parent;
            int k = 0; while (k < 15 && old[i].name[k]) { fsn[i].name[k] = old[i].name[k]; k++; }
            fsn[i].name[k] = 0;
            if (!old[i].dir && old[i].size > 0 && old[i].size <= 8192u) {
                if (ata_read_sectors(16u + (u32)i * 16u, 16, slot_buf) == 0) {
                    fs_write(i, (const char *)slot_buf, (int)old[i].size, 0);
                }
            }
        }
        fs_mem_free(v2n);
        migrated = 1;
    } else {
        (void)sec;
        return 0;
    }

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
#define MAX_MOUNTS 6
struct mount_ent {
    char dev[24];
    char target[24];
    char fstype[16];
    char opts[24];
    int active;
};
static struct mount_ent mounts[MAX_MOUNTS] = {
    { "ramfs", "/", "ramfs", "rw,unlimited", 1 }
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
          "ramfs            /              ramfs      rw,unlimited    0      0\n"
          "/dev/ata0        /mnt           cravgfs3   rw,sync         0      1\n"
        : "# /etc/fstab: static file system information for Cravgos\n"
          "# <file system>  <mount point>  <type>     <options>       <dump> <pass>\n"
          "ramfs            /              ramfs      rw,unlimited    0      0\n"
          "# /dev/ata0      /mnt           cravgfs3   rw,sync         0      1\n";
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
    if (stor_eq(dev, "/dev/ata0") || stor_eq(dev, "/dev/ata0p1") || stor_eq(dev, "/dev/sda")) {
        if (!stor_has_root_disk() && !ata_formatted) {
            ata_mounted = 1;
            return mount_add(dev, target, "ramfs", "rw,staging");
        }
        ata_mounted = 1;
        return mount_add(dev, target, "cravgfs3", "rw,sync");
    }
    if (stor_eq(dev, "/dev/ata1") || stor_eq(dev, "/dev/sdb") || stor_eq(dev, "/dev/fat")) {
        if (ata1_present && fat32_mount(&fat_vol, ata1_read_sectors, ata1_write_sectors) == 0) {
            return mount_add(dev, target, "fat32", "rw");
        }
        if (ahci_present && fat32_mount(&fat_vol, ahci_read_sectors, ahci_write_sectors) == 0) {
            return mount_add(dev, target, "fat32", "rw");
        }
        return -3;
    }
    if (stor_eq(dev, "ramfs") || stor_eq(dev, "/dev/ram0")) {
        return mount_add(dev, target, "ramfs", "rw,unlimited");
    }
    return -2;
}

static int umount_path(const char *target) {
    if (!target || stor_eq(target, "/")) return -1;
    for (int i = 1; i < MAX_MOUNTS; i++) {
        if (mounts[i].active && stor_eq(mounts[i].target, target)) {
            mounts[i].active = 0;
            if (stor_eq(mounts[i].dev, "/dev/ata0") || stor_eq(mounts[i].dev, "/dev/ata0p1")) ata_mounted = 0;
            if (stor_eq(mounts[i].fstype, "fat32")) fat_vol.mounted = 0;
            return 0;
        }
    }
    return -2;
}

static int mount_from_fstab(void) {
    int fi = fs_resolve("/etc/fstab");
    if (fi < 0 || fsn[fi].dir || !fsdata[fi]) return -1;
    const u8 *d = fsdata[fi]; int sz = (int)fsn[fi].size, p = 0, cnt = 0;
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
    if (!stor_has_root_disk()) return 0;
    return disk_save();
}

static void storage_boot_sync(void) {
    stor_ensure_dir("/mnt");
    stor_ensure_dir("/boot");
    stor_ensure_dir("/downloads");
    if (ata_formatted) mount_add(ata_present ? "/dev/ata0" : "/dev/sda", "/mnt", "cravgfs3", "rw,sync");
    if (fat_vol.mounted) {
        stor_ensure_dir("/mnt/fat");
        mount_add(ata1_present ? "/dev/ata1" : "/dev/sdb", "/mnt/fat", "fat32", "rw");
    }
    if (fs_resolve("/etc/fstab") < 0) fstab_write_default(stor_has_root_disk() || ata_formatted);
    else mount_from_fstab();
}

#endif
