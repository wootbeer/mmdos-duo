/* engine.h - the engine both games run on (docs/ENGINE.md), without SDL: the platform (platform/)
 * gives it an EngineHost and picks a GameModule; the engine loads the game, runs it, and calls
 * the host at the end of each display frame to show it, play its sound and take input.
 *
 *   engine/clock     virtual time, timer, interrupts  engine/image   memory, the EXE, DOS blocks, snapshots
 *   engine/display   EGA, CGA, Tandy, text, video BIOS engine/ports  I/O ports, keyboard, joystick
 *   engine/dos       BIOS and DOS services           engine/files   game files in any case, open files
 *   engine/cpu       registers (scratch), memory bus engine/lift    the converted routines' dispatch
 *   engine/exepack   EXEPACK unpacking in C          engine/audio   speaker, effects, music, mixer
 *   engine/context   the screen shown, for music      engine/games.c the two GameModules
 *   engine/scene     the scene tap, the Enhanced picture
 *
 * The test rig (rig/) runs the originals on the same machine, with its interpreter. Phases 1-3:
 * the game owns its loop (run); the clock calls the host from inside it (EngineHost.frame). */
#ifndef ENG_ENGINE_H
#define ENG_ENGINE_H
#include <stdint.h>
#include <setjmp.h>
#include "clock.h"
#include "image.h"
#include "files.h"
#include "context.h"
#include "scene.h"
#include "audio/audio.h"
#include "../game/lift.h"

typedef struct Engine Engine;           /* (one engine, the running one: there is no state to pass yet) */
typedef struct EngInput EngInput;       /* Phase 4 */
typedef struct EngTrace EngTrace;

/* what the platform does for the engine */
typedef struct EngineHost {
    /* a display frame of the game ended: show it, make its sound (eng_audio_render), take
       input (eng_key, eng_joystick). It may leave the game with eng_leave */
    void (*frame)(void);
} EngineHost;

/* a game on the engine */
typedef struct GameModule {
    const char *id;                     /* "mm1", "mm3": also the [music] keys' prefix */
    const char *title, *exe;
    int  (*load)(const struct GameModule *g, const char *dir);   /* the EXE into memory, ready to run; 1 done */
    void (*run)(void);                  /* Phases 1-3: runs the game until it goes back to DOS */
    int  (*step)(const EngInput *in);   /* Phase 4 on: one display frame; NULL until then */
    uint64_t (*digest)(void);           /* the canonical game state (game/digest.h) */
    void (**frame_hook)(void);          /* called at each game frame end, when set */
    const EngVideoOps *video;           /* the map and the camera's limits, for the Enhanced picture (scene.h) */
    uint16_t sound_lists;               /* where its sound lists are (words, data segment) */
    int nsounds;
    const uint8_t *sound_kinds;         /* ENG_KIND_* of each sound */
    uint16_t jingles;                   /* bit n: sound n is a jingle (muted under a track if asked) */
    const EngContextHooks *context;     /* the screen shown (read-only) */
    /* how the converted routines go in: game/lift.h */
    const Lifted *lifted; const int *nlifted;
    uint16_t code_para, data_para;
} GameModule;

extern const GameModule mm1_module, mm3_module;
extern const GameModule *const eng_games[];
#define ENG_NGAMES 2

/* 1 if dir holds the game (its EXE, any letter case) */
int eng_game_in(const GameModule *g, const char *dir);
/* load the game from dir and make it the one running; 1 done */
int eng_start(const GameModule *g, const char *dir, const EngineHost *host);
const GameModule *eng_game(void);       /* the one running, or NULL */
/* run it until it goes back to DOS (0) or the host leaves (1, from eng_leave) */
int eng_run(void);
/* from inside EngineHost.frame: stop the game, eng_run returns 1. Does not come back */
void eng_leave(void);

/* input: a key (PC scancode, set 1; 80h set when let go), the PC joystick (-1, 0, 1 and its
   two buttons) */
void eng_key(uint8_t scancode);
void eng_joystick(int x, int y, int b1, int b2);

/* the screen now as the context hook sees it, and its [music] keys; written at each display
   frame to the log, if one is open (--log-context) */
const EngContext *eng_context(void);
int eng_log_context(const char *path);
void eng_log_close(void);

/* the state trace (as rig -S writes it: display frame, game frame, digest at each game frame
   end), for the check that the enhancements only change what is seen and heard */
int eng_state_log(const char *path);
void eng_state_close(void);
#endif
