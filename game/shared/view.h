/* view.h - Widescreen "Wide" (docs/ENGINE.md, "Phase 5: widescreen"): the play area wider than the
 * original 320 pixels. It changes play, so it is off unless the player chooses it.
 *
 * Every test of the games that decides by the view's left or right edge (an object on the screen,
 * a shot gone off it, an enemy far enough behind the player to come again) takes the game's
 * extension: the pixels the view reaches beyond the original's edge on each side. The engine sets
 * game_view_extra (0: off, always in the rig); each game gives it to its tests through its own
 * function (mm1_view_extra, mm3_view_extra), which gives 0 where Wide falls back to the original
 * range (a stage not converted yet, a boss room). With 0 every test computes exactly what the
 * original does, so the @lift wrappers, the verifier and the state traces see no difference.
 *
 * The engine changes game_view_extra only at the game's safe points (game/resume.h), so a snapshot
 * holds the value its frame was played with (engine/state.c). */
#ifndef SHARED_VIEW_H
#define SHARED_VIEW_H

extern int game_view_extra;     /* pixels beyond the original view on each side; 0: the original */

/* the original's view: its edges in the tests are the view's left (to the tile, as the sprite
   queue takes it) and that + 14Fh (the page's width less one) */
#define SH_VIEW_RIGHT   0x14F
#endif
