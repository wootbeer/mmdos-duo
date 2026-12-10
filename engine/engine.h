/* engine.h - the engine both games run on (docs/ENGINE.md), without SDL: the platform (platform/)
 * picks a GameModule; the engine loads the game and runs it a display frame at a time
 * (eng_frame); between two frames the platform shows the frame, plays its sound and gives input.
 *
 *   engine/clock     virtual time, timer, interrupts  engine/image   memory, the EXE, DOS blocks, snapshots
 *   engine/display   EGA, CGA, Tandy, text, video BIOS engine/ports  I/O ports, keyboard, joystick
 *   engine/dos       BIOS and DOS services           engine/files   game files in any case, open files
 *   engine/cpu       registers (scratch), memory bus engine/lift    the converted routines' dispatch
 *   engine/exepack   EXEPACK unpacking in C          engine/audio   speaker, effects, music, mixer
 *   engine/context   the screen shown, for music      engine/games.c the two GameModules
 *   engine/scene     the scene tap, the Enhanced picture engine/fiber   the game's own stack
 *
 * The test rig (rig/) runs the originals on the same machine, with its interpreter. The game
 * keeps its own loops (the converted C is unchanged); it runs on its own stack (fiber.h), and
 * the end of each display frame hands control back to the platform. */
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
#include "state.h"

typedef struct Engine Engine;           /* (one engine, the running one: there is no state to pass yet) */
typedef struct EngTrace EngTrace;

/* a game on the engine */
typedef struct GameModule {
    const char *id;                     /* "mm1", "mm3": also the [music] keys' prefix */
    const char *title, *exe;
    int  (*load)(const struct GameModule *g, const char *dir);   /* the EXE into memory, ready to run; 1 done */
    void (*run)(void);                  /* runs the game until it goes back to DOS (NULL: from the EXE's entry) */
    void (*main)(void);                 /* its C main: a run taken up again at a safe point starts in it (game/resume.h) */
    const GameVar *const *saved;        /* its C statics a snapshot holds (lists, NULL at the end) */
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
    /* the PC joystick's travel (ports.c): the one-shot's length at rest and how much the stick
       moves it either way, in 4-instruction steps; 0, 0: 40 and 30 */
    int joy_mid, joy_reach;
    uint16_t slowdown_loc;              /* the F1/F2 slowdown (word, data segment) */
} GameModule;

extern const GameModule mm1_module, mm3_module;
extern int game_god_mode;              /* game/shared/shared.h: God mode, set by the client */
extern unsigned long eng_game_frames;   /* game frames ended so far (the frame rate shown) */
extern const GameModule *const eng_games[];
#define ENG_NGAMES 2

/* 1 if dir holds the game (its EXE, any letter case) */
int eng_game_in(const GameModule *g, const char *dir);
/* load the game from dir and make it the one running (any game running is stopped); 1 done */
int eng_start(const GameModule *g, const char *dir);
const GameModule *eng_game(void);       /* the one running, or NULL */
/* run the game until its next display frame ends: 1, then show it, make its sound
   (eng_audio_render) and give input (eng_key, eng_joystick); 0: it went back to DOS (it is
   stopped) */
int eng_frame(void);
/* after eng_frame (and the input for the next frame): run on to the end of the retrace, where
   the picture is as the display shows it (the EGA's panning is set in the retrace); 0 if the
   game ended. The game's own course is the same either way */
int eng_picture(void);
/* stop the game where it is (between two frames) */
void eng_stop(void);

/* input: a key (PC scancode, set 1; 80h set when let go), the PC joystick (-1, 0, 1 and its
   two buttons) */
void eng_key(uint8_t scancode);
/* 1 if the game has been given this key down and not up (after loading a state, the keys the
   game holds may not be the ones held now: the platform lets go of the others) */
int eng_key_held(uint8_t scancode);
void eng_joystick(int x, int y, int b1, int b2);
/* tests (--pokes): a byte or a word into the game's data segment, as the rig's script pokes do
   (logged with the input, so a state's replay makes it too) */
void eng_poke(uint16_t off, uint16_t val, int word);
uint16_t eng_peek16(uint16_t off);     /* a word of the game's data segment */

/* Widescreen "Wide" (game/shared/view.h; it changes play): the pixels the play area reaches
   beyond the original view on each side, 0 for the original. The game takes it at its next safe
   point (game/resume.h), so a snapshot holds the value its frame was played with and a run from
   it plays the same (engine/state.c). eng_view_extra_now: what the game's tests take now (0 where
   Wide falls back: a stage not converted, a boss room), for the picture; read only */
void eng_set_view_extra(int px);
int eng_view_extra_want(void);
int eng_view_extra_now(void);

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
