/* context.h - what screen a game shows, for custom music (docs/ENGINE.md, "Custom music").
 *
 * Each game has a read-only context hook (game/mm1/context.c, game/mm3/context.c): it never
 * writes the game's memory. It learns the screen from two things: the converted routines the
 * game enters (the engine passes each one on: the setup screen's drawing, a picture loaded, a
 * stage loaded, the player's frame, the weapon menu, the boss's energy bar, ...), since in
 * the original several screens differ only by where the program is, not by any variable; and
 * the game's variables, read at each display frame (the stage, the part of Wily's stage, the
 * player dying, the boss beaten, the picture's file). engine/context.c turns an EngContext into
 * the keys the [music] section maps. */
#ifndef ENG_CONTEXT_H
#define ENG_CONTEXT_H
#include <stdint.h>
#include "../game/lift.h"

enum {
    ENG_CTX_NONE,           /* nothing yet */
    ENG_CTX_SETUP,          /* the setup screen (text mode) */
    ENG_CTX_TITLE,          /* the title pictures */
    ENG_CTX_STAGE_SELECT,
    ENG_CTX_WILY_INTRO,     /* MM1's skull before Wily's stage, MM3's castle picture */
    ENG_CTX_STAGE,          /* in a stage: see stage, part, boss */
    ENG_CTX_STAGE_CLEAR,    /* the boss is beaten (the game's own jingle, the sparkles) */
    ENG_CTX_DEATH,          /* the player dies */
    ENG_CTX_WEAPON_GET,     /* "you got ...": the weapon got screen */
    ENG_CTX_WEAPON_MENU,
    ENG_CTX_PAUSE,          /* F9, and MM3's quit question */
    ENG_CTX_GAME_OVER,
    ENG_CTX_ENDING,
    ENG_CTX_COUNT
};
extern const char *const eng_ctx_names[ENG_CTX_COUNT];  /* "setup", "title", ... */

typedef struct {
    int screen;             /* ENG_CTX_* */
    const char *stage;      /* in a stage: its name ("sewer", "volt", "wily"), else NULL */
    int stage_no;           /* the robot master's stage 1..6 (MM3) or 1..3 (MM1); 0 else */
    int part;               /* Wily's stage: its part, from 1; 0 else */
    int boss;               /* a boss is being fought */
} EngContext;

/* a game's context hook (game/<game>/context.c). Read-only: none writes the game's memory */
typedef struct {
    void (*reset)(void);                /* the game starts */
    void (*routine)(const Lifted *l);   /* the game enters this converted routine */
    void (*game_frame)(void);           /* a game frame ended (the state digest's hook) */
    void (*frame)(EngContext *c);       /* a display frame ended: the screen now */
    int (*sound_now)(void);             /* the sound playing (0..12), -1 if none */
    int (*screen_x)(int map_x);         /* where map x (pixels) is on the screen now, 0..319 at the edges */
} EngContextHooks;
extern const EngContextHooks mm1_context_hooks, mm3_context_hooks;

/* the keys for a context of game id, most particular first, NULL-terminated; "keep" in the
   list means: unmapped up to there, what plays, plays on. keys must hold ENG_CTX_KEYS_MAX */
#define ENG_CTX_KEYS_MAX 24
int eng_context_keys(const char *game, const EngContext *c, char keys[][64], const char **list);
/* a line for the log: "stage sewer part 0 boss" */
void eng_context_describe(const EngContext *c, char *out, int n);
#endif
