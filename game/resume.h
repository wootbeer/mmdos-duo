/* resume.h - safe points: places in the games' loops where a run can be taken up again from a
 * snapshot of the machine (save states, engine/state.c).
 *
 * The converted C keeps the original's loops and waits, so a run's state is the machine (memory,
 * registers, time, the video card...) plus where the C is: its call chain and the locals live in
 * it. At a safe point that chain is known and short (the main loop and the screen it runs) and
 * nothing lives in C locals, so a run can start again there: the game's main is called with
 * game_resume.point set, and each function on the chain jumps (goto) straight to the place it
 * was at, skipping what it had done before (it is in the snapshot). The function that reaches
 * the safe point clears game_resume.point. Locals that live across a safe point are file
 * statics, listed in the game's saved variables (GameVar), so they go into the snapshot too.
 *
 * game_safe_point() costs nothing when no one listens (the rig: game_safe_point_hook is NULL)
 * and changes nothing in the game: the engine only copies the machine there. */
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

/* things the engine may want to know of (save states: a stage's start, for its quick restart) */
enum { GAME_EV_STAGE = 1 };            /* a stage starts: its first frame comes next */
extern void (*game_event_hook)(int ev);
static inline void game_event(int ev)
{
    if (game_event_hook) game_event_hook(ev);
}

/* 1 (and cleared) if the run is starting again from safe point `point` */
static inline int game_resume_at(int point)
{
    if (game_resume.point != point) return 0;
    game_resume.point = 0;
    return 1;
}

/* a game's own variables that a snapshot must hold besides the machine (C statics the game
   keeps across frames); a list ends with { 0, 0 } */
typedef struct GameVar { void *p; unsigned n; } GameVar;
#endif
