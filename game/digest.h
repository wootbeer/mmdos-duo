/* digest.h - the state digest: the canonical game state at the end of each game frame, as one
 * hash (docs/ENGINE.md, "State digest"). Each game lists the parts of its memory that make up its
 * state (game/mm1/digest.c, game/mm3/digest.c): its variables, objects, map and tile tables,
 * camera and screen state, sprite queue, sound pointer, random seed (and MM1's stage overlay), and
 * not what the drivers own (tile and sprite buffers, row tables, the sprite being drawn), video
 * memory, the stack, the LZW table or file buffers. The regions were chosen with RIG_WRITERS
 * (rig/verify.c, tools/writers.py). The rig writes a trace of digests with -S (rig/main.c), and
 * tools/statediff.py compares two. */
#ifndef GAME_DIGEST_H
#define GAME_DIGEST_H
#include <stdint.h>

/* a part of the state: seg names the game's segment ("data", "code", "ovl"; "ds", "map"),
   off is the offset in it, lin where it is now */
typedef struct { const char *seg; uint16_t off; uint32_t len, lin; } StateRegion;
#define STATE_REGIONS_MAX 16

/* FNV-1a, 64 bits */
#define STATE_HASH_INIT 0xCBF29CE484222325ull
static inline uint64_t state_hash(uint64_t h, const uint8_t *p, uint32_t n)
{
    while (n--) h = (h ^ *p++) * 0x100000001B3ull;
    return h;
}

/* a game's parts of its memory, as it lists them: a segment (para from the game's base
   paragraph, named seg), an offset and a length */
typedef struct { const char *seg; uint16_t para, off; uint32_t len; } StatePart;
/* the regions (r) of n parts from the base paragraph now; returns n */
static inline int state_regions_of(StateRegion *r, const StatePart *p, int n, uint16_t base)
{
    for (int i = 0; i < n; i++)
        r[i] = (StateRegion){ p[i].seg, p[i].off, p[i].len, (((uint32_t)(base + p[i].para) << 4) + p[i].off) & 0xFFFFF };  /* LIN */
    return n;
}
/* the digest over a game's regions now */
static inline uint64_t state_digest_of(const uint8_t *memory, int (*regions)(StateRegion *r))
{
    StateRegion r[STATE_REGIONS_MAX];
    int n = regions(r);
    uint64_t h = STATE_HASH_INIT;
    for (int i = 0; i < n; i++) h = state_hash(h, memory + r[i].lin, r[i].len);
    return h;
}

/* the regions now (n of them), and the digest over them */
int mm1_state_regions(StateRegion *r);
uint64_t mm1_state_digest(void);
int mm3_state_regions(StateRegion *r);
uint64_t mm3_state_digest(void);
/* called at the end of each game frame (mm1_frame_end, MM3's frame_finish) when set */
extern void (*mm1_frame_hook)(void);
extern void (*mm3_frame_hook)(void);

/* save states (game/resume.h): each game's C statics a snapshot holds besides the machine
   (lists of GameVar, NULL at the end; in context.c), and its main, which a run taken up again
   from a safe point starts in */
#include "resume.h"
extern const GameVar *const mm1_saved_vars[];
extern const GameVar *const mm3_saved_vars[];
void mm1_main(void);
void mm3_main(void);
#endif
