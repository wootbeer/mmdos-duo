/* resume.h - safe points: places in the games' loops where a run can resume from a snapshot of the
 * machine (save states, engine/state.c). At a safe point the C call chain is short and known and
 * no state lives in C locals. To resume, the game's main is called with game_resume.point set and
 * each function on the chain jumps straight to where it was; the one that reaches the point
 * clears it. Statics that live across a safe point are listed as GameVar so snapshots hold them.
 */
#ifndef GAME_RESUME_H
#define GAME_RESUME_H
#include <stdint.h>

typedef struct { int point; } GameResume;
extern GameResume game_resume;          /* the safe point a run starts from (0: the EXE's entry) */
extern void (*game_safe_point_hook)(int point);

static inline void game_safe_point(int point)
{
    if (game_safe_point_hook) game_safe_point_hook(point);
}

/* events the engine listens for (a stage's start, for quick restart) */
enum { GAME_EV_STAGE = 1 };            /* a stage starts: its first frame comes next */
extern void (*game_event_hook)(int ev);
static inline void game_event(int ev)
{
    if (game_event_hook) game_event_hook(ev);
}

/* 1 (and clears it) if the run is resuming from safe point `point` */
static inline int game_resume_at(int point)
{
    if (game_resume.point != point) return 0;
    game_resume.point = 0;
    return 1;
}

/* a C static a snapshot must hold besides the machine; a list ends with { 0, 0 } */
typedef struct GameVar { void *p; unsigned n; } GameVar;
#endif
