/* object.h - Mega Man 3's game data as C types: the objects (the player, his shots, enemies,
 * items, bosses), their animation frames and the map. Views over the emulated memory (see
 * GAME_VIEW in x86.h): the game keeps these at fixed places in its segment, and the verifier
 * compares that memory, so the data stays there and C reads and writes it through these. */
#ifndef MM3_OBJECT_H
#define MM3_OBJECT_H
#include <stddef.h>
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
    uint8_t  phys;              /* 0C PHYS_* (the player, items); enemies: their kind */
    uint8_t  flags;             /* 0D OBJ_* */
    uint16_t anim;              /* 0E the animation frame shown (offset of an Mm3Frame) */
    uint16_t left, x, right;    /* 10 the box and the hot spot, in map pixels */
    uint16_t top, y, bottom;    /* 16 */
    union {                     /* 1C */
        struct { uint16_t area_right, area_left, area_bottom, area_top; };  /* enemies: where they act */
        struct { int16_t piece_vx, piece_vy; };                             /* block debris: speed */
        struct { uint16_t unused_1c; int16_t swing; };                      /* weapon 2's shot: vx change */
    };
    uint8_t  timer;             /* 24 the player: frames since hit; enemies: blinking after a hit;
                                   enemy shots: their lifetime */
    uint8_t  step;              /* 25 animation step */
    uint8_t  count;             /* 26 counts down (ladders, shots); enemies: what they are doing,
                                   or for how long */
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
#define OBJ_ACTIVE      0x80            /* set up and running */
#define OBJ_PRESENT     0x40            /* enemies: in the stage (the object loop runs only these) */
#define OBJ_HURT        0x20            /* the player: hit, blinking */
#define OBJ_GONE        0x20            /* the same bit for the others: a boss door that has opened;
                                           an item with two frames, shown in turn */
#define OBJ_TOUCHED     0x10            /* the player touched it, or stands on it; an item: placed in
                                           the stage, it stays until collected */
#define OBJ_FLASHING    0x08            /* enemy shots: two frames */
#define OBJ_FLOATS      0x04            /* enemy shots: no gravity */
#define OBJ_SOLID       0x02            /* a platform, solid from the sides and below too */
#define OBJ_PLATFORM    0x01            /* a platform to stand on */
#define OBJ_PLATFORMS   (OBJ_SOLID | OBJ_PLATFORM)

/* the stage's objects: object_count of them, from OBJ_LIST (the first eight are the boss, in
   slot 0, and its shots); the object loop runs the handler of each one present */
#define OBJ_LIST        0x2805
#define object_count    V16(0x4D65)
static inline Mm3Obj *stage_obj(int i) { return obj_at((uint16_t)(OBJ_LIST + i * OBJ_SIZE)); }
#define level_done      V8(0x5986)      /* set by a handler: the object loop says the stage is over */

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
#define FRAME_SIZE      0x12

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
#define MAP_STRIDE      0x597A
#define map_stride      V16(MAP_STRIDE)                 /* cells a row */
#define MAP_ROW_STARTS  0x5B49                          /* a word a row: */
#define map_row_start(row) V16(MAP_ROW_STARTS + 2 * (row))  /* the index of a row's first cell */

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

/* breakable blocks that take more than one hit: 3-byte entries */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW Mm3Breakable {
    uint16_t cell;              /* its map index */
    int8_t hits;                /* hits left */
} Mm3Breakable;
GAME_VIEW_END
_Static_assert(sizeof(Mm3Breakable) == 3, "Mm3Breakable is 3 bytes");
#define BREAKABLES      0x4D67
#define breakables_n    V16(0x4DFD)
#define breakables_done V16(0x4DFF)     /* counts the ones broken whose tile has BREAK_COUNTED */
#define BREAK_COUNTED   0x20            /* in breaks */
static inline Mm3Breakable *breakable_at(int i) { return (Mm3Breakable *)VPTR(BREAKABLES + 3 * i); }

/* the restart point: the last tile with TILE_MARK the player touched (hit_map_index, player.h),
   split into its column and row once it changes */
#define restart_cell    V16(0x4E05)
#define restart_col     V16(0x4E07)
#define restart_row     V16(0x4E09)

/* ---- plain C of the shared object routines ---- */
/* what the moving platforms did to an object moving through them (platform_contact.c) */
enum { PLAT_NONE, PLAT_WALL, PLAT_LAND, PLAT_BUMP, PLAT_RIDE, PLAT_RIDE_LINED_UP, PLAT_HURT };
typedef struct {
    uint8_t ran;                /* the platforms were looked at */
    uint8_t how;                /* PLAT_*: what the platform it stopped at did */
    uint8_t hurt;               /* PLAT_HURT: it hurt (player_hurt) */
    Mm3Obj *at;                 /* that platform, 0 if none did anything */
} Mm3Plat;
/* a map tile's column and row */
typedef struct { uint16_t col, row; } Mm3Tile;

/* pickups.c */
int breakable_hits(uint16_t cell);
int restart_track(void);
void obj_box_from_frame(Mm3Obj *o, uint16_t anim);
void item_drop(Mm3Obj *o);
int obj_hit(Mm3Obj *o, uint16_t table, uint16_t hits);
#if GAME_LIFT
int obj_hit_regs(Mm3Obj *o, uint16_t table, uint16_t hits);   /* leaving obj_take_damage's registers */
void obj_box_flags(const Mm3Obj *o, uint16_t anim);            /* the flags obj_set_box leaves */
#endif
void item_frame(Mm3Obj *o);
void item_put(Mm3Obj *o, uint16_t anim, uint8_t flags);
/* platform_contact.c */
Mm3Plat platforms_x(Mm3Obj *o);
Mm3Plat platforms_y(Mm3Obj *o);
void platform_regs(const Mm3Obj *o, const Mm3Plat *r);      /* for the wrappers */
int objects_frame(void);
Mm3Tile restart_view(void);

/* the routines (register wrappers) */
void breakable_hit(void);
void hit_tile_locate(void);
void handler_zero_ax(void);
void handler_nothing(void);
void obj_set_box(void);
void drop_item(void);
void obj_take_damage(void);
void item_run(void);
void item_kind1_place(void);
void item_kind2_place(void);
void item_kind3_place(void);
void item_kind5_place(void);
void handler_none(void);
void platform_push_x(void);
void platform_push_y(void);
void objects_run(void);
void restart_camera(void);

/* the object handlers as plain C, for the client (the rig runs them through the machine, at
   o->handler, as the original): the routine's address and its plain function (what it returns,
   how it ended, is for the wrapper). Each file of handlers has a table, ending in { 0, 0 } */
typedef struct { uint16_t off; int (*frame)(Mm3Obj *o); } Mm3Handler;
extern const Mm3Handler mm3_pickups_handlers[], mm3_enemies_handlers[], mm3_walkers_handlers[],
    mm3_masters_handlers[], mm3_doors_handlers[], mm3_shots_handlers[];
void mm3_handler_run(Mm3Obj *o);
/* what the original has in cx when it runs a handler (the objects left, from the object loop):
   the one handler that reads it (enemy_walkers.c, the wanderers) gets it from here */
extern uint16_t mm3_handler_cx;        /* platform_contact.c: the handler at o->handler */

/* flags as an instruction would leave them, for the wrappers */
#if GAME_REGS
static inline void flags_logic(uint16_t r) { set_cf(0); set_zf(r == 0); }
static inline void flags_cmp16(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }
static inline void flags_cmp8(uint8_t a, uint8_t b) { set_cf(a < b); set_zf(a == b); }
static inline void flags_add16(uint16_t a, uint16_t b) { set_cf((uint32_t)a + b > 0xFFFF); set_zf((uint16_t)(a + b) == 0); }
#endif
#endif
