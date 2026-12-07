/* fiber.c - the game's own stack (fiber.h): Windows fibers, or a second thread with a strict
 * hand-off. One stack serves every game run: a run (fn) ends by returning, and the stack waits
 * for the next. */
#include "fiber.h"
#include <stddef.h>

#define FIBER_STACK (16u << 20)         /* the converted C nests its routines deeply */

static void (*fiber_fn)(void);
static int fiber_finished = 1;

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600             /* IsThreadAFiber */
#endif
#include <windows.h>

static LPVOID host_fiber, game_fiber;

static VOID CALLBACK fiber_main(LPVOID arg)
{
    (void)arg;
    for (;;) {                          /* a fiber's function must not return: it would end the thread */
        void (*fn)(void) = fiber_fn;
        fiber_fn = NULL;
        if (fn) fn();
        fiber_finished = 1;
        SwitchToFiber(host_fiber);
    }
}

int eng_fiber_start(void (*fn)(void))
{
    if (!host_fiber) host_fiber = IsThreadAFiber() ? GetCurrentFiber() : ConvertThreadToFiber(NULL);
    if (!host_fiber) return 0;
    if (!game_fiber) game_fiber = CreateFiber(FIBER_STACK, fiber_main, NULL);
    if (!game_fiber) return 0;
    fiber_fn = fn;
    fiber_finished = 0;
    return 1;
}

void eng_fiber_resume(void) { if (!fiber_finished) SwitchToFiber(game_fiber); }
void eng_fiber_yield(void) { SwitchToFiber(host_fiber); }
int eng_fiber_on(void) { return game_fiber && GetCurrentFiber() == game_fiber; }

#else
#include <pthread.h>

static pthread_t game_thread;
static int thread_made;
static pthread_mutex_t fiber_mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t fiber_cv = PTHREAD_COND_INITIALIZER;
static int fiber_turn;                  /* 0: the platform runs, 1: the game */

/* give the turn to the other side and wait for it to come back */
static void hand_over(int to)
{
    pthread_mutex_lock(&fiber_mu);
    fiber_turn = to;
    pthread_cond_broadcast(&fiber_cv);
    while (fiber_turn == to) pthread_cond_wait(&fiber_cv, &fiber_mu);
    pthread_mutex_unlock(&fiber_mu);
}

static void *fiber_main(void *arg)
{
    (void)arg;
    pthread_mutex_lock(&fiber_mu);
    while (fiber_turn != 1) pthread_cond_wait(&fiber_cv, &fiber_mu);
    pthread_mutex_unlock(&fiber_mu);
    for (;;) {
        void (*fn)(void) = fiber_fn;
        fiber_fn = NULL;
        if (fn) fn();
        fiber_finished = 1;
        hand_over(0);
    }
    return NULL;
}

int eng_fiber_start(void (*fn)(void))
{
    if (!thread_made) {
        pthread_attr_t a;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, FIBER_STACK);
        int bad = pthread_create(&game_thread, &a, fiber_main, NULL);
        pthread_attr_destroy(&a);
        if (bad) return 0;
        pthread_detach(game_thread);
        thread_made = 1;
    }
    fiber_fn = fn;
    fiber_finished = 0;
    return 1;
}

void eng_fiber_resume(void) { if (!fiber_finished) hand_over(1); }
void eng_fiber_yield(void) { hand_over(0); }
int eng_fiber_on(void) { return thread_made && pthread_equal(pthread_self(), game_thread); }
#endif

int eng_fiber_done(void) { return fiber_finished; }
int eng_fiber_begun(void) { return !fiber_fn; }
