/* fiber.h - the game's own stack (engine/fiber.c), so that the engine can run the game one display
 * frame at a time (eng_frame, engine.h) without changing the game's code: the converted C keeps
 * its loops and waits, and at the end of each display frame (deep inside them) it hands control
 * back to the platform, which comes back for the next frame. The two take turns: only one of
 * them ever runs, so they share the engine's state with no locking.
 *
 * Backends: Windows fibers (CreateFiber/SwitchToFiber); elsewhere (Linux, macOS, Android, a web
 * build with pthreads) a second thread with a strict hand-off (a mutex and a condition
 * variable), which costs two thread switches a frame. */
#ifndef ENG_FIBER_H
#define ENG_FIBER_H

/* the platform's side: run fn on the game's stack from the next resume (the last one must have
   finished); 0 if the stack could not be made */
int eng_fiber_start(void (*fn)(void));
/* run the game's stack until it yields or its fn returns */
void eng_fiber_resume(void);
/* 1 once fn has returned (nothing left to resume) */
int eng_fiber_done(void);
/* 1 once fn has begun (a fn started but not yet resumed can be replaced by eng_fiber_start) */
int eng_fiber_begun(void);

/* the game's side: back to the platform until the next resume */
void eng_fiber_yield(void);
/* 1 when called on the game's stack */
int eng_fiber_on(void);
#endif
