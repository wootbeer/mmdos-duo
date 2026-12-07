/* effects.c - the sound options, each off by default:
 *   Soft tone     two one-pole low passes that follow the note (1.5 times its frequency): the
 *                 square rounds toward a warmer, rounder wave
 *   Speaker       a gentle 12 dB/octave low pass at 5 kHz, like a small speaker cone
 *   Bass boost    a low shelf, +8 dB below about 180 Hz
 *   Stereo        two slowly moving delays (chorus) on the left and right: width
 *   Reverb        Freeverb's design (8 combs and 4 allpasses a side), Low, Medium or High
 * and the volume. A soft limiter (applied by the mixer, after the music is added) keeps the
 * loudest settings from clipping.
 */
#include "audio_int.h"
#include <string.h>
#include <math.h>

typedef struct { float b0, b1, b2, a1, a2, x1, x2, y1, y2; } AudBiquad;

static float biquad_run(AudBiquad *q, float x)
{
    float y = q->b0 * x + q->b1 * q->x1 + q->b2 * q->x2 - q->a1 * q->y1 - q->a2 * q->y2;
    q->x2 = q->x1; q->x1 = x;
    q->y2 = q->y1; q->y1 = y;
    return y;
}

/* RBJ cookbook: 0 low pass, 1 high pass, 2 low shelf (gain in dB) */
static void biquad_set(AudBiquad *q, int kind, double f, double qv, double db)
{
    double w = 2 * AUD_PI * f / AUD_RATE, cw = cos(w), sw = sin(w), alpha = sw / (2 * qv);
    double b0, b1, b2, a0, a1, a2;
    if (kind == 0) { b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; }
    else if (kind == 1) { b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = b0; a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha; }
    else {
        double A = pow(10, db / 40), sa = 2 * sqrt(A) * alpha;
        b0 = A * ((A + 1) - (A - 1) * cw + sa);
        b1 = 2 * A * ((A - 1) - (A + 1) * cw);
        b2 = A * ((A + 1) - (A - 1) * cw - sa);
        a0 = (A + 1) + (A - 1) * cw + sa;
        a1 = -2 * ((A - 1) + (A + 1) * cw);
        a2 = (A + 1) + (A - 1) * cw - sa;
    }
    memset(q, 0, sizeof *q);
    q->b0 = (float)(b0 / a0); q->b1 = (float)(b1 / a0); q->b2 = (float)(b2 / a0);
    q->a1 = (float)(a1 / a0); q->a2 = (float)(a2 / a0);
}

static AudBiquad fx_spk_lp, fx_bass, fx_spk_lp_r, fx_bass_r;     /* (_r: the right side of a stereo input) */
static float fx_soft1, fx_soft2, fx_soft_a;

/* Stereo: a chorus line */
#define CHORUS_LEN 2048
static float fx_chorus[CHORUS_LEN];
static int fx_chorus_pos;
static double fx_lfo;

static float chorus_tap(double delay)
{
    double p = fx_chorus_pos - delay;
    while (p < 0) p += CHORUS_LEN;
    int i = (int)p;
    float f = (float)(p - i);
    return fx_chorus[i % CHORUS_LEN] * (1 - f) + fx_chorus[(i + 1) % CHORUS_LEN] * f;
}

/* Reverb: Freeverb (Jezar at Dreampoint, public domain), its tunings at 44.1 kHz */
typedef struct { float buf[1700]; int size, pos; float store; } AudComb;
typedef struct { float buf[600]; int size, pos; } AudAllpass;
static AudComb fx_combs[2][8];
static AudAllpass fx_allpasses[2][4];
static float fx_rev_hx, fx_rev_hy, fx_rev_hy2, fx_rev_hx2;

static void reverb_clear(void)
{
    static const int comb_sizes[8] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
    static const int ap_sizes[4] = { 556, 441, 341, 225 };
    for (int c = 0; c < 2; c++) {
        for (int i = 0; i < 8; i++) {
            memset(&fx_combs[c][i], 0, sizeof fx_combs[c][i]);
            fx_combs[c][i].size = comb_sizes[i] + c * 23;   /* the right side a little longer: width */
        }
        for (int i = 0; i < 4; i++) {
            memset(&fx_allpasses[c][i], 0, sizeof fx_allpasses[c][i]);
            fx_allpasses[c][i].size = ap_sizes[i] + c * 23;
        }
    }
    fx_rev_hx = fx_rev_hy = fx_rev_hx2 = fx_rev_hy2 = 0;
}

static float reverb_side(int c, float in, float feedback, float damp)
{
    float out = 0;
    for (int i = 0; i < 8; i++) {
        AudComb *k = &fx_combs[c][i];
        float y = k->buf[k->pos];
        k->store = y * (1 - damp) + k->store * damp;
        k->buf[k->pos] = in + k->store * feedback;
        if (++k->pos >= k->size) k->pos = 0;
        out += y;
    }
    for (int i = 0; i < 4; i++) {
        AudAllpass *a = &fx_allpasses[c][i];
        float b = a->buf[a->pos];
        a->buf[a->pos] = out + b * 0.5f;
        if (++a->pos >= a->size) a->pos = 0;
        out = b - out;
    }
    return out;
}

int fx_ready;

void fx_setup(void)
{
    biquad_set(&fx_spk_lp, 0, 5000, 0.707, 0);
    biquad_set(&fx_bass, 2, 180, 0.707, 8);
    fx_spk_lp_r = fx_spk_lp;
    fx_bass_r = fx_bass;
    fx_soft1 = fx_soft2 = 0;
    fx_soft_a = 1;
    memset(fx_chorus, 0, sizeof fx_chorus);
    fx_chorus_pos = 0;
    reverb_clear();
    fx_ready = 1;
}

static int last_reverb = -1;
void fx_reverb_check(void)
{
    if (aud_cfg.reverb != last_reverb) { reverb_clear(); last_reverb = aud_cfg.reverb; }
}

/* below 0.75 as it is, above it bends smoothly toward 0.98: never clips */
float fx_limit(float y)
{
    float a = fabsf(y);
    if (a <= 0.75f) return y;
    float o = 0.75f + 0.23f * tanhf((a - 0.75f) / 0.23f);
    return y < 0 ? -o : o;
}

/* one sample of the wave, f its note, to left and right */
void fx_run(float x, float f, float *l, float *r)
{
    const EngAudioSettings *s = &aud_cfg;
    x *= (s->volume < 0 ? 0 : s->volume > 100 ? 100 : s->volume) * 300.0f / 32767.0f;
    if (s->soft) {
        if (f > 0) {
            float fc = f * 1.5f;
            if (fc < 150) fc = 150;
            if (fc > 4000) fc = 4000;
            fx_soft_a = 1 - expf((float)(-2 * AUD_PI) * fc / AUD_RATE);
        }
        fx_soft1 += fx_soft_a * (x - fx_soft1);
        fx_soft2 += fx_soft_a * (fx_soft1 - fx_soft2);
        x = fx_soft2 * 1.3f;            /* about as loud as the square's first harmonic was */
    }
    if (s->speaker) x = biquad_run(&fx_spk_lp, x);
    if (s->bass) x = biquad_run(&fx_bass, x) * 0.8f;
    float L = x, R = x;
    if (s->stereo) {
        fx_chorus[fx_chorus_pos] = x;
        fx_lfo += 1.0 / AUD_RATE;
        if (fx_lfo > 1000) fx_lfo -= 1000;
        double d1 = (0.012 + 0.0025 * sin(2 * AUD_PI * 0.25 * fx_lfo)) * AUD_RATE;
        double d2 = (0.016 + 0.0025 * cos(2 * AUD_PI * 0.31 * fx_lfo)) * AUD_RATE;
        float c1 = chorus_tap(d1), c2 = chorus_tap(d2);
        L = 0.8f * x + 0.45f * c1 - 0.15f * c2;
        R = 0.8f * x + 0.45f * c2 - 0.15f * c1;
        if (++fx_chorus_pos >= CHORUS_LEN) fx_chorus_pos = 0;
    }
    int rv = s->reverb;
    if (rv > 0 && rv < ENG_REVERB_COUNT) {
        static const float feedback[ENG_REVERB_COUNT] = { 0, 0.70f, 0.78f, 0.84f };
        static const float wet[ENG_REVERB_COUNT] = { 0, 0.20f, 0.28f, 0.36f };
        /* no lows into the reverb: a 12 dB/octave high pass at about 300 Hz */
        float in = (L + R) * 0.5f * 0.07f;
        const float hp = 0.958f;
        float y1 = hp * (fx_rev_hy + in - fx_rev_hx);
        fx_rev_hx = in; fx_rev_hy = y1;
        float y2 = hp * (fx_rev_hy2 + y1 - fx_rev_hx2);
        fx_rev_hx2 = y1; fx_rev_hy2 = y2;
        L += reverb_side(0, y2, feedback[rv], 0.4f) * wet[rv];
        R += reverb_side(1, y2, feedback[rv], 0.4f) * wet[rv];
    }
    *l = L;
    *r = R;
}

/* the chorus line and the reverb, after the input's own filters: shared by both inputs */
static void fx_space(float x, float *L, float *R)
{
    const EngAudioSettings *s = &aud_cfg;
    if (s->stereo) {
        fx_chorus[fx_chorus_pos] = x;
        fx_lfo += 1.0 / AUD_RATE;
        if (fx_lfo > 1000) fx_lfo -= 1000;
        double d1 = (0.012 + 0.0025 * sin(2 * AUD_PI * 0.25 * fx_lfo)) * AUD_RATE;
        double d2 = (0.016 + 0.0025 * cos(2 * AUD_PI * 0.31 * fx_lfo)) * AUD_RATE;
        float c1 = chorus_tap(d1), c2 = chorus_tap(d2);
        *L = 0.8f * *L + 0.45f * c1 - 0.15f * c2;
        *R = 0.8f * *R + 0.45f * c2 - 0.15f * c1;
        if (++fx_chorus_pos >= CHORUS_LEN) fx_chorus_pos = 0;
    }
    int rv = s->reverb;
    if (rv > 0 && rv < ENG_REVERB_COUNT) {
        static const float feedback[ENG_REVERB_COUNT] = { 0, 0.70f, 0.78f, 0.84f };
        static const float wet[ENG_REVERB_COUNT] = { 0, 0.20f, 0.28f, 0.36f };
        float in = (*L + *R) * 0.5f * 0.07f;
        const float hp = 0.958f;
        float y1 = hp * (fx_rev_hy + in - fx_rev_hx);
        fx_rev_hx = in; fx_rev_hy = y1;
        float y2 = hp * (fx_rev_hy2 + y1 - fx_rev_hx2);
        fx_rev_hx2 = y1; fx_rev_hy2 = y2;
        *L += reverb_side(0, y2, feedback[rv], 0.4f) * wet[rv];
        *R += reverb_side(1, y2, feedback[rv], 0.4f) * wet[rv];
    }
}

/* a stereo input (the Enhanced path's voices) to left and right: the volume, Speaker tone and
   Bass boost on each side, then Stereo and Reverb as fx_run has them (the chorus taken from
   the middle) */
void fx_run_stereo(float xl, float xr, float *l, float *r)
{
    const EngAudioSettings *s = &aud_cfg;
    float g = (s->volume < 0 ? 0 : s->volume > 100 ? 100 : s->volume) * 300.0f / 32767.0f;
    xl *= g; xr *= g;
    if (s->speaker) { xl = biquad_run(&fx_spk_lp, xl); xr = biquad_run(&fx_spk_lp_r, xr); }
    if (s->bass) { xl = biquad_run(&fx_bass, xl) * 0.8f; xr = biquad_run(&fx_bass_r, xr) * 0.8f; }
    float L = xl, R = xr;
    fx_space((xl + xr) * 0.5f, &L, &R);
    *l = L;
    *r = R;
}

/* the options' state, for save states (aud_vars, mixer.c) */
const GameVar aud_fx_vars[] = {
    { &fx_spk_lp, sizeof fx_spk_lp }, { &fx_bass, sizeof fx_bass }, { &fx_spk_lp_r, sizeof fx_spk_lp_r },
    { &fx_bass_r, sizeof fx_bass_r }, { &fx_soft1, sizeof fx_soft1 }, { &fx_soft2, sizeof fx_soft2 },
    { &fx_soft_a, sizeof fx_soft_a }, { fx_chorus, sizeof fx_chorus }, { &fx_chorus_pos, sizeof fx_chorus_pos },
    { &fx_lfo, sizeof fx_lfo }, { fx_combs, sizeof fx_combs }, { fx_allpasses, sizeof fx_allpasses },
    { &fx_rev_hx, sizeof fx_rev_hx }, { &fx_rev_hy, sizeof fx_rev_hy }, { &fx_rev_hy2, sizeof fx_rev_hy2 },
    { &fx_rev_hx2, sizeof fx_rev_hx2 }, { &fx_ready, sizeof fx_ready }, { &last_reverb, sizeof last_reverb },
    { 0, 0 },
};
