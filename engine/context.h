/* context.h - which screen a game shows, for custom music (docs/ENGINE.md, "Custom music").
 * Each game's read-only hook (game/<game>/context.c) watches the converted routines it enters,
 * since some screens differ only by where the program is, and reads its variables each frame.
 * context.c turns an EngContext into the [music] keys. */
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
    const char *master;     /* its Robot Master, another name for it ("bitman"), else NULL */
    int stage_no;           /* the robot master's stage 1..6 (MM3) or 1..3 (MM1); 0 else */
    int part;               /* Wily's stage: its part, from 1; 0 else */
    int boss;               /* a boss is being fought */
} EngContext;

/* a game's context hook (game/<game>/context.c); it never writes the game's memory */
typedef struct {
    void (*reset)(void);                /* the game starts */
    void (*routine)(const Lifted *l);   /* the game enters this converted routine */
    void (*game_frame)(void);           /* a game frame ended (the state digest's hook) */
    void (*frame)(EngContext *c);       /* a display frame ended: the screen now */
    int (*sound_now)(void);             /* the sound playing (0..12), -1 if none */
    int (*screen_x)(int map_x);         /* where map x (pixels) is on the screen now, 0..319 at the edges */
} EngContextHooks;
extern const EngContextHooks mm1_context_hooks, mm3_context_hooks;

/* the [music] keys for a context, most particular first, NULL-terminated. A "keep" entry means
   the music playing goes on if nothing before it is mapped. keys holds ENG_CTX_KEYS_MAX */
#define ENG_CTX_KEYS_MAX 24
int eng_context_keys(const char *game, const EngContext *c, char keys[][64], const char **list);
/* a line for the log: "stage sewer part 0 boss" */
void eng_context_describe(const EngContext *c, char *out, int n);
#endif
