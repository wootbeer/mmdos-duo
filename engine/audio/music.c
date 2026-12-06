/* music.c - custom music: the player's own tracks for each screen of the games (off by default,
 * view-only: the games never see it).
 *
 * The engine tells us each display frame which screen is shown, as a list of keys from the most
 * particular to the broadest (eng_music_context; engine/context.c makes them, e.g.
 * "mm3.stage.sewer.boss", "stage.sewer.boss", "mm3.boss", "boss", "mm3.stage.sewer", ...). The
 * first key the [music] section of the ini maps decides: a track (looped, from its loop point),
 * "none" (silence) or "keep" (what plays, plays on). A key mapped to nothing found is silence
 * too, except where the context says "keep" by itself (pause, weapon menu: engine/context.c).
 * A change has to hold for a few frames (no flapping on screens that pass in a moment); then
 * the old track fades out while the new one fades in. The tracks are streamed from their files
 * (decode.c) and resampled to the output rate.
 */
#include "audio_int.h"
#include "decode.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#define MUS_SETTLE 6                    /* display frames a new choice must hold */
#define MUS_MAP_MAX 256

typedef struct {
    char key[64];
    char file[256];                     /* "" with none or keep */
    int what;                           /* MAP_FILE, MAP_NONE, MAP_KEEP */
    double loop_start, loop_end;        /* seconds; loop_end 0: the end of the file */
} MusMap;
enum { MAP_FILE, MAP_NONE, MAP_KEEP };

static MusMap mus_map[MUS_MAP_MAX];
static int mus_nmap;
static char mus_dir[1024];

/* a track playing */
typedef struct {
    MusDecoder *dec;
    const MusMap *map;
    int rate;
    long long src_pos;                  /* frames read from the file since its start */
    long long loop_from, loop_to;       /* frames; loop_to 0: the end */
    float buf[2 * 4098];                /* decoded frames; buf_n of them; pos the fraction into them */
    int buf_n;
    double pos, step;
    float gain, target, fade_step;      /* the fade: gain moves to target by fade_step a sample */
    int ended;                          /* the file ran out and could not loop */
} MusVoice;

static MusVoice mus_voices[2];          /* the track playing, and one fading out */
static const MusMap *mus_want;          /* the choice the context last made (NULL: silence) */
static const MusMap *mus_pending;
static int mus_pending_n;
static int mus_have_choice;

void eng_music_folder(const char *dir) { snprintf(mus_dir, sizeof mus_dir, "%s", dir ? dir : ""); }

void eng_music_clear_map(void) { mus_nmap = 0; }

static MusMap *map_find(const char *key)
{
    for (int i = 0; i < mus_nmap; i++)
        if (!strcmp(mus_map[i].key, key)) return &mus_map[i];
    return NULL;
}

static void lower_copy(char *d, size_t n, const char *s)
{
    size_t i = 0;
    for (; s[i] && i + 1 < n; i++) d[i] = (char)(s[i] >= 'A' && s[i] <= 'Z' ? s[i] + 32 : s[i]);
    d[i] = 0;
}

/* "12.5" or "12.5-95" into the map's loop */
static void map_loop(MusMap *m, const char *v)
{
    char *end;
    m->loop_start = strtod(v, &end);
    m->loop_end = 0;
    if (*end == '-' ) m->loop_end = strtod(end + 1, NULL);
    if (m->loop_start < 0) m->loop_start = 0;
    if (m->loop_end <= m->loop_start) m->loop_end = 0;
}

int eng_music_map(const char *key_in, const char *value)
{
    char key[64];
    lower_copy(key, sizeof key, key_in);
    size_t kl = strlen(key);
    int is_loop = kl > 5 && !strcmp(key + kl - 5, ".loop");
    if (is_loop) key[kl - 5] = 0;
    if (!key[0]) return 0;
    MusMap *m = map_find(key);
    if (!m) {
        if (mus_nmap == MUS_MAP_MAX) return 0;
        m = &mus_map[mus_nmap++];
        memset(m, 0, sizeof *m);
        snprintf(m->key, sizeof m->key, "%s", key);
        m->what = MAP_NONE;
    }
    if (is_loop) { map_loop(m, value); return 1; }
    char v[256];
    snprintf(v, sizeof v, "%s", value);
    char *at = strrchr(v, '@');
    if (at) { *at = 0; map_loop(m, at + 1); }
    if (!v[0] || !strcmp(v, "none") || !strcmp(v, "off") || !strcmp(v, "-")) m->what = MAP_NONE;
    else if (!strcmp(v, "keep")) m->what = MAP_KEEP;
    else { m->what = MAP_FILE; snprintf(m->file, sizeof m->file, "%s", v); }
    return 1;
}

/* ---------------- tracks ---------------- */
static void voice_stop(MusVoice *v)
{
    if (v->dec) mdec_close(v->dec);
    memset(v, 0, sizeof *v);
}

static int voice_start(MusVoice *v, const MusMap *m)
{
    char path[1400];
    if (m->file[0] == '/' || (m->file[0] && m->file[1] == ':') || !mus_dir[0]) snprintf(path, sizeof path, "%s", m->file);
    else snprintf(path, sizeof path, "%s/%s", mus_dir, m->file);
    MusDecoder *d = mdec_open(path);
    if (!d) { fprintf(stderr, "music: cannot play %s\n", path); return 0; }
    voice_stop(v);
    v->dec = d;
    v->map = m;
    v->rate = mdec_rate(d);
    v->step = (double)v->rate / AUD_RATE;
    v->loop_from = (long long)(m->loop_start * v->rate);
    v->loop_to = (long long)(m->loop_end * v->rate);
    long long len = mdec_frames(d);
    if (len && v->loop_from >= len) v->loop_from = 0;
    if (len && v->loop_to > len) v->loop_to = 0;
    return 1;
}

/* more frames from the file into buf (after what is kept), looping at the end */
static void voice_fill(MusVoice *v)
{
    while (v->buf_n < 4096 && !v->ended) {
        int want = 4096 - v->buf_n;
        if (v->loop_to && v->src_pos + want > v->loop_to) want = (int)(v->loop_to - v->src_pos);
        int got = want > 0 ? mdec_read(v->dec, v->buf + 2 * v->buf_n, want) : 0;
        v->buf_n += got;
        v->src_pos += got;
        if (got > 0 && got == want && !(v->loop_to && v->src_pos >= v->loop_to)) continue;
        if (got > 0) continue;          /* a short read: try again, an end gives 0 */
        /* the end (or the loop's end): back to the loop point */
        if (v->src_pos == 0 || !mdec_seek(v->dec, v->loop_from)) { v->ended = 1; break; }
        if (v->src_pos == v->loop_from) { v->ended = 1; break; }  /* nothing between */
        v->src_pos = v->loop_from;
    }
}

/* n frames of this voice added to out */
static void voice_render(MusVoice *v, float *out, int n)
{
    for (int k = 0; k < n; k++) {
        if ((int)v->pos + 1 >= v->buf_n) {
            /* keep the last frame (for the interpolation), then refill */
            int keep = (int)v->pos < v->buf_n ? v->buf_n - (int)v->pos : 0;
            if (keep) memmove(v->buf, v->buf + 2 * (int)v->pos, sizeof(float) * 2 * (size_t)keep);
            v->pos -= (int)v->pos;
            v->buf_n = keep;
            voice_fill(v);
            if ((int)v->pos + 1 >= v->buf_n) { v->ended = 1; v->target = v->gain = 0; return; }
        }
        int i = (int)v->pos;
        float f = (float)(v->pos - i);
        const float *a = v->buf + 2 * i;
        if (v->gain != v->target) {
            v->gain += v->fade_step;
            if ((v->fade_step > 0 && v->gain > v->target) || (v->fade_step < 0 && v->gain < v->target)) v->gain = v->target;
        }
        out[k * 2] += (a[0] + (a[2] - a[0]) * f) * v->gain;
        out[k * 2 + 1] += (a[1] + (a[3] - a[1]) * f) * v->gain;
        v->pos += v->step;
    }
}

static void voice_fade(MusVoice *v, float target)
{
    int ms = aud_cfg.music_fade_ms;
    v->target = target;
    if (ms <= 0) { v->gain = target; v->fade_step = 0; return; }
    v->fade_step = (target - v->gain) / (ms * (AUD_RATE / 1000.0f));
    if (v->fade_step == 0) v->gain = target;
}

/* what plays to the choice m (NULL: silence) */
static void mus_switch(const MusMap *m)
{
    MusVoice *cur = &mus_voices[0], *old = &mus_voices[1];
    if (cur->dec && m && cur->map && !strcmp(cur->map->file, m->file)) { voice_fade(cur, 1); return; }
    if (!m && !cur->dec) return;
    /* the current one fades out (taking the place of one still fading) */
    if (cur->dec) {
        voice_stop(old);
        *old = *cur;
        memset(cur, 0, sizeof *cur);
        voice_fade(old, 0);
    }
    if (!m) return;
    if (old->dec && old->map && !strcmp(old->map->file, m->file)) {     /* it comes back */
        *cur = *old;
        memset(old, 0, sizeof *old);
        voice_fade(cur, 1);
        return;
    }
    if (voice_start(cur, m)) { cur->gain = 0; voice_fade(cur, 1); }
}

void eng_music_context(const char *const *keys)
{
    const MusMap *choice = NULL;
    int keep = 0, found = 0;
    for (int i = 0; keys && keys[i]; i++) {
        if (!strcmp(keys[i], "keep")) { keep = 1; break; }     /* the context's own "keep" */
        const MusMap *m = map_find(keys[i]);
        if (!m) continue;
        found = 1;
        if (m->what == MAP_KEEP) keep = 1;
        else if (m->what == MAP_FILE) choice = m;
        break;
    }
    (void)found;
    if (keep) { mus_pending_n = 0; return; }
    if (mus_have_choice && choice == mus_want) { mus_pending_n = 0; return; }
    if (choice != mus_pending || !mus_pending_n) { mus_pending = choice; mus_pending_n = 1; return; }
    if (++mus_pending_n < MUS_SETTLE) return;
    mus_want = choice;
    mus_have_choice = 1;
    mus_pending_n = 0;
    if (aud_cfg.music) mus_switch(mus_want);
}

int eng_music_playing(void)
{
    return aud_cfg.music && mus_voices[0].dec && !mus_voices[0].ended;
}

const char *eng_music_now(void)
{
    return mus_voices[0].dec && mus_voices[0].map ? mus_voices[0].map->file : "";
}

void mus_reset(void)
{
    voice_stop(&mus_voices[0]);
    voice_stop(&mus_voices[1]);
    mus_want = mus_pending = NULL;
    mus_pending_n = 0;
    mus_have_choice = 0;
}

int mus_render(float *out, int n)
{
    static int was_on;
    if (!aud_cfg.music) {
        if (was_on) { voice_stop(&mus_voices[0]); voice_stop(&mus_voices[1]); }
        was_on = 0;
        return 0;
    }
    if (!was_on) { was_on = 1; if (mus_have_choice) mus_switch(mus_want); }
    int any = 0;
    static float tmp[ENG_AUDIO_MAX_FRAMES * 2];
    if (n > ENG_AUDIO_MAX_FRAMES) n = ENG_AUDIO_MAX_FRAMES;
    memset(tmp, 0, sizeof(float) * 2 * (size_t)n);
    for (int i = 0; i < 2; i++) {
        MusVoice *v = &mus_voices[i];
        if (!v->dec) continue;
        voice_render(v, tmp, n);
        any = 1;
        if (v->ended || (v->target == 0 && v->gain == 0)) voice_stop(v);
    }
    if (!any) return 0;
    float g = (aud_cfg.music_volume < 0 ? 0 : aud_cfg.music_volume > 100 ? 100 : aud_cfg.music_volume) / 100.0f * 0.5f;
    for (int k = 0; k < 2 * n; k++) out[k] += tmp[k] * g;
    return 1;
}
