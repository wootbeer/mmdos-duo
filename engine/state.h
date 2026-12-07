/* state.h - save states, quick restart and rewind (engine/state.c).
 *
 * A state is where a game is between two display frames, exactly: the run goes on from it as it
 * would have gone on from there. The game's C keeps its loops and waits (fiber.h), so a run can
 * only start again where its C call chain is known: at a safe point (game/resume.h; the main
 * loop's frame, the weapon menu, the pause, the stage select) or at the EXE's entry. The engine
 * keeps a snapshot of the latest safe point (the machine, the engine's and the game's C state;
 * taken at the first safe point of each display frame) and the input given since; a state is
 * that snapshot, that input, the display frame it was taken at, and what is only seen and heard
 * as it was then (the sound being made, the Enhanced picture's scene). Loading one starts the
 * run again at the snapshot's safe point and runs it to that display frame with that input,
 * without sound or picture (in play that is less than a frame; on a screen with no safe point,
 * such as the setup or game over, it is the time since the last one), then puts back the sound
 * and the scene. So the run after a load is the run after the save, frame for frame.
 *
 * In files: a header (magic, version, game, the EXE's size and hash, this build's machine size,
 * the display frame), then the state, run-length packed. A file from another game, another EXE
 * or another build's layout is refused. */
#ifndef ENG_STATE_H
#define ENG_STATE_H
#include <stddef.h>
#include <stdint.h>

typedef struct EngState EngState;

/* the game running now, between two frames (after the platform has shown the frame and given
   its input); NULL: no game, or no memory */
EngState *eng_state_capture(void);
/* go back to it: 1 done; 0 not a state of the game running (nothing changed) */
int eng_state_apply(const EngState *s);
void eng_state_free(EngState *s);
uint64_t eng_state_frame(const EngState *s);    /* the display frame it was taken at */
/* Widescreen "Wide": the view's extension the last state applied was taken with (game/shared/
   view.h). A state of the other mode is converted, not refused: its snapshot comes back with the
   value it was taken with, and the game takes the mode set now at its next safe point (the next
   frame, in play), as if the setting had been changed then */
int eng_state_view_extra(void);

/* files; err gets why not (as text) */
int eng_state_write(const EngState *s, const char *path, char *err, size_t n);
EngState *eng_state_read(const char *path, char *err, size_t n);
/* capture and write; read and apply */
int eng_state_save(const char *path, char *err, size_t n);
int eng_state_load(const char *path, char *err, size_t n);

/* quick restart: the state at the start of the stage being played (taken at its first frame);
   0 if there is none yet */
int eng_state_restart(void);

/* rewind: a state every `every` display frames goes into a ring of up to `keep` (packed against
   the one before); eng_rewind_back goes back to the latest and drops it (0: none left) */
void eng_rewind_setup(int every, int keep);
void eng_rewind_clear(void);
int eng_rewind_back(void);
int eng_rewind_count(void);
size_t eng_rewind_bytes(void);          /* the ring's size now */

/* the engine's side (engine.c) */
void eng_state_start(void);             /* a game was started: the first snapshot (its entry) */
void eng_state_stop(void);              /* the game stopped */
void eng_state_input(int kind, int a, int b, int c, int d);   /* input given (logged) */
enum { ENG_IN_KEY = 1, ENG_IN_JOY, ENG_IN_POKE8, ENG_IN_POKE16 };
void eng_state_between(void);           /* between two frames, before the next one runs */
#endif
