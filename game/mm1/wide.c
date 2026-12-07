/* wide.c - Mega Man (MM1): Widescreen "Wide" (game/shared/view.h, docs/ENGINE.md "Phase 5"): the
 * extension of the view each test of the view's edges takes, or 0 where Wide falls back to the
 * original range.
 *
 * MM1's enemies come when the player touches a door tile (the overlays' events, at places of the
 * map), not by the view. What the view decides: "on the screen", the sprite queue's answer (shots
 * and enemies' shots and things gone off it, sounds made only on it), and a few distances from the
 * player that are the screen's half: the Sonic shot's range (weapons.c), the carrier gone and the
 * Volt flier come again A0h past the player (overlay_enemies.c, overlay_volt.c). Each takes the
 * extension. The tests are listed in docs/ENGINE.md; a stage falls back until all of its are
 * hooked, by the table below. Boss rooms keep the original range (their arenas are a screen wide):
 * while a boss is about, until the stage ends. */
#include <string.h>
#include "overlay.h"
#include "../shared/view.h"

/* the overlays: their every test of the view's edges takes the extension (1), and their bosses
   (objects; 0 ends the list) */
typedef struct { const char *name; uint8_t wide; uint16_t boss[5]; } Mm1WideStage;
static const Mm1WideStage mm1_wide_stages[] = {
    { "SECUR", 1, { 0 } },
    { "SONIC", 1, { 0x05CA, 0 } },
    { "VOLT",  0, { 0x07A0, 0 } },
    { "DYNA",  1, { 0x0A34, 0 } },
    { "WILEY", 1, { 0x0628, 0x0740, 0x09C4, 0x0A6C, 0 } },  /* the three again, Wily's machine */
};

int mm1_view_extra(void)
{
    if (game_view_extra <= 0) return 0;
    const Mm1WideStage *st = NULL;
    for (unsigned i = 0; i < sizeof mm1_wide_stages / sizeof mm1_wide_stages[0]; i++)
        if (!strcmp(ovl_name, mm1_wide_stages[i].name)) st = &mm1_wide_stages[i];
    if (!st || !st->wide) return 0;
    if (boss_state & BOSS_BEATEN) return 0;
    for (const uint16_t *b = st->boss; *b; b++)
        if (ovl_obj(*b)->flags & OBJ_ACTIVE) return 0;
    return game_view_extra;
}
