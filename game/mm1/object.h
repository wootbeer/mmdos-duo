/* object.h - Mega Man (MM1)'s game data as C types: the objects (the player, his shots, the
 * explosion's pieces, and the stage overlay's enemies and items), their animation frames, the
 * sprite queue, the stage map and its tile tables, and the camera and video state. Views over
 * the emulated memory (GAME_VIEW in x86.h): the game keeps these at fixed places, and the
 * verifier compares that memory, so the data stays there and C reads and writes it through these.
 *
 * MM1 is not one segment as MM3 is. Its variables are at the start of its code segment, and
 * the rest is in far buffers:
 *   - code segment 0FFA (SEG_CODE0 = game_dseg, so V8/V16/VPTR): the game's variables, the
 *     player, his shots and the explosion's pieces, the player's and the shots' frames, the
 *     sprite queue;
 *   - data segment 0000 (SEG_DATA0): the map's row table, the video state and the camera
 *     (87F0-8837), the tile tables and the map (from 89F4);
 *   - the stage overlay, 2FB0 (SEG_STAGE_BUF): its enemies, items and bosses, and their frames;
 *   - a frame's sprite data is anywhere (its far pointer: MEGA.FRM at 1540, the rest at 1FC0).
 * An object's frame is in the segment the object is in (the original reaches both through ds),
 * so the routines that move or draw objects of either kind take the segment with the object:
 * mm1_obj(seg, off), mm1_obj_frame(seg, o). */
#ifndef MM1_OBJECT_H
#define MM1_OBJECT_H
#include "mm1.h"
#include "../shared/shared.h"

/* segments, as paragraphs (the program's segments relative to where it was loaded) */
#define SEG_LOADED      ((uint16_t)(game_dseg - 0x0FFA))
#define SEG_DATA0       SEG_LOADED                      /* 0000: the stage map, row table, scroll state */
#define PARA_DATA0      (-0x0FFA)                       /* the same, from game_dseg (ShAddr, game/shared) */
#define SEG_CODE0       game_dseg                       /* 0FFA: code, and the variables below */
#define SEG_STAGE_BUF   ((uint16_t)(SEG_LOADED + 0x2FB0)) /* 2FB0: the stage overlay (.BIN) */
#define SEG_GFX_BUF     ((uint16_t)(SEG_LOADED + 0x1FC0)) /* 1FC0: graphics (.FRM) */
#define SEG_SPR_BUF     ((uint16_t)(SEG_LOADED + 0x1540)) /* 1540: Mega Man's frames (MEGA.FRM) */

/* ---- an object: 1Ch bytes ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm1Obj {
    uint16_t x, y;              /* 00 the hot spot, in map pixels */
    uint16_t frame;             /* 04 the animation frame shown (an Mm1Frame in the object's segment) */
    uint8_t  energy;            /* 06 0..20h */
    uint8_t  damage;            /* 07 what touching it costs the player */
    uint8_t  phys;              /* 08 PHYS_*; the explosion's pieces: when each one starts */
    uint8_t  flags;             /* 09 OBJ_* */
    union {                     /* 0A */
        uint16_t var[4];        /* the overlay's enemies: their own (where they turn, ...) */
        struct { int16_t step_x, step_y; };     /* the explosion's pieces: their move a frame */
    };
    uint8_t  timer;             /* 12 the player: frames since he was hit */
    uint8_t  anim;              /* 13 animation step (the player: of his walk) */
    uint8_t  count;             /* 14 counts down (ladders, Sonic's bounces, Dyna's fuse, Volt's energy) */
    uint8_t  facing;            /* 15 0 right, FFh left */
    uint16_t state;             /* 16 STATE_* */
    int16_t  vx, vy;            /* 18 speed */
} Mm1Obj;
GAME_VIEW_END
_Static_assert(sizeof(Mm1Obj) == 0x1C, "Mm1Obj is 1Ch bytes");
#define OBJ_SIZE        0x1C

static inline Mm1Obj *mm1_obj(uint16_t seg, uint16_t off) { return (Mm1Obj *)&cpu.memory[LIN(seg, off)]; }
/* the offset of an object in its segment, for register code (si) */
static inline uint16_t mm1_obj_off(uint16_t seg, const Mm1Obj *o)
{
    return (uint16_t)((const uint8_t *)o - &cpu.memory[LIN(seg, 0)]);
}

/* flags */
#define OBJ_ACTIVE      0x80
#define OBJ_HURT        0x20            /* the player: hit, blinking */
#define OBJ_ON_SCREEN   0x10            /* the overlay's enemies */
/* phys: what moving the object takes into account */
#define PHYS_CONVEYORS  0x01
#define PHYS_FRICTION   0x02
#define PHYS_GRAVITY    0x04            /* also: shots do not hit it (Dyna's bomb) */
/* state (the player, and what move_object_y does to any object's) */
#define STATE_RISE      0x007F          /* rising in a jump: a bit shifted up each frame */
#define STATE_FALL      0x0080          /* the rise is over: falling */
#define STATE_JUMP      0x0100          /* in the air: only a ladder top stops the fall */
#define STATE_AIR       (STATE_FALL | STATE_JUMP)
#define STATE_LADDER    0x0200
#define STATE_LADDER_TOP 0x0400         /* getting on or off a ladder at its top */
#define STATE_ON_LADDER (STATE_LADDER | STATE_LADDER_TOP)
#define STATE_MOVES     0x07FF          /* all of the above */

/* the code segment's objects: the player, his three shots (the weapons other than the buster
   use the first), the explosion's five pieces */
#define PLAYER          0x0A17
#define SHOT0           0x0A33
#define SHOT_COUNT      3
#define SHOT_LAST       0x0A6B
#define BLAST0          0x0A87
#define BLAST_PIECES    5
#define BLAST_LAST      0x0AF7          /* the middle one */
static inline Mm1Obj *mm1_cobj(uint16_t off) { return mm1_obj(SEG_CODE0, off); }
static inline Mm1Obj *mm1_player(void) { return mm1_cobj(PLAYER); }
static inline Mm1Obj *mm1_shot(int i) { return mm1_cobj((uint16_t)(SHOT0 + i * OBJ_SIZE)); }
static inline Mm1Obj *mm1_blast(int i) { return mm1_cobj((uint16_t)(BLAST0 + i * OBJ_SIZE)); }

/* ---- an animation frame: 12h bytes; the box around the hot spot, then the sprite ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm1Frame {
    int16_t  left, right, top, bottom;  /* the box, from the hot spot */
    int16_t  spr_x, spr_y;              /* the sprite's top left, from the hot spot (facing right) */
    uint16_t width;                     /* the sprite's width in pixels */
    uint16_t data, data_seg;            /* far pointer to its data (an Mm1SpriteData) */
} Mm1Frame;
GAME_VIEW_END
_Static_assert(sizeof(Mm1Frame) == 0x12, "Mm1Frame is 12h bytes");
#define FRAME_SIZE      0x12
static inline Mm1Frame *mm1_frame(uint16_t seg, uint16_t off) { return (Mm1Frame *)&cpu.memory[LIN(seg, off)]; }
static inline Mm1Frame *mm1_obj_frame(uint16_t seg, const Mm1Obj *o) { return mm1_frame(seg, o->frame); }

/* a sprite's data: this header, then the pixels (and a copy shifted 4 pixels after size bytes) */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm1SpriteData {
    uint8_t  units;             /* bytes a row */
    uint8_t  rows;
    uint16_t size;              /* bytes of pixels: where the shifted copy starts */
    uint8_t  mirrored;          /* 80h: the driver has mirrored the data in place */
} Mm1SpriteData;
GAME_VIEW_END
_Static_assert(sizeof(Mm1SpriteData) == 5, "Mm1SpriteData is 5 bytes");

/* ---- the sprite queue (code segment 0264): what the video driver draws at the end of a frame ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm1Sprite {
    uint8_t  mode;              /* 00 the driver's VF_* bits (the queue's own bits cleared) */
    uint8_t  facing;            /* 01 80h: mirrored */
    uint8_t  units, rows;       /* 02 bytes a row; rows to draw, clipped to the screen */
    uint16_t all_units, all_rows; /* 04 the same, unclipped */
    uint16_t size;              /* 08 Mm1SpriteData.size */
    uint16_t x;                 /* 0A in map pixels */
    uint16_t line;              /* 0C the screen row it starts at, times 2 */
    uint16_t skip;              /* 0E rows cut off at the top */
    uint16_t data, data_seg;    /* 10 its pixels */
} Mm1Sprite;
typedef struct GAME_VIEW Mm1SpriteQueue {
    Mm1Sprite back[32];         /* 0264 QUEUE_BACK (80h): drawn first */
    Mm1Sprite front[32];        /* 04E4 the others: drawn last */
    uint16_t back_end, front_end;   /* 0764 the offsets after the last of each */
    Mm1Sprite one;              /* 0768 QUEUE_ONE (40h): the player, drawn between */
    uint8_t  one_used;          /* 077C */
} Mm1SpriteQueue;
GAME_VIEW_END
_Static_assert(sizeof(Mm1Sprite) == 0x14, "Mm1Sprite is 14h bytes");
_Static_assert(sizeof(Mm1SpriteQueue) == 0x519, "Mm1SpriteQueue");
#define SPRQ            0x0264
#define SPRQ_A          0x0264
#define SPRQ_B          0x04E4
#define SPRQ_ONE        0x0768
#define SPRQ_SIZE       0x14
#define SPRQ_A_LAST     0x04D0          /* the last entry of each list */
#define SPRQ_B_LAST     0x0750
#define QUEUE_ONE       0x40            /* queue_sprite's mode: the single slot */
#define QUEUE_BACK      0x80            /* list A */
static inline Mm1SpriteQueue *mm1_sprq(void) { return (Mm1SpriteQueue *)VPTR(SPRQ); }
static inline Mm1Sprite *mm1_sprite_at(uint16_t off) { return (Mm1Sprite *)VPTR(off); }

/* ---- the stage: the row table (data segment 0000), the tile tables and the map (from 89F4) ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm1Tiles {
    uint8_t kind[256];          /* 89F4 TILE_BREAKABLE and how far it breaks (the drivers: 10h/20h animated) */
    uint8_t flags[256];         /* 8AF4 TILE_* */
    uint8_t damage[256];        /* 8BF4 low 7 bits */
    uint8_t attr[256];          /* 8CF4 low 4 bits: 7 + the pull; ATTR_CONVEYOR and its speed */
} Mm1Tiles;
GAME_VIEW_END
_Static_assert(sizeof(Mm1Tiles) == 0x400, "Mm1Tiles");
#define TILES_AT        0x89F4
#define MAP_AT          0x8DF4          /* the map: a byte a tile, row after row (map_width a row) */
static inline Mm1Tiles *mm1_tiles(void) { return (Mm1Tiles *)&cpu.memory[LIN(SEG_DATA0, TILES_AT)]; }
/* the map index (from MAP_AT) where a row starts (200 rows), and a map cell, as lvalues */
#define map_row_start(r) (*(u16a *)&cpu.memory[LIN(SEG_DATA0, (uint16_t)(2 * (r)))])
#define map_cell(i)     (cpu.memory[LIN(SEG_DATA0, (uint16_t)(MAP_AT + (i)))])

/* flags */
#define TILE_LADDER     0x01
#define TILE_LADDER_TOP 0x02
#define TILE_FLOOR      0x04
#define TILE_CEILING    0x08
#define TILE_WALL_LEFT  0x10            /* stops a move to the left */
#define TILE_WALL_RIGHT 0x20            /* stops a move to the right */
#define TILE_DOOR       0x80            /* door_tile remembers it */
/* kind */
#define TILE_BREAKABLE  0x40
#define TILE_BREAKS_2   0x20            /* breaking it steps the tile number 2 (and 3 with ..._3) */
#define TILE_BREAKS_3   0x10
/* attr */
#define ATTR_PULL       0x0F            /* 7 + the pull (below 0: water) */
#define ATTR_CONVEYOR   0x80            /* bits 4-6: its push, 4 = none */

/* ---- the camera and the video state (data segment 87F0-8837) ---- */
GAME_VIEW_BEGIN
/* a page: what of the map it shows, where it is, and the camera */
typedef struct GAME_VIEW Mm1Page {
    uint16_t map_at;            /* the map byte at its top left */
    uint16_t mem, mem_mask;     /* EGA: its video offset; Tandy, CGA: its buffer's segment (Tandy: and of its tile masks) */
    uint16_t x, col, fine_x;    /* the camera: in pixels, in tiles, pixels into the tile */
    uint16_t y, row, fine_y;
} Mm1Page;
/* the sprite the driver is drawing */
typedef struct GAME_VIEW Mm1SpriteDraw {
    uint8_t  mirror, cols, rows;
    uint16_t all_rows, units, size, src_skip, dst_skip;
} Mm1SpriteDraw;
typedef struct GAME_VIEW Mm1Screen {
    uint8_t  vflags;            /* 87F0 the setup screen's choices (VF_* in vdrv.h; 8 invincible), and the sprite's */
    Mm1SpriteDraw spr;          /* 87F1 */
    Mm1Page  shown;             /* 87FE the page on the screen */
    Mm1Page  back;              /* 8810 the page drawn into: the camera for the next frame */
    uint16_t copy_from, copy_to, copy_count;    /* 8822 a scroll's page copy */
    uint8_t  edges;             /* 8828 1 right, 2 left, 4 down, 8 up: the edges to draw */
    uint8_t  tick;              /* 8829 counts frames */
    uint8_t  phase[4];          /* 882A four counters, 2-1-0, each stepping the next */
    uint16_t width, x_max;      /* 882E the map's width in tiles, the camera's limit */
    uint16_t height, y_max;     /* 8832 */
    uint16_t below;             /* 8836 width * 12: the map offset of the row below the screen */
} Mm1Screen;
GAME_VIEW_END
_Static_assert(sizeof(Mm1Page) == 0x12, "Mm1Page");
_Static_assert(sizeof(Mm1Screen) == 0x48, "Mm1Screen");
#define SCREEN_AT       0x87F0
static inline Mm1Screen *mm1_screen(void) { return (Mm1Screen *)&cpu.memory[LIN(SEG_DATA0, SCREEN_AT)]; }
/* the same, as the shared code sees it (game/shared/shared.h: laid out the same up to the width) */
_Static_assert(offsetof(Mm1Screen, shown) == offsetof(ShScreen, cur) && offsetof(Mm1Screen, back) == offsetof(ShScreen, next)
               && offsetof(Mm1Screen, edges) == offsetof(ShScreen, edges) && offsetof(Mm1Screen, width) == offsetof(ShScreen, width)
               && offsetof(Mm1Page, mem) == offsetof(ShView, page) && offsetof(Mm1Page, fine_y) == offsetof(ShView, fine_y), "ShScreen");
static inline ShScreen *mm1_sh_screen(void) { return (ShScreen *)mm1_screen(); }
#endif
