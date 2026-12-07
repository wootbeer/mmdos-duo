/* sound.h - the PC speaker's sound effects, the same mechanism in both games (sound.c): a sound
 * is a list of timer divisors ending in 0; starting one points sound_ptr at it and turns the
 * speaker on, and each tick of the timer (72.8 Hz) plays the next divisor. What differs is where
 * the variables and lists are, MM3's count of game ticks, and that MM3 starts a sound with
 * interrupts off (MM1 with them on): a ShSound per game. */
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

/* start sound effect n on the PC speaker, if the sound is on and there is such a sound; 1 if
   it started. Interrupts are on after */
int sh_sound_start(const ShSound *s, uint16_t n);
/* a tick of the timer: the speaker's next divisor (or off at the sound's end); 1 every fourth
   tick, when the game goes on to the old handler */
int sh_sound_tick(const ShSound *s);

/* which sound is playing: the list sound_ptr is in (they lie one after another), or -1. Read
   only (the engine's view of the game, engine/context.h) */
int sh_sound_now(const ShSound *s);

/* ---- the sound tap (docs/ENGINE.md, "Sound"): read-only, for the engine's sequencer ----
   The engine sets sh_sound_tap to hear what the game does with its one voice: a sound started
   (its number and where its divisors are, a pointer into the game's memory), each timer tick,
   the speaker turned off for good (the timer restored), and where on the map a sound comes
   from (sh_sound_at, called by the places that start a sound for an object). None of these
   writes the game's memory or changes a register; the pointer is NULL in the rig. */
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
