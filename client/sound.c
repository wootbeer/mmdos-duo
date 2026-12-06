/* sound.c - the PC speaker, played as a square wave, and the sound options.
 *
 * The emulated PC tells us each change of the speaker (on = gate and data both on, and the PIT
 * channel 2 divisor: 1193182 Hz / div), with its machine time. The square is made from those
 * changes as a series of steps at their exact (fractional) sample times. Each step is a
 * band-limited step (a windowed sinc, BLEP-style, as blip_buf does it: the steps' impulses go
 * into a buffer that is then summed up), so the edges fall between samples without aliasing:
 * the same square as before, minus the whistles that folded back from above 22 kHz. [sound]
 * bandlimit = 0 puts each edge on the next whole sample, the plain square of earlier versions.
 *
 * Then, each off by default:
 *   Soft tone     two one-pole low passes that follow the note (1.5 times its frequency): the
 *                 square rounds toward a warmer, rounder wave
 *   Speaker       a gentle 12 dB/octave low pass at 5 kHz, like a small speaker cone
 *   Bass boost    a low shelf, +8 dB below about 180 Hz
 *   Stereo        two slowly moving delays (chorus) on the left and right: width
 *   Reverb        Freeverb's design (8 combs and 4 allpasses a side), Low, Medium or High
 * and the volume. A soft limiter keeps the loudest settings from clipping.
 * The output is 44100 Hz stereo, 16 bits; --wav writes it to a file as well.
 */
#include "client.h"
#include <stdio.h>
#include <string.h>
#include <math.h>

#define AUD_RATE 44100
#define AUD_PI 3.14159265358979323846

static SDL_AudioDeviceID aud_dev;
long aud_changes;

/* ---------------- the speaker's changes in machine time ---------------- */
typedef struct { double us; int on; uint16_t div; } AudEv;
static AudEv aud_ev[4096];
static int aud_nev;

void aud_event(double us, int on, uint16_t div)
{
    aud_changes++;
    if (aud_nev < (int)(sizeof aud_ev / sizeof aud_ev[0])) aud_ev[aud_nev++] = (AudEv){ us, on, div };
}

/* ---------------- band-limited steps ---------------- */
#define BLEP_HALF 16                    /* taps each side */
#define BLEP_TAPS (BLEP_HALF * 2)
#define BLEP_PHASES 512
#define RING 16384                      /* samples, a power of two */
static float blep_kernel[BLEP_PHASES + 1][BLEP_TAPS];
static float aud_diff[RING];            /* the steps' impulses, summed up into the wave */
static float aud_freq[RING];            /* the note at each sample (0: silent), for Soft tone */
static double aud_base_us;              /* machine time of sample 0 */
static double aud_cur;                  /* the square is made up to here (samples) */
static long long aud_out;               /* samples given out so far */
static double aud_acc;                  /* the sum of the impulses: the wave */
static int aud_on;                      /* speaker state */
static uint16_t aud_div;
static int aud_sign = 1;                /* +1 or -1: which half of the square */
static double aud_halfpos;              /* how far into the current half period, 0..1 */
static float aud_level;                 /* the wave's level now: -1, 0 or 1 */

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
static void aud_step(double t, float d)
{
    if (d == 0) return;
    long long i0 = (long long)floor(t);
    double frac = t - (double)i0;
    if (!cfg_now.bandlimit) { aud_diff[(i0 + (frac > 0)) & (RING - 1)] += d; return; }
    int p = (int)(frac * BLEP_PHASES + 0.5);
    const float *k = blep_kernel[p];
    for (int j = 0; j < BLEP_TAPS; j++) aud_diff[(i0 + j - BLEP_HALF + 1) & (RING - 1)] += d * k[j];
}

static double aud_note(void)
{
    double f = aud_div ? 1193182.0 / aud_div : 1193182.0 / 65536;
    return aud_on && f < 20000 ? f : 0;
}

/* make the square from aud_cur up to sample time t, with no change of the speaker */
static void aud_run(double t)
{
    double f = aud_note();
    for (long long n = (long long)ceil(aud_cur); (double)n < t; n++) aud_freq[n & (RING - 1)] = (float)f;
    if (f > 0) {
        double half = AUD_RATE / (2 * f);       /* samples a half period */
        double edge = aud_cur + (1 - aud_halfpos) * half;
        while (edge < t) {
            aud_step(edge, (float)(-2 * aud_sign));
            aud_sign = -aud_sign;
            aud_level = (float)aud_sign;
            aud_cur = edge;
            aud_halfpos = 0;
            edge = aud_cur + half;
        }
        aud_halfpos += (t - aud_cur) / half;
    }
    aud_cur = t;
}

/* the speaker changed at sample time t */
static void aud_change(double t, int on, uint16_t div)
{
    aud_run(t);
    aud_on = on;
    aud_div = div;
    float want = aud_note() > 0 ? (float)aud_sign : 0.0f;
    aud_step(t, want - aud_level);
    aud_level = want;
}

/* ---------------- the options ---------------- */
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

static AudBiquad fx_spk_lp, fx_bass;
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

static int fx_ready;

static void fx_setup(void)
{
    biquad_set(&fx_spk_lp, 0, 5000, 0.707, 0);
    biquad_set(&fx_bass, 2, 180, 0.707, 8);
    fx_soft1 = fx_soft2 = 0;
    fx_soft_a = 1;
    memset(fx_chorus, 0, sizeof fx_chorus);
    fx_chorus_pos = 0;
    reverb_clear();
    fx_ready = 1;
}

/* below 0.75 as it is, above it bends smoothly toward 0.98: never clips */
static float aud_limit(float y)
{
    float a = fabsf(y);
    if (a <= 0.75f) return y;
    float o = 0.75f + 0.23f * tanhf((a - 0.75f) / 0.23f);
    return y < 0 ? -o : o;
}

/* one sample of the wave, f its note, to left and right */
static void aud_effects(float x, float f, float *l, float *r)
{
    const ClientSettings *s = &cfg_now;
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
    if (rv > 0 && rv < REVERB_COUNT) {
        static const float feedback[REVERB_COUNT] = { 0, 0.70f, 0.78f, 0.84f };
        static const float wet[REVERB_COUNT] = { 0, 0.20f, 0.28f, 0.36f };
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
    *l = aud_limit(L);
    *r = aud_limit(R);
}

/* ---------------- WAV ---------------- */
static FILE *aud_wav;
static long aud_wav_bytes;

static void wav_header(FILE *f, long bytes)
{
    uint8_t h[44];
    uint32_t v;
    memcpy(h, "RIFF", 4); v = (uint32_t)(36 + bytes); memcpy(h + 4, &v, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    v = 16; memcpy(h + 16, &v, 4);
    uint16_t fmt = 1, ch = 2, bits = 16, align = 4;
    memcpy(h + 20, &fmt, 2); memcpy(h + 22, &ch, 2);
    v = AUD_RATE; memcpy(h + 24, &v, 4);
    v = AUD_RATE * 4; memcpy(h + 28, &v, 4);
    memcpy(h + 32, &align, 2); memcpy(h + 34, &bits, 2);
    memcpy(h + 36, "data", 4); v = (uint32_t)bytes; memcpy(h + 40, &v, 4);
    fseek(f, 0, SEEK_SET);
    fwrite(h, 1, 44, f);
}

int aud_wav_open(const char *path)
{
    aud_wav = fopen(path, "wb");
    if (!aud_wav) { perror(path); return 0; }
    aud_wav_bytes = 0;
    wav_header(aud_wav, 0);             /* little-endian hosts; filled in at the end */
    return 1;
}

void aud_wav_close(void)
{
    if (!aud_wav) return;
    wav_header(aud_wav, aud_wav_bytes);
    fclose(aud_wav);
    aud_wav = NULL;
}

/* ---------------- device, and making the samples ---------------- */
void aud_open(void)
{
    blep_init();
    SDL_AudioSpec want, have;
    SDL_zero(want);
    want.freq = AUD_RATE; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 1024;
    aud_dev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (aud_dev) SDL_PauseAudioDevice(aud_dev, 0);
}

void aud_close(void)
{
    aud_wav_close();
    if (aud_dev) SDL_CloseAudioDevice(aud_dev);
    aud_dev = 0;
}

void aud_reset(double now_us)
{
    blep_init();
    aud_nev = 0;
    aud_base_us = now_us;
    aud_cur = 0;
    aud_out = -BLEP_HALF;               /* the steps reach this far ahead: start that late */
    aud_acc = 0;
    aud_on = 0; aud_div = 0; aud_sign = 1; aud_halfpos = 0; aud_level = 0;
    memset(aud_diff, 0, sizeof aud_diff);
    memset(aud_freq, 0, sizeof aud_freq);
    fx_setup();
}

void aud_flush(double now_us)
{
    static int16_t buf[RING * 2];
    static int last_reverb = -1;
    if (!fx_ready) fx_setup();
    if (cfg_now.reverb != last_reverb) { reverb_clear(); last_reverb = cfg_now.reverb; }
    double end = (now_us - aud_base_us) * AUD_RATE / 1e6;
    /* a long gap (the game was busy): skip it, so the buffers hold a frame or so */
    double room = RING / 2 - BLEP_TAPS;
    if (end - aud_cur > room) {
        double skip = end - aud_cur - room;
        aud_base_us += skip * 1e6 / AUD_RATE;
        end -= skip;
    }
    for (int e = 0; e < aud_nev; e++) {
        double t = (aud_ev[e].us - aud_base_us) * AUD_RATE / 1e6;
        if (t < aud_cur) t = aud_cur;
        if (t > end) t = end;
        aud_change(t, aud_ev[e].on, aud_ev[e].div);
    }
    aud_nev = 0;
    aud_run(end);
    /* samples up to where no later step can reach any more */
    long long upto = (long long)floor(end) - BLEP_HALF;
    int n = 0;
    for (; aud_out < upto && n < RING; aud_out++, n++) {
        long long i = aud_out & (RING - 1);
        aud_acc = aud_acc * (1 - 1e-6) + aud_diff[i];     /* a very slow leak: rounding never builds up */
        aud_diff[i] = 0;
        float l, r;
        aud_effects((float)aud_acc, aud_out >= 0 ? aud_freq[i] : 0, &l, &r);
        buf[n * 2] = (int16_t)lrintf(l * 32767);
        buf[n * 2 + 1] = (int16_t)lrintf(r * 32767);
    }
    if (aud_wav && n) { fwrite(buf, 4, (size_t)n, aud_wav); aud_wav_bytes += n * 4L; }
    if (!aud_dev || !n) return;
    if (SDL_GetQueuedAudioSize(aud_dev) > AUD_RATE / 5 * 4) SDL_ClearQueuedAudio(aud_dev);    /* keep the lag short */
    SDL_QueueAudio(aud_dev, buf, (Uint32)n * 4);
}
