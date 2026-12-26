/* acpi.h - компактный парсер ACPI (RSDP / RSDT / XSDT / FADT / DSDT _S5_) для CravgOS 0.14.0.
 * Обеспечивает аппаратное выключение (ACPI S5 + VirtualBox/QEMU/Bochs fallback) и надёжную перезагрузку
 * (ACPI Reset Register -> PCI 0xCF9 -> PS/2 0x64 -> Triple Fault) на реальных ПК и ВМ. */
#ifndef CRAVG_ACPI_H
#define CRAVG_ACPI_H

static int  acpi_ok;
static int  acpi_rev;
static char acpi_oem[8];
static u16  acpi_pm1a_cnt;
static u16  acpi_pm1b_cnt;
static u16  acpi_slp_typa;
static u16  acpi_slp_typb;
static int  acpi_s5_ok;
static u16  acpi_reset_port;
static u8   acpi_reset_val;
static int  acpi_reset_ok;

static u32 acpi_rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u64 acpi_rd64(const u8 *p) { return (u64)acpi_rd32(p) | ((u64)acpi_rd32(p + 4) << 32); }

static int acpi_cksum(const u8 *p, u32 len) {
    u8 s = 0;
    for (u32 i = 0; i < len; i++) s = (u8)(s + p[i]);
    return s == 0;
}

static int acpi_tag4(const u8 *p, const char *t) {
    return p[0] == (u8)t[0] && p[1] == (u8)t[1] && p[2] == (u8)t[2] && p[3] == (u8)t[3];
}

/* Извлечение SLP_TYPa / SLP_TYPb из AML-объекта _S5_ в таблице DSDT */
static int acpi_parse_s5_aml(const u8 *dsdt, u32 len) {
    if (!dsdt || len < 44u || !acpi_tag4(dsdt, "DSDT")) return 0;
    for (u32 i = 36u; i + 8u < len; i++) {
        if (dsdt[i] == '_' && dsdt[i + 1] == 'S' && dsdt[i + 2] == '5' && dsdt[i + 3] == '_') {
            /* Проверяем NameOp (0x08) перед _S5_ или _S5_ с префиксом '\' */
            int valid_hdr = (i > 0 && dsdt[i - 1] == 0x08) ||
                            (i > 1 && dsdt[i - 2] == 0x08 && dsdt[i - 1] == '\\');
            if (!valid_hdr) continue;
            u32 p = i + 4u;
            if (p < len && dsdt[p] != 0x12) continue; /* PackageOp */
            p++;
            if (p >= len) continue;
            /* Пропускаем PkgLength (1..4 байта) */
            u8 pk = dsdt[p];
            u32 pk_extra = (pk >> 6) & 3u;
            p += 1u + pk_extra;
            if (p >= len) continue;
            p++; /* NumElements */
            if (p >= len) continue;
            /* Первый элемент: SLP_TYPa */
            if (dsdt[p] == 0x0A) { p++; if (p >= len) continue; acpi_slp_typa = dsdt[p++]; }
            else if (dsdt[p] == 0x00 || dsdt[p] == 0x01) { acpi_slp_typa = dsdt[p++]; }
            else { acpi_slp_typa = dsdt[p++]; }
            /* Второй элемент: SLP_TYPb */
            if (p < len) {
                if (dsdt[p] == 0x0A) { p++; if (p < len) acpi_slp_typb = dsdt[p++]; }
                else if (dsdt[p] == 0x00 || dsdt[p] == 0x01) { acpi_slp_typb = dsdt[p++]; }
                else { acpi_slp_typb = dsdt[p++]; }
            }
            acpi_s5_ok = 1;
            return 1;
        }
    }
    return 0;
}

static void acpi_parse_fadt(const u8 *fadt, u32 len) {
    if (!fadt || len < 76u || !acpi_tag4(fadt, "FACP")) return;
    acpi_pm1a_cnt = (u16)acpi_rd32(fadt + 64);
    acpi_pm1b_cnt = (u16)acpi_rd32(fadt + 68);
    /* ACPI 2.0+ Reset Register (смещение 116: GAS 12 байт, смещение 128: RESET_VALUE) */
    if (len >= 129u && (acpi_rd32(fadt + 112) & (1u << 10))) {
        u8 asid = fadt[116]; /* 1 = System I/O */
        u64 addr = acpi_rd64(fadt + 120);
        if (asid == 1 && addr > 0 && addr < 0x10000ULL) {
            acpi_reset_port = (u16)addr;
            acpi_reset_val = fadt[128];
            acpi_reset_ok = 1;
        }
    }
    u64 dsdt_addr = (u64)acpi_rd32(fadt + 40);
    if (len >= 148u) {
        u64 x_dsdt = acpi_rd64(fadt + 140);
        if (x_dsdt > 0 && x_dsdt < 0x100000000ULL) dsdt_addr = x_dsdt;
    }
    if (dsdt_addr >= 0x1000u && dsdt_addr < 0xFF000000ULL) {
        const u8 *dsdt = (const u8 *)(uintptr_t)dsdt_addr;
        if (acpi_tag4(dsdt, "DSDT")) {
            u32 dlen = acpi_rd32(dsdt + 4);
            if (dlen >= 44u && dlen <= 512u * 1024u) acpi_parse_s5_aml(dsdt, dlen);
        }
    }
}

static int acpi_init_from_rsdp(const u8 *rsdp) {
    if (!rsdp) return 0;
    if (!(rsdp[0] == 'R' && rsdp[1] == 'S' && rsdp[2] == 'D' && rsdp[3] == ' ' &&
          rsdp[4] == 'P' && rsdp[5] == 'T' && rsdp[6] == 'R' && rsdp[7] == ' ')) return 0;
    if (!acpi_cksum(rsdp, 20u)) return 0;
    acpi_rev = rsdp[15];
    for (int i = 0; i < 6; i++) acpi_oem[i] = (char)rsdp[9 + i];
    acpi_oem[6] = 0;
    acpi_ok = 1;

    u64 sdt_addr = 0;
    int is_xsdt = 0;
    if (acpi_rev >= 2 && acpi_cksum(rsdp, 36u)) {
        u64 x = acpi_rd64(rsdp + 24);
        if (x >= 0x1000u && x < 0xFF000000ULL) { sdt_addr = x; is_xsdt = 1; }
    }
    if (!sdt_addr) sdt_addr = (u64)acpi_rd32(rsdp + 16);
    if (sdt_addr < 0x1000u || sdt_addr >= 0xFF000000ULL) return 1;

    const u8 *sdt = (const u8 *)(uintptr_t)sdt_addr;
    if (!(acpi_tag4(sdt, "RSDT") || acpi_tag4(sdt, "XSDT"))) return 1;
    u32 slen = acpi_rd32(sdt + 4);
    if (slen < 36u || slen > 65536u || !acpi_cksum(sdt, slen)) return 1;
    u32 esz = is_xsdt ? 8u : 4u;
    u32 cnt = (slen - 36u) / esz;
    for (u32 i = 0; i < cnt && i < 64u; i++) {
        u64 ta = is_xsdt ? acpi_rd64(sdt + 36u + i * 8u) : (u64)acpi_rd32(sdt + 36u + i * 4u);
        if (ta < 0x1000u || ta >= 0xFF000000ULL) continue;
        const u8 *t = (const u8 *)(uintptr_t)ta;
        if (acpi_tag4(t, "FACP")) {
            u32 flen = acpi_rd32(t + 4);
            if (flen >= 76u && flen <= 4096u) acpi_parse_fadt(t, flen);
            break;
        }
    }
    return 1;
}

#ifndef ACPI_NO_HW
static int acpi_init(void) {
    acpi_ok = 0; acpi_rev = 0; acpi_oem[0] = 0;
    acpi_pm1a_cnt = acpi_pm1b_cnt = 0;
    acpi_slp_typa = acpi_slp_typb = 0;
    acpi_s5_ok = 0; acpi_reset_ok = 0;

    /* 1. Поиск RSDP в первых 1 КБ EBDA */
    volatile uintptr_t ebda_reg = 0x40Eu;
    u32 ebda = (u32)(*(const volatile u16 *)ebda_reg) << 4;
    if (ebda >= 0x80000u && ebda < 0xA0000u) {
        for (u32 p = ebda; p < ebda + 1024u; p += 16u) {
            if (acpi_init_from_rsdp((const u8 *)(uintptr_t)p)) return 1;
        }
    }
    /* 2. Поиск RSDP в BIOS ROM 0xE0000..0xFFFFF */
    for (u32 p = 0xE0000u; p < 0x100000u; p += 16u) {
        if (acpi_init_from_rsdp((const u8 *)(uintptr_t)p)) return 1;
    }
    return 0;
}

static void acpi_poweroff(void) {
    __asm__ volatile("cli");
    if (acpi_s5_ok && acpi_pm1a_cnt) {
        outw(acpi_pm1a_cnt, (u16)((acpi_slp_typa << 10) | (1u << 13)));
        if (acpi_pm1b_cnt) outw(acpi_pm1b_cnt, (u16)((acpi_slp_typb << 10) | (1u << 13)));
    }
    /* Резервные порты выключения для QEMU / VirtualBox / Bochs / старых чипсетов */
    outw(0x4004, 0x3400); /* VirtualBox */
    outw(0x604,  0x2000); /* QEMU >= 2.0 */
    outw(0xB004, 0x2000); /* Bochs / старый QEMU */
    outw(0x600,  0x0034); /* Cloud Hypervisor */
    for (;;) __asm__ volatile("cli; hlt");
}

static void acpi_hw_reboot(void) {
    __asm__ volatile("cli");
    if (acpi_reset_ok && acpi_reset_port) {
        outb(acpi_reset_port, acpi_reset_val);
        for (volatile int i = 0; i < 100000; i++) __asm__ volatile("pause");
    }
    /* PCI Chipset Reset Control (работает на современных ПК без контроллера PS/2) */
    outb(0xCF9, 0x02);
    for (volatile int i = 0; i < 50000; i++) __asm__ volatile("pause");
    outb(0xCF9, 0x06);
    for (volatile int i = 0; i < 100000; i++) __asm__ volatile("pause");
    /* PS/2 Keyboard Controller Reset */
    for (int i = 0; i < 100000 && (inb(0x64) & 2); i++) ;
    outb(0x64, 0xFE);
    for (volatile int i = 0; i < 100000; i++) __asm__ volatile("pause");
    /* Гарантированный Triple Fault */
    struct { u16 lim; u64 base; } __attribute__((packed)) zidt = { 0, 0 };
    __asm__ volatile("lidt %0; int $3" : : "m"(zidt));
    for (;;) __asm__ volatile("hlt");
}
#endif

#endif
