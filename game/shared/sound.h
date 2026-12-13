/* sound.h - PC speaker sound effects, shared by both games (sound.c). A sound is a list of timer
 * divisors ending in 0; each timer tick (72.8 Hz) plays the next one. What differs per game is
 * in ShSound. */
#ifndef SHARED_SOUND_H
#define SHARED_SOUND_H
#include "shared.h"

typedef struct {
    uint16_t lists_loc;         /* words: where sound n's divisors are */
    uint16_t last;              /* the last sound */
    uint16_t on_loc;            /* byte: the sound is on */
    uint16_t ptr_loc;           /* word: the next divisor of the sound playing (its word 0: silence) */
    uint16_t tick_div_loc;      /* word: counts 4 timer ticks down to one BIOS tick */
    uint16_t ticks_loc;         /* word: counts those (0: not counted) */
    uint8_t cli;                /* starting a sound: interrupts off first */
} ShSound;

/* starts sound n if sound is on and n exists; returns 1 if it started. Leaves interrupts on */
int sh_sound_start(const ShSound *s, uint16_t n);
/* plays the next divisor (or turns the speaker off at the end). Returns 1 every fourth tick,
   when the game chains to the old handler */
int sh_sound_tick(const ShSound *s);

/* the sound playing (the list sound_ptr points into), or -1. Read only, for engine/context.h */
int sh_sound_now(const ShSound *s);

/* ---- the sound tap (docs/ENGINE.md, "Sound") ----
   The engine's sequencer sets sh_sound_tap to hear sound starts, timer ticks, the final stop and
   where a sound comes from. It is read only and NULL in the rig. */
enum { SH_TAP_START, SH_TAP_TICK, SH_TAP_STOP, SH_TAP_AT };
extern void (*sh_sound_tap)(int what, uint16_t n, const uint8_t *list, int x);
/* sound n, just started, comes from map x (pixels) */
static inline void sh_sound_at(uint16_t n, uint16_t x)
{
    if (sh_sound_tap) sh_sound_tap(SH_TAP_AT, n, NULL, x);
}
/* the speaker is off for good (the timer restored) */
static inline void sh_sound_stop(void)
{
    if (sh_sound_tap) sh_sound_tap(SH_TAP_STOP, 0, NULL, 0);
}
#endif
