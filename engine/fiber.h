/* fiber.h - the game's own stack (fiber.c), so the game's C keeps its loops and still hands control
 * back to the platform at the end of each display frame. Only one side runs at a time, so they
 * share state without locking. Windows uses fibers; elsewhere a second thread with a strict
 * hand-off (mutex and condition variable). */
#ifndef ENG_FIBER_H
#define ENG_FIBER_H

/* the platform's side: run fn on the game's stack from the next resume (the previous fn must have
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
