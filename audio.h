/* audio.h - звуковая подсистема CravgOS: Intel AC'97 (PCI DMA), Sound Blaster 16 (ISA),
 * PC Speaker (PIT fallback), программный 48 кГц стерео микшер, декодер RIFF WAV и плеер видео/аудио .cva. */
#ifndef AUDIO_H
#define AUDIO_H

#ifndef XBSS
#define XBSS
#endif

typedef signed short s16;

enum { AUD_NONE = 0, AUD_PCSPK = 1, AUD_SB16 = 2, AUD_AC97 = 3, AUD_HDA = 4 };

#define AUD_RATE       48000u
#define AUD_BDL_N      32
#define AUD_RING_SAMPS 1024u        /* 1024 16-бит сэмплов = 512 стерео кадров (~10.6 мс) на дескриптор */
#define AUD_RING_FRAMES (AUD_RING_SAMPS / 2u)
#define MEDIA_DEF_CAP  (64u * 1024u)

struct ac97_bde {
    u32 addr;
    u16 samples;
    u16 flags;
};

struct hda_bde {
    u64 addr;
    u32 len;
    u32 ioc;
} __attribute__((packed));

static struct ac97_bde aud_bdl[AUD_BDL_N] XBSS __attribute__((aligned(128)));
static struct hda_bde  hda_bdl[AUD_BDL_N] XBSS __attribute__((aligned(128)));
static s16 aud_ring[AUD_BDL_N][AUD_RING_SAMPS] XBSS __attribute__((aligned(128)));
static volatile u8 *hda_mmio;
static u32 hda_sd_off;
static u8  hda_codec_addr;
static u8  hda_dac_nid;
static u8  hda_pin_nid;
static u8 media_def_buf[MEDIA_DEF_CAP] XBSS;
static u8 *media_buf = media_def_buf;
static u32 media_cap = MEDIA_DEF_CAP;
static u32 media_len = 0;
static char media_name[64];

static void audio_set_media_arena(u8 *p, u32 cap) {
    if (p && cap >= MEDIA_DEF_CAP) { media_buf = p; media_cap = cap; }
}

static int aud_kind = AUD_NONE;
static u16 aud_nambar, aud_nabmbar, aud_sb_port;
static int aud_vol = 85;
static int aud_muted = 0;
static int aud_dma_on = 0;
static int aud_playing = 0, aud_paused = 0, aud_loop = 0;
static u8  aud_widx = 0;

/* Активный источник: тон/ноты, WAV PCM или потоковый PCM (эмуляторы) */
static int aud_mode = 0;            /* 0 = тишина, 1 = тон, 2 = WAV PCM, 3 = демо, 4 = PCM ring stream */
static u32 aud_tone_hz = 0, aud_tone_end = 0, aud_phase = 0;
static u32 aud_demo_step = 0, aud_demo_next = 0;

/* Кольцевой буфер потокового PCM реального времени (48 кГц, 16-бит моно, 16 КБ в .bigbss) */
#define AUD_ST_CAP  8192u
#define AUD_ST_MASK (AUD_ST_CAP - 1u)
static s16 aud_st_ring[AUD_ST_CAP] XBSS;
static u32 aud_st_rd = 0, aud_st_wr = 0, aud_st_last_ms = 0;

/* Декодированный WAV PCM в media_buf */
static u32 aud_wav_off = 0, aud_wav_bytes = 0, aud_wav_rate = 8000, aud_wav_ch = 1, aud_wav_bits = 8;
static u64 aud_wav_fp = 0, aud_wav_step_fp = 0;
static u32 aud_wav_dur_ms = 0;

static u32 aud_u16le(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }
static u32 aud_u32le(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static int aud_tag4(const u8 *p, const char *s) { return p[0]==(u8)s[0] && p[1]==(u8)s[1] && p[2]==(u8)s[2] && p[3]==(u8)s[3]; }
static void aud_scpy(char *d, int max, const char *s) {
    int i = 0; while (s && s[i] && i < max - 1) { d[i] = s[i]; i++; } d[i] = 0;
}

static const char *audio_driver_name(void) {
    switch (aud_kind) {
        case AUD_HDA:   return "Intel HD Audio";
        case AUD_AC97:  return "Intel AC97";
        case AUD_SB16:  return "Sound Blaster 16";
        case AUD_PCSPK: return "PC Speaker";
        default:        return "None";
    }
}

static const char *audio_driver_id(void) {
    switch (aud_kind) {
        case AUD_HDA:   return "hda";
        case AUD_AC97:  return "ac97";
        case AUD_SB16:  return "sb16";
        case AUD_PCSPK: return "pcspk";
        default:        return "none";
    }
}

#ifndef AUD_NO_HW
static void aud_sb_write(u8 val) {
    for (int i = 0; i < 4000; i++) {
        if ((inb(aud_sb_port + 0x0C) & 0x80) == 0) break;
    }
    outb(aud_sb_port + 0x0C, val);
}
static int aud_sb_probe(u16 base) {
    outb(base + 0x06, 1);
    for (int i = 0; i < 32; i++) (void)inb(0x80);
    outb(base + 0x06, 0);
    for (int i = 0; i < 4000; i++) {
        if (inb(base + 0x0E) & 0x80) {
            if (inb(base + 0x0A) == 0xAA) return 1;
            return 0;
        }
    }
    return 0;
}
/* ---------- Intel HD Audio (PCI class 0x04 / subclass 0x03) ---------- */
static inline u32 hda_r32(u32 off) { return *(volatile u32 *)(hda_mmio + off); }
static inline u16 hda_r16(u32 off) { return *(volatile u16 *)(hda_mmio + off); }
static inline u8  hda_r8(u32 off)  { return *(volatile u8 *)(hda_mmio + off); }
static inline void hda_w32(u32 off, u32 v) { *(volatile u32 *)(hda_mmio + off) = v; }
static inline void hda_w16(u32 off, u16 v) { *(volatile u16 *)(hda_mmio + off) = v; }
static inline void hda_w8(u32 off, u8 v)   { *(volatile u8 *)(hda_mmio + off) = v; }

static u32 hda_verb(u8 cad, u8 nid, u32 verb, u32 payload) {
    if (!hda_mmio) return 0;
    u32 cmd = ((u32)(cad & 15u) << 28) | ((u32)nid << 20);
    if (verb < 0x10u) cmd |= ((verb & 0xFu) << 16) | (payload & 0xFFFFu);
    else cmd |= ((verb & 0xFFFu) << 8) | (payload & 0xFFu);
    for (u32 s = 0; (hda_r16(0x68) & 1u) && s < 20000u; s++) __asm__ volatile("pause");
    hda_w16(0x68, 2u); /* clear IRV */
    hda_w32(0x60, cmd);
    hda_w16(0x68, 1u); /* ICB = 1 */
    for (u32 s = 0; s < 40000u; s++) {
        u16 st = hda_r16(0x68);
        if ((st & 2u) && !(st & 1u)) return hda_r32(0x64);
        __asm__ volatile("pause");
    }
    return 0;
}

static int aud_hda_probe(void) {
    for (u32 b = 0; b < 8; b++) {
        if (b > 0 && (pci_read(b, 0, 0, 0) & 0xFFFFu) == 0xFFFFu) continue;
        for (u32 d = 0; d < 32; d++) {
            if ((pci_read(b, d, 0, 0) & 0xFFFFu) == 0xFFFFu) continue;
            int nfn = ((pci_read(b, d, 0, 0x0C) >> 16) & 0x80u) ? 8 : 1;
            for (int f = 0; f < nfn; f++) {
                u32 id = pci_read(b, d, (u32)f, 0);
                if ((id & 0xFFFFu) == 0xFFFFu) continue;
                u32 cl = pci_read(b, d, (u32)f, 8) >> 16;
                if (cl != 0x0403u) continue;
                u32 bar0 = pci_read(b, d, (u32)f, 0x10);
                if (bar0 & 1u) continue;
                u64 base = (u64)(bar0 & ~0xFu);
                if (((bar0 >> 1) & 3u) == 2u) base |= ((u64)pci_read(b, d, (u32)f, 0x14) << 32);
                if (!base || base >= 0x100000000ULL) continue;
                pci_write(b, d, (u32)f, 4, pci_read(b, d, (u32)f, 4) | 0x06u); /* Memory + Bus Master */
                hda_mmio = (volatile u8 *)(uintptr_t)base;
                /* Сброс контроллера HDA (GCTL bit 0) */
                hda_w32(0x08, hda_r32(0x08) & ~1u);
                for (u32 s = 0; (hda_r32(0x08) & 1u) && s < 200000u; s++) __asm__ volatile("pause");
                hda_w32(0x08, hda_r32(0x08) | 1u);
                for (u32 s = 0; !(hda_r32(0x08) & 1u) && s < 200000u; s++) __asm__ volatile("pause");
                for (int k = 0; k < 4000; k++) (void)inb(0x80);
                u16 st = hda_r16(0x0E); /* STATESTS */
                if (!st) { hda_mmio = 0; continue; }
                u8 cad = 0;
                for (u8 c = 0; c < 15; c++) if (st & (1u << c)) { cad = c; break; }
                hda_codec_addr = cad;

                /* Вычисляем смещение первого Output Stream Descriptor */
                u16 gcap = hda_r16(0x00);
                u32 iss = (gcap >> 8) & 0x0Fu;
                u32 oss = (gcap >> 12) & 0x0Fu;
                if (!oss) { hda_mmio = 0; continue; }
                hda_sd_off = 0x80u + iss * 0x20u;

                /* Ищем AFG, первый Audio Output DAC и выходные Pin Complex (Line Out / Speaker / HP) */
                hda_dac_nid = 0; hda_pin_nid = 0;
                u32 root_cnt = hda_verb(cad, 0, 0xF00u, 0x04u);
                u32 f0 = (root_cnt >> 16) & 0xFFu, fn = root_cnt & 0xFFu;
                for (u32 fg = f0; fg < f0 + fn && fg < 32u; fg++) {
                    u32 fgt = hda_verb(cad, (u8)fg, 0xF00u, 0x05u) & 0xFFu;
                    if (fgt != 1u) continue; /* не Audio Function Group */
                    hda_verb(cad, (u8)fg, 0x705u, 0x00u); /* Power D0 */
                    u32 wcnt = hda_verb(cad, (u8)fg, 0xF00u, 0x04u);
                    u32 w0 = (wcnt >> 16) & 0xFFu, wn = wcnt & 0xFFu;
                    for (u32 nid = w0; nid < w0 + wn && nid < 64u; nid++) {
                        u32 wcap = hda_verb(cad, (u8)nid, 0xF00u, 0x09u);
                        u32 wtype = (wcap >> 20) & 0x0Fu;
                        if (wtype == 0u) { /* Audio Output DAC */
                            hda_verb(cad, (u8)nid, 0x705u, 0x00u); /* D0 */
                            hda_verb(cad, (u8)nid, 0x2u, 0x0011u); /* Format: 48kHz 16-bit stereo */
                            hda_verb(cad, (u8)nid, 0x706u, 0x10u); /* Stream 1, Channel 0 */
                            hda_verb(cad, (u8)nid, 0x3u, 0xB07Fu); /* Unmute + Gain */
                            if (!hda_dac_nid) hda_dac_nid = (u8)nid;
                        } else if (wtype == 4u) { /* Pin Complex */
                            u32 cfg = hda_verb(cad, (u8)nid, 0xF1Cu, 0x00u);
                            u32 devt = (cfg >> 20) & 0x0Fu;
                            if (devt == 0u || devt == 1u || devt == 2u) { /* Line Out / Speaker / HP Out */
                                hda_verb(cad, (u8)nid, 0x705u, 0x00u);
                                hda_verb(cad, (u8)nid, 0x707u, (devt == 2u) ? 0xC0u : 0x40u); /* OUT_EN (+HP_EN) */
                                hda_verb(cad, (u8)nid, 0x70Cu, 0x02u); /* EAPD */
                                hda_verb(cad, (u8)nid, 0x3u, 0xB07Fu); /* Unmute */
                                if (!hda_pin_nid) hda_pin_nid = (u8)nid;
                            }
                        } else if (wtype == 2u || wtype == 3u) { /* Audio Mixer / Selector */
                            hda_verb(cad, (u8)nid, 0x705u, 0x00u);
                            hda_verb(cad, (u8)nid, 0x3u, 0xB07Fu);
                        }
                    }
                }
                for (int i = 0; i < AUD_BDL_N; i++) {
                    hda_bdl[i].addr = (u64)(uintptr_t)&aud_ring[i][0];
                    hda_bdl[i].len  = (u32)(AUD_RING_SAMPS * 2u);
                    hda_bdl[i].ioc  = 0;
                    for (u32 j = 0; j < AUD_RING_SAMPS; j++) aud_ring[i][j] = 0;
                }
                return 1;
            }
        }
    }
    return 0;
}

static int aud_ac97_probe(void) {
    for (u32 b = 0; b < 8; b++) {
        if (b > 0 && (pci_read(b, 0, 0, 0) & 0xFFFFu) == 0xFFFFu) continue;
        for (u32 d = 0; d < 32; d++) {
            if ((pci_read(b, d, 0, 0) & 0xFFFFu) == 0xFFFFu) continue;
            int nfn = ((pci_read(b, d, 0, 0x0C) >> 16) & 0x80u) ? 8 : 1;
            for (int f = 0; f < nfn; f++) {
                u32 id = pci_read(b, d, (u32)f, 0);
                if ((id & 0xFFFFu) == 0xFFFFu) continue;
                u32 ven = id & 0xFFFFu, dev = id >> 16;
                u32 cl = pci_read(b, d, (u32)f, 8) >> 16;
                int is_ac97 = (cl == 0x0401u) ||
                    (ven == 0x8086u && (dev == 0x2415u || dev == 0x24C5u || dev == 0x24D5u || dev == 0x25A6u || dev == 0x266Eu || dev == 0x7195u));
                if (!is_ac97) continue;
                u32 bar0 = pci_read(b, d, (u32)f, 0x10);
                u32 bar1 = pci_read(b, d, (u32)f, 0x14);
                if (!(bar0 & 1u) || !(bar1 & 1u)) continue;
                u16 nam = (u16)(bar0 & ~3u), nabm = (u16)(bar1 & ~3u);
                if (!nam || !nabm) continue;
                pci_write(b, d, (u32)f, 4, pci_read(b, d, (u32)f, 4) | 0x05u);
                aud_nambar = nam; aud_nabmbar = nabm;
                outl(nabm + 0x2Cu, (inl(nabm + 0x2Cu) & ~0x0Cu) | 0x02u);  /* Cold reset release */
                for (int k = 0; k < 2000; k++) (void)inb(0x80);
                outw(nam + 0x00u, 0);                                      /* Codec reset */
                for (int k = 0; k < 2000; k++) (void)inb(0x80);
                outw(nam + 0x02u, 0x0000u);                                /* Master Vol 0dB */
                outw(nam + 0x04u, 0x0000u);                                /* Aux Out Vol */
                outw(nam + 0x18u, 0x0808u);                                /* PCM Out Vol */
                u16 ext = inw(nam + 0x28u);
                if (ext & 1u) {
                    outw(nam + 0x2Au, inw(nam + 0x2Au) | 1u);             /* Enable VRA */
                    outw(nam + 0x2Cu, (u16)AUD_RATE);                      /* DAC 48 kHz */
                }
                outb(nabm + 0x1Bu, 0x02u);                                 /* Reset PCM Out */
                for (int k = 0; k < 2000 && (inb(nabm + 0x1Bu) & 2u); k++) ;
                for (int i = 0; i < AUD_BDL_N; i++) {
                    aud_bdl[i].addr = (u32)(uintptr_t)&aud_ring[i][0];
                    aud_bdl[i].samples = (u16)AUD_RING_SAMPS;
                    aud_bdl[i].flags = 0;
                    for (u32 j = 0; j < AUD_RING_SAMPS; j++) aud_ring[i][j] = 0;
                }
                outl(nabm + 0x10u, (u32)(uintptr_t)aud_bdl);               /* PO_BDBAR */
                outb(nabm + 0x15u, AUD_BDL_N - 1);                         /* PO_LVI */
                return 1;
            }
        }
    }
    return 0;
}
#endif

static void audio_hw_stop(void) {
    aud_dma_on = 0;
#ifndef AUD_NO_HW
    if (aud_kind == AUD_HDA && hda_mmio) {
        hda_w8(hda_sd_off + 0x00u, 0x00u);
        for (int i = 0; i < AUD_BDL_N; i++)
            for (u32 j = 0; j < AUD_RING_SAMPS; j++) aud_ring[i][j] = 0;
    } else if (aud_kind == AUD_AC97) {
        outb(aud_nabmbar + 0x1Bu, 0x00u);
        for (int i = 0; i < AUD_BDL_N; i++)
            for (u32 j = 0; j < AUD_RING_SAMPS; j++) aud_ring[i][j] = 0;
    } else if (aud_kind == AUD_PCSPK) {
        outb(0x61, inb(0x61) & ~3);
    }
#endif
}

static void audio_stop(void) {
    aud_playing = 0; aud_paused = 0; aud_mode = 0; aud_tone_hz = 0;
    aud_wav_fp = 0;
    aud_st_rd = 0; aud_st_wr = 0;
    audio_hw_stop();
}

static void audio_init(void) {
    aud_kind = AUD_NONE;
#ifndef AUD_NO_HW
    if (aud_hda_probe()) { aud_kind = AUD_HDA; return; }
    if (aud_ac97_probe()) { aud_kind = AUD_AC97; return; }
    if (aud_sb_probe(0x220)) { aud_sb_port = 0x220; aud_sb_write(0xD1); aud_kind = AUD_SB16; return; }
    if (aud_sb_probe(0x240)) { aud_sb_port = 0x240; aud_sb_write(0xD1); aud_kind = AUD_SB16; return; }
    aud_kind = AUD_PCSPK;
#endif
}

static void audio_set_volume(int v) {
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    aud_vol = v;
}

static int aud_sample_wav(void) {
    u32 bytes_per_frame = aud_wav_ch * (aud_wav_bits / 8u);
    if (!bytes_per_frame || !aud_wav_bytes) return 0;
    u32 frame = (u32)(aud_wav_fp >> 16);
    u32 off = frame * bytes_per_frame;
    if (off + bytes_per_frame > aud_wav_bytes) {
        if (aud_loop) { aud_wav_fp = 0; off = 0; }
        else { aud_playing = 0; aud_mode = 0; return 0; }
    }
    const u8 *p = media_buf + aud_wav_off + off;
    int s = 0;
    if (aud_wav_bits == 8) {
        int l = ((int)p[0] - 128) * 256;
        int r = aud_wav_ch > 1 ? ((int)p[1] - 128) * 256 : l;
        s = (l + r) / 2;
    } else {
        int l = (s16)aud_u16le(p);
        int r = aud_wav_ch > 1 ? (s16)aud_u16le(p + 2) : l;
        s = (l + r) / 2;
    }
    aud_wav_fp += aud_wav_step_fp;
    return s;
}

/* Генерация треугольно-синусоидной волны (целочисленная, без переполнения и хрипов) */
static int aud_sample_synth(u32 hz) {
    if (!hz) return 0;
    u32 step = (u32)(((u64)hz << 16) / AUD_RATE) << 16;
    aud_phase += step;
    u32 ph = aud_phase >> 22;           /* 0..1023 */
    int tri = (ph < 512) ? ((int)ph * 48 - 12288) : (12288 - ((int)ph - 512) * 48);
    int sq  = (ph < 512) ? 4500 : -4500;
    return (tri * 3 + sq) / 4;
}

static void aud_fill_chunk(s16 *dst) {
    int vol = aud_muted ? 0 : aud_vol;
    for (u32 i = 0; i < AUD_RING_FRAMES; i++) {
        int s = 0;
        if (aud_playing && !aud_paused) {
            if (aud_mode == 1 || aud_mode == 3) s = aud_sample_synth(aud_tone_hz);
            else if (aud_mode == 2) s = aud_sample_wav();
            else if (aud_mode == 4) {
                if (aud_st_rd != aud_st_wr) {
                    s = aud_st_ring[aud_st_rd];
                    aud_st_rd = (aud_st_rd + 1u) & AUD_ST_MASK;
                }
            }
        }
        s = (s * vol) / 100;
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        dst[i * 2] = (s16)s;
        dst[i * 2 + 1] = (s16)s;
    }
}

static void audio_pump(void) {
    if (!aud_playing || aud_paused) {
        if (aud_dma_on) audio_hw_stop();
        return;
    }
    u32 t = now_ms();
    if (aud_mode == 1 && (int)(t - aud_tone_end) >= 0) {
        audio_stop();
        return;
    }
    if (aud_mode == 4 && aud_st_rd == aud_st_wr && (int)(t - aud_st_last_ms) > 400) {
        audio_stop();
        return;
    }
    if (aud_mode == 3 && (int)(t - aud_demo_next) >= 0) {
        static const u16 dnotes[] = { 330, 392, 523, 659, 523, 784, 659, 523, 440, 523, 659, 880, 784, 659, 587, 523, 0 };
        u16 f = dnotes[aud_demo_step];
        if (!f) {
            if (aud_loop) { aud_demo_step = 0; f = dnotes[0]; }
            else { audio_stop(); return; }
        }
        aud_tone_hz = f;
        aud_demo_step++;
        aud_demo_next = t + 160u;
#ifndef AUD_NO_HW
        if (aud_kind == AUD_PCSPK && f) {
            u32 div = 1193180u / f;
            outb(0x43, 0xB6); outb(0x42, (u8)(div & 0xFF)); outb(0x42, (u8)(div >> 8));
            outb(0x61, inb(0x61) | 3);
        }
#endif
    }
#ifndef AUD_NO_HW
    if (aud_kind == AUD_HDA && hda_mmio) {
        if (!aud_dma_on) {
            hda_w8(hda_sd_off + 0x00u, 0x01u); /* SRST = 1 */
            for (u32 s = 0; !(hda_r8(hda_sd_off + 0x00u) & 1u) && s < 50000u; s++) __asm__ volatile("pause");
            hda_w8(hda_sd_off + 0x00u, 0x00u); /* SRST = 0 */
            for (u32 s = 0; (hda_r8(hda_sd_off + 0x00u) & 1u) && s < 50000u; s++) __asm__ volatile("pause");
            for (int i = 0; i < 6; i++) aud_fill_chunk(aud_ring[i]);
            for (int i = 6; i < AUD_BDL_N; i++)
                for (u32 j = 0; j < AUD_RING_SAMPS; j++) aud_ring[i][j] = 0;
            aud_widx = 6;
            hda_w32(hda_sd_off + 0x08u, (u32)(AUD_BDL_N * AUD_RING_SAMPS * 2u)); /* CBL */
            hda_w16(hda_sd_off + 0x0Cu, (u16)(AUD_BDL_N - 1));                   /* LVI */
            hda_w16(hda_sd_off + 0x12u, 0x0011u);                                /* 48 kHz 16-bit stereo */
            hda_w32(hda_sd_off + 0x18u, (u32)(uintptr_t)hda_bdl);                /* BDPL */
            hda_w32(hda_sd_off + 0x1Cu, (u32)((uintptr_t)hda_bdl >> 32));        /* BDPU */
            hda_w32(hda_sd_off + 0x00u, (1u << 20) | 0x02u);                     /* Stream Tag 1 | RUN */
            aud_dma_on = 1;
        } else {
            u32 lpib = hda_r32(hda_sd_off + 0x04u);
            u8 civ = (u8)((lpib / (AUD_RING_SAMPS * 2u)) & 31u);
            u8 want = (civ + 6u) & 31u;
            int lim = 0;
            while (aud_widx != want && lim++ < 10) {
                aud_fill_chunk(aud_ring[aud_widx]);
                aud_widx = (aud_widx + 1u) & 31u;
            }
        }
    } else if (aud_kind == AUD_AC97) {
        if (!aud_dma_on) {
            outb(aud_nabmbar + 0x1Bu, 0x02u);
            for (int k = 0; k < 1000 && (inb(aud_nabmbar + 0x1Bu) & 2u); k++) ;
            for (int i = 0; i < 6; i++) aud_fill_chunk(aud_ring[i]);
            for (int i = 6; i < AUD_BDL_N; i++)
                for (u32 j = 0; j < AUD_RING_SAMPS; j++) aud_ring[i][j] = 0;
            aud_widx = 6;
            outl(aud_nabmbar + 0x10u, (u32)(uintptr_t)aud_bdl);
            outb(aud_nabmbar + 0x15u, AUD_BDL_N - 1);
            outb(aud_nabmbar + 0x1Bu, 0x01u);  /* RUN */
            aud_dma_on = 1;
        } else {
            u8 civ = inb(aud_nabmbar + 0x14u) & 31u;
            u8 want = (civ + 6u) & 31u;
            int lim = 0;
            while (aud_widx != want && lim++ < 10) {
                aud_fill_chunk(aud_ring[aud_widx]);
                aud_widx = (aud_widx + 1u) & 31u;
            }
            outb(aud_nabmbar + 0x15u, (aud_widx - 1u) & 31u);
            if (!(inb(aud_nabmbar + 0x1Bu) & 1u) || (inw(aud_nabmbar + 0x16u) & 1u)) {
                outw(aud_nabmbar + 0x16u, 0x1Cu);
                outb(aud_nabmbar + 0x1Bu, 0x01u);
            }
        }
    } else if (aud_kind == AUD_SB16 && aud_mode == 2 && aud_wav_bytes) {
        /* Для простейшего SB16 прямого DAC продвигаем тайминг без блокировки ядра */
        int s = aud_sample_wav();
        u8 v = (u8)((s >> 8) + 128);
        aud_sb_write(0x10);
        aud_sb_write(v);
    }
#endif
}

static void audio_tone_nb(u32 hz, u32 ms) {
    if (!hz || !ms) return;
    aud_mode = 1; aud_tone_hz = hz; aud_tone_end = now_ms() + ms;
    aud_playing = 1; aud_paused = 0; aud_loop = 0;
#ifndef AUD_NO_HW
    if (aud_kind == AUD_PCSPK) {
        u32 div = 1193180u / hz;
        outb(0x43, 0xB6); outb(0x42, (u8)(div & 0xFF)); outb(0x42, (u8)(div >> 8));
        outb(0x61, inb(0x61) | 3);
    }
#endif
    audio_pump();
}

static void audio_demo(int loop) {
    audio_stop();
    aud_mode = 3; aud_demo_step = 0; aud_demo_next = now_ms();
    aud_playing = 1; aud_paused = 0; aud_loop = loop ? 1 : 0;
    aud_scpy(media_name, sizeof media_name, "Built-in Synth Demo");
    audio_pump();
}

/* Разбор RIFF/WAVE PCM из произвольного буфера (скопирует в media_buf при необходимости) */
static int aud_parse_wav_buf(const u8 *d, u32 len, const char *name) {
    if (!d || len < 44u || !aud_tag4(d, "RIFF") || !aud_tag4(d + 8, "WAVE")) return -1;
    u32 pos = 12, fmt_ok = 0, data_off = 0, data_len = 0;
    u32 ch = 0, rate = 0, bits = 0;
    while (pos + 8u <= len) {
        u32 csz = aud_u32le(d + pos + 4);
        if (pos + 8u + csz > len) csz = len - pos - 8u;
        if (aud_tag4(d + pos, "fmt ") && csz >= 16u) {
            u32 fmt = aud_u16le(d + pos + 8);
            ch = aud_u16le(d + pos + 10);
            rate = aud_u32le(d + pos + 12);
            bits = aud_u16le(d + pos + 22);
            if (fmt == 1 && (ch == 1 || ch == 2) && (bits == 8 || bits == 16) && rate >= 4000 && rate <= 96000) fmt_ok = 1;
        } else if (aud_tag4(d + pos, "data")) {
            data_off = pos + 8u; data_len = csz; break;
        }
        pos += 8u + csz + (csz & 1u);
    }
    if (!fmt_ok || !data_off || !data_len) return -2;
    if (d != media_buf) {
        if (len > media_cap) len = media_cap;
        for (u32 i = 0; i < len; i++) media_buf[i] = d[i];
        media_len = len;
        if (data_off >= len) return -2;
        if (data_off + data_len > len) data_len = len - data_off;
    }
    aud_wav_off = data_off; aud_wav_bytes = data_len;
    aud_wav_rate = rate; aud_wav_ch = ch; aud_wav_bits = bits;
    aud_wav_fp = 0;
    aud_wav_step_fp = ((u64)rate << 16) / AUD_RATE;
    if (!aud_wav_step_fp) aud_wav_step_fp = 1;
    u32 bpf = ch * (bits / 8u);
    u32 nframes = bpf ? (data_len / bpf) : 0;
    aud_wav_dur_ms = rate ? (u32)(((u64)nframes * 1000u) / rate) : 0;
    aud_scpy(media_name, sizeof media_name, name ? name : "audio.wav");
    return 0;
}

static int audio_play_wav_buf(const u8 *d, u32 len, const char *name, int loop) {
    audio_stop();
    if (aud_parse_wav_buf(d, len, name) < 0) return -1;
    aud_mode = 2; aud_playing = 1; aud_paused = 0; aud_loop = loop ? 1 : 0;
    audio_pump();
    return 0;
}

static u32 audio_pos_ms(void) {
    if (aud_mode != 2 || !aud_wav_rate) return 0;
    u32 frame = (u32)(aud_wav_fp >> 16);
    return (u32)(((u64)frame * 1000u) / aud_wav_rate);
}

static void audio_seek_ms(u32 ms) {
    if (aud_mode != 2 || !aud_wav_rate) return;
    if (ms > aud_wav_dur_ms) ms = aud_wav_dur_ms;
    u64 frame = ((u64)ms * aud_wav_rate) / 1000u;
    aud_wav_fp = frame << 16;
}

/* ---------- Генерация компактного демо WAV (<= 8192 Б) для /home/chime.wav ---------- */
static void aud_w16(u8 *p, u16 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }
static void aud_w32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static int aud_build_sample_wav(u8 *out, int cap) {
    /* 8000 Hz, 8-bit mono, 0.90 сек = 7200 сэмплов -> всего 7244 байта (< 8192) */
    const u32 rate = 8000u, ns = 7200u;
    if (cap < (int)(44u + ns)) return -1;
    out[0]='R'; out[1]='I'; out[2]='F'; out[3]='F';
    aud_w32(out + 4, 36u + ns);
    out[8]='W'; out[9]='A'; out[10]='V'; out[11]='E';
    out[12]='f'; out[13]='m'; out[14]='t'; out[15]=' ';
    aud_w32(out + 16, 16u);
    aud_w16(out + 20, 1u);   /* PCM */
    aud_w16(out + 22, 1u);   /* mono */
    aud_w32(out + 24, rate);
    aud_w32(out + 28, rate);
    aud_w16(out + 32, 1u);
    aud_w16(out + 34, 8u);
    out[36]='d'; out[37]='a'; out[38]='t'; out[39]='a';
    aud_w32(out + 40, ns);
    static const u16 notes[] = { 523, 659, 784, 1046, 784, 1046 };
    u32 ph = 0;
    for (u32 i = 0; i < ns; i++) {
        u32 ni = (i * 6u) / ns; if (ni > 5u) ni = 5u;
        u32 hz = notes[ni];
        ph += ((hz << 16) / rate) << 16;
        int tri = (ph >> 31) ? 90 : -90;
        u32 inote = i % (ns / 6u);
        int env = inote > (ns / 6u - 160u) ? (int)((ns / 6u - inote) * 100u / 160u) : 100;
        int v = 128 + (tri * env) / 100;
        out[44u + i] = (u8)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
    return (int)(44u + ns);
}

/* ---------- Видео + аудио формат CVA1 (.cva) ---------- */
/* Формат: [16B заголовок: "CVA1", u16 w, u16 h, u16 fps, u16 nframes, u16 rate, u16 pcm_bytes] +
 *         [таблица nframes*4B смещений кадров] + [кадры в RLE (count, col_idx 0..15)] + [8-bit PCM аудио] */
struct cva_info {
    int ok, w, h, fps, nframes, aud_rate, pcm_off, pcm_len, ftab_off;
};

static int cva_inspect(const u8 *d, u32 len, struct cva_info *ci) {
    if (!ci) return -1;
    ci->ok = 0;
    if (!d || len < 16u || !aud_tag4(d, "CVA1")) return -1;
    ci->w = (int)aud_u16le(d + 4);
    ci->h = (int)aud_u16le(d + 6);
    ci->fps = (int)aud_u16le(d + 8);
    ci->nframes = (int)aud_u16le(d + 10);
    ci->aud_rate = (int)aud_u16le(d + 12);
    ci->pcm_len = (int)aud_u16le(d + 14);
    if (ci->w < 8 || ci->w > 320 || ci->h < 8 || ci->h > 240 || ci->fps < 1 || ci->fps > 60 || ci->nframes < 1 || ci->nframes > 600) return -2;
    u32 ftab = 16u;
    u32 ftab_sz = (u32)ci->nframes * 4u;
    if (ftab + ftab_sz > len) return -2;
    ci->ftab_off = (int)ftab;
    if (ci->pcm_len > 0 && (u32)ci->pcm_len < len) ci->pcm_off = (int)(len - (u32)ci->pcm_len);
    else { ci->pcm_len = 0; ci->pcm_off = 0; }
    ci->ok = 1;
    return 0;
}

static const u32 cva_pal[16] = {
    0xFF0A0E18, 0xFF1D4ED8, 0xFF22AA44, 0xFF0EA5E9, 0xFFCC3333, 0xFF9333EA, 0xFFD97706, 0xFFCBD5E1,
    0xFF334155, 0xFF38BDF8, 0xFF4ADE80, 0xFF22D3EE, 0xFFF87171, 0xFFE879F9, 0xFFFACC15, 0xFFFFFFFF
};

static int cva_decode_frame(const u8 *d, u32 len, const struct cva_info *ci, int fi, u32 *px_out, int max_px) {
    if (!ci || !ci->ok || fi < 0 || fi >= ci->nframes || !px_out) return -1;
    u32 need = (u32)ci->w * (u32)ci->h;
    if ((u32)max_px < need) return -1;
    u32 off = aud_u32le(d + (u32)ci->ftab_off + (u32)fi * 4u);
    if (off >= len) return -1;
    u32 out = 0, p = off;
    while (out < need && p + 1u < len) {
        u32 run = d[p++];
        u32 col = cva_pal[d[p++] & 15u];
        if (!run) run = 1;
        while (run-- && out < need) px_out[out++] = col;
    }
    while (out < need) px_out[out++] = cva_pal[0];
    return 0;
}

/* Построить компактный демо CVA1 клип: 48x32 x 16 кадров RLE (~5 КБ, < 8192 B для RAMFS) */
static int cva_build_sample(u8 *out, int cap) {
    const int w = 48, h = 32, nf = 16, fps = 10;
    const u32 rate = 8000u, pcm_n = 1600u;
    if (cap < 16 + nf * 4 + 256 + (int)pcm_n) return -1;
    out[0]='C'; out[1]='V'; out[2]='A'; out[3]='1';
    aud_w16(out + 4, (u16)w); aud_w16(out + 6, (u16)h);
    aud_w16(out + 8, (u16)fps); aud_w16(out + 10, (u16)nf);
    aud_w16(out + 12, (u16)rate); aud_w16(out + 14, (u16)pcm_n);
    u32 pos = 16u + (u32)nf * 4u;
    for (int f = 0; f < nf; f++) {
        aud_w32(out + 16u + (u32)f * 4u, pos);
        int bx = 6 + ((f * 3) % 32);
        int by = 6 + ((f < 8 ? f : 15 - f) * 2);
        u8 cur = 0, run = 0;
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                u8 c = (u8)((y > 24) ? 2 : 0);
                if (x >= bx && x < bx + 8 && y >= by && y < by + 6) c = (u8)(9 + (f % 6));
                else if (y == 3 && ((x + f) % 8) < 4) c = 14;
                if (run == 0) { cur = c; run = 1; }
                else if (c == cur && run < 250) run++;
                else {
                    if ((int)(pos + 2u) >= cap - (int)pcm_n) return -1;
                    out[pos++] = run; out[pos++] = cur;
                    cur = c; run = 1;
                }
            }
        }
        if (run > 0) {
            if ((int)(pos + 2u) >= cap - (int)pcm_n) return -1;
            out[pos++] = run; out[pos++] = cur;
        }
    }
    if ((int)(pos + pcm_n) > cap) return -1;
    u32 ph = 0;
    for (u32 i = 0; i < pcm_n; i++) {
        u32 hz = (i < 800u) ? 440u : 660u;
        ph += ((hz << 16) / rate) << 16;
        out[pos + i] = (u8)(128 + ((ph >> 31) ? 75 : -75));
    }
    pos += pcm_n;
    return (int)pos;
}

static void cva_start_audio(const u8 *d, const struct cva_info *ci, int loop) {
    audio_stop();
    if (!ci || !ci->ok || ci->pcm_len <= 0 || ci->aud_rate <= 0) return;
    if (d != media_buf) {
        u32 tot = (u32)(ci->pcm_off + ci->pcm_len);
        if (tot > media_cap) return;
        for (u32 i = 0; i < tot; i++) media_buf[i] = d[i];
        media_len = tot;
    }
    aud_wav_off = (u32)ci->pcm_off; aud_wav_bytes = (u32)ci->pcm_len;
    aud_wav_rate = (u32)ci->aud_rate; aud_wav_ch = 1; aud_wav_bits = 8;
    aud_wav_fp = 0;
    aud_wav_step_fp = ((u64)ci->aud_rate << 16) / AUD_RATE;
    if (!aud_wav_step_fp) aud_wav_step_fp = 1;
    aud_wav_dur_ms = (u32)(((u64)ci->pcm_len * 1000u) / (u32)ci->aud_rate);
    aud_mode = 2; aud_playing = 1; aud_paused = 0; aud_loop = loop ? 1 : 0;
    audio_pump();
}

static int audio_stream_queued(void) {
    return (int)((aud_st_wr - aud_st_rd) & AUD_ST_MASK);
}

static int audio_stream_push(const short *pcm, int frames, int rate) {
    if (!pcm || frames <= 0) return 0;
    if (rate < 4000 || rate > 96000) rate = AUD_RATE;
    if (aud_mode != 4) { aud_st_rd = 0; aud_st_wr = 0; }
    u64 step = ((u64)(u32)rate << 16) / (u64)AUD_RATE;
    if (!step) step = 1;
    u64 limit = (u64)(u32)frames << 16;
    u64 fp = 0;
    int pushed = 0;
    while (fp < limit) {
        u32 next_wr = (aud_st_wr + 1u) & AUD_ST_MASK;
        if (next_wr == aud_st_rd) break;
        aud_st_ring[aud_st_wr] = (s16)pcm[fp >> 16];
        aud_st_wr = next_wr;
        fp += step;
        pushed++;
    }
    aud_mode = 4;
    aud_playing = 1;
    aud_paused = 0;
    aud_st_last_ms = now_ms();
    audio_pump();
    return pushed;
}

#endif
