/* voices.c - the Enhanced path's voices: what the sequencer (sequencer.c) plays, made as
 * sound. Each voice is an oscillator at the note of the divisor it was given (1193182 Hz /
 * divisor, as the speaker), with an instrument, an envelope, a gain (the volume of its kind
 * of sound), a place left to right, and, with Chorus, a second oscillator a little sharper.
 *
 * The sequencer's events come with their machine time; they are applied at the sample of that
 * time, on the speaker's timeline (spk_time_us), so the voices sound where the speaker would.
 *
 * Instruments (Settings "Instruments", by kind of sound):
 *   Square      the speaker's square (band-limited with polyBLEP)
 *   Pulse 25%   thinner, brighter
 *   Pulse 12.5% thinner still, nasal
 *   Triangle    soft and hollow, like the NES's bass channel
 *   Soft        a rounded wave: a sine with a little of its third harmonic
 * With instruments off every voice is a plain square, switched on and off as the speaker is.
 * With them on each note has a short attack, a decay toward a sustain (a new divisor starts
 * the decay again) and a release at the end of the sound, so sounds no longer click.
 */
#include "audio_int.h"
#include <string.h>
#include <math.h>

const char *const eng_inst_names[ENG_INST_COUNT] = { "Square", "Pulse 25%", "Pulse 12.5%", "Triangle", "Soft" };
const char *const eng_inst_keys[ENG_INST_COUNT] = { "square", "pulse25", "pulse12", "triangle", "soft" };
/* shots bright and thin, hits square, blasts square, items a triangle, menus thin, the rest soft */
const int eng_inst_defaults[ENG_KINDS] = {
    ENG_INST_PULSE25, ENG_INST_SQUARE, ENG_INST_SQUARE, ENG_INST_TRIANGLE, ENG_INST_PULSE12, ENG_INST_SOFT,
};

/* each instrument's envelope (seconds), level and duty */
typedef struct { float attack, decay, sustain, release, level, duty; } VoiceInst;
static const VoiceInst voice_insts[ENG_INST_COUNT] = {
    { 0.001f, 0.000f, 1.00f, 0.006f, 1.00f, 0.5f },       /* square */
    { 0.001f, 0.080f, 0.70f, 0.010f, 1.15f, 0.25f },      /* pulse 25% */
    { 0.001f, 0.080f, 0.70f, 0.010f, 1.30f, 0.125f },     /* pulse 12.5% */
    { 0.002f, 0.000f, 1.00f, 0.020f, 1.40f, 0.5f },       /* triangle */
    { 0.004f, 0.150f, 0.60f, 0.030f, 1.15f, 0.5f },       /* soft */
};

typedef struct {
    int on;                     /* a note sounds */
    uint16_t div;
    int kind, jingle, inst;
    float pan;                  /* -1 .. 1 */
    double phase, phase2;       /* 0..1, the oscillator and the chorus's */
    float env;                  /* the envelope now */
    int attacking;              /* rising to 1, then the decay */
    double note_t;              /* seconds into the decay */
    double held_t;              /* seconds since the divisor last changed */
} Voice;

static Voice voices[ENG_MAX_CHANNELS];

typedef struct { double us; int type, v, a, b; } VoiceEv;
#define VEV_MAX 4096
static VoiceEv vev[VEV_MAX];
static int vev_head, vev_n;

void voices_reset(void)
{
    memset(voices, 0, sizeof voices);
    vev_head = vev_n = 0;
}

void voice_event(double us, int type, int v, int a, int b)
{
    if (v < 0 || v >= ENG_MAX_CHANNELS || vev_n == VEV_MAX) return;
    VoiceEv *e = &vev[(vev_head + vev_n++) % VEV_MAX];
    e->us = us; e->type = type; e->v = v; e->a = a; e->b = b;
}

static void voice_apply(const VoiceEv *e)
{
    Voice *v = &voices[e->v];
    switch (e->type) {
    case VEV_START:             /* a sound starts on it: silent until its first note */
        v->kind = e->a & 15;
        v->jingle = e->a >> 4 & 1;
        v->inst = e->b >= 0 && e->b < ENG_INST_COUNT ? e->b : ENG_INST_SQUARE;
        v->on = 0;
        v->pan = 0;
        break;
    case VEV_NOTE:
        /* a new note: from silence, or a leap (over a semitone) after a note held two ticks
           or more; the sweeps of most sounds glide on without it */
        if (e->a && (!v->on || (e->b != v->div && v->held_t > 0.02 &&
                                (e->b > v->div * 1.06 || v->div > e->b * 1.06)))) {
            v->attacking = 1;
            v->note_t = 0;
        }
        if (e->b != v->div) v->held_t = 0;
        v->on = e->a;
        v->div = (uint16_t)e->b;
        break;
    case VEV_PAN: v->pan = e->a / 1000.0f; break;
    case VEV_OFF: v->on = 0; break;
    default: break;
    }
}

/* the events due by sample n */
static void voices_events(long long n)
{
    double now = spk_time_us(n);
    while (vev_n && vev[vev_head].us <= now) {
        voice_apply(&vev[vev_head]);
        vev_head = (vev_head + 1) % VEV_MAX;
        vev_n--;
    }
}

void voices_skip(long long n)
{
    voices_events(n);
}

/* polyBLEP: the step's correction near a jump at phase 0 (t the phase, dt its step) */
static double poly_blep(double t, double dt)
{
    if (t < dt) { t /= dt; return t + t - t * t - 1; }
    if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
    return 0;
}

/* one sample of the oscillator at phase p (step dt) */
static float voice_wave(int inst, double p, double dt)
{
    const VoiceInst *in = &voice_insts[inst];
    switch (inst) {
    case ENG_INST_TRIANGLE: return (float)(4 * fabs(p - 0.5) - 1);
    case ENG_INST_SOFT: return (float)(0.92 * (sin(2 * AUD_PI * p) + 0.18 * sin(6 * AUD_PI * p)));
    default: {
        double d = in->duty;
        double y = p < d ? 1 : -1;
        y += poly_blep(p, dt);
        double q = p - d; if (q < 0) q += 1;
        y -= poly_blep(q, dt);
        return (float)(y - (2 * d - 1));         /* no DC: the pulse around 0 */
    }
    }
}

void voices_take(long long n, float *l, float *r, int *active)
{
    const EngAudioSettings *s = &aud_cfg;
    voices_events(n);
    float L = 0, R = 0;
    int any = 0;
    int mute_jingles = s->music_mute_jingles && eng_music_playing();
    for (int i = 0; i < ENG_MAX_CHANNELS; i++) {
        Voice *v = &voices[i];
        double f = v->div ? 1193182.0 / v->div : 1193182.0 / 65536;
        int sounds = v->on && f < 20000;
        const VoiceInst *in = &voice_insts[v->inst];
        int shaped = s->instruments;
        /* the envelope */
        if (!shaped) v->env = sounds ? 1.0f : 0.0f;
        else if (sounds) {
            if (v->attacking) {
                v->env += 1.0f / (in->attack * AUD_RATE);
                if (v->env >= 1) { v->env = 1; v->attacking = 0; v->note_t = 0; }
            } else {
                v->env = in->decay > 0 ? in->sustain + (1 - in->sustain) * expf((float)(-v->note_t / in->decay)) : 1.0f;
                v->note_t += 1.0 / AUD_RATE;
            }
        } else if (v->env > 0) {
            v->env -= 1.0f / (in->release * AUD_RATE);
            if (v->env < 0) v->env = 0;
        }
        v->held_t += 1.0 / AUD_RATE;
        if (v->env <= 0) continue;
        if (sounds) any = 1;
        double dt = f / AUD_RATE;
        if (dt >= 0.5) continue;
        int inst = shaped ? v->inst : ENG_INST_SQUARE;
        float level = shaped ? in->level : 1.0f;
        int kv = s->kind_volume[v->kind < ENG_KINDS ? v->kind : ENG_KIND_OTHER];
        float gain = (kv < 0 ? 0 : kv > 100 ? 100 : kv) / 100.0f;
        if (v->jingle && mute_jingles) gain = 0;
        float a = voice_wave(inst, v->phase, dt) * v->env * level * gain;
        v->phase += dt;
        if (v->phase >= 1) v->phase -= 1;
        float pan = s->positional ? v->pan : 0;
        float pl = pan > 0 ? 1 - pan : 1, pr = pan < 0 ? 1 + pan : 1;
        if (s->chorus) {
            double dt2 = dt * 1.0045;   /* about 8 cents sharp */
            float b = voice_wave(inst, v->phase2, dt2) * v->env * level * gain;
            v->phase2 += dt2;
            if (v->phase2 >= 1) v->phase2 -= 1;
            L += (0.70f * a + 0.40f * b) * pl;
            R += (0.40f * a + 0.70f * b) * pr;
        } else {
            L += a * pl;
            R += a * pr;
        }
    }
    *l = L;
    *r = R;
    *active = any;
}

/* the voices' state, for save states (aud_vars, mixer.c) */
const GameVar aud_voice_vars[] = {
    { voices, sizeof voices }, { vev, sizeof vev }, { &vev_head, sizeof vev_head }, { &vev_n, sizeof vev_n }, { 0, 0 },
};
