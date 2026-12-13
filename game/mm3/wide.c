/* wide.c - Mega Man 3: the Widescreen "Wide" view extension (game/shared/view.h).
 * MM3 runs every object every frame, so the only view test is the sprite queue's "on screen"
 * (game/shared/sprites.c). Boss rooms keep the original range: the bosses aim from the view's left. */
#include "main_loop.h"
#include "enemy.h"
#include "../shared/view.h"

/* per stage (stage_index / 2: the six robot masters, then Wily): 1 uses the extension */
static const uint8_t mm3_wide_stages[7] = { 1, 1, 1, 1, 1, 1, 1 };

#define DOOR_BOSS_ROOM  0xE0            /* door_state: boss beaten */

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
