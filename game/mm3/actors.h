/* actors.h - Mega Man 3: the objects of a stage (enemies, items, bosses, the boss door) as the
 * routines in pickups.c, enemies.c, robot_masters.c and boss_door.c see them, and the CGA setup.
 * Names are ours; the address is where the original keeps it. */
#ifndef MM3_ACTORS_H
#define MM3_ACTORS_H
#include "mm3.h"

/* ---- an object: 2Eh bytes. The stage's list starts at 0x2805 (the first eight slots are the
   boss and its shots); si points at the one being run. ---- */
#define OBJ_SIZE        0x2E
#define OBJ_LIST        0x2805          /* slot 0: the boss */
#define obj_handler(o)  V16((o) + 0x00) /* routine run each frame */
#define obj_home_x(o)   V16((o) + 0x02) /* where the stage placed it (feet) */
#define obj_home_y(o)   V16((o) + 0x04)
#define obj_tile(o)     V8((o) + 0x07)  /* the map tile under it when placed */
#define obj_map_pos(o)  V16((o) + 0x08) /* index of that tile in the map */
#define obj_hp(o)       V8((o) + 0x0A)
#define obj_touch_dmg(o) V8((o) + 0x0B) /* damage to the player on touch */
#define obj_kind(o)     V8((o) + 0x0C)
#define obj_flags(o)    V8((o) + 0x0D)  /* OF_* */
#define obj_frame(o)    V16((o) + 0x0E) /* current sprite frame record (12h bytes each) */
#define obj_left(o)     V16((o) + 0x10) /* hit box and centre */
#define obj_x(o)        V16((o) + 0x12)
#define obj_right(o)    V16((o) + 0x14)
#define obj_top(o)      V16((o) + 0x16)
#define obj_y(o)        V16((o) + 0x18)
#define obj_bottom(o)   V16((o) + 0x1A)
#define obj_area_right(o)  V16((o) + 0x1C)  /* the area it acts in */
#define obj_area_left(o)   V16((o) + 0x1E)
#define obj_area_bottom(o) V16((o) + 0x20)
#define obj_area_top(o)    V16((o) + 0x22)
#define obj_hurt(o)     V8((o) + 0x24)  /* blinks while counting down after a hit */
#define obj_anim(o)     V8((o) + 0x25)
#define obj_timer(o)    V8((o) + 0x26)
#define obj_facing(o)   V8((o) + 0x27)  /* 0 right, FFh left */
#define obj_state(o)    V16((o) + 0x28) /* ST_AIR while jumping */
#define obj_vx(o)       V16((o) + 0x2A)
#define obj_vy(o)       V16((o) + 0x2C)

#define OF_ACTIVE       0x80            /* set up and running */
#define OF_PRESENT      0x40            /* in the stage (the list runs only these) */
#define OF_GONE         0x20
#define OF_TOUCHED      0x10            /* touched by the player (or landed, for some) */
#define OF_SOLID        0x02            /* the player can stand on it */
#define ST_AIR          8

/* a sprite frame record: the hit box offsets from the centre */
#define frame_left(f)   V16((f) + 0)
#define frame_right(f)  V16((f) + 2)
#define frame_top(f)    V16((f) + 4)
#define frame_bottom(f) V16((f) + 6)
#define FRAME_SIZE      0x12

/* ---- the game ---- */
#define PLAYER          0x0EFF          /* the player's object */
#define player_x        V16(0x0F11)
#define player_y        V16(0x0F17)
#define game_state      V8(0x53A2)      /* 40h/80h: the stage is frozen (door, death, boss intro) */
#define door_state      V8(0x53BB)      /* 20h: boss beaten, 80h: walking out */
#define scroll_step_x   V16(0x53A3)     /* forced scrolling and walking (doors) */
#define scroll_step_y   V16(0x53A5)
#define walk_step_x     V16(0x53A7)
#define walk_step_y     V16(0x53A9)
#define weapon          V16(0x53AD)     /* current weapon, an index into the damage tables */
#define boss_bar_skip   V16(0x4E0F)
#define camera_x        V16(0x5950)
#define scroll_x        V16(0x5962)     /* the view, in tiles and pixels */
#define scroll_fine_x   V16(0x5966)
#define scroll_y        V16(0x5968)
#define scroll_fine_y   V16(0x596C)
#define map_width       V16(0x597A)     /* tiles per map row */
#define door_anim       V8(0x5F07)
#define stage_index     V16(0x1A71)     /* stage * 2 */
#define boss_handlers   0x1A61          /* boss routine per stage */
#define draw_bar_ptr    V16(0x5E17)     /* video driver: draw an energy bar */

/* probe distances for the wall and floor checks */
#define probe_x_lo      V16(0x5396)
#define probe_x_hi      V16(0x5398)
#define probe_y_lo      V16(0x539C)
#define probe_y_hi      V16(0x539E)

/* breakable tiles: 3-byte entries (map index, hits left) */
#define breakables_n    V16(0x4DFD)
#define BREAKABLES      0x4D67
#define breakables_done V16(0x4DFF)

#define hit_tile_pos    V16(0x53A0)     /* last map index the player's shot hit */
#define hit_tile_last   V16(0x4E05)
#define hit_tile_col    V16(0x4E07)
#define hit_tile_row    V16(0x4E09)

/* ---- routines of the other parts, called through call_asm ---- */
#define ASM_DRAW_OBJECT 0xB6FB          /* di = frame, al = mode; cf = on screen */
#define ASM_CHECK_HITS  0xCB61          /* ah = what hurts; cl = hits taken */
#define ASM_MOVE_X      0xBBDD          /* cx = step; cx = step allowed, dl = blocked */
#define ASM_MOVE_Y      0xBCF6          /* bx, cx, ah: gravity; cx = step, dl = landed */
#define ASM_PLAY_SOUND  0xBA9B          /* ax = sound */
#define ASM_MAP_AT      0xBABD          /* bx = x, di = y; di = map index, bx = tile */
#define ASM_SET_FRAME   0xBDE2          /* si = object, di = frame */
#define ASM_SHOT_IF_FACING 0xA7BB       /* the spawners: bx = slot (from si), cx/dx = speed, di = frame */
#define ASM_SHOT_IF_FREE   0xA7E8
#define ASM_SHOT           0xA7EE
#define ASM_SHOT_IF_LEVEL  0xA828
#define ASM_SHOT2_IF_FREE  0xA85B
#define ASM_SHOT2          0xA861
#define ASM_DROP_SHOT      0xA89B
#define ASM_SHOT3_IF_LEVEL 0xA8CE
#define ASM_HOMING_IF_FREE 0xA9A2
#define ASM_BOUNCER_IF_FREE 0xA9F3
#define ASM_BOUNCER        0xA9F9
#define ASM_FALLER         0xAA44
#define ASM_EXIT_TO_DOS    0xB044       /* text mode, error message, exit */

/* ---- flags as the original's last instruction leaves them ---- */
static inline uint16_t add16_f(uint16_t a, uint16_t b) { uint32_t r = (uint32_t)a + b; set_cf(r > 0xFFFF); set_zf((uint16_t)r == 0); return (uint16_t)r; }
static inline uint16_t sub16_f(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); return a - b; }
static inline uint8_t sub8_f(uint8_t a, uint8_t b) { set_cf(a < b); set_zf(a == b); return a - b; }
static inline void logic_f(uint16_t r) { set_cf(0); set_zf(r == 0); }       /* and/or/xor/test */

/* cga_setup.c */
void cga_setup(void);
/* pickups.c */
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
/* enemies.c */
void spread_shooter_run(void);
void shooter_run(void);
void homing_launcher_run(void);
void aiming_turret_run(void);
void thrower_run(void);
void turning_thrower_run(void);
void vertical_lift_run(void);
void falling_block_run(void);
void bouncing_block_a_run(void);
void bouncing_block_b_run(void);
void bouncing_block_c_run(void);
void shooting_walker_run(void);
void walker_b_run(void);
void walker_a_run(void);
void ambusher_run(void);
/* boss_door.c */
void boss_door_run(void);
void exit_door_run(void);
/* robot_masters.c */
void boss_rain_run(void);
void boss_jumper_a_run(void);
void boss_jumper_b_run(void);
void boss_jumper_c_run(void);
void boss_jumper_d_run(void);
void boss_sprayer_run(void);
void boss_runner_run(void);
void boss_twin_run(void);
#endif
