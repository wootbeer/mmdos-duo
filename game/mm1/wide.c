/* wide.c - Mega Man (MM1): widescreen (game/shared/view.h, docs/ENGINE.md). Returns
 * how far the view's edge tests are extended, or 0 for the original range.
 * MM1 spawns enemies at door tiles, not by the view, so only the "on screen" tests and a few
 * half-screen distances use it (docs/ENGINE.md lists them). Boss fights keep the original range. */
#include <string.h>
#include "overlay.h"
#include "../shared/view.h"

/* per overlay: whether all its edge tests are hooked, and its boss objects (0 ends the list) */
typedef struct { const char *name; uint8_t wide; uint16_t boss[5]; } Mm1WideStage;
static const Mm1WideStage mm1_wide_stages[] = {
    { "SECUR", 1, { 0 } },
    { "SONIC", 1, { 0x05CA, 0 } },
    { "VOLT",  1, { 0x07A0, 0 } },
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
