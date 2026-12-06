/* actors.h - Mega Man 3: the objects of a stage (enemies, items, bosses, the boss door) as the
 * routines in pickups.c, enemies.c, robot_masters.c and boss_door.c see them, and the CGA setup.
 * Names are ours; the address is where the original keeps it. */
#ifndef MM3_ACTORS_H
#define MM3_ACTORS_H
#include "object.h"

/* ---- an object: Mm3Obj (object.h). The routines not made plain yet reach the fields of the
   object at si with these, at the same offsets ---- */
#define OBJ_FIELD8(o, f)  V8((o) + offsetof(Mm3Obj, f))
#define OBJ_FIELD16(o, f) V16((o) + offsetof(Mm3Obj, f))
#define obj_handler(o)  OBJ_FIELD16(o, handler)
#define obj_home_x(o)   OBJ_FIELD16(o, home_x)
#define obj_home_y(o)   OBJ_FIELD16(o, home_y)
#define obj_tile(o)     OBJ_FIELD8(o, home_tile)
#define obj_map_pos(o)  OBJ_FIELD16(o, home_cell)
#define obj_hp(o)       OBJ_FIELD8(o, health)
#define obj_touch_dmg(o) OBJ_FIELD8(o, damage)
#define obj_kind(o)     OBJ_FIELD8(o, phys)
#define obj_flags(o)    OBJ_FIELD8(o, flags)
#define obj_frame(o)    OBJ_FIELD16(o, anim)
#define obj_left(o)     OBJ_FIELD16(o, left)
#define obj_x(o)        OBJ_FIELD16(o, x)
#define obj_right(o)    OBJ_FIELD16(o, right)
#define obj_top(o)      OBJ_FIELD16(o, top)
#define obj_y(o)        OBJ_FIELD16(o, y)
#define obj_bottom(o)   OBJ_FIELD16(o, bottom)
#define obj_area_right(o)  OBJ_FIELD16(o, area_right)
#define obj_area_left(o)   OBJ_FIELD16(o, area_left)
#define obj_area_bottom(o) OBJ_FIELD16(o, area_bottom)
#define obj_area_top(o)    OBJ_FIELD16(o, area_top)
#define obj_hurt(o)     OBJ_FIELD8(o, timer)
#define obj_anim(o)     OBJ_FIELD8(o, step)
#define obj_timer(o)    OBJ_FIELD8(o, count)
#define obj_facing(o)   OBJ_FIELD8(o, facing)
#define obj_state(o)    OBJ_FIELD16(o, state)   /* ST_AIR while jumping */
#define obj_vx(o)       OBJ_FIELD16(o, vx)
#define obj_vy(o)       OBJ_FIELD16(o, vy)
#define ST_AIR          8

/* an animation frame (Mm3Frame): the box around the hot spot */
#define frame_left(f)   V16((f) + offsetof(Mm3Frame, left))
#define frame_right(f)  V16((f) + offsetof(Mm3Frame, right))
#define frame_top(f)    V16((f) + offsetof(Mm3Frame, top))
#define frame_bottom(f) V16((f) + offsetof(Mm3Frame, bottom))

/* ---- the game ---- */
#define player_x        (player_obj()->x)
#define player_y        (player_obj()->y)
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
#define map_width       map_stride      /* tiles per map row */
#define door_anim       V8(0x5F07)
#define stage_index     V16(0x1A71)     /* stage * 2 */
#define boss_handlers   0x1A61          /* boss routine per stage */
#define draw_bar_ptr    V16(0x5E17)     /* video driver: draw an energy bar */

/* probe distances for the wall and floor checks */
#define probe_x_lo      V16(0x5396)
#define probe_x_hi      V16(0x5398)
#define probe_y_lo      V16(0x539C)
#define probe_y_hi      V16(0x539E)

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
