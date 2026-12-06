/* mm1.h - Mega Man's variables and routines. MM1 keeps its variables at the start of its code
 * segment (0FFA, reached with cs:), so V8/V16 there are the game's variables.
 * Names are ours. The address is where the original keeps it. */
#ifndef MM1_H
#define MM1_H
#include "../x86.h"
#include "../shared/sound.h"

/* the sound effects (the shared code, game/shared/sound.c; defined in input_timer.c) */
extern const ShSound mm1_sound;
#endif
