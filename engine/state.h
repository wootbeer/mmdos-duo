/* state.h - save states, quick restart and rewind (state.c).
 * A run can only restart where its C call chain is known: at a safe point (game/resume.h) or the
 * EXE's entry. So a state is the snapshot of the latest safe point, the input given since, the
 * display frame and the sound and scene at that frame. Loading replays from the safe point to the
 * frame silently, so the run after a load is the run after the save, frame for frame.
 * A file is a header (magic, version, game, EXE size and hash, machine size, frame) and the
 * state, run-length packed; one from another game, EXE or build layout is refused. */
#ifndef ENG_STATE_H
#define ENG_STATE_H
#include <stddef.h>
#include <stdint.h>

typedef struct EngState EngState;

/* the running game, between two frames (after the frame's input); NULL: no game or no memory */
EngState *eng_state_capture(void);
/* go back to it: 1 done; 0 not a state of the game running (nothing changed) */
int eng_state_apply(const EngState *s);
void eng_state_free(EngState *s);
/* Widescreen "Wide": the view's extension the last applied state was taken with. A state of the
   other mode is not refused: the game takes the current setting at its next safe point. */
int eng_state_view_extra(void);

/* files; on failure err says why */
int eng_state_write(const EngState *s, const char *path, char *err, size_t n);
EngState *eng_state_read(const char *path, char *err, size_t n);
/* capture and write; read and apply */
int eng_state_save(const char *path, char *err, size_t n);
int eng_state_load(const char *path, char *err, size_t n);

/* quick restart: back to the first frame of the stage being played; 0 if none yet */
int eng_state_restart(void);

/* rewind: a state every `every` display frames in a ring of up to `keep`, each packed against
   the one before; eng_rewind_back goes back to the latest and drops it (0: none left) */
void eng_rewind_setup(int every, int keep);
void eng_rewind_clear(void);
int eng_rewind_back(void);

/* the engine's side (engine.c) */
void eng_state_start(void);             /* a game was started: the first snapshot (its entry) */
void eng_state_stop(void);              /* the game stopped */
void eng_state_input(int kind, int a, int b, int c, int d);   /* input given (logged) */
enum { ENG_IN_KEY = 1, ENG_IN_JOY, ENG_IN_POKE8, ENG_IN_POKE16 };
void eng_state_between(void);           /* between two frames, before the next one runs */
#endif
