/* nic.h - мульти-драйвер Ethernet-карт для CravgOS 0.14.0 (реальное железо + ВМ).
 * Поддержка: Intel e1000/e1000e, Realtek RTL8139, Realtek RTL8168/8169/8111, VirtIO-Net (legacy PCI).
 * Все драйверы переиспользуют единый пул буферов rxbuf/txbuf (0 лишних КБ в .bigbss). */
#ifndef CRAVG_NIC_H
#define CRAVG_NIC_H

#ifndef XBSS
#define XBSS
#endif

#define NIC_RX_N 32
#define NIC_TX_N 32

static u8 rxbuf[NIC_RX_N][2048] XBSS __attribute__((aligned(256)));
static u8 txbuf[NIC_TX_N][2048] XBSS __attribute__((aligned(256)));

static const char *nic_drv_name = "none";

static const char *nic_driver_name(void) { return nic_drv_name; }
static int nic_link_up(void);

/* ===================== 1. Intel e1000 / e1000e ===================== */
struct e1k_rxd { u32 lo, hi; u16 len, csum; u8 status, err; u16 spec; } __attribute__((packed));
struct e1k_txd { u32 lo, hi; u16 len; u8 cso, cmd, status, css; u16 spec; } __attribute__((packed));
static volatile struct e1k_rxd e1k_rxr[NIC_RX_N] __attribute__((aligned(128))) XBSS;
static volatile struct e1k_txd e1k_txr[NIC_TX_N] __attribute__((aligned(128))) XBSS;
static volatile u32 *e1k_mmio;
static u32 e1k_rx_cur, e1k_tx_cur;

static u32 e1k_r(u32 reg) { return e1k_mmio[reg / 4]; }
static void e1k_w(u32 reg, u32 v) { e1k_mmio[reg / 4] = v; }

static int e1000_send(const u8 *d, int len) {
    volatile struct e1k_txd *t = &e1k_txr[e1k_tx_cur];
    if (len > 2040) return -1;
    for (u32 spin = 0; !(t->status & 1); spin++) if (spin > 3000000u) return -1;
    for (int i = 0; i < len; i++) txbuf[e1k_tx_cur][i] = d[i];
    t->lo = (u32)(uintptr_t)txbuf[e1k_tx_cur];
    t->hi = (u32)((uintptr_t)txbuf[e1k_tx_cur] >> 32);
    t->len = (u16)len;
    t->cso = 0; t->cmd = 0x0B; t->status = 0; t->css = 0; t->spec = 0;
    e1k_tx_cur = (e1k_tx_cur + 1u) % NIC_TX_N;
    __asm__ volatile("mfence" : : : "memory");
    e1k_w(0x3818, e1k_tx_cur);
    return 0;
}

static int e1000_recv(u8 *buf, int max) {
    volatile struct e1k_rxd *r = &e1k_rxr[e1k_rx_cur];
    if (!(r->status & 1)) return 0;
    int len = r->len;
    if (len > max) len = max;
    for (int i = 0; i < len; i++) buf[i] = rxbuf[e1k_rx_cur][i];
    r->lo = (u32)(uintptr_t)rxbuf[e1k_rx_cur];
    r->hi = (u32)((uintptr_t)rxbuf[e1k_rx_cur] >> 32);
    r->status = 0;
    __asm__ volatile("mfence" : : : "memory");
    e1k_w(0x2818, e1k_rx_cur);
    e1k_rx_cur = (e1k_rx_cur + 1u) % NIC_RX_N;
    return len;
}

static int e1000_is_dev(u32 ven, u32 dev) {
    if (ven != 0x8086) return 0;
    static const u16 ids[] = {
        0x100E, 0x100F, 0x1004, 0x100C, 0x1019, 0x107C, 0x107D, 0x10D3,
        0x10EA, 0x10F5, 0x1502, 0x1503, 0x1539, 0x153A, 0x153B, 0x156F,
        0x1570, 0x15A0, 0x15A1, 0x15B7, 0x15B8, 0x15D7, 0x15D8
    };
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; i++) if (dev == ids[i]) return 1;
    return 0;
}

static int e1000_init_dev(u32 b, u32 d, u32 f, u32 id) {
    pci_write(b, d, f, 4, pci_read(b, d, f, 4) | 7u);
    u32 bar0 = pci_read(b, d, f, 0x10);
    if (bar0 & 1u) return 0;
    u64 base = (u64)(bar0 & ~0xFu);
    if (((bar0 >> 1) & 3u) == 2u) base |= ((u64)pci_read(b, d, f, 0x14) << 32);
    if (!base || base >= 0x100000000ULL) return 0;
    e1k_mmio = (volatile u32 *)(uintptr_t)base;
    e1k_w(0x00D8, 0xFFFFFFFFu);
    e1k_w(0x0000, e1k_r(0) | (1u << 26));
    for (u32 spin = 0; (e1k_r(0) & (1u << 26)) && spin < 1000000u; spin++) ;
    delay_ms(20);
    e1k_w(0x00D8, 0xFFFFFFFFu); (void)e1k_r(0x00C0);
    e1k_w(0x0000, (e1k_r(0) | (1u << 6) | (1u << 5)) & ~((1u << 3) | (1u << 7) | (1u << 30) | (1u << 31)));
    u32 ral = e1k_r(0x5400), rah = e1k_r(0x5404);
    if (!ral && !(rah & 0xFFFF)) {
        u16 w[3];
        for (u32 i = 0; i < 3; i++) {
            e1k_w(0x0014, (i << 8) | 1u);
            u32 v = 0;
            for (u32 spin = 0; spin < 100000u; spin++) { v = e1k_r(0x0014); if (v & 0x10) break; }
            w[i] = (u16)(v >> 16);
        }
        ral = w[0] | ((u32)w[1] << 16); rah = w[2];
    }
    nmac[0] = (u8)ral; nmac[1] = (u8)(ral >> 8); nmac[2] = (u8)(ral >> 16); nmac[3] = (u8)(ral >> 24);
    nmac[4] = (u8)rah; nmac[5] = (u8)(rah >> 8);
    e1k_w(0x5400, ral); e1k_w(0x5404, (rah & 0xFFFF) | (1u << 31));
    for (u32 i = 0; i < 128; i++) e1k_w(0x5200 + i * 4, 0);
    for (u32 i = 0; i < NIC_RX_N; i++) {
        e1k_rxr[i].lo = (u32)(uintptr_t)rxbuf[i]; e1k_rxr[i].hi = (u32)((uintptr_t)rxbuf[i] >> 32); e1k_rxr[i].status = 0;
    }
    e1k_w(0x2800, (u32)(uintptr_t)e1k_rxr); e1k_w(0x2804, (u32)((uintptr_t)e1k_rxr >> 32)); e1k_w(0x2808, NIC_RX_N * 16);
    e1k_w(0x2810, 0); e1k_w(0x2818, NIC_RX_N - 1); e1k_rx_cur = 0;
    e1k_w(0x0100, (1u << 1) | (1u << 15) | (1u << 26));
    for (u32 i = 0; i < NIC_TX_N; i++) { e1k_txr[i].lo = 0; e1k_txr[i].hi = 0; e1k_txr[i].status = 1; }
    e1k_w(0x3800, (u32)(uintptr_t)e1k_txr); e1k_w(0x3804, (u32)((uintptr_t)e1k_txr >> 32)); e1k_w(0x3808, NIC_TX_N * 16);
    e1k_w(0x3810, 0); e1k_w(0x3818, 0); e1k_tx_cur = 0;
    e1k_w(0x0400, (1u << 1) | (1u << 3) | (0x0Fu << 4) | (0x40u << 12));
    e1k_w(0x0410, 0x0060200A);
    nic_id = id;
    nic_tx = e1000_send;
    nic_rx = e1000_recv;
    nic_drv_name = ((id >> 16) == 0x100E || (id >> 16) == 0x100F || (id >> 16) == 0x1004) ? "e1000" : "e1000e";
    return 1;
}

/* ===================== 2. Realtek RTL8139 (0x10EC:0x8139) ===================== */
static u16 r8139_io;
static u32 r8139_tx_cur;
static u32 r8139_rx_off;

static int rtl8139_send(const u8 *d, int len) {
    if (len <= 0 || len > 1792) return -1;
    u32 idx = r8139_tx_cur & 3u;
    int plen = len < 60 ? 60 : len;
    for (int i = 0; i < len; i++) txbuf[idx][i] = d[i];
    for (int i = len; i < plen; i++) txbuf[idx][i] = 0;
    __asm__ volatile("mfence" : : : "memory");
    outl((u16)(r8139_io + 0x20 + idx * 4u), (u32)(uintptr_t)txbuf[idx]);
    outl((u16)(r8139_io + 0x10 + idx * 4u), (u32)plen);
    r8139_tx_cur = (idx + 1u) & 3u;
    return 0;
}

static int rtl8139_recv(u8 *buf, int max) {
    if (inb((u16)(r8139_io + 0x37)) & 1u) return 0; /* BUFE */
    u8 *ring = &rxbuf[0][0];
    u16 status = (u16)(ring[r8139_rx_off] | ((u16)ring[r8139_rx_off + 1u] << 8));
    u16 pkt_len = (u16)(ring[r8139_rx_off + 2u] | ((u16)ring[r8139_rx_off + 3u] << 8));
    int out_len = 0;
    if ((status & 1u) && pkt_len >= 4u && pkt_len <= 2000u) {
        int data_len = (int)pkt_len - 4; /* убираем 4-байтный FCS */
        out_len = data_len > max ? max : data_len;
        for (int i = 0; i < out_len; i++) buf[i] = ring[(r8139_rx_off + 4u + (u32)i) & 0x7FFFu];
    }
    r8139_rx_off = (r8139_rx_off + (u32)pkt_len + 4u + 3u) & ~3u;
    r8139_rx_off &= 0x7FFFu; /* 32 KiB кольцо */
    outw((u16)(r8139_io + 0x38), (u16)(r8139_rx_off - 16u));
    outw((u16)(r8139_io + 0x3E), 0x0005u); /* ack ISR ROK/TOK */
    return out_len;
}

static int rtl8139_init_dev(u32 b, u32 d, u32 f, u32 id) {
    pci_write(b, d, f, 4, pci_read(b, d, f, 4) | 5u); /* I/O + Bus Master */
    u32 bar0 = pci_read(b, d, f, 0x10);
    if (!(bar0 & 1u)) return 0;
    r8139_io = (u16)(bar0 & ~3u);
    if (!r8139_io) return 0;
    outb((u16)(r8139_io + 0x52), 0x00); /* LWAKE / Power on */
    outb((u16)(r8139_io + 0x37), 0x10); /* Software Reset */
    for (u32 s = 0; (inb((u16)(r8139_io + 0x37)) & 0x10) && s < 500000u; s++) __asm__ volatile("pause");
    for (int i = 0; i < 6; i++) nmac[i] = inb((u16)(r8139_io + i));
    /* Используем 32 KiB + WRAP буфер из общего rxbuf (всего 64 KiB) */
    outl((u16)(r8139_io + 0x30), (u32)(uintptr_t)&rxbuf[0][0]);
    outw((u16)(r8139_io + 0x3C), 0x0000u); /* IMR=0 (поллинг) */
    outl((u16)(r8139_io + 0x44), 0x0000000Fu | (1u << 7) | (2u << 11)); /* AB|AM|APM|AAP | WRAP | 32K+16 */
    outl((u16)(r8139_io + 0x40), 0x03000700u); /* TCR */
    r8139_rx_off = 0; r8139_tx_cur = 0;
    outb((u16)(r8139_io + 0x37), 0x0C); /* RE | TE */
    nic_id = id;
    nic_tx = rtl8139_send;
    nic_rx = rtl8139_recv;
    nic_drv_name = "rtl8139";
    return 1;
}

/* ===================== 3. Realtek RTL8168 / RTL8169 / RTL8111 (GbE) ===================== */
struct r8169_desc { u32 opts1, opts2, addr_lo, addr_hi; } __attribute__((packed));
static volatile struct r8169_desc r69_rx[NIC_RX_N] __attribute__((aligned(256))) XBSS;
static volatile struct r8169_desc r69_tx[NIC_TX_N] __attribute__((aligned(256))) XBSS;
static volatile u8 *r69_mmio;
static u16 r69_io;
static u32 r69_rx_cur, r69_tx_cur;

static u8  r69_r8(u32 o)  { return r69_mmio ? r69_mmio[o] : inb((u16)(r69_io + o)); }
static void r69_w8(u32 o, u8 v) { if (r69_mmio) r69_mmio[o] = v; else outb((u16)(r69_io + o), v); }
static void r69_w16(u32 o, u16 v) { if (r69_mmio) *(volatile u16 *)(r69_mmio + o) = v; else outw((u16)(r69_io + o), v); }
static void r69_w32(u32 o, u32 v) { if (r69_mmio) *(volatile u32 *)(r69_mmio + o) = v; else outl((u16)(r69_io + o), v); }

static int rtl8169_send(const u8 *d, int len) {
    if (len <= 0 || len > 2000) return -1;
    volatile struct r8169_desc *t = &r69_tx[r69_tx_cur];
    for (u32 s = 0; (t->opts1 & 0x80000000u) && s < 2000000u; s++) __asm__ volatile("pause");
    if (t->opts1 & 0x80000000u) return -1;
    int plen = len < 60 ? 60 : len;
    for (int i = 0; i < len; i++) txbuf[r69_tx_cur][i] = d[i];
    for (int i = len; i < plen; i++) txbuf[r69_tx_cur][i] = 0;
    t->addr_lo = (u32)(uintptr_t)txbuf[r69_tx_cur];
    t->addr_hi = (u32)((uintptr_t)txbuf[r69_tx_cur] >> 32);
    t->opts2 = 0;
    u32 eor = (r69_tx_cur == NIC_TX_N - 1u) ? (1u << 30) : 0u;
    __asm__ volatile("mfence" : : : "memory");
    t->opts1 = (1u << 31) | eor | (1u << 29) | (1u << 28) | (u32)plen; /* OWN | EOR | FS | LS | len */
    r69_tx_cur = (r69_tx_cur + 1u) % NIC_TX_N;
    r69_w8(0x38, 0x40); /* TxPoll NPQ */
    return 0;
}

static int rtl8169_recv(u8 *buf, int max) {
    volatile struct r8169_desc *r = &r69_rx[r69_rx_cur];
    if (r->opts1 & 0x80000000u) return 0; /* OWN=1: принадлежит NIC */
    int len = (int)(r->opts1 & 0x3FFFu) - 4;
    if (len < 0) len = 0;
    if (len > max) len = max;
    for (int i = 0; i < len; i++) buf[i] = rxbuf[r69_rx_cur][i];
    u32 eor = (r69_rx_cur == NIC_RX_N - 1u) ? (1u << 30) : 0u;
    r->opts2 = 0;
    __asm__ volatile("mfence" : : : "memory");
    r->opts1 = (1u << 31) | eor | 2048u;
    r69_rx_cur = (r69_rx_cur + 1u) % NIC_RX_N;
    r69_w16(0x3E, 0xFFFFu);
    return len;
}

static int rtl8169_init_dev(u32 b, u32 d, u32 f, u32 id) {
    pci_write(b, d, f, 4, pci_read(b, d, f, 4) | 7u);
    r69_mmio = 0; r69_io = 0;
    for (u32 bi = 0; bi < 6; bi++) {
        u32 bar = pci_read(b, d, f, 0x10 + bi * 4u);
        if (!bar) continue;
        if (!(bar & 1u) && !r69_mmio) {
            u64 base = (u64)(bar & ~0xFu);
            if (((bar >> 1) & 3u) == 2u && bi < 5) { base |= ((u64)pci_read(b, d, f, 0x14 + bi * 4u) << 32); bi++; }
            if (base && base < 0x100000000ULL) r69_mmio = (volatile u8 *)(uintptr_t)base;
        } else if ((bar & 1u) && !r69_io) {
            r69_io = (u16)(bar & ~3u);
        }
    }
    if (!r69_mmio && !r69_io) return 0;
    r69_w8(0x37, 0x10); /* Reset */
    for (u32 s = 0; (r69_r8(0x37) & 0x10) && s < 500000u; s++) __asm__ volatile("pause");
    for (int i = 0; i < 6; i++) nmac[i] = r69_r8((u32)i);
    r69_w8(0x50, 0xC0); /* Unlock config */
    r69_w16(0x3C, 0x0000); /* IMR=0 */
    r69_w16(0xE0, 0x0000); /* C+Cmd */
    r69_w16(0xDA, 2048);   /* RMS */
    r69_w8(0xEC, 0x3F);    /* MTPS */
    for (u32 i = 0; i < NIC_RX_N; i++) {
        r69_rx[i].addr_lo = (u32)(uintptr_t)rxbuf[i];
        r69_rx[i].addr_hi = (u32)((uintptr_t)rxbuf[i] >> 32);
        r69_rx[i].opts2 = 0;
        r69_rx[i].opts1 = (1u << 31) | ((i == NIC_RX_N - 1u) ? (1u << 30) : 0u) | 2048u;
    }
    for (u32 i = 0; i < NIC_TX_N; i++) {
        r69_tx[i].addr_lo = (u32)(uintptr_t)txbuf[i];
        r69_tx[i].addr_hi = (u32)((uintptr_t)txbuf[i] >> 32);
        r69_tx[i].opts1 = 0; r69_tx[i].opts2 = 0;
    }
    r69_w32(0x20, (u32)(uintptr_t)r69_tx); r69_w32(0x24, (u32)((uintptr_t)r69_tx >> 32));
    r69_w32(0xE4, (u32)(uintptr_t)r69_rx); r69_w32(0xE8, (u32)((uintptr_t)r69_rx >> 32));
    r69_w32(0x44, 0x0000E70Fu); /* RxConfig */
    r69_w32(0x40, 0x03000700u); /* TxConfig */
    r69_w8(0x37, 0x0C);         /* RE | TE */
    r69_w8(0x50, 0x00);         /* Lock config */
    r69_rx_cur = 0; r69_tx_cur = 0;
    nic_id = id;
    nic_tx = rtl8169_send;
    nic_rx = rtl8169_recv;
    nic_drv_name = "rtl8169";
    return 1;
}

/* ===================== 4. VirtIO-Net Legacy PCI (0x1AF4:0x1000) ===================== */
static u16 vio_io;
static u16 vio_qsz[2];
static u16 vio_last_used[2];
static u8  vio_qmem[2][32768] XBSS __attribute__((aligned(4096)));

struct vio_desc { u64 addr; u32 len; u16 flags, next; } __attribute__((packed));
struct vio_avail { u16 flags, idx, ring[]; } __attribute__((packed));
struct vio_used_elem { u32 id, len; } __attribute__((packed));
struct vio_used { u16 flags, idx; struct vio_used_elem ring[]; } __attribute__((packed));

static struct vio_desc *vio_descs(int q) { return (struct vio_desc *)vio_qmem[q]; }
static struct vio_avail *vio_av(int q) { return (struct vio_avail *)(vio_qmem[q] + (u32)vio_qsz[q] * 16u); }
static struct vio_used *vio_us(int q) {
    u32 off = ((u32)vio_qsz[q] * 16u + 6u + (u32)vio_qsz[q] * 2u + 4095u) & ~4095u;
    return (struct vio_used *)(vio_qmem[q] + off);
}

static int virtio_net_send(const u8 *d, int len) {
    if (len <= 0 || len > 1900 || !vio_qsz[1]) return -1;
    u16 slot = vio_av(1)->idx % (u16)(vio_qsz[1] < NIC_TX_N ? vio_qsz[1] : NIC_TX_N);
    for (int i = 0; i < 10; i++) txbuf[slot][i] = 0; /* 10-байтный virtio_net_hdr */
    for (int i = 0; i < len; i++) txbuf[slot][10 + i] = d[i];
    struct vio_desc *ds = vio_descs(1);
    ds[slot].addr = (u64)(uintptr_t)txbuf[slot];
    ds[slot].len = (u32)(10 + len);
    ds[slot].flags = 0;
    ds[slot].next = 0;
    struct vio_avail *av = vio_av(1);
    av->ring[av->idx % vio_qsz[1]] = slot;
    __asm__ volatile("mfence" : : : "memory");
    av->idx++;
    outw((u16)(vio_io + 0x10), 1u); /* notify TX queue */
    return 0;
}

static int virtio_net_recv(u8 *buf, int max) {
    if (!vio_qsz[0]) return 0;
    struct vio_used *us = vio_us(0);
    __asm__ volatile("lfence" : : : "memory");
    if (vio_last_used[0] == us->idx) return 0;
    struct vio_used_elem e = us->ring[vio_last_used[0] % vio_qsz[0]];
    vio_last_used[0]++;
    int out_len = 0;
    if (e.id < NIC_RX_N && e.len > 10u) {
        int n = (int)e.len - 10;
        out_len = n > max ? max : n;
        for (int i = 0; i < out_len; i++) buf[i] = rxbuf[e.id][10 + i];
    }
    if (e.id < NIC_RX_N) {
        struct vio_avail *av = vio_av(0);
        av->ring[av->idx % vio_qsz[0]] = (u16)e.id;
        __asm__ volatile("mfence" : : : "memory");
        av->idx++;
        outw((u16)(vio_io + 0x10), 0u);
    }
    return out_len;
}

static int virtio_net_init_dev(u32 b, u32 d, u32 f, u32 id) {
    pci_write(b, d, f, 4, pci_read(b, d, f, 4) | 7u);
    vio_io = 0;
    for (u32 reg = 0x10; reg <= 0x24; reg += 4) {
        u32 bar = pci_read(b, d, f, reg);
        if ((bar & 1u) && (bar & ~3u)) { vio_io = (u16)(bar & ~3u); break; }
    }
    if (!vio_io) return 0;
    outb((u16)(vio_io + 0x12), 0); /* reset */
    (void)inb((u16)(vio_io + 0x12));
    outb((u16)(vio_io + 0x12), 1); /* ACKNOWLEDGE */
    outb((u16)(vio_io + 0x12), 1 | 2); /* ACKNOWLEDGE | DRIVER */
    u32 host_feat = inl((u16)(vio_io + 0x00));
    outl((u16)(vio_io + 0x04), host_feat & (1u << 5)); /* VIRTIO_NET_F_MAC */
    for (int i = 0; i < 6; i++) nmac[i] = inb((u16)(vio_io + 0x14 + i));
    for (int q = 0; q < 2; q++) {
        outw((u16)(vio_io + 0x0E), (u16)q);
        u16 qsz = inw((u16)(vio_io + 0x0C));
        if (!qsz || qsz > 1024u) return 0;
        vio_qsz[q] = qsz;
        vio_last_used[q] = 0;
        for (unsigned k = 0; k < sizeof vio_qmem[q]; k++) vio_qmem[q][k] = 0;
        outl((u16)(vio_io + 0x08), (u32)((uintptr_t)vio_qmem[q] >> 12));
    }
    /* Заполняем RX queue буферами */
    u16 nrx = vio_qsz[0] < NIC_RX_N ? vio_qsz[0] : NIC_RX_N;
    struct vio_desc *ds = vio_descs(0);
    struct vio_avail *av = vio_av(0);
    for (u16 i = 0; i < nrx; i++) {
        ds[i].addr = (u64)(uintptr_t)rxbuf[i];
        ds[i].len = 2048u;
        ds[i].flags = 2u; /* VIRTQ_DESC_F_WRITE */
        ds[i].next = 0;
        av->ring[i] = i;
    }
    __asm__ volatile("mfence" : : : "memory");
    av->idx = nrx;
    outb((u16)(vio_io + 0x12), 1 | 2 | 4); /* DRIVER_OK */
    outw((u16)(vio_io + 0x10), 0u);
    nic_id = id;
    nic_tx = virtio_net_send;
    nic_rx = virtio_net_recv;
    nic_drv_name = "virtio-net";
    return 1;
}

/* ===================== Единая автоинициализация всех NIC ===================== */
static int nic_init_all(void) {
    nic_drv_name = "none";
    for (u32 b = 0; b < 32; b++) {
        if (b > 0 && (pci_read(b, 0, 0, 0) & 0xFFFF) == 0xFFFF) continue;
        for (u32 d = 0; d < 32; d++) {
            if ((pci_read(b, d, 0, 0) & 0xFFFF) == 0xFFFF) continue;
            int nfn = ((pci_read(b, d, 0, 0x0C) >> 16) & 0x80) ? 8 : 1;
            for (u32 f = 0; f < (u32)nfn; f++) {
                u32 id = pci_read(b, d, f, 0);
                if ((id & 0xFFFF) == 0xFFFF) continue;
                u32 ven = id & 0xFFFF, dev = id >> 16;
                if (e1000_is_dev(ven, dev) && e1000_init_dev(b, d, f, id)) return 1;
                if (ven == 0x10EC && dev == 0x8139 && rtl8139_init_dev(b, d, f, id)) return 1;
                if (ven == 0x10EC && (dev == 0x8168 || dev == 0x8169 || dev == 0x8136 || dev == 0x8167 || dev == 0x8125) &&
                    rtl8169_init_dev(b, d, f, id)) return 1;
                if (ven == 0x1AF4 && dev == 0x1000 && virtio_net_init_dev(b, d, f, id)) return 1;
            }
        }
    }
    return 0;
}

static int nic_link_up(void) {
    if (nic_tx == e1000_send && e1k_mmio) return (e1k_r(0x0008) & 2u) != 0;
    if (nic_tx == rtl8169_send) return (r69_r8(0x6C) & 2u) != 0;
    return nic_tx != 0;
}

#endif
