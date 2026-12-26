/* apps/media_codecs.c - реализация декодеров MP3 (minimp3), OGG Vorbis (stb_vorbis), MPEG-1 (pl_mpeg). */
#include "media_codecs.h"
#include <stdlib.h>
#include <string.h>

#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "../third_party/media/minimp3.h"

#define get_bits stbv_get_bits
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PUSHDATA_API
#define STB_VORBIS_NO_FAST_SCALED_FLOAT
#include "../third_party/media/stb_vorbis.c"
#undef get_bits

#define PLM_NO_STDIO
#define PL_MPEG_IMPLEMENTATION
#include "../third_party/media/pl_mpeg.h"

static void wr16le(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void wr32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

uint8_t *mdec_pack_wav16(const int16_t *pcm, uint32_t total_samples, int sample_rate, int channels, uint32_t *wav_len_out) {
    if (wav_len_out) *wav_len_out = 0;
    if (!pcm || total_samples == 0 || sample_rate <= 0 || (channels != 1 && channels != 2)) return NULL;
    uint32_t data_bytes = total_samples * 2u;
    uint32_t total = 44u + data_bytes;
    uint8_t *wav = (uint8_t *)malloc(total);
    if (!wav) return NULL;
    memcpy(wav, "RIFF", 4);
    wr32le(wav + 4, total - 8u);
    memcpy(wav + 8, "WAVEfmt ", 8);
    wr32le(wav + 16, 16u);
    wr16le(wav + 20, 1u);
    wr16le(wav + 22, (uint16_t)channels);
    wr32le(wav + 24, (uint32_t)sample_rate);
    wr32le(wav + 28, (uint32_t)(sample_rate * channels * 2));
    wr16le(wav + 32, (uint16_t)(channels * 2));
    wr16le(wav + 34, 16u);
    memcpy(wav + 36, "data", 4);
    wr32le(wav + 40, data_bytes);
    memcpy(wav + 44, pcm, data_bytes);
    if (wav_len_out) *wav_len_out = total;
    return wav;
}

int mdec_mp3_to_wav(const uint8_t *data, size_t len,
                    uint8_t **wav_out, uint32_t *wav_len_out,
                    int *rate_out, int *ch_out, uint32_t *dur_ms_out) {
    if (wav_out) *wav_out = NULL;
    if (wav_len_out) *wav_len_out = 0;
    if (!data || len < 16) return -1;

    mp3dec_t *dec = (mp3dec_t *)calloc(1, sizeof(mp3dec_t));
    int16_t *frame_pcm = (int16_t *)malloc(MINIMP3_MAX_SAMPLES_PER_FRAME * sizeof(int16_t));
    if (!dec || !frame_pcm) { free(dec); free(frame_pcm); return -2; }
    mp3dec_init(dec);

    /* Ограничение до ~16 MiB PCM (~90 сек стерео 44.1 кГц), чтобы не переполнить kheap */
    size_t cap = 65536;
    size_t count = 0;
    int16_t *pcm = (int16_t *)malloc(cap * sizeof(int16_t));
    if (!pcm) { free(dec); free(frame_pcm); return -2; }

    int hz = 0, ch = 0;
    size_t pos = 0;
    while (pos < len) {
        mp3dec_frame_info_t info;
        memset(&info, 0, sizeof info);
        int samples = mp3dec_decode_frame(dec, data + pos, (int)(len - pos), frame_pcm, &info);
        if (info.frame_bytes <= 0) break;
        pos += (size_t)info.frame_bytes;
        if (samples > 0 && info.channels > 0 && info.hz > 0) {
            if (!hz) { hz = info.hz; ch = info.channels; }
            size_t add = (size_t)samples * (size_t)info.channels;
            if (count + add > 8u * 1024u * 1024u) break;
            if (count + add > cap) {
                size_t nc = cap * 2;
                while (nc < count + add) nc *= 2;
                int16_t *np = (int16_t *)realloc(pcm, nc * sizeof(int16_t));
                if (!np) break;
                pcm = np; cap = nc;
            }
            memcpy(pcm + count, frame_pcm, add * sizeof(int16_t));
            count += add;
        }
    }
    free(dec);
    free(frame_pcm);

    if (count == 0 || hz <= 0 || ch <= 0) {
        free(pcm);
        return -3;
    }

    uint32_t wlen = 0;
    uint8_t *wav = mdec_pack_wav16(pcm, (uint32_t)count, hz, ch, &wlen);
    free(pcm);
    if (!wav) return -4;

    if (wav_out) *wav_out = wav;
    if (wav_len_out) *wav_len_out = wlen;
    if (rate_out) *rate_out = hz;
    if (ch_out) *ch_out = ch;
    if (dur_ms_out) {
        uint64_t frames = (uint64_t)count / (uint64_t)ch;
        *dur_ms_out = (uint32_t)(frames * 1000ULL / (uint64_t)hz);
    }
    return 0;
}

int mdec_ogg_to_wav(const uint8_t *data, size_t len,
                    uint8_t **wav_out, uint32_t *wav_len_out,
                    int *rate_out, int *ch_out, uint32_t *dur_ms_out) {
    if (wav_out) *wav_out = NULL;
    if (wav_len_out) *wav_len_out = 0;
    if (!data || len < 32) return -1;

    int channels = 0, sample_rate = 0;
    short *pcm = NULL;
    int frames = stb_vorbis_decode_memory(data, (int)len, &channels, &sample_rate, &pcm);
    if (frames <= 0 || !pcm || channels <= 0 || sample_rate <= 0) {
        if (pcm) free(pcm);
        return -2;
    }
    uint32_t total_samples = (uint32_t)frames * (uint32_t)channels;
    uint32_t wlen = 0;
    uint8_t *wav = mdec_pack_wav16(pcm, total_samples, sample_rate, channels, &wlen);
    free(pcm);
    if (!wav) return -3;

    if (wav_out) *wav_out = wav;
    if (wav_len_out) *wav_len_out = wlen;
    if (rate_out) *rate_out = sample_rate;
    if (ch_out) *ch_out = channels;
    if (dur_ms_out) *dur_ms_out = (uint32_t)((uint64_t)frames * 1000ULL / (uint64_t)sample_rate);
    return 0;
}

struct mdec_mpg {
    plm_t *plm;
    const uint8_t *raw;
    size_t raw_len;
    int w, h;
};

static inline uint8_t cl8(int v) { return (uint8_t)(v < 0 ? 0 : (v > 255 ? 255 : v)); }

struct mdec_mpg *mdec_mpg_open(const uint8_t *data, size_t len,
                               int *w_out, int *h_out, int *fps_x100_out,
                               uint32_t *dur_ms_out,
                               uint8_t **audio_wav_out, uint32_t *audio_wav_len) {
    if (audio_wav_out) *audio_wav_out = NULL;
    if (audio_wav_len) *audio_wav_len = 0;
    if (!data || len < 64) return NULL;

    plm_t *plm = plm_create_with_memory((uint8_t *)data, len, 0);
    if (!plm) return NULL;
    if (!plm_probe(plm, len < 65536 ? len : 65536)) {
        plm_destroy(plm);
        return NULL;
    }

    int w = plm_get_width(plm);
    int h = plm_get_height(plm);
    double fps = plm_get_framerate(plm);
    if (fps < 1.0 || fps > 120.0) fps = 25.0;
    double dur = plm_get_duration(plm);
    if (w <= 0 || h <= 0 || w > 1920 || h > 1080) {
        plm_destroy(plm);
        return NULL;
    }

    /* Извлекаем встроенную MP2-аудиодорожку (если есть) в отдельный 16-бит WAV буфер */
    if (audio_wav_out && plm_get_num_audio_streams(plm) > 0) {
        plm_t *aplm = plm_create_with_memory((uint8_t *)data, len, 0);
        if (aplm) {
            plm_set_video_enabled(aplm, 0);
            plm_set_audio_enabled(aplm, 1);
            int srate = plm_get_samplerate(aplm);
            if (srate > 0) {
                size_t cap = 65536, cnt = 0;
                int16_t *pcm = (int16_t *)malloc(cap * sizeof(int16_t));
                if (pcm) {
                    plm_samples_t *s;
                    while ((s = plm_decode_audio(aplm)) != NULL) {
                        size_t n = (size_t)s->count * 2u; /* pl_mpeg возвращает интерливированный стерео float */
                        if (cnt + n > 6u * 1024u * 1024u) break;
                        if (cnt + n > cap) {
                            size_t nc = cap * 2;
                            while (nc < cnt + n) nc *= 2;
                            int16_t *np = (int16_t *)realloc(pcm, nc * sizeof(int16_t));
                            if (!np) break;
                            pcm = np; cap = nc;
                        }
                        for (size_t i = 0; i < n; i++) {
                            float v = s->interleaved[i];
                            if (v > 1.0f) v = 1.0f;
                            if (v < -1.0f) v = -1.0f;
                            pcm[cnt + i] = (int16_t)(v * 32767.0f);
                        }
                        cnt += n;
                    }
                    if (cnt > 0) {
                        uint32_t wl = 0;
                        uint8_t *wav = mdec_pack_wav16(pcm, (uint32_t)cnt, srate, 2, &wl);
                        if (wav) { *audio_wav_out = wav; if (audio_wav_len) *audio_wav_len = wl; }
                    }
                    free(pcm);
                }
            }
            plm_destroy(aplm);
        }
    }

    plm_set_audio_enabled(plm, 0);
    plm_set_video_enabled(plm, 1);
    plm_set_loop(plm, 0);

    struct mdec_mpg *m = (struct mdec_mpg *)calloc(1, sizeof(struct mdec_mpg));
    if (!m) { plm_destroy(plm); return NULL; }
    m->plm = plm;
    m->raw = data;
    m->raw_len = len;
    m->w = w;
    m->h = h;

    if (w_out) *w_out = w;
    if (h_out) *h_out = h;
    if (fps_x100_out) *fps_x100_out = (int)(fps * 100.0 + 0.5);
    if (dur_ms_out) *dur_ms_out = (dur > 0.0) ? (uint32_t)(dur * 1000.0) : 0u;
    return m;
}

int mdec_mpg_next_frame(struct mdec_mpg *m, uint32_t *argb_out) {
    if (!m || !m->plm || !argb_out) return 0;
    plm_frame_t *f = plm_decode_video(m->plm);
    if (!f) return 0;
    int w = (int)f->width, h = (int)f->height;
    int yw = (int)f->y.width, cw = (int)f->cb.width;
    const uint8_t *py = f->y.data, *pcb = f->cb.data, *pcr = f->cr.data;
    for (int y = 0; y < h; y++) {
        const uint8_t *yr = py + y * yw;
        const uint8_t *cbr = pcb + (y >> 1) * cw;
        const uint8_t *crr = pcr + (y >> 1) * cw;
        uint32_t *dst = argb_out + y * w;
        for (int x = 0; x < w; x++) {
            int Y = (int)yr[x] - 16;
            int U = (int)cbr[x >> 1] - 128;
            int V = (int)crr[x >> 1] - 128;
            int c = 298 * Y;
            int r = (c + 409 * V + 128) >> 8;
            int g = (c - 100 * U - 208 * V + 128) >> 8;
            int b = (c + 516 * U + 128) >> 8;
            dst[x] = 0xFF000000U | ((uint32_t)cl8(r) << 16) | ((uint32_t)cl8(g) << 8) | (uint32_t)cl8(b);
        }
    }
    return 1;
}

void mdec_mpg_rewind(struct mdec_mpg *m) {
    if (m && m->plm) plm_rewind(m->plm);
}

void mdec_mpg_close(struct mdec_mpg *m) {
    if (!m) return;
    if (m->plm) plm_destroy(m->plm);
    free(m);
}
