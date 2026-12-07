/* mixer.c - puts the sound together: the speaker's square (speaker.c) through the options
 * (effects.c), the custom music (music.c) added after them, ducked under the effects if asked,
 * then the soft limiter, to 16 bits. With the music off nothing is added: the output is the
 * speaker's alone, as before the engine. */
#include "audio_int.h"
#include <string.h>
#include <math.h>

EngAudioSettings aud_cfg = {
    10, 0, 0, 0, ENG_REVERB_OFF, 0, 1, { 100, 100, 100, 100, 100, 100 },
    0, 70, 100, 0, 1000,
    0, 1, 0, { ENG_INST_PULSE25, ENG_INST_SQUARE, ENG_INST_SQUARE, ENG_INST_TRIANGLE, ENG_INST_PULSE12, ENG_INST_SOFT }, 0, 0,
};

const char *const eng_kind_names[ENG_KINDS] = { "Shots", "Hits", "Blasts", "Items", "Menus", "Other" };
const char *const eng_kind_keys[ENG_KINDS] = { "shots", "hits", "blasts", "items", "menus", "other" };

void eng_audio_configure(const EngAudioSettings *s) { aud_cfg = *s; }
const EngAudioSettings *eng_audio_settings(void) { return &aud_cfg; }

void eng_audio_reset(double now_us)
{
    spk_reset(now_us);
    seq_reset();
    fx_setup();
    mus_reset();
}

static float mix_duck = 1;              /* the music's level under the effects, 0..1 */

int eng_audio_render(double now_us, int16_t *out, int max)
{
    static float music[ENG_AUDIO_MAX_FRAMES * 2];
    if (!fx_ready) fx_setup();
    fx_reverb_check();
    long long first, upto;
    spk_advance(now_us, &first, &upto);
    int n = (int)(upto - first);
    if (n > max) n = max;               /* (max is at least the ring: never) */
    int with_music = 0;
    if (n > 0) {
        memset(music, 0, sizeof(float) * 2 * (size_t)n);
        with_music = mus_render(music, n);
    }
    /* the Enhanced path: the voices in place of the speaker (whose wave is still made, and
       left unused); the voices' events are applied either way */
    int enhanced = aud_cfg.enhanced;
    if (!enhanced && n > 0) voices_skip(upto - 1);
    /* ducking: down to music_duck percent within 10 ms of an effect, back up over 300 ms */
    float duck_to = (aud_cfg.music_duck < 0 ? 0 : aud_cfg.music_duck > 100 ? 100 : aud_cfg.music_duck) / 100.0f;
    const float att = 1 - expf(-1.0f / (0.010f * AUD_RATE)), rel = 1 - expf(-1.0f / (0.300f * AUD_RATE));
    for (int k = 0; k < n; k++) {
        float wave, note, l, r;
        spk_take(first + k, &wave, &note);
        if (enhanced) {
            float vl, vr;
            int active;
            voices_take(first + k, &vl, &vr, &active);
            fx_run_stereo(vl, vr, &l, &r);
            note = (float)active;
        } else fx_run(wave, note, &l, &r);
        if (with_music) {
            float want = note > 0 ? duck_to : 1;
            mix_duck += (want - mix_duck) * (want < mix_duck ? att : rel);
            l += music[k * 2] * mix_duck;
            r += music[k * 2 + 1] * mix_duck;
        }
        l = fx_limit(l);
        r = fx_limit(r);
        out[k * 2] = (int16_t)lrintf(l * 32767);
        out[k * 2 + 1] = (int16_t)lrintf(r * 32767);
    }
    return n < 0 ? 0 : n;
}

/* everything the sound keeps from one frame to the next but the music (a track plays on, or
   starts as the screen says), for save states (engine/state.c) */
static const GameVar aud_mix_vars[] = { { &mix_duck, sizeof mix_duck }, { 0, 0 } };
const GameVar *const eng_audio_vars[] = { aud_spk_vars, aud_fx_vars, aud_seq_vars, aud_voice_vars, aud_mix_vars, NULL };
