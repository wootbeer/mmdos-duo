/* speaker.c - the PC speaker, made as a square wave.
 *
 * The emulated PC tells us each change of the speaker (on = gate and data both on, and the PIT
 * channel 2 divisor: 1193182 Hz / div), with its machine time. The square is made from those
 * changes as a series of steps at their exact (fractional) sample times. Each step is a
 * band-limited step (a windowed sinc, BLEP-style, as blip_buf does it: the steps' impulses go
 * into a buffer that is then summed up), so the edges fall between samples without aliasing.
 * Settings bandlimit = 0 puts each edge on the next whole sample, the plain square.
 *
 * Each change also carries a gain: the volume of the kind of sound playing (engine.h). At 1 the
 * square is exactly the one before the volume per kind existed.
 */
#include "audio_int.h"
#include <string.h>
#include <math.h>

long eng_audio_changes;

/* ---------------- the speaker's changes in machine time ---------------- */
typedef struct { double us; int on; uint16_t div; float gain; } SpkEv;
static SpkEv spk_ev[4096];
static int spk_nev;

void eng_audio_speaker(double us, int on, uint16_t div, float gain)
{
    eng_audio_changes++;
    if (spk_nev < (int)(sizeof spk_ev / sizeof spk_ev[0])) spk_ev[spk_nev++] = (SpkEv){ us, on, div, gain };
}

/* ---------------- band-limited steps ---------------- */
#define BLEP_PHASES 512
static float blep_kernel[BLEP_PHASES + 1][BLEP_TAPS];
static float spk_diff[AUD_RING];        /* the steps' impulses, summed up into the wave */
static float spk_freq[AUD_RING];        /* the note at each sample (0: silent), for Soft tone */
static double spk_base_us;              /* machine time of sample 0 */
static double spk_cur;                  /* the square is made up to here (samples) */
static long long spk_out;               /* samples given out so far */
static double spk_acc;                  /* the sum of the impulses: the wave */
static int spk_on;                      /* speaker state */
static uint16_t spk_div;
static int spk_sign = 1;                /* +1 or -1: which half of the square */
static float spk_gain = 1;              /* the level of the square: the sound's gain */
static double spk_halfpos;              /* how far into the current half period, 0..1 */
static float spk_level;                 /* the wave's level now: -gain, 0 or gain */

static void blep_init(void)
{
    static int done;
    if (done) return;
    done = 1;
    /* a band-limited impulse, cut at 0.40 of the sample rate (17.6 kHz), Blackman window */
    const double fc = 0.40;
    for (int p = 0; p <= BLEP_PHASES; p++) {
        double frac = (double)p / BLEP_PHASES, sum = 0;
        for (int j = 0; j < BLEP_TAPS; j++) {
            double t = (j - BLEP_HALF + 1) - frac;      /* taps at -15..16 around the step */
            double x = 2 * fc * t;
            double s = fabs(x) < 1e-9 ? 1.0 : sin(AUD_PI * x) / (AUD_PI * x);
            double wpos = (t + BLEP_HALF) / (2.0 * BLEP_HALF);     /* 0..1 over the window */
            double w = wpos <= 0 || wpos >= 1 ? 0 : 0.42 - 0.5 * cos(2 * AUD_PI * wpos) + 0.08 * cos(4 * AUD_PI * wpos);
            blep_kernel[p][j] = (float)(s * w);
            sum += s * w;
        }
        for (int j = 0; j < BLEP_TAPS; j++) blep_kernel[p][j] = (float)(blep_kernel[p][j] / sum);    /* steps of exactly d */
    }
}

/* the wave steps by d at sample time t */
static void spk_step(double t, float d)
{
    if (d == 0) return;
    long long i0 = (long long)floor(t);
    double frac = t - (double)i0;
    if (!aud_cfg.bandlimit) { spk_diff[(i0 + (frac > 0)) & (AUD_RING - 1)] += d; return; }
    int p = (int)(frac * BLEP_PHASES + 0.5);
    const float *k = blep_kernel[p];
    for (int j = 0; j < BLEP_TAPS; j++) spk_diff[(i0 + j - BLEP_HALF + 1) & (AUD_RING - 1)] += d * k[j];
}

static double spk_note(void)
{
    double f = spk_div ? 1193182.0 / spk_div : 1193182.0 / 65536;
    return spk_on && f < 20000 ? f : 0;
}

/* make the square from spk_cur up to sample time t, with no change of the speaker */
static void spk_run(double t)
{
    double f = spk_note();
    for (long long n = (long long)ceil(spk_cur); (double)n < t; n++) spk_freq[n & (AUD_RING - 1)] = (float)f;
    if (f > 0) {
        double half = AUD_RATE / (2 * f);       /* samples a half period */
        double edge = spk_cur + (1 - spk_halfpos) * half;
        while (edge < t) {
            spk_step(edge, (float)(-2 * spk_sign) * spk_gain);
            spk_sign = -spk_sign;
            spk_level = (float)spk_sign * spk_gain;
            spk_cur = edge;
            spk_halfpos = 0;
            edge = spk_cur + half;
        }
        spk_halfpos += (t - spk_cur) / half;
    }
    spk_cur = t;
}

/* the speaker changed at sample time t */
static void spk_change(double t, int on, uint16_t div, float gain)
{
    spk_run(t);
    spk_on = on;
    spk_div = div;
    spk_gain = gain;
    float want = spk_note() > 0 ? (float)spk_sign * spk_gain : 0.0f;
    spk_step(t, want - spk_level);
    spk_level = want;
}

void spk_reset(double now_us)
{
    blep_init();
    spk_nev = 0;
    spk_base_us = now_us;
    spk_cur = 0;
    spk_out = -BLEP_HALF;               /* the steps reach this far ahead: start that late */
    spk_acc = 0;
    spk_on = 0; spk_div = 0; spk_sign = 1; spk_halfpos = 0; spk_level = 0; spk_gain = 1;
    memset(spk_diff, 0, sizeof spk_diff);
    memset(spk_freq, 0, sizeof spk_freq);
}

void spk_advance(double now_us, long long *first, long long *upto)
{
    blep_init();
    double end = (now_us - spk_base_us) * AUD_RATE / 1e6;
    /* a long gap (the game was busy): skip it, so the buffers hold a frame or so */
    double room = AUD_RING / 2 - BLEP_TAPS;
    if (end - spk_cur > room) {
        double skip = end - spk_cur - room;
        spk_base_us += skip * 1e6 / AUD_RATE;
        end -= skip;
    }
    for (int e = 0; e < spk_nev; e++) {
        double t = (spk_ev[e].us - spk_base_us) * AUD_RATE / 1e6;
        if (t < spk_cur) t = spk_cur;
        if (t > end) t = end;
        spk_change(t, spk_ev[e].on, spk_ev[e].div, spk_ev[e].gain);
    }
    spk_nev = 0;
    spk_run(end);
    /* samples up to where no later step can reach any more */
    *first = spk_out;
    *upto = (long long)floor(end) - BLEP_HALF;
    if (*upto < spk_out) *upto = spk_out;
    if (*upto - spk_out > AUD_RING) *upto = spk_out + AUD_RING;
    spk_out = *upto;
}

double spk_time_us(long long n)
{
    return spk_base_us + (double)n * 1e6 / AUD_RATE;
}

void spk_take(long long n, float *wave, float *note)
{
    long long i = n & (AUD_RING - 1);
    spk_acc = spk_acc * (1 - 1e-6) + spk_diff[i];     /* a very slow leak: rounding never builds up */
    spk_diff[i] = 0;
    *wave = (float)spk_acc;
    *note = n >= 0 ? spk_freq[i] : 0;
}

/* the square's state, for save states (aud_vars, mixer.c) */
const GameVar aud_spk_vars[] = {
    { &eng_audio_changes, sizeof eng_audio_changes }, { spk_ev, sizeof spk_ev }, { &spk_nev, sizeof spk_nev },
    { spk_diff, sizeof spk_diff }, { spk_freq, sizeof spk_freq }, { &spk_base_us, sizeof spk_base_us },
    { &spk_cur, sizeof spk_cur }, { &spk_out, sizeof spk_out }, { &spk_acc, sizeof spk_acc },
    { &spk_on, sizeof spk_on }, { &spk_div, sizeof spk_div }, { &spk_sign, sizeof spk_sign },
    { &spk_gain, sizeof spk_gain }, { &spk_halfpos, sizeof spk_halfpos }, { &spk_level, sizeof spk_level },
    { 0, 0 },
};
