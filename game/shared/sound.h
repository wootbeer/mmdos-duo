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
#endif
