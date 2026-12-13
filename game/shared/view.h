/* view.h - Widescreen "Wide" (docs/ENGINE.md): a play area wider than 320
 * pixels. Game tests on the view's edges add game_view_extra through mm1_view_extra/mm3_view_extra.
 * With 0 (always in the rig) they compute exactly what the original does. The engine changes it
 * only at safe points (game/resume.h), so a snapshot holds the value its frame used. */
#ifndef SHARED_VIEW_H
#define SHARED_VIEW_H

extern int game_view_extra;     /* pixels beyond the original view on each side; 0: the original */

/* the original view's right edge: its left (to the tile) + 14Fh */
#define SH_VIEW_RIGHT   0x14F
#endif
