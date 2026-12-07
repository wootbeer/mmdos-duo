/* wide.c - Mega Man 3: Widescreen "Wide" (game/shared/view.h, docs/ENGINE.md "Phase 5"): the
 * extension of the view each test of the view's edges takes, or 0 where Wide falls back to the
 * original range.
 *
 * MM3 runs every present object every frame wherever it is (objects_frame): nothing wakes by the
 * view. What the view decides is "on the screen", which is the sprite queue's answer (spr_queue's
 * cf): the player's and the enemies' shots go when it is no, falling blocks thud aloud when it is
 * yes, the player's burst runs until it is no. So the one test is the queue's (game/shared/
 * sprites.c), and every stage has it. The bosses' attacks measure from the view's left
 * (robot_masters.c outside_view): boss rooms keep the original range (their arenas are a screen
 * wide), as soon as the boss is in its slot until the stage ends. */
#include "main_loop.h"
#include "enemy.h"
#include "../shared/view.h"

/* the stages whose every test of the view's edges takes the extension (by stage_index / 2: the
   six robot masters' stages, then Wily's); 0 falls back to the original range there */
static const uint8_t mm3_wide_stages[7] = { 1, 1, 1, 1, 1, 1, 1 };

#define DOOR_BOSS_ROOM  0xE0            /* door_state: the boss beaten, sparkled, the way out */

/* a boss fight: the boss is in its slot (put there by the boss door), or beaten */
static int mm3_boss_room(void)
{
    return (boss_obj()->flags & (OBJ_PRESENT | OBJ_ACTIVE)) || (door_state & DOOR_BOSS_ROOM);
}

int mm3_view_extra(void)
{
    if (game_view_extra <= 0) return 0;
    uint16_t s = stage_index;
    if (s > 12 || (s & 1) || !mm3_wide_stages[s / 2]) return 0;
    if (mm3_boss_room()) return 0;
    return game_view_extra;
}
