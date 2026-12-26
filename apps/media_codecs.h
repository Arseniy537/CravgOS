/* apps/media_codecs.h - единый C-интерфейс декодеров MP3 (minimp3), OGG Vorbis (stb_vorbis)
 * и MPEG-1 Video + MP2 Audio (pl_mpeg) для CravgOS 0.13.0. */
#ifndef CRAVG_MEDIA_CODECS_H
#define CRAVG_MEDIA_CODECS_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Упаковывает 16-бит PCM в стандартный 44-байтный WAV буфер (освобождается через free()). */
uint8_t *mdec_pack_wav16(const int16_t *pcm, uint32_t total_samples, int sample_rate, int channels, uint32_t *wav_len_out);

/* Декодирует MP3 в 16-бит WAV буфер. Возвращает 0 при успехе. */
int mdec_mp3_to_wav(const uint8_t *data, size_t len,
                    uint8_t **wav_out, uint32_t *wav_len_out,
                    int *rate_out, int *ch_out, uint32_t *dur_ms_out);

/* Декодирует OGG Vorbis в 16-бит WAV буфер. Возвращает 0 при успехе. */
int mdec_ogg_to_wav(const uint8_t *data, size_t len,
                    uint8_t **wav_out, uint32_t *wav_len_out,
                    int *rate_out, int *ch_out, uint32_t *dur_ms_out);

/* MPEG-1 Video + MP2 Audio */
struct mdec_mpg;
struct mdec_mpg *mdec_mpg_open(const uint8_t *data, size_t len,
                               int *w_out, int *h_out, int *fps_x100_out,
                               uint32_t *dur_ms_out,
                               uint8_t **audio_wav_out, uint32_t *audio_wav_len);
int  mdec_mpg_next_frame(struct mdec_mpg *m, uint32_t *argb_out);
void mdec_mpg_rewind(struct mdec_mpg *m);
void mdec_mpg_close(struct mdec_mpg *m);

#ifdef __cplusplus
}
#endif

#endif
