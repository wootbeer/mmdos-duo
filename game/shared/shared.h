/* shared.h - code the two games share (game/shared/): where MM1 and MM3 do exactly the same
 * thing, one function does it for both, with what differs between them as parameters (a
 * per-game rules struct: table addresses, flag bits, limits, list sizes). Each game keeps its
 * own @lift wrappers and plain functions, which call these, so the verifier still checks every
 * call of both games against their originals (docs/ENGINE.md, "Phase 6: shared code").
 *
 * The games keep their data in different segments: MM1 its variables in its code segment
 * (game_dseg) and the map and the screen state in far segment 0000 (the load segment); MM3 all
 * in one segment (game_dseg) but the map, which has a segment of its own. So a place in a
 * game's memory is a ShAddr: a paragraph relative to game_dseg and an offset.
 *
 * Names here start with sh_ / Sh (one binary holds both games). Not read by tools/c_calls.py:
 * nothing here calls a game's converted routines (only through function pointers the games
 * pass, which their own C names). */
#ifndef SHARED_H
#define SHARED_H
#include <stddef.h>
#ifndef GAME_PLAIN
#define GAME_PLAIN                      /* plain C: no registers in the client (game/x86.h) */
#endif
#include "../x86.h"

/* a place in the game's memory: segment game_dseg + para, offset off */
typedef struct { int16_t para; uint16_t off; } ShAddr;
static inline uint16_t sh_seg(ShAddr a) { return (uint16_t)(game_dseg + a.para); }
/* the byte at a + i (the offset wraps at 64K, as the 8086's does) */
static inline uint8_t *sh_at(ShAddr a, uint16_t i) { return &cpu.memory[LIN(sh_seg(a), (uint16_t)(a.off + i))]; }
static inline uint8_t sh_byte(ShAddr a, uint16_t i) { return *sh_at(a, i); }
static inline u16a *sh_word(ShAddr a, uint16_t i) { return (u16a *)sh_at(a, i); }
static inline s16a *sh_sword(ShAddr a, uint16_t i) { return (s16a *)sh_at(a, i); }

/* ---- the screen state: laid out the same in both games up to its width (MM1 Mm1Screen at
   0000:87F0, MM3 Mm3Screen at 593C; MM1 has more fields after it) ---- */
GAME_VIEW_BEGIN
/* the sprite the driver is drawing */
typedef struct GAME_VIEW ShSpriteDraw {
    uint8_t  mirror, cols, rows;
    uint16_t height, stride, shift, src_skip, dst_skip;
} ShSpriteDraw;
/* a page: where it shows the map, where it is, and the camera */
typedef struct GAME_VIEW ShView {
    uint16_t map_at;            /* the map byte at its top left */
    uint16_t page;              /* EGA: its offset in A000; CGA, Tandy: its buffer's segment */
    uint16_t aux;               /* MM1: Tandy's masks' segment; MM3: Tandy's background copy */
    uint16_t x, col, fine_x;    /* the camera: pixels, tiles, pixels into the tile (0-15) */
    uint16_t y, row, fine_y;
} ShView;
typedef struct GAME_VIEW ShScreen {
    uint8_t  vflags;            /* 00 the drivers' VF_* (the games' own) */
    ShSpriteDraw spr;           /* 01 */
    ShView   cur;               /* 0E the page this frame is drawn on (MM1: "shown") */
    ShView   next;              /* 20 the next frame's page, which the scroll moves (MM1: "back") */
    uint16_t copy_from, copy_to, copy_count;    /* 32 the scroll's page copy */
    uint8_t  edges;             /* 38 SH_EDGE_*: the edges that need new tiles */
    uint8_t  tick;              /* 39 counts frames (animated tiles, friction) */
    uint8_t  phase[4];          /* 3A four counters 2..0, each carrying into the next */
    uint16_t width;             /* 3E map bytes a row */
} ShScreen;
GAME_VIEW_END
_Static_assert(sizeof(ShSpriteDraw) == 0x0D, "ShSpriteDraw");
_Static_assert(sizeof(ShView) == 0x12, "ShView");
_Static_assert(sizeof(ShScreen) == 0x40, "ShScreen");
static inline ShScreen *sh_screen(ShAddr a) { return (ShScreen *)sh_at(a, 0); }
enum { SH_EDGE_RIGHT = 1, SH_EDGE_LEFT = 2, SH_EDGE_DOWN = 4, SH_EDGE_UP = 8 };
/* ShScreen.vflags both games' drivers read alike; ShSpriteDraw.mirror, ShSprite.facing */
enum { SH_VF_NO_MASKING = 0x01, SH_VF_OPAQUE = 0x02 };
#define SH_SPR_MIRROR   0x80
/* what both keep right after the screen state (MM1 in Mm1Screen, MM3 as variables of its own) */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW ShScreenMap {
    uint16_t x_max;             /* 40 the camera's limits, the map's height */
    uint16_t height, y_max;
    uint16_t below;             /* 46 map bytes from the view's top row to the row below it */
} ShScreenMap;
GAME_VIEW_END
static inline ShScreenMap *sh_screen_map(ShScreen *s) { return (ShScreenMap *)(s + 1); }

/* a driver's tile draw, tile at seg:at in a page: the games' own plain function of the routine,
   which the shared drivers' code draws through (so tools/c_calls.py, which reads only the games'
   files, still sees each game's calls) */
typedef void ShTileFn(uint8_t tile, uint16_t seg, uint16_t at);

/* what drawing a sprite queue entry did (both games' drivers), for the wrappers */
typedef struct {
    uint8_t drawn;              /* 0: all of it off the left edge */
    uint8_t mirrored;           /* the image was mirrored first */
    uint8_t masked;             /* drawn behind the tiles (not VF_NO_MASKING or VF_OPAQUE) */
    uint16_t src;               /* the rows the blit started from */
    uint16_t at;                /* where the blit started (without the page); not drawn: the row's offset */
    uint16_t cut;               /* not drawn: the columns off the left edge */
    uint16_t over;              /* drawn: its right end past the row (cols + column - row bytes) */
} ShDrawn;

/* ---- sprites: a frame's sprite part, the image header, a queue entry (the same in both) ---- */
GAME_VIEW_BEGIN
/* the sprite part of an animation frame (its bytes 8-11h) */
typedef struct GAME_VIEW ShFrameSprite {
    int16_t  off_x, off_y;      /* the top left from the object's hot spot (off_x mirrored with it) */
    uint16_t width;             /* pixels */
    uint16_t image, image_seg;  /* far pointer to its ShSpriteImage */
} ShFrameSprite;
/* an image: this header, then the rows */
typedef struct GAME_VIEW ShSpriteImage {
    uint8_t  cols, rows;        /* bytes a row (MM1: "units"), rows */
    uint16_t shift;             /* bytes to the copy shifted by 4 pixels (MM1: "size") */
    uint8_t  mirrored;          /* 80h: the rows are stored mirrored now */
} ShSpriteImage;
/* a sprite queue entry */
typedef struct GAME_VIEW ShSprite {
    uint8_t  mode;              /* 00 the driver's VF_* for this draw (the queue's own bits cleared) */
    uint8_t  facing;            /* 01 80h: mirrored */
    uint8_t  cols, rows;        /* 02 bytes a row; the rows to draw */
    uint16_t stride, height;    /* 04 the image's: bytes a row, rows */
    uint16_t shift;             /* 08 the image's */
    uint16_t x;                 /* 0A map pixels */
    uint16_t line;              /* 0C the screen row it starts at, times 2 */
    uint16_t skip;              /* 0E rows of the image above the screen */
    uint16_t data, data_seg;    /* 10 its rows */
} ShSprite;
GAME_VIEW_END
_Static_assert(sizeof(ShFrameSprite) == 0x0A, "ShFrameSprite");
_Static_assert(sizeof(ShSpriteImage) == 5, "ShSpriteImage");
_Static_assert(sizeof(ShSprite) == 0x14, "ShSprite");
/* God mode (the client's settings; game/shared/keyboard.c): the player takes no damage, as with
   the setup screens' N, D cheat, and not even from spikes. But a pit still kills: its deadly row
   is tiles he falls through, not ones he lands on, so each frame god_pit_frame is told whether he
   is falling through deadly tiles, and after a few frames of it god_spared() lets the death
   through (else he falls on through the map, below the stage). Never in the rig */
#if GAME_LIFT
#define GOD_MODE 0
#define god_pit_frame(falling_deadly) ((void)(falling_deadly))
#define god_spared() 0
#else
extern int game_god_mode;
#define GOD_MODE game_god_mode
void god_pit_frame(int falling_deadly);
int god_spared(void);
#endif
#endif
