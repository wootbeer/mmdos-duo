/* wav_out.c - the sound to a WAV file (16-bit stereo at ENG_AUDIO_RATE), for tests (--wav) */
#include "../osfile.h"
#include "audio.h"
#include <string.h>

static void wav_header(FILE *f, long bytes)
{
    uint8_t h[44];
    uint32_t v;
    memcpy(h, "RIFF", 4); v = (uint32_t)(36 + bytes); memcpy(h + 4, &v, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    v = 16; memcpy(h + 16, &v, 4);
    uint16_t fmt = 1, ch = 2, bits = 16, align = 4;
    memcpy(h + 20, &fmt, 2); memcpy(h + 22, &ch, 2);
    v = ENG_AUDIO_RATE; memcpy(h + 24, &v, 4);
    v = ENG_AUDIO_RATE * 4; memcpy(h + 28, &v, 4);
    memcpy(h + 32, &align, 2); memcpy(h + 34, &bits, 2);
    memcpy(h + 36, "data", 4); v = (uint32_t)bytes; memcpy(h + 40, &v, 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
}

int eng_wav_open(EngWav *w, const char *path)
{
    w->f = eng_fopen(path, "wb");
    w->bytes = 0;
    if (!w->f) { perror(path); return 0; }
    wav_header(w->f, 0);                /* little-endian hosts; filled in at the end */
    return 1;
}

void eng_wav_write(EngWav *w, const int16_t *frames, int n)
{
    if (!w->f || n <= 0) return;
    fwrite(frames, 4, (size_t)n, w->f);
    w->bytes += n * 4L;
}

void eng_wav_close(EngWav *w)
{
    if (!w->f) return;
    wav_header(w->f, w->bytes);
    fclose(w->f);
    w->f = NULL;
}
