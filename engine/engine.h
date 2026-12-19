/* engine.h - the engine both games run on, without SDL (docs/ENGINE.md). The platform picks a
 * GameModule and runs it one display frame at a time (eng_frame); between frames it shows the
 * picture, plays the sound and gives input. The game runs on its own stack (fiber.h). */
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

/* a game on the engine */
typedef struct GameModule {
    const char *id;                     /* "mm1", "mm3": also the [music] keys' prefix */
    const char *title, *exe;
    long exe_size;                      /* the EXE's size, to know it under another name */
    int  (*load)(const struct GameModule *g, const char *dir);   /* the EXE into memory; 1 done */
    void (*run)(void);                  /* runs the game until it goes back to DOS (NULL: from the EXE's entry) */
    void (*main)(void);                 /* its C main, where a run resumed at a safe point starts (game/resume.h) */
    const GameVar *const *saved;        /* its C statics for snapshots (lists, NULL-terminated) */
    uint64_t (*digest)(void);           /* the canonical game state (game/digest.h) */
    void (**frame_hook)(void);          /* called at each game frame end, when set */
    const EngVideoOps *video;           /* the map and the camera's limits, for the Enhanced picture (scene.h) */
    uint16_t sound_lists;               /* where its sound lists are (words, data segment) */
    int nsounds;
    const uint8_t *sound_kinds;         /* ENG_KIND_* of each sound */
    uint16_t jingles;                   /* bit n: sound n is a jingle (muted under a track if asked) */
    const EngContextHooks *context;     /* the screen shown (read-only) */
    /* the converted routines (game/lift.h) */
    const Lifted *lifted; const int *nlifted;
    uint16_t code_para, data_para;
    /* the PC joystick's one-shot length at rest and its reach either way, in 4-instruction steps
       (ports.c); 0, 0 means 40 and 30 */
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
/* run the game until its next display frame ends: 1, then show it, render its sound and give
   input; 0 if it went back to DOS (it is stopped) */
int eng_frame(void);
/* after eng_frame and its input: run on to the end of the retrace, where the picture is as the
   display shows it (the EGA panning is set in the retrace); 0 if the game ended. The game runs
   the same either way. */
int eng_picture(void);
/* stop the game where it is (between two frames) */
void eng_stop(void);
/* the game speed, in percent of the original's (machine time to real time; the game itself is
   the same at any speed). The sound slows with it at the same pitch. */
void eng_set_speed(int percent);
int eng_speed(void);
/* the sound's clock, for eng_audio_render: the machine's at 100% */
double eng_audio_clock(void);
void eng_audio_clock_loaded(void);     /* the state's sound was put back (state.c) */

/* input: a key (PC scancode set 1, 80h set on release), the joystick (-1, 0, 1, two buttons) */
void eng_key(uint8_t scancode);
/* 1 if the game was given this key down and not up (after a state load the platform releases
   the others) */
int eng_key_held(uint8_t scancode);
void eng_joystick(int x, int y, int b1, int b2);
/* tests (--pokes): a byte or word into the game's data segment, logged with the input */
void eng_poke(uint16_t off, uint16_t val, int word);
uint16_t eng_peek16(uint16_t off);     /* a word of the game's data segment */

/* Widescreen "Wide" (game/shared/view.h; it changes play): the pixels the play area reaches beyond
   the original view on each side, 0 for the original. The game takes it at its next safe point.
   eng_view_extra_now is the value in use now (0 where Wide falls back, e.g. a boss room). */
void eng_set_view_extra(int px);
int eng_view_extra_want(void);
int eng_view_extra_now(void);

/* log the screen and its [music] keys at each display frame (--log-context) */
int eng_log_context(const char *path);
void eng_log_close(void);

/* the state trace, as rig -S writes it, to check that the enhancements do not change play */
int eng_state_log(const char *path);
void eng_state_close(void);
#endif
