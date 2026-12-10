/* sequencer.c - the Enhanced path's sequencer and its self-check (docs/ENGINE.md, "Sound").
 *
 * Both games play their sounds the same way: a sound is a list of PIT divisors ending in 0;
 * starting one points sound_ptr at it and turns the speaker on, and each timer tick (72.8 Hz)
 * sets the speaker to the next divisor, or turns it off at the 0. The game keeps doing that
 * (its state is untouched); the engine is told of each start and tick (sh_sound_tap, engine.c)
 * and plays the same lists here, on voices (voices.c):
 *
 *   - a sound starts on a voice: with one channel always the same one (a new sound cuts the
 *     old, as on the speaker); with more, the voice already playing that sound (a sound
 *     started again starts again), else a free one, else the one started longest ago. A
 *     jingle (the player bursting, a boss beaten) stops the others: the game means it to be
 *     heard alone. Sound 0 (silence) stops them all.
 *   - each tick, each voice plays its next divisor, or stops at the 0.
 *   - a voice is silent from its start to the next tick. (The speaker sounds the last divisor
 *     the timer was given for that moment: the self-check's model keeps that, the voices
 *     don't.)
 *
 * The self-check: a model of the game's single voice, run from the same starts and ticks,
 * makes the events (time, on, divisor) the speaker should make; the speaker's own changes
 * (eng_seq_check_speaker) are compared with them as they come. Both are reduced to what can
 * be heard: the speaker's state after all the changes at one time (a divisor is written a
 * byte at a time), only when it changes, with the divisor of an off speaker left out.
 */
#include "../osfile.h"
#include "audio_int.h"
#include <stdio.h>
#include <string.h>

#define SEQ_NOTES 1024                  /* divisors kept of a sound */

typedef struct {
    int active;                         /* a sound plays on it (its list not at its 0) */
    int n, kind, jingle;
    uint16_t notes[SEQ_NOTES];
    int len, pos;
    int on;
    uint16_t div;
    long age;                           /* when its sound started (higher: later) */
} SeqVoice;

static SeqVoice seq_v[ENG_MAX_CHANNELS];
static long seq_clock;
static int seq_last = -1;               /* the voice of the last sound started */

/* ---------------- the self-check ---------------- */
typedef struct { double t; int on; uint16_t div; } SeqEv;
typedef struct {
    int pending;                        /* an event at time pend.t not yet final */
    SeqEv pend;
    int on; uint16_t div;               /* the state heard */
    SeqEv q[256];                       /* changes not yet compared */
    int qn;
} SeqSide;

static struct {
    int on;
    FILE *out;
    SeqSide side[2];                    /* 0: the speaker, 1: the model */
    SeqVoice model;
    long compared, mismatches;
} chk;

static void chk_report(const char *fmt, double t, int on0, unsigned d0, int on1, unsigned d1)
{
    if (chk.mismatches > 40) return;
    char line[200];
    snprintf(line, sizeof line, fmt, t, on0, d0, on1, d1);
    fputs(line, stderr);
    if (chk.out) fputs(line, chk.out);
}

/* compare what both sides have */
static void chk_compare(void)
{
    SeqSide *a = &chk.side[0], *b = &chk.side[1];
    int i = 0, j = 0;
    while (i < a->qn && j < b->qn) {
        SeqEv x = a->q[i], y = b->q[j];
        if (x.t == y.t && x.on == y.on && x.div == y.div) { chk.compared++; i++; j++; continue; }
        chk.mismatches++;
        if (x.t <= y.t) { chk_report("seq-check: %.1f us: speaker %d %u, sequencer has nothing (next %d %u)\n", x.t, x.on, x.div, y.on, y.div); i++; }
        else { chk_report("seq-check: %.1f us: sequencer %d %u, speaker has nothing (next %d %u)\n", y.t, y.on, y.div, x.on, x.div); j++; }
        if (x.t == y.t) j++;            /* the same time, another state: both used up */
    }
    memmove(a->q, a->q + i, sizeof a->q[0] * (size_t)(a->qn - i)); a->qn -= i;
    memmove(b->q, b->q + j, sizeof b->q[0] * (size_t)(b->qn - j)); b->qn -= j;
}

/* side s's state after the changes at one time */
static void chk_final(SeqSide *s)
{
    if (!s->pending) return;
    s->pending = 0;
    int on = s->pend.on;
    uint16_t div = on ? s->pend.div : 0;
    if (on == s->on && div == s->div) return;
    s->on = on; s->div = div;
    if (s->qn == (int)(sizeof s->q / sizeof s->q[0])) {     /* the other side is far behind */
        chk.mismatches++;
        memmove(s->q, s->q + 1, sizeof s->q[0] * (size_t)--s->qn);
    }
    s->q[s->qn++] = (SeqEv){ s->pend.t, on, div };
    chk_compare();
}

static void chk_event(int side, double t, int on, uint16_t div)
{
    SeqSide *s = &chk.side[side];
    if (s->pending && s->pend.t != t) chk_final(s);
    s->pending = 1;
    s->pend = (SeqEv){ t, on, div };
    /* the other side's changes before t are final too */
    SeqSide *o = &chk.side[!side];
    if (o->pending && o->pend.t < t) chk_final(o);
}

int eng_seq_check_open(const char *path)
{
    memset(&chk, 0, sizeof chk);
    if (path && !(chk.out = eng_fopen(path, "w"))) { perror(path); return 0; }
    chk.on = 1;
    return 1;
}

void eng_seq_check_speaker(double us, int on, uint16_t div)
{
    if (chk.on) chk_event(0, us, on, div);
}

long eng_seq_check_close(long *compared)
{
    if (!chk.on) { if (compared) *compared = 0; return 0; }
    chk_final(&chk.side[0]);
    chk_final(&chk.side[1]);
    chk_compare();
    chk.mismatches += chk.side[0].qn + chk.side[1].qn;     /* left over: not matched */
    char line[160];
    snprintf(line, sizeof line, "seq-check: %ld events the same, %ld mismatches\n", chk.compared, chk.mismatches);
    fputs(line, stderr);
    if (chk.out) { fputs(line, chk.out); fclose(chk.out); }
    chk.out = NULL;
    chk.on = 0;
    if (compared) *compared = chk.compared;
    return chk.mismatches;
}

/* ---------------- the sequencer ---------------- */

static void seq_copy(SeqVoice *v, int n, const uint16_t *notes, int len)
{
    if (len > SEQ_NOTES) len = SEQ_NOTES;
    v->n = n;
    v->len = len;
    memcpy(v->notes, notes, sizeof notes[0] * (size_t)len);
    v->pos = 0;
}

/* the next divisor of voice v at a tick: 1 on, 0 off (at its list's 0) */
static int seq_step(SeqVoice *v)
{
    if (v->pos < v->len && v->notes[v->pos]) { v->div = v->notes[v->pos++]; return 1; }
    v->active = 0;
    return 0;
}

static void seq_off(SeqVoice *v, int i, double us)
{
    if (v->on) voice_event(us, VEV_NOTE, i, 0, v->div);
    v->on = 0;
    v->active = 0;
}

void eng_seq_start(double us, int n, const uint16_t *notes, int len, int kind, int jingle)
{
    if (chk.on) {                       /* the model: the speaker on, at the divisor it had */
        SeqVoice *m = &chk.model;
        seq_copy(m, n, notes, len);
        m->active = 1;
        m->on = 1;
        chk_event(1, us, 1, m->div);
    }
    const EngAudioSettings *s = &aud_cfg;
    int nv = s->channels < 1 ? 1 : s->channels > ENG_MAX_CHANNELS ? ENG_MAX_CHANNELS : s->channels;
    if (n == 0 || len == 0 || !notes[0]) {     /* silence: everything stops */
        for (int i = 0; i < ENG_MAX_CHANNELS; i++) seq_off(&seq_v[i], i, us);
        seq_last = -1;
        return;
    }
    int pick = 0;
    if (nv > 1) {
        pick = -1;
        for (int i = 0; i < nv && pick < 0; i++) if (seq_v[i].active && seq_v[i].n == n) pick = i;
        for (int i = 0; i < nv && pick < 0; i++) if (!seq_v[i].active) pick = i;
        if (pick < 0) {
            pick = 0;
            for (int i = 1; i < nv; i++) if (seq_v[i].age < seq_v[pick].age) pick = i;
        }
    }
    /* a jingle alone; voices beyond the channels (fewer than before) stop */
    for (int i = 0; i < ENG_MAX_CHANNELS; i++)
        if (i != pick && (jingle || i >= nv)) seq_off(&seq_v[i], i, us);
    SeqVoice *v = &seq_v[pick];
    seq_copy(v, n, notes, len);
    v->kind = kind;
    v->jingle = jingle;
    v->active = 1;
    v->age = ++seq_clock;
    v->on = 0;
    int inst = s->instruments ? s->inst[kind < ENG_KINDS ? kind : ENG_KIND_OTHER] : ENG_INST_SQUARE;
    voice_event(us, VEV_START, pick, (kind & 15) | (jingle ? 16 : 0), inst);
    seq_last = pick;
}

void eng_seq_tick(double us)
{
    if (chk.on) {
        SeqVoice *m = &chk.model;
        if (m->active && seq_step(m)) chk_event(1, us, m->on, m->div);
        else { m->active = 0; m->on = 0; chk_event(1, us, 0, m->div); }
    }
    for (int i = 0; i < ENG_MAX_CHANNELS; i++) {
        SeqVoice *v = &seq_v[i];
        if (!v->active) continue;
        uint16_t was = v->div;
        int wason = v->on;
        if (seq_step(v)) {
            v->on = 1;
            if (!wason || v->div != was) voice_event(us, VEV_NOTE, i, 1, v->div);
        } else seq_off(v, i, us);
    }
}

void eng_seq_stop(double us)
{
    if (chk.on) { chk.model.active = 0; chk.model.on = 0; chk_event(1, us, 0, chk.model.div); }
    for (int i = 0; i < ENG_MAX_CHANNELS; i++) seq_off(&seq_v[i], i, us);
    seq_last = -1;
}

void eng_seq_at(double us, int n, float pan)
{
    if (seq_last < 0 || seq_v[seq_last].n != n) return;
    if (pan < -1) pan = -1;
    if (pan > 1) pan = 1;
    voice_event(us, VEV_PAN, seq_last, (int)(pan * 1000), 0);
}

void seq_reset(void)
{
    memset(seq_v, 0, sizeof seq_v);
    seq_clock = 0;
    seq_last = -1;
    if (chk.on) memset(&chk.model, 0, sizeof chk.model);
    voices_reset();
}

/* the sequencer's state, for save states (aud_vars, mixer.c; not the self-check's) */
const GameVar aud_seq_vars[] = {
    { seq_v, sizeof seq_v }, { &seq_clock, sizeof seq_clock }, { &seq_last, sizeof seq_last }, { 0, 0 },
};
