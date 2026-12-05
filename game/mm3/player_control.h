/* player_control.h - Mega Man 3: the player's movement and weapons, the shots, dying, the boss
 * defeated sequence, the stage start and the setup screen (MM3.EXE BA9B..D5B2).
 * Names are ours; the address is where the original keeps the variable. */
#ifndef PLAYER_CONTROL_H
#define PLAYER_CONTROL_H
#include "mm3.h"

/* ---- objects: 2Eh bytes each, si/di point at one ---- */
#define OB(o, f)        V8((uint16_t)((o) + (f)))
#define OW(o, f)        V16((uint16_t)((o) + (f)))
#define O_HEALTH        0x0A            /* byte, 0..20h */
#define O_DAMAGE        0x0B            /* byte, what touching it costs the player */
#define O_PHYS          0x0C            /* byte: 1 conveyors, 2 ice, 4 gravity, 8 extra x/y hooks */
#define O_FLAGS         0x0D            /* byte: 80h active, 20h hurt (blinking) */
#define O_ANIM          0x0E            /* word: current animation record */
#define O_LEFT          0x10            /* words: the box and the hot spot */
#define O_X             0x12
#define O_RIGHT         0x14
#define O_TOP           0x16
#define O_Y             0x18
#define O_BOTTOM        0x1A
#define O_SPEED         0x1E            /* word: shot speed change (weapon 2) */
#define O_TIMER         0x24            /* byte: hurt timer */
#define O_STEP          0x25            /* byte: animation step */
#define O_COUNT         0x26            /* byte: a count down (ladders, shots) */
#define O_FACING        0x27            /* byte: 0 right, FFh left */
#define O_STATE         0x28            /* word: see ST_* */
#define O_VX            0x2A            /* word: velocity */
#define O_VY            0x2C

#define FL_ACTIVE       0x80
#define FL_HURT         0x20

/* player state word (O_STATE) */
#define ST_JUMP_UP      0x08            /* low 5 bits: in the air */
#define ST_KNOCKBACK    0x10
#define ST_LADDER_TOP   0x40            /* 20h/40h: on a ladder */
#define ST_LADDER       0x60
#define ST_SLIDE        0x100           /* high byte bit 0 */

#define PLAYER          0x0EFF          /* the player's object */
#define SHOT0           0x0F2D          /* three shot slots */
#define SHOT_LAST       0x0F89
#define OBJ_SIZE        0x2E
#define DEBRIS          0x0FB7          /* first object after the shots */

/* ---- the map: a segment of its own (es), relocated ---- */
#define MAP_PARA        0x0D8A          /* paragraph, relative to the load segment */
#define MAP_TILE(i)     M8(es, (uint16_t)(0x400 + (i)))     /* tile number at a map index */
#define TILE_BREAK(t)   M8(es, (uint16_t)(t))               /* 10h: breakable; 0Ch: how it breaks */
#define TILE_SOLID(t)   M8(es, (uint16_t)(0x100 + (t)))     /* 10h wall left, 20h wall right, 40h ladder, 80h ... */
#define TILE_HARM(t)    M8(es, (uint16_t)(0x200 + (t)))     /* low 7 bits: damage */
#define TILE_KIND(t)    M8(es, (uint16_t)(0x300 + (t)))     /* surface: conveyors, ice, ... */
#define map_row_offset(r) V16(0x5B49 + (r))                 /* r = row * 2 */
#define map_stride      V16(0x597A)                         /* map indexes per row */

/* ---- movement of the object being moved (the player) ---- */
#define move_dx         V16(0x5394)     /* this frame's move, signed */
#define move_dx_min     V16(0x5396)
#define move_dx_max     V16(0x5398)
#define move_dy         V16(0x539A)
#define move_dy_min     V16(0x539C)
#define move_dy_max     V16(0x539E)
#define hit_map_index   V16(0x53A0)     /* where the last scan found a tile with bit 80h */
#define scroll_y_left   V16(0x5392)     /* screen-high vertical scroll in progress */
#define camera_x        V16(0x5962)
#define camera_y        V16(0x5968)
#define frame_count     V8(0x5975)
#define player_prev_x   V16(0x4E0B)
#define player_prev_y   V16(0x4E0D)

/* ---- the game ---- */
#define player_status   V8(0x53A2)      /* 80h: scripted move (53A3..53A9), 40h dying, 01h ... */
#define auto_scroll_x   V16(0x53A3)
#define auto_scroll_y   V16(0x53A5)
#define auto_move_dx    V16(0x53A7)
#define auto_move_dy    V16(0x53A9)
#define lives           V8(0x53AB)
#define energy_tanks    V8(0x53AC)
#define weapon          V16(0x53AD)     /* 0 Mega Buster, 1..6 */
#define weapon_energy(i) V8(0x53AF + (i))   /* i = weapon - 1 */
#define weapon_color(i)  V8(0x53B5 + (i))
#define boss_phase      V8(0x53BB)      /* 60h: boss beaten sequence */
#define load_name       V16(0x53BD)     /* file to load (B344, B391) */
#define load_kind       V8(0x53BC)
#define load_name2      V16(0x53BF)
#define quit_code       V8(0x53C1)
#define cheats          V8(0x593C)      /* 8: invincible */
#define touch_type      V8(0x5905)      /* the enemy's type in enemy_touch */
#define shots_hit       V8(0x5904)
#define sequence_step   V16(0x4E0F)     /* dying, boss beaten: frame of the sequence */
#define sparkle_phase   V16(0x4E11)
#define block_debris_on V8(0x4E53)      /* frames of block debris left */
#define death_frames    V8(0x0A23)
#define stage_index     V16(0x1958)     /* 0..10 by 2; 12 = Wily */
#define bosses_beaten   V8(0x1957)      /* a bit per robot master */
#define wily_part       V16(0x1A71)
#define file_seg_lo     V16(0x55C4)     /* where B391 loads to */
#define file_seg_hi     V16(0x55C6)
#define file_extra      V16(0x55C8)

/* video driver entries (EGA, CGA, Tandy) */
#define VID_DRAW_TILE   0x5E11
#define VID_SCROLL      0x5E15
#define VID_DRAW_BAR    0x5E17
#define VID_DRAW_BAR2   0x5E25
#define VID_PUT_CELL    0x5E23
#define VID_PUT_SPRITE  0x5E27

/* setup screen (text mode) */
#define text_col        V8(0x538A)
#define text_row        V8(0x5389)
#define text_len        V8(0x538B)
#define text_attr       V8(0x538C)
#define setup_line      V8(0x538D)

/* flags as an instruction would leave them */
static inline void flags_logic(uint16_t r) { set_cf(0); set_zf(r == 0); }
static inline void flags_cmp16(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }
static inline void flags_cmp8(uint8_t a, uint8_t b) { set_cf(a < b); set_zf(a == b); }
static inline void flags_add16(uint16_t a, uint16_t b) { set_cf((uint32_t)a + b > 0xFFFF); set_zf((uint16_t)(a + b) == 0); }
static inline void flags_add8(uint8_t a, uint8_t b) { set_cf(a + b > 0xFF); set_zf((uint8_t)(a + b) == 0); }
static inline void flags_neg16(uint16_t a) { set_cf(a != 0); set_zf(a == 0); }
static inline uint16_t sar16(uint16_t v, int n) { return (uint16_t)((int16_t)v >> n); }
static inline uint16_t map_seg(void) { return game_dseg + MAP_PARA; }

/* call through a video driver entry */
static inline void call_vector(uint16_t at) { call_asm(V16(at)); }

void sound_play(void);
void map_tile_at(void);
void apply_friction(void);
void conveyor_push(void);
void scan_column(void);
void move_x(void);
void gravity(void);
void scan_row(void);
void move_y(void);
void set_anim(void);
void auto_move(void);
void scroll_step(void);
void hurt_knockback(void);
void ladder_control(void);
void airborne_control(void);
void slide_control(void);
void ground_control(void);
void player_damage(void);
void scroll_follow(void);
void player_update(void);
void weapon_fire(void);
void fire_button(void);
void block_debris(void);
void shot_hits_map(void);
void shots_update(void);
void item_pickup(void);
void enemy_touch(void);
void player_dying(void);
void camera_recenter(void);
void boss_beaten(void);
void stage_start(void);
void text_print(void);
void setup_draw(void);
#endif
