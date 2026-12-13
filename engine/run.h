/* run.h - engine.c's control of a game run, for save states (state.c). Not a public header */
#ifndef ENG_RUN_H
#define ENG_RUN_H
#include <stdint.h>
#include "../game/resume.h"

/* restart the run from safe point `point` (0: the EXE's entry) on the machine as it is now; the
   next eng_frame starts it. 1 done */
int eng_run_from(int point);
/* a state load's replay to its frame: no sound, scene, music or logging */
void eng_replay(int on);
int eng_replaying(void);
/* the engine's own state for snapshots */
extern const GameVar eng_vars[];
/* the running game's EXE: size and FNV-1a hash */
uint32_t eng_exe_size(void);
uint64_t eng_exe_hash(void);
#endif
