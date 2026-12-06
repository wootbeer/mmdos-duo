/* object.h - Mega Man 3's game data as C types: the objects (the player, his shots, enemies,
 * items, bosses), their animation frames and the map. Views over the emulated memory (see
 * GAME_VIEW in x86.h): the game keeps these at fixed places in its segment, and the verifier
 * compares that memory, so the data stays there and C reads and writes it through these. */
#ifndef MM3_OBJECT_H
#define MM3_OBJECT_H
#include "mm3.h"

/* ---- an object: 2Eh bytes ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3Obj {
    uint16_t handler;           /* 00 enemies: the routine run each frame */
    uint16_t home_x, home_y;    /* 02 where the stage placed it (feet) */
    uint8_t  unused_06;
    uint8_t  home_tile;         /* 07 the map tile under it when placed */
    uint16_t home_cell;         /* 08 that tile's map index */
    uint8_t  health;            /* 0A 0..20h */
    uint8_t  damage;            /* 0B what touching it costs the player */
    uint8_t  phys;              /* 0C the player: PHYS_*; enemies: their kind */
    uint8_t  flags;             /* 0D OBJ_* */
    uint16_t anim;              /* 0E the animation frame shown (offset of an Mm3Frame) */
    uint16_t left, x, right;    /* 10 the box and the hot spot, in map pixels */
    uint16_t top, y, bottom;    /* 16 */
    union {                     /* 1C */
        struct { uint16_t area_right, area_left, area_bottom, area_top; };  /* enemies: where they act */
        struct { int16_t piece_vx, piece_vy; };                             /* block debris: speed */
        struct { uint16_t unused_1c; int16_t swing; };                      /* weapon 2's shot: vx change */
    };
    uint8_t  timer;             /* 24 the player: frames since hit; enemies: blinking after a hit */
    uint8_t  step;              /* 25 animation step */
    uint8_t  count;             /* 26 counts down (ladders, shots) */
    uint8_t  facing;            /* 27 0 right, FFh left */
    uint16_t state;             /* 28 the player: STATE_* */
    int16_t  vx, vy;            /* 2A speed */
} Mm3Obj;
GAME_VIEW_END
_Static_assert(sizeof(Mm3Obj) == 0x2E, "Mm3Obj is 2Eh bytes");

#define OBJ_SIZE        0x2E
static inline Mm3Obj *obj_at(uint16_t off) { return (Mm3Obj *)VPTR(off); }
/* the offset of an object, for register code (si, di) */
static inline uint16_t obj_off(const Mm3Obj *o) { return (uint16_t)((const uint8_t *)o - VPTR(0)); }

/* flags */
#define OBJ_ACTIVE      0x80
#define OBJ_PRESENT     0x40            /* enemies: in the stage */
#define OBJ_HURT        0x20            /* the player: hit, blinking */

/* the player, his three shots, then the five pieces of a broken block */
#define PLAYER          0x0EFF
#define SHOT0           0x0F2D
#define SHOTS           3
#define DEBRIS          0x0FB7
#define DEBRIS_PIECES   5
static inline Mm3Obj *player_obj(void) { return obj_at(PLAYER); }
static inline Mm3Obj *shot_obj(int i) { return obj_at((uint16_t)(SHOT0 + i * OBJ_SIZE)); }
static inline Mm3Obj *debris_obj(int i) { return obj_at((uint16_t)(DEBRIS + i * OBJ_SIZE)); }

/* ---- an animation frame: 12h bytes; the box around the hot spot, then the sprite ---- */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3Frame {
    int16_t left, right, top, bottom;
    uint8_t sprite[10];
} Mm3Frame;
GAME_VIEW_END
_Static_assert(sizeof(Mm3Frame) == 0x12, "Mm3Frame is 12h bytes");
static inline Mm3Frame *frame_at(uint16_t off) { return (Mm3Frame *)VPTR(off); }
/* pickups.c: the box of an object from its position and frame (the routine 8143) */
void obj_box_from_frame(Mm3Obj *o, uint16_t anim);

/* ---- the map: a segment of its own (MAP_PARA), four tables by tile number, then the cells ---- */
#define MAP_PARA        0x0D8A          /* paragraph, relative to the load segment */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3Map {
    uint8_t breaks[256];        /* TILE_BREAKABLE, and how it breaks (0Ch) */
    uint8_t solid[256];         /* TILE_FLOOR ... TILE_MARK */
    uint8_t harm[256];          /* low 7 bits: the damage it does */
    uint8_t kind[256];          /* low 4 bits: KIND_*; bits 4-6: friction or conveyor speed; KIND_CONVEYOR */
    uint8_t cell[];             /* the tile numbers, row by row (map_stride a row) */
} Mm3Map;
GAME_VIEW_END
static inline uint16_t map_seg(void) { return game_dseg + MAP_PARA; }
static inline Mm3Map *mm3_map(void) { return (Mm3Map *)&cpu.memory[LIN(map_seg(), 0)]; }
#define map_stride      V16(0x597A)                     /* cells a row */
#define map_row_start(row) V16(0x5B49 + 2 * (row))      /* the index of a row's first cell */

/* solid */
#define TILE_FLOOR      0x04            /* stands on it */
#define TILE_CEILING    0x08            /* bumps the head */
#define TILE_WALL_LEFT  0x10            /* stops a move to the left */
#define TILE_WALL_RIGHT 0x20            /* stops a move to the right */
#define TILE_LADDER     0x40
#define TILE_MARK       0x80            /* scans remember the last one (hit_map_index) */
/* breaks */
#define TILE_BREAKABLE  0x10
/* kind */
#define KIND_CONVEYOR   0x80            /* bits 4-6: its push, 4 = none */
#define KIND_LOW_CEILING 0x0F           /* in the low four bits: too low to stand */
#endif
