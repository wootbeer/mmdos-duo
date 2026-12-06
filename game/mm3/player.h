/* player.h - Mega Man 3: the player's movement and weapons, and his shots (player_move.c,
 * player_weapons.c: MM3.EXE BA9B..CBE0), in plain C. Names are ours; the address is where the
 * original keeps the variable. (player_control.h has the register-era names the main loop,
 * the menus and the stage flow still use.) */
#ifndef MM3_PLAYER_H
#define MM3_PLAYER_H
#include "object.h"

/* ---- the move of the object being moved (the player, or an enemy through move_x/move_y) ---- */
#define move_dx         VS16(0x5394)    /* this frame's move */
#define move_dx_min     VS16(0x5396)    /* and its limits */
#define move_dx_max     VS16(0x5398)
#define move_dy         VS16(0x539A)
#define move_dy_min     VS16(0x539C)
#define move_dy_max     VS16(0x539E)
#define hit_map_index   V16(0x53A0)     /* the last map index a scan found with TILE_MARK */
#define scroll_y_left   V16(0x5392)     /* a screen-high vertical scroll in progress (counts up to 0) */
#define camera_y        V16(0x5968)
#define frame_count     V8(0x5975)
#define player_prev_x   V16(0x4E0B)
#define player_prev_y   V16(0x4E0D)

/* ---- the game ---- */
#define player_status   V8(0x53A2)      /* STATUS_* */
#define auto_scroll_x   VS16(0x53A3)    /* a scripted move (STATUS_AUTO): the scroll and the move */
#define auto_scroll_y   VS16(0x53A5)
#define auto_move_dx    VS16(0x53A7)
#define auto_move_dy    VS16(0x53A9)
#define lives           V8(0x53AB)
#define energy_tanks    V8(0x53AC)
#define weapon          V16(0x53AD)     /* 0 Mega Buster, 1..6 */
#define weapon_energy(w) V8(0x53AF + (w) - 1)   /* w = 1..6 */
#define weapon_color(w)  V8(0x53B5 + (w) - 1)
#define cheats          V8(0x593C)      /* CHEAT_* */
#define touch_type      V8(0x5905)      /* the enemy's type in enemy_touch */
#define shots_hit       V8(0x5904)
#define block_debris_on V8(0x4E53)      /* frames of block debris left */

#define STATUS_CAMERA_HELD 0x01         /* the camera does not follow the player */
#define STATUS_DYING    0x40
#define STATUS_AUTO     0x80            /* a scripted move (doors) */
#define STATUS_DEAD     (STATUS_DYING | STATUS_CAMERA_HELD)
#define CHEAT_INVINCIBLE 0x08

/* input_bits (mm3.h): held and pressed bits of the two buttons */
#define INPUT_SIDEWAYS  (INPUT_RIGHT | INPUT_LEFT)
#define INPUT_UPDOWN    (INPUT_UP | INPUT_DOWN)
#define INPUT_ARROWS    (INPUT_SIDEWAYS | INPUT_UPDOWN)
#define INPUT_JUMP_HELD 0x10
#define INPUT_FIRE_HELD 0x20
#define INPUT_JUMP_PRESSED 0x40         /* cleared when the jump is made */
#define INPUT_FIRE_PRESSED 0x80         /* cleared when the shot is fired */

/* the player's state (Mm3Obj.state) */
#define STATE_AIR       0x001F          /* in the air: the low bits count the jump */
#define STATE_FALL      0x0008
#define STATE_JUMP      0x0010          /* also knocked back by a hit */
#define STATE_LADDER    0x0020
#define STATE_LADDER_TOP 0x0040         /* getting on or off at the top of a ladder */
#define STATE_ON_LADDER (STATE_LADDER | STATE_LADDER_TOP)
#define STATE_SLIDE     0x0100
#define STATE_PLATFORM  0x8000          /* standing on a moving platform */

/* Mm3Obj.phys: what moving the object takes into account */
#define PHYS_CONVEYORS  0x01
#define PHYS_FRICTION   0x02
#define PHYS_GRAVITY    0x04
#define PHYS_PLATFORMS  0x08

/* the pull of the tile under the player: its kind's low bits - 7. Gravity in the air; this
   one marks a ceiling too low to stand under */
#define PULL_LOW_CEILING (KIND_LOW_CEILING - 7)

/* the player's animation frames (Mm3Frame offsets) */
#define ANIM_STAND      0x0A25
#define ANIM_BLINK      0x0A37
#define ANIM_STAND_SHOOT 0x0A5B
#define ANIM_CLIMB      0x0A6D
#define ANIM_CLIMB_ALT  0x0A7F
#define ANIM_CLIMB_OVER 0x0A91          /* at the top of a ladder */
#define ANIM_CLIMB_SHOOT 0x0AA3
#define ANIM_JUMP       0x0B21
#define ANIM_JUMP_SHOOT 0x0B33
#define ANIM_HURT       0x0B45
#define ANIM_HURT_FLASH 0x0B57
#define ANIM_SLIDE      0x0B69
#define ANIM_SLIDE_SHOOT 0x0B9F
#define ANIM_HURT_LOW   0x0BB1          /* hit under a low ceiling */
#define walk_anim(i)    V16(0x10AD + 2 * (i))  /* five steps; each one's shooting frame follows it */
#define slide_anim(i)   V16(0x10B7 + 2 * (i))  /* four */
#define FRAME_SIZE      0x12
/* the shots' */
#define ANIM_BUSTER     0x0CD1
#define ANIM_SHOT1      0x0BC3
#define ANIM_SHOT2      0x0BE7
#define ANIM_SHOT3      0x0C1D
#define ANIM_SHOT4      0x0C53
#define ANIM_SHOT5      0x0C77
#define ANIM_SHOT6      0x0CAD

/* sounds */
enum { SOUND_SHOT = 1, SOUND_LAND = 2, SOUND_SHOT_HIT = 3, SOUND_HURT = 4, SOUND_ITEM = 5,
       SOUND_CLINK = 6, SOUND_BLOCK_BREAKS = 9, SOUND_LAST = 12 };

/* items (enemy_touch's type & 3Fh) */
enum { ITEM_LIFE = 1, ITEM_TANK, ITEM_HEALTH_BIG, ITEM_HEALTH, ITEM_ENERGY_BIG, ITEM_ENERGY };

/* the energy bars: screen columns */
#define BAR_HEALTH      0x0BD2
#define BAR_WEAPON      0x0BD4

/* ---- register code of other parts, called through call_asm and the video driver ---- */
#define VID_DRAW_TILE   0x5E11          /* ah = tile, di = column, bx = row */
#define VID_SCROLL      0x5E15          /* bx = x, cx = y */
#define VID_DRAW_BAR    0x5E17          /* di = column, ch = units, cl = colour */
static inline void call_vector(uint16_t at) { call_asm(V16(at)); }
#define ASM_BREAKS_BLOCK 0x80F0         /* ax = weapon: cf = it breaks the block at di */
#define ASM_HIT_TILE    0x8121          /* after the player's frame */
#define ASM_OBJ_SET_BOX 0x8143          /* si = object, di = frame */
#define ASM_PLATFORMS_X 0xADA8          /* si = the player: platforms across */
#define ASM_PLATFORMS_Y 0xAE7D          /* and up and down */
#define ASM_SPR_QUEUE   0xB6FB          /* si = object, di = frame, al = mode: cf = on the screen */
/* draw an object as a sprite with animation frame anim (mode 0 front, 40h the top sprite):
   1 if it is on the screen. Register code: leaves si = the object and what it leaves */
static inline int obj_draw(Mm3Obj *o, uint16_t anim, uint8_t mode)
{
    si = obj_off(o); di = anim; al = mode;
    call_asm(ASM_SPR_QUEUE);
    return get_cf();
}

/* flags as an instruction would leave them, for the wrappers */
static inline void flags_logic(uint16_t r) { set_cf(0); set_zf(r == 0); }
static inline void flags_cmp16(uint16_t a, uint16_t b) { set_cf(a < b); set_zf(a == b); }
static inline void flags_cmp8(uint8_t a, uint8_t b) { set_cf(a < b); set_zf(a == b); }
static inline void flags_add16(uint16_t a, uint16_t b) { set_cf((uint32_t)a + b > 0xFFFF); set_zf((uint16_t)(a + b) == 0); }

/* ---- plain C: player_move.c ---- */
/* what a scan of the map found */
typedef struct {
    uint8_t solid;              /* the tiles' solid bits, ORed */
    uint8_t damage;             /* the worst damage of them */
    uint8_t last;               /* the last tile */
    uint16_t end;               /* the map index after it */
} Mm3Scan;
/* what a move through the map did */
typedef struct {
    int16_t move;               /* the move made (also in move_dx or move_dy) */
    int8_t dir;                 /* the way it scanned the map: 1 right or down, -1 left or up, 0 not */
    uint8_t stopped;            /* it stopped at a wall, landed or bumped its head */
    uint8_t hit;                /* the solid bit that stops it, if the scan found it */
    int16_t speed;              /* its speed when it got there, before a stop */
    uint8_t friction;           /* move_x: friction pushed against the move */
    Mm3Scan scan;               /* the scan along its leading edge */
} Mm3Move;

int sound_start(uint16_t n);
void sound_regs(uint16_t n);     /* for the wrappers: the registers sound_play leaves */
uint16_t map_index_at(uint16_t x, uint16_t y);
static inline uint8_t tile_at(uint16_t x, uint16_t y) { return mm3_map()->cell[map_index_at(x, y)]; }
static inline uint8_t solid_at(uint16_t x, uint16_t y) { return mm3_map()->solid[tile_at(x, y)]; }
static inline uint8_t kind_at(uint16_t x, uint16_t y) { return mm3_map()->kind[tile_at(x, y)]; }
Mm3Scan scan_down(uint16_t x, uint16_t top, uint16_t bottom);
Mm3Scan scan_across(uint16_t y, uint16_t left, uint16_t right);
Mm3Move obj_move_x(Mm3Obj *o, int16_t step);
Mm3Move obj_move_y(Mm3Obj *o, int16_t across, int16_t step, int8_t pull);
void obj_set_anim(Mm3Obj *o, uint16_t anim);
int player_hurt(Mm3Obj *p, uint8_t damage);
void player_frame(void);
/* player_weapons.c */
int fire_pressed(void);
void shots_frame(void);
uint8_t touch_player(Mm3Obj *e, uint8_t type);

/* the routines (register wrappers) */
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
void obj_set_box(void);         /* pickups.c */
#endif
