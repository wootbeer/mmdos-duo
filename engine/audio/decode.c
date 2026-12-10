/* decode.c - reading music files for music.c: OGG Vorbis (stb_vorbis), MP3 (dr_mp3), FLAC
 * (dr_flac) and WAV (dr_wav), single-file decoders in vendor/ (public domain, or MIT /
 * MIT-0: licenses/stb_vorbis-LICENSE.txt, licenses/dr_libs-LICENSE.txt). Streamed from the file:
 * a few thousand frames at a time, always as stereo floats. */
#include "../osfile.h"
#include "decode.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wunused-value"
#pragma GCC diagnostic ignored "-Wpragmas"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#endif
#define STB_VORBIS_NO_PUSHDATA_API
#include "vendor/stb_vorbis.c"
#undef L
#undef C
#undef R
#define DR_MP3_IMPLEMENTATION
#include "vendor/dr_mp3.h"
#define DR_FLAC_IMPLEMENTATION
#include "vendor/dr_flac.h"
#define DR_WAV_IMPLEMENTATION
#include "vendor/dr_wav.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

enum { MDEC_OGG, MDEC_MP3, MDEC_FLAC, MDEC_WAV };

struct MusDecoder {
    int kind, rate, channels;
    long long frames;                   /* the length, 0 if not known */
    stb_vorbis *ogg;
    drmp3 mp3;
    drflac *flac;
    drwav wav;
    float tmp[4096 * 8];                /* frames in the file's channels, before going to stereo */
};

static int mdec_kind(const char *path)
{
    /* by the first bytes, else by the name */
    FILE *f = eng_fopen(path, "rb");
    unsigned char h[12] = { 0 };
    if (!f) return -1;
    size_t n = fread(h, 1, sizeof h, f);
    fclose(f);
    if (n >= 4 && !memcmp(h, "OggS", 4)) return MDEC_OGG;
    if (n >= 4 && !memcmp(h, "fLaC", 4)) return MDEC_FLAC;
    if (n >= 12 && (!memcmp(h, "RIFF", 4) || !memcmp(h, "RIFX", 4) || !memcmp(h, "RF64", 4)) && !memcmp(h + 8, "WAVE", 4)) return MDEC_WAV;
    if (n >= 3 && !memcmp(h, "ID3", 3)) return MDEC_MP3;
    if (n >= 2 && h[0] == 0xFF && (h[1] & 0xE0) == 0xE0) return MDEC_MP3;
    const char *dot = strrchr(path, '.');
    char ext[8] = "";
    for (int i = 0; dot && dot[i + 1] && i < 7; i++) { ext[i] = (char)tolower((unsigned char)dot[i + 1]); ext[i + 1] = 0; }
    if (!strcmp(ext, "ogg") || !strcmp(ext, "oga")) return MDEC_OGG;
    if (!strcmp(ext, "flac")) return MDEC_FLAC;
    if (!strcmp(ext, "wav")) return MDEC_WAV;
    if (!strcmp(ext, "mp3")) return MDEC_MP3;
    return -1;
}

MusDecoder *mdec_open(const char *path)
{
    int kind = mdec_kind(path);
    if (kind < 0) return NULL;
#ifdef _WIN32
    /* the decoders open the file themselves: in Windows' wide characters, so UTF-8 folder
       names (a user folder with letters outside the system's code page) work there too */
    wchar_t wpath[1024];
    if (!eng_wide(path, wpath, 1024)) return NULL;
#define MDEC_FILE wpath
#define MDEC_W(f) f##_w
#else
#define MDEC_FILE path
#define MDEC_W(f) f
#endif
    MusDecoder *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->kind = kind;
    int ok = 0;
    switch (kind) {
    case MDEC_OGG: {
        int err = 0;
        FILE *f = eng_fopen(path, "rb");
        d->ogg = f ? stb_vorbis_open_file(f, 1, &err, NULL) : NULL;
        if (!d->ogg) break;
        stb_vorbis_info i = stb_vorbis_get_info(d->ogg);
        d->rate = (int)i.sample_rate;
        d->channels = 2;                /* stb_vorbis makes stereo of it */
        d->frames = stb_vorbis_stream_length_in_samples(d->ogg);
        ok = 1;
        break; }
    case MDEC_MP3:
        if (!MDEC_W(drmp3_init_file)(&d->mp3, MDEC_FILE, NULL)) break;
        d->rate = (int)d->mp3.sampleRate;
        d->channels = (int)d->mp3.channels;
        d->frames = 0;                  /* (counting them would read the whole file) */
        ok = 1;
        break;
    case MDEC_FLAC:
        d->flac = MDEC_W(drflac_open_file)(MDEC_FILE, NULL);
        if (!d->flac) break;
        d->rate = (int)d->flac->sampleRate;
        d->channels = d->flac->channels;
        d->frames = (long long)d->flac->totalPCMFrameCount;
        ok = 1;
        break;
    case MDEC_WAV:
        if (!MDEC_W(drwav_init_file)(&d->wav, MDEC_FILE, NULL)) break;
        d->rate = (int)d->wav.sampleRate;
        d->channels = d->wav.channels;
        d->frames = (long long)d->wav.totalPCMFrameCount;
        ok = 1;
        break;
    }
    if (!ok || d->rate <= 0 || d->channels <= 0 || d->channels > 8) { mdec_close(d); return NULL; }
    return d;
}

int mdec_rate(const MusDecoder *d) { return d->rate; }
long long mdec_frames(const MusDecoder *d) { return d->frames; }

int mdec_read(MusDecoder *d, float *out, int n)
{
    if (n > 4096) n = 4096;
    if (d->kind == MDEC_OGG) return stb_vorbis_get_samples_float_interleaved(d->ogg, 2, out, n * 2);
    long long got = 0;
    float *src = d->channels == 2 ? out : d->tmp;
    if (d->kind == MDEC_MP3) got = (long long)drmp3_read_pcm_frames_f32(&d->mp3, (drmp3_uint64)n, src);
    else if (d->kind == MDEC_FLAC) got = (long long)drflac_read_pcm_frames_f32(d->flac, (drflac_uint64)n, src);
    else got = (long long)drwav_read_pcm_frames_f32(&d->wav, (drwav_uint64)n, src);
    if (d->channels != 2)
        for (long long i = 0; i < got; i++) {
            const float *s = d->tmp + i * d->channels;
            out[i * 2] = s[0];
            out[i * 2 + 1] = d->channels == 1 ? s[0] : s[1];
        }
    return (int)got;
}

int mdec_seek(MusDecoder *d, long long frame)
{
    if (frame < 0) frame = 0;
    switch (d->kind) {
    case MDEC_OGG: return stb_vorbis_seek(d->ogg, (unsigned)frame);
    case MDEC_MP3: return drmp3_seek_to_pcm_frame(&d->mp3, (drmp3_uint64)frame);
    case MDEC_FLAC: return drflac_seek_to_pcm_frame(d->flac, (drflac_uint64)frame);
    default: return drwav_seek_to_pcm_frame(&d->wav, (drwav_uint64)frame);
    }
}

void mdec_close(MusDecoder *d)
{
    if (!d) return;
    if (d->ogg) stb_vorbis_close(d->ogg);
    if (d->kind == MDEC_MP3 && d->rate) drmp3_uninit(&d->mp3);
    if (d->flac) drflac_close(d->flac);
    if (d->kind == MDEC_WAV && d->rate) drwav_uninit(&d->wav);
    free(d);
}
