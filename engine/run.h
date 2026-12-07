/* run.h - engine.c's control of a game run, for save states (state.c). Not a public header */
#ifndef ENG_RUN_H
#define ENG_RUN_H
#include <stdint.h>
#include "../game/resume.h"

/* replace the run with one from safe point `point` (0: the EXE's entry), the machine as it is
   now; the next eng_frame starts it. 1 done */
int eng_run_from(int point);
/* a load's run to its frame: no sound, no scene, no music, nothing written to the logs */
void eng_replay(int on);
int eng_replaying(void);
/* the engine's own state a snapshot holds (the state trace's count, the screen seen, the keys
   held) */
extern const GameVar eng_vars[];
/* the EXE of the game running: its size and FNV-1a hash */
uint32_t eng_exe_size(void);
uint64_t eng_exe_hash(void);
#endif
