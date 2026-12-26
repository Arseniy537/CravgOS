/* apps/cravgmedia.cpp - нативный аудио/видео плеер CravgOS 0.13.0.
 * Форматы: WAV (PCM), MP3 (minimp3), OGG Vorbis (stb_vorbis), MPEG-1 Video + MP2 (pl_mpeg), CVA1.
 * Плейлист (/downloads/, /home/, /share/), живой осциллограф, плавное видео, громкость и прогресс. */
#include "../sdk/cravg_sdk.h"
#include "media_codecs.h"

namespace {

static bool ends_ci(const char *s, const char *suf) {
    size_t sl = strlen(s), fl = strlen(suf);
    if (fl > sl) return false;
    for (size_t i = 0; i < fl; i++) {
        if (tolower((unsigned char)s[sl - fl + i]) != tolower((unsigned char)suf[i])) return false;
    }
    return true;
}

static bool is_media_name(const char *s) {
    return ends_ci(s, ".wav") || ends_ci(s, ".mp3") || ends_ci(s, ".ogg") ||
           ends_ci(s, ".mpg") || ends_ci(s, ".mpeg") || ends_ci(s, ".cva");
}

static void scpy(char *d, size_t max, const char *s) {
    if (!d || !max) return;
    size_t i = 0;
    if (s) while (s[i] && i + 1 < max) { d[i] = s[i]; i++; }
    d[i] = 0;
}

static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | ((uint16_t)p[1] << 8)); }
static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

enum MediaKind { MK_NONE = 0, MK_AUDIO, MK_MPG, MK_CVA };

struct MediaApp {
    const cravg_api *api;
    int win_w, win_h;

    static constexpr int MAX_ITEMS = 48;
    char items[MAX_ITEMS][128];
    int nitems;
    int cur_idx;

    MediaKind kind;
    char cur_path[128];
    char cur_info[128];
    char status_msg[128];

    uint8_t *raw_data;
    uint32_t raw_len;
    uint8_t *wav_data;
    uint32_t wav_len;
    bool wav_owned_separately;

    // Параметры аудио (для визуализатора)
    int aud_rate, aud_ch, aud_bits;
    uint32_t dur_ms;
    uint32_t elapsed_ms;
    bool playing;
    int volume;

    // Видео (MPEG-1 или CVA)
    mdec_mpg *mpg;
    int vid_surf;
    int vid_w, vid_h;
    int fps_x100;
    uint32_t frame_acc_ms;
    int cva_frames, cva_cur_frame, cva_fps;
    uint32_t cva_vid_off;

    static constexpr int LIST_W = 200;
    static constexpr int CTRL_H = 54;

    explicit MediaApp(const cravg_api *a)
        : api(a), win_w(720), win_h(460), nitems(0), cur_idx(-1), kind(MK_NONE),
          raw_data(nullptr), raw_len(0), wav_data(nullptr), wav_len(0), wav_owned_separately(false),
          aud_rate(22050), aud_ch(1), aud_bits(16), dur_ms(0), elapsed_ms(0), playing(false), volume(85),
          mpg(nullptr), vid_surf(0), vid_w(0), vid_h(0), fps_x100(2500), frame_acc_ms(0),
          cva_frames(0), cva_cur_frame(0), cva_fps(12), cva_vid_off(0) {
        cur_path[0] = 0;
        scpy(cur_info, sizeof cur_info, "No media loaded");
        scpy(status_msg, sizeof status_msg, "Select a track from the playlist");
    }

    ~MediaApp() {
        unload_current();
    }

    void unload_current() {
        if (api->audio_stop) api->audio_stop();
        playing = false;
        if (mpg) { mdec_mpg_close(mpg); mpg = nullptr; }
        if (vid_surf > 0) { api->gfx_free(vid_surf); vid_surf = 0; }
        if (wav_owned_separately && wav_data) free(wav_data);
        wav_data = nullptr; wav_len = 0; wav_owned_separately = false;
        if (raw_data) { api->free(raw_data); raw_data = nullptr; }
        raw_len = 0;
        kind = MK_NONE;
        vid_w = vid_h = 0;
        dur_ms = elapsed_ms = 0;
    }

    void add_unique(const char *p) {
        if (!p || !*p || nitems >= MAX_ITEMS) return;
        for (int i = 0; i < nitems; i++) if (strcmp(items[i], p) == 0) return;
        scpy(items[nitems++], sizeof items[0], p);
    }

    void scan_dir(const char *dir) {
        if (!api->fs_list_dir) return;
        char buf[2048];
        if (api->fs_list_dir(dir, buf, (int)sizeof buf) <= 0) return;
        const char *p = buf;
        while (*p && nitems < MAX_ITEMS) {
            char nm[64]; int k = 0;
            while (*p && *p != '\n' && k < 63) nm[k++] = *p++;
            nm[k] = 0;
            if (*p == '\n') p++;
            if (k > 0 && nm[k - 1] != '/' && is_media_name(nm)) {
                char full[128];
                snprintf(full, sizeof full, "%s/%s", dir, nm);
                add_unique(full);
            }
        }
    }

    void refresh_playlist(const char *initial) {
        nitems = 0;
        if (initial && *initial) add_unique(initial);
        scan_dir("/downloads");
        scan_dir("/home");
        static const char *const iso_demos[] = { "/share/demo.mpg", "/share/demo.mp3", "/share/demo.ogg" };
        for (size_t i = 0; i < 3; i++) {
            uint32_t sz = 0; int idir = 0;
            if (api->iso_stat && api->iso_stat(iso_demos[i], &sz, &idir) == 0 && !idir) {
                add_unique(iso_demos[i]);
            }
        }
    }

    void parse_wav_meta(const uint8_t *w, uint32_t wl) {
        aud_rate = 22050; aud_ch = 1; aud_bits = 16; dur_ms = 0;
        if (!w || wl < 44) return;
        aud_ch = rd16le(w + 22);
        aud_rate = (int)rd32le(w + 24);
        aud_bits = rd16le(w + 34);
        uint32_t dbytes = rd32le(w + 40);
        uint32_t bps = (uint32_t)(aud_rate * aud_ch * (aud_bits / 8));
        if (bps > 0) dur_ms = (uint32_t)((uint64_t)dbytes * 1000ULL / bps);
    }

    void render_cva_frame(int fidx) {
        static const uint32_t cva_pal[16] = {
            0xFF0A0E18, 0xFF1D4ED8, 0xFF22AA44, 0xFF0EA5E9, 0xFFCC3333, 0xFF9333EA, 0xFFD97706, 0xFFCBD5E1,
            0xFF334155, 0xFF38BDF8, 0xFF4ADE80, 0xFF22D3EE, 0xFFF87171, 0xFFE879F9, 0xFFFACC15, 0xFFFFFFFF
        };
        if (!raw_data || vid_surf <= 0 || vid_w <= 0 || vid_h <= 0 || fidx < 0 || fidx >= cva_frames) return;
        uint32_t tab_pos = cva_vid_off + (uint32_t)fidx * 4u;
        if (tab_pos + 4u > raw_len) return;
        uint32_t off = rd32le(raw_data + tab_pos);
        if (off >= raw_len) return;
        int sw = 0, sh = 0;
        uint32_t *dst = api->gfx_pixels(vid_surf, &sw, &sh);
        if (!dst || sw != vid_w || sh != vid_h) return;
        uint32_t need = (uint32_t)vid_w * (uint32_t)vid_h;
        uint32_t out = 0, p = off;
        while (out < need && p + 1u < raw_len) {
            uint32_t run = raw_data[p++];
            uint32_t col = cva_pal[raw_data[p++] & 15u];
            if (!run) run = 1;
            while (run-- && out < need) dst[out++] = col;
        }
        while (out < need) dst[out++] = cva_pal[0];
    }

    bool load_media(const char *path, bool auto_play) {
        unload_current();
        scpy(cur_path, sizeof cur_path, path ? path : "");
        if (!path || !*path) return false;

        uint32_t sz = 0;
        uint8_t *buf = nullptr;
        if (api->fs_read_alloc && api->fs_exists(path)) buf = api->fs_read_alloc(path, &sz);
        if (!buf && api->iso_read_alloc) buf = api->iso_read_alloc(path, &sz);
        if (!buf || sz < 16) {
            if (buf) api->free(buf);
            snprintf(status_msg, sizeof status_msg, "Cannot load %s", path);
            return false;
        }
        raw_data = buf; raw_len = sz;
        for (int i = 0; i < nitems; i++) if (strcmp(items[i], path) == 0) { cur_idx = i; break; }

        // 1. WAV
        if (sz >= 44 && memcmp(buf, "RIFF", 4) == 0 && memcmp(buf + 8, "WAVE", 4) == 0) {
            kind = MK_AUDIO;
            wav_data = buf; wav_len = sz; wav_owned_separately = false;
            parse_wav_meta(wav_data, wav_len);
            snprintf(cur_info, sizeof cur_info, "WAV PCM | %d Hz | %d ch | %d-bit", aud_rate, aud_ch, aud_bits);
        }
        // 2. CVA1 (CravgOS Video/Audio: 16B header + ftab + RLE frames + 8-bit PCM tail)
        else if (sz >= 20 && memcmp(buf, "CVA1", 4) == 0) {
            int cw = rd16le(buf + 4), ch = rd16le(buf + 6), cfps = rd16le(buf + 8), cnf = rd16le(buf + 10);
            int crate = rd16le(buf + 12), cpcm = rd16le(buf + 14);
            if (cw >= 8 && ch >= 8 && cw <= 320 && ch <= 240 && cnf > 0 && cnf <= 600 &&
                16u + (uint32_t)cnf * 4u <= sz) {
                kind = MK_CVA;
                vid_w = cw; vid_h = ch; cva_fps = cfps > 0 ? cfps : 10;
                fps_x100 = cva_fps * 100;
                cva_frames = cnf; cva_cur_frame = 0; cva_vid_off = 16;
                vid_surf = api->gfx_surface(vid_w, vid_h);
                render_cva_frame(0);
                if (cpcm > 0 && crate >= 4000 && (uint32_t)cpcm < sz) {
                    const uint8_t *pcm8 = buf + (sz - (uint32_t)cpcm);
                    int16_t *pcm16 = (int16_t *)malloc((size_t)cpcm * sizeof(int16_t));
                    if (pcm16) {
                        for (int i = 0; i < cpcm; i++) pcm16[i] = (int16_t)(((int)pcm8[i] - 128) << 8);
                        uint32_t wl = 0;
                        uint8_t *wb = mdec_pack_wav16(pcm16, (uint32_t)cpcm, crate, 1, &wl);
                        free(pcm16);
                        if (wb && wl >= 44) {
                            wav_data = wb; wav_len = wl; wav_owned_separately = true;
                            parse_wav_meta(wav_data, wav_len);
                        }
                    }
                }
                uint32_t vdur = (uint32_t)((uint64_t)cva_frames * 1000ULL / (uint64_t)cva_fps);
                if (vdur > dur_ms) dur_ms = vdur;
                snprintf(cur_info, sizeof cur_info, "CVA1 Video | %dx%d @ %d fps | %d frames%s",
                         vid_w, vid_h, cva_fps, cva_frames, wav_data ? " + Audio" : "");
            }
        }
        // 3. OGG Vorbis
        else if (memcmp(buf, "OggS", 4) == 0 || ends_ci(path, ".ogg")) {
            int hz = 0, ch = 0; uint32_t dms = 0, wl = 0; uint8_t *wb = nullptr;
            if (mdec_ogg_to_wav(buf, sz, &wb, &wl, &hz, &ch, &dms) == 0 && wb) {
                kind = MK_AUDIO;
                wav_data = wb; wav_len = wl; wav_owned_separately = true;
                aud_rate = hz; aud_ch = ch; aud_bits = 16; dur_ms = dms;
                snprintf(cur_info, sizeof cur_info, "OGG Vorbis | %d Hz | %d ch | %u.%us", hz, ch, dms / 1000, (dms % 1000) / 100);
            } else {
                scpy(status_msg, sizeof status_msg, "OGG Vorbis decode failed");
                return false;
            }
        }
        // 4. MPEG-1 Video + MP2 Audio (.mpg / .mpeg / 0x000001BA / 0x000001B3)
        else if (ends_ci(path, ".mpg") || ends_ci(path, ".mpeg") ||
                 (buf[0] == 0x00 && buf[1] == 0x00 && buf[2] == 0x01 && (buf[3] == 0xBA || buf[3] == 0xB3))) {
            int vw = 0, vh = 0, fx100 = 2500; uint32_t dms = 0, wl = 0; uint8_t *wb = nullptr;
            mpg = mdec_mpg_open(buf, sz, &vw, &vh, &fx100, &dms, &wb, &wl);
            if (mpg && vw > 0 && vh > 0) {
                kind = MK_MPG;
                vid_w = vw; vid_h = vh; fps_x100 = fx100; dur_ms = dms;
                vid_surf = api->gfx_surface(vid_w, vid_h);
                if (vid_surf > 0) {
                    int sw = 0, sh = 0;
                    uint32_t *px = api->gfx_pixels(vid_surf, &sw, &sh);
                    if (px && sw == vid_w && sh == vid_h) mdec_mpg_next_frame(mpg, px);
                }
                if (wb && wl >= 44) {
                    wav_data = wb; wav_len = wl; wav_owned_separately = true;
                    parse_wav_meta(wav_data, wav_len);
                    if (dms > dur_ms) dur_ms = dms;
                }
                snprintf(cur_info, sizeof cur_info, "MPEG-1 Video | %dx%d @ %d.%02d fps%s",
                         vid_w, vid_h, fps_x100 / 100, fps_x100 % 100, wav_data ? " + MP2 Audio" : "");
            } else {
                scpy(status_msg, sizeof status_msg, "MPEG-1 decode failed");
                return false;
            }
        }
        // 5. MP3
        else {
            int hz = 0, ch = 0; uint32_t dms = 0, wl = 0; uint8_t *wb = nullptr;
            if (mdec_mp3_to_wav(buf, sz, &wb, &wl, &hz, &ch, &dms) == 0 && wb) {
                kind = MK_AUDIO;
                wav_data = wb; wav_len = wl; wav_owned_separately = true;
                aud_rate = hz; aud_ch = ch; aud_bits = 16; dur_ms = dms;
                snprintf(cur_info, sizeof cur_info, "MP3 Audio | %d Hz | %d ch | %u.%us", hz, ch, dms / 1000, (dms % 1000) / 100);
            } else {
                scpy(status_msg, sizeof status_msg, "Unsupported audio/video format");
                return false;
            }
        }

        scpy(status_msg, sizeof status_msg, cur_path);
        if (auto_play) start_play();
        return true;
    }

    void start_play() {
        if (kind == MK_NONE) return;
        elapsed_ms = 0;
        frame_acc_ms = 0;
        if (kind == MK_MPG && mpg) {
            mdec_mpg_rewind(mpg);
            if (vid_surf > 0) {
                int sw = 0, sh = 0;
                uint32_t *px = api->gfx_pixels(vid_surf, &sw, &sh);
                if (px) mdec_mpg_next_frame(mpg, px);
            }
        } else if (kind == MK_CVA) {
            cva_cur_frame = 0;
            render_cva_frame(0);
        }
        if (wav_data && wav_len >= 44 && api->audio_play_wav) {
            if (api->audio_volume) api->audio_volume(volume);
            api->audio_play_wav(wav_data, wav_len, cur_path, 0);
        }
        playing = true;
    }

    void stop_play() {
        if (api->audio_stop) api->audio_stop();
        playing = false;
        elapsed_ms = 0;
    }

    int on_tick(cravg_u32 dt_ms) {
        if (!playing || kind == MK_NONE) return 0;
        if (dt_ms > 200) dt_ms = 200;
        elapsed_ms += dt_ms;

        if (kind == MK_MPG && mpg && vid_surf > 0) {
            uint32_t fdur = fps_x100 > 0 ? (100000u / (uint32_t)fps_x100) : 40u;
            if (fdur < 15u) fdur = 15u;
            frame_acc_ms += dt_ms;
            if (frame_acc_ms >= fdur) {
                frame_acc_ms %= fdur;
                int sw = 0, sh = 0;
                uint32_t *px = api->gfx_pixels(vid_surf, &sw, &sh);
                if (px && !mdec_mpg_next_frame(mpg, px)) {
                    stop_play();
                }
                return 1;
            }
            return 0;
        }
        if (kind == MK_CVA && vid_surf > 0) {
            uint32_t fdur = cva_fps > 0 ? (1000u / (uint32_t)cva_fps) : 83u;
            frame_acc_ms += dt_ms;
            if (frame_acc_ms >= fdur) {
                frame_acc_ms %= fdur;
                cva_cur_frame++;
                if (cva_cur_frame >= cva_frames) stop_play();
                else render_cva_frame(cva_cur_frame);
                return 1;
            }
            return 0;
        }
        if (kind == MK_AUDIO) {
            if (api->audio_status) {
                int apl = 0; cravg_u32 ap = 0, ad = 0; int av = 0;
                api->audio_status(&apl, &ap, &ad, &av);
                if (apl) elapsed_ms = ap;
                else if (dur_ms > 0 && elapsed_ms >= dur_ms) playing = false;
            } else if (dur_ms > 0 && elapsed_ms >= dur_ms) {
                playing = false;
            }
            return 1; // перерисовать осциллограф
        }
        return 0;
    }

    void draw_btn(int x, int y, int w, int h, const char *lbl, uint32_t bg) {
        api->gfx_round(x, y, w, h, 4, bg, 255);
        int tl = (int)strlen(lbl);
        api->gfx_text(x + (w - tl * 8) / 2, y + (h - 16) / 2, lbl, tl, 0xF1F5F9, 1);
    }

    void draw_audio_viz(int vx, int vy, int vw, int vh) {
        api->gfx_grad(vx, vy, vw, vh, 0x0D1522, 0x16243B, 1);
        int mid = vy + vh / 2;
        api->gfx_fill(vx + 12, mid, vw - 24, 1, 0x263B5C, 255);

        // Рисуем осциллограф по текущим PCM сэмплам из wav_data
        if (wav_data && wav_len > 44 && aud_rate > 0 && aud_bits == 16) {
            uint32_t total_frames = (wav_len - 44u) / (uint32_t)(aud_ch * 2);
            uint32_t cur_f = (uint32_t)((uint64_t)elapsed_ms * (uint64_t)aud_rate / 1000ULL);
            const int16_t *pcm = (const int16_t *)(wav_data + 44);
            int bars = 32;
            int bw = (vw - 40) / bars;
            if (bw < 4) bw = 4;
            for (int i = 0; i < bars; i++) {
                uint32_t f0 = cur_f + (uint32_t)(i * 32);
                int amp = 4;
                if (playing && f0 < total_frames) {
                    int16_t s = pcm[f0 * (uint32_t)aud_ch];
                    int a = s < 0 ? -s : s;
                    amp = 4 + (a * (vh / 2 - 24)) / 32768;
                }
                uint32_t col = (i & 1) ? 0x3B82F6 : 0x22C55E;
                api->gfx_round(vx + 20 + i * bw, mid - amp, bw - 3, amp * 2, 2, col, 220);
            }
        }
        int il = (int)strlen(cur_info);
        api->gfx_text(vx + (vw - il * 8) / 2, vy + 18, cur_info, il, 0xE2E8F0, 1);
        const char *drv = api->audio_driver ? api->audio_driver() : "audio";
        char dline[64];
        snprintf(dline, sizeof dline, "Audio Driver: %s", drv ? drv : "none");
        api->gfx_text(vx + 16, vy + vh - 24, dline, (int)strlen(dline), 0x8BA0BD, 1);
    }

    void draw(int surf, int w, int h) {
        win_w = w; win_h = h;
        api->gfx_target(surf);
        api->gfx_clip(0, 0, w, h);
        api->gfx_fill(0, 0, w, h, 0x111722, 255);

        // Левая панель: плейлист
        api->gfx_fill(0, 0, LIST_W, h - CTRL_H, 0x171F2E, 255);
        api->gfx_fill(LIST_W - 1, 0, 1, h - CTRL_H, 0x2A364B, 255);
        api->gfx_text(10, 8, "Playlist", 8, 0x93C5FD, 1);
        api->gfx_fill(8, 28, LIST_W - 16, 1, 0x2A364B, 255);

        int py = 34;
        for (int i = 0; i < nitems && py + 20 < h - CTRL_H; i++) {
            bool sel = (i == cur_idx);
            if (sel) api->gfx_round(6, py, LIST_W - 12, 20, 3, 0x2557A7, 255);
            const char *bn = items[i];
            for (const char *q = items[i]; *q; q++) if (*q == '/') bn = q + 1;
            int ml = (LIST_W - 22) / 8;
            int bl = (int)strlen(bn);
            if (bl > ml) bl = ml;
            api->gfx_text(12, py + 2, bn, bl, sel ? 0xFFFFFF : 0xCBD5E1, 1);
            py += 22;
        }

        // Правая область: видео или визуализатор
        int vx = LIST_W, vy = 0, vw = w - LIST_W, vh = h - CTRL_H;
        api->gfx_clip(vx, vy, vw, vh);
        if ((kind == MK_MPG || kind == MK_CVA) && vid_surf > 0 && vid_w > 0 && vid_h > 0) {
            api->gfx_fill(vx, vy, vw, vh, 0x090C12, 255);
            int aw = vw - 16, ah = vh - 32;
            int dw = aw, dh = vid_h * aw / vid_w;
            if (dh > ah) { dh = ah; dw = vid_w * ah / vid_h; }
            if (dw < 16) dw = 16;
            if (dh < 16) dh = 16;
            api->gfx_scale(vid_surf, vx + (vw - dw) / 2, vy + (vh - 20 - dh) / 2, dw, dh, 255);
            api->gfx_text(vx + 10, vy + vh - 20, cur_info, (int)strlen(cur_info), 0x9FB3CC, 1);
        } else {
            draw_audio_viz(vx, vy, vw, vh);
        }

        // Нижняя панель управления
        api->gfx_clip(0, 0, w, h);
        int cy = h - CTRL_H;
        api->gfx_fill(0, cy, w, CTRL_H, 0x1A2232, 255);
        api->gfx_fill(0, cy, w, 1, 0x303E57, 255);

        // Полоса прогресса
        int bar_x = 12, bar_y = cy + 8, bar_w = w - 24;
        api->gfx_round(bar_x, bar_y, bar_w, 8, 3, 0x2B374C, 255);
        if (dur_ms > 0) {
            uint32_t el = elapsed_ms > dur_ms ? dur_ms : elapsed_ms;
            int fw = (int)((uint64_t)el * (uint64_t)bar_w / (uint64_t)dur_ms);
            if (fw > 2) api->gfx_round(bar_x, bar_y, fw, 8, 3, 0x3B82F6, 255);
        }

        int by = cy + 22;
        draw_btn(12,  by, 34, 24, "|<", 0x2C3A52);
        draw_btn(52,  by, 64, 24, playing ? "Stop" : "Play", playing ? 0xB83232 : 0x257A4B);
        draw_btn(122, by, 34, 24, ">|", 0x2C3A52);

        char tbuf[48];
        uint32_t es = elapsed_ms / 1000, ds = dur_ms / 1000;
        snprintf(tbuf, sizeof tbuf, "%02u:%02u / %02u:%02u", es / 60, es % 60, ds / 60, ds % 60);
        api->gfx_text(170, by + 4, tbuf, (int)strlen(tbuf), 0xCBD5E1, 1);

        // Громкость справа
        int vx0 = w - 165;
        draw_btn(vx0, by, 26, 24, "-", 0x2C3A52);
        char vbuf[24];
        snprintf(vbuf, sizeof vbuf, "Vol %d%%", volume);
        api->gfx_text(vx0 + 32, by + 4, vbuf, (int)strlen(vbuf), 0xE2E8F0, 1);
        draw_btn(w - 38, by, 26, 24, "+", 0x2C3A52);
    }

    int step_track(int dir) {
        if (nitems <= 0) return 0;
        int nx = (cur_idx < 0) ? 0 : (cur_idx + dir + nitems) % nitems;
        load_media(items[nx], true);
        return 1;
    }

    void change_vol(int d) {
        volume += d;
        if (volume < 0) volume = 0;
        if (volume > 100) volume = 100;
        if (api->audio_volume) api->audio_volume(volume);
    }

    int on_key(int key, int /*mods*/, int base) {
        int k = base ? base : key;
        if (key == ' ') { if (playing) stop_play(); else start_play(); return 1; }
        if (key == CRAVG_KEY_UP || k == 'p') return step_track(-1);
        if (key == CRAVG_KEY_DOWN || k == 'n') return step_track(1);
        if (key == '+' || key == '=') { change_vol(10); return 1; }
        if (key == '-' || key == '_') { change_vol(-10); return 1; }
        return 0;
    }

    int on_mouse(int ev, int x, int y, int btn, int wheel) {
        if (ev == CRAVG_MEV_WHEEL && wheel != 0) { change_vol(wheel > 0 ? 5 : -5); return 1; }
        if (ev != CRAVG_MEV_DOWN || !(btn & 1)) return 0;
        int cy = win_h - CTRL_H;
        if (x < LIST_W && y >= 34 && y < cy) {
            int idx = (y - 34) / 22;
            if (idx >= 0 && idx < nitems) { load_media(items[idx], true); return 1; }
            return 0;
        }
        if (y >= cy + 20) {
            if (x >= 12 && x < 46) return step_track(-1);
            if (x >= 52 && x < 116) { if (playing) stop_play(); else start_play(); return 1; }
            if (x >= 122 && x < 156) return step_track(1);
            int vx0 = win_w - 165;
            if (x >= vx0 && x < vx0 + 26) { change_vol(-10); return 1; }
            if (x >= win_w - 38 && x < win_w - 12) { change_vol(10); return 1; }
        }
        return 0;
    }
};

static void m_draw(void *s, int sf, int w, int h) { static_cast<MediaApp *>(s)->draw(sf, w, h); }
static int  m_tick(void *s, cravg_u32 dt) { return static_cast<MediaApp *>(s)->on_tick(dt); }
static int  m_key(void *s, int k, int m, int b) { return static_cast<MediaApp *>(s)->on_key(k, m, b); }
static int  m_mouse(void *s, int e, int x, int y, int b, int w, int) { return static_cast<MediaApp *>(s)->on_mouse(e, x, y, b, w); }
static void m_resize(void *s, int w, int h) { auto *a = static_cast<MediaApp *>(s); a->win_w = w; a->win_h = h; }
static void m_close(void *s) { delete static_cast<MediaApp *>(s); }

} // namespace

extern "C" int cravg_main(const struct cravg_api *api, int mode, const char *args, struct cravg_app_desc *out) {
    if (mode == CRAVG_MODE_CLI) {
        api->puts("CravgMedia 0.13.0 — WAV / MP3 / OGG / MPEG-1 / CVA media player (open in WM mode)\n");
        return 0;
    }
    MediaApp *app = new MediaApp(api);
    if (!app) return -1;
    const char *arg = (args && *args) ? args : "";
    while (*arg == ' ') arg++;
    app->refresh_playlist(arg);
    if (*arg) app->load_media(arg, true);
    else if (app->nitems > 0) app->load_media(app->items[0], false);

    scpy(out->title, sizeof out->title, "CravgMedia - Audio/Video Player");
    scpy(out->class_name, sizeof out->class_name, "cravgmedia");
    out->init_w = 720; out->init_h = 460;
    out->min_w = 480;  out->min_h = 320;
    out->state = app;
    out->on_draw = m_draw;
    out->on_tick = m_tick;
    out->on_key = m_key;
    out->on_mouse = m_mouse;
    out->on_resize = m_resize;
    out->on_close = m_close;
    return 0;
}
