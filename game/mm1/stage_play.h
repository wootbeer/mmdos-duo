/* stage_play.h - Mega Man (MM1): names for the second half of the code segment (0FFA:3274 to the
 * end): stage loading, the sprite queue, tile collision, the player, the weapons, death, the
 * boss-defeated sequence and the setup screen text. Names are ours, addresses the original's.
 * Variables in the code segment are V8/V16; those in the data segment (0000) are DATA8/DATA16.
 * The game's data as C types (objects, frames, the sprite queue, the map, the camera): object.h. */
#ifndef MM1_STAGE_PLAY_H
#define MM1_STAGE_PLAY_H
#include "object.h"
#include "vdrv_ops.h"
#include "../shared/tiles.h"
#include "../shared/sprites.h"
#include "../shared/screen.h"

/* memory through ds and es, and in the data segment, as lvalues */
#define D8(o)       (cpu.memory[LIN(ds, (uint16_t)(o))])
#define D16(o)      (*(u16a *)&cpu.memory[LIN(ds, (uint16_t)(o))])
#define E8(o)       (cpu.memory[LIN(es, (uint16_t)(o))])
#define E16(o)      (*(u16a *)&cpu.memory[LIN(es, (uint16_t)(o))])
#define DATA8(o)    (cpu.memory[LIN(SEG_DATA0, (uint16_t)(o))])
#define DATA16(o)   (*(u16a *)&cpu.memory[LIN(SEG_DATA0, (uint16_t)(o))])

/* ---- data segment 0000 ---- */
#define map_rows        0x0000          /* word per map row: offset of the row in the map (200 rows) */
#define tile_flags      0x8AF4          /* per tile: 1 ladder, 2 ladder top, 4 floor, 8 ceiling, 10h/20h wall left/right, 80h door */
#define tile_damage     0x8BF4          /* per tile: damage (low 7 bits) */
#define tile_attr       0x8CF4          /* per tile: low nibble 7+gravity, 80h conveyor (70h its speed) */
#define tile_kind       0x89F4          /* per tile: 40h breakable, 20h/10h how many steps it breaks in */
#define stage_map       0x8DF4          /* the tile map, row after row */
#define vid_flags       (mm1_screen()->vflags)  /* setup choices: VF_INVINCIBLE */
#define VF_INVINCIBLE   0x08            /* the setup screen's N, D: no damage */
#define scroll_x        (mm1_screen()->shown.x)  /* the camera, as drawn this frame */
#define scroll_y        (mm1_screen()->shown.y)
#define anim_tick       (mm1_screen()->tick)     /* counts frames */
#define map_width       (mm1_screen()->width)    /* in tiles */
#define map_height      (mm1_screen()->height)
#define cam_x_next      (mm1_screen()->back.x)   /* the camera for the next frame */
#define cam_tile_x      (mm1_screen()->back.col)
#define cam_y_next      (mm1_screen()->back.y)
#define cam_tile_y      (mm1_screen()->back.row)

/* ---- code segment 0FFA ---- */
#define sound_on        V8(0x114C)
#define joystick_on     V8(0x1149)
#define input_bits      V8(0x1204)      /* see INPUT_* */
#define last_scancode   V8(0x1205)
#define slowdown        V16(0x1206)     /* F1/F2 */
#define auto_scroll     V16(0x1208)     /* vertical scroll to do, when the player stands near the bottom */
#define MOVE_DX         0x120A
#define move_dx         V16(MOVE_DX)    /* this frame's movement of the object being moved */
#define MOVE_DY         0x120C
#define move_dy         V16(MOVE_DY)
#define DOOR_TILE       0x120E
#define door_tile       V16(DOOR_TILE)  /* map offset of a door tile touched */
#define screen_state    V8(0x1210)      /* 80h: a screen transition is running */
#define lives           V8(0x1211)
#define energy_tanks    V8(0x1212)
#define bosses_beaten   V8(0x1213)      /* 1 Sonicman, 2 Voltman, 4 Dynaman, 40h the intro stage */
#define stage_now       V8(0x1214)      /* the same bits: which stage is played (80h Wily) */
#define weapon          V16(0x1215)     /* 0 the buster, 1 Sonic, 2 Volt, 3 Dyna */
#define weapon_energy(w) V8(0x1217 + (w))  /* weapons 1-3 (index 0-2), 20h = full */
#define weapon_colour(w) V8(0x121A + (w))
#define boss_state      V8(0x121D)      /* 80h: the boss is beaten */
#define boss_x          V16(0x121E)
#define boss_y          V16(0x1220)
#define exit_code       V8(0x1226)      /* shown at the top left after the game: O open, R read error, ... */
#define file_handle     V16(0x1227)
#define file_header     0x1229          /* 13 bytes read from a .SCN file: map width, height, ... */
#define stage_file_off  V16(0x1325)     /* far pointer to the stage's file name */
#define stage_file_dot  V16(0x1329)     /* where its extension goes */
#define explode_timer   V8(0x0B75)      /* counts down while an explosion is shown */
#define death_timer     V16(0x0B31)
#define death_frame     V16(0x0B33)
#define prev_x          V16(0x0B2D)     /* the player's position before this frame's move */
#define prev_y          V16(0x0B2F)

/* sprite queue (in the code segment, Mm1SpriteQueue): two lists of 20-byte entries and one single slot */
#define sprq_a_end      (mm1_sprq()->back_end)  /* list from SPRQ_A */
#define sprq_b_end      (mm1_sprq()->front_end) /* list from SPRQ_B */
#define sprq_one_used   (mm1_sprq()->one_used)  /* the slot at SPRQ_ONE */

/* the stage overlay's entry points (far, segment 2FB0 after each) */
#define STAGE_START     0x13A2          /* returns the start column in ax, row in bx */
#define STAGE_BREAK     0x13A6          /* can weapon ax break a block? cf */
#define STAGE_TOUCH     0x13AA          /* doors and items at the player */
#define STAGE_SCROLL    0x13AE          /* screen transitions */
#define STAGE_ENEMIES   0x13B2          /* runs the enemies and the boss; cf when the boss is beaten */

/* objects (Mm1Obj, object.h): the register-era names of their fields' offsets, for the
   overlays and the screens not converted yet */
enum {
    O_X = 0x00, O_Y = 0x02, O_FRAME = 0x04, O_ENERGY = 0x06, O_PHYS = 0x08, O_FLAGS = 0x09,
    O_TIMER = 0x12, O_ANIM = 0x13, O_COUNT = 0x14, O_FACE = 0x15, O_STATE = 0x16, O_VX = 0x18, O_VY = 0x1A,
};
/* a frame (Mm1Frame): hit box left, right, top, bottom (words), then the sprite's x/y offset, width, data pointer */
enum { F_LEFT = 0, F_RIGHT = 2, F_TOP = 4, F_BOTTOM = 6 };

/* input_bits: like Mega Man 3's, the high bit of a pair is "pressed", the low one "held" */
#define INPUT_RIGHT     0x01
#define INPUT_LEFT      0x02
#define INPUT_DOWN      0x04
#define INPUT_UP        0x08
#define INPUT_JUMP_HELD 0x10
#define INPUT_FIRE_HELD 0x20
#define INPUT_JUMP      0x40
#define INPUT_FIRE      0x80

/* sounds for play_sound */
enum { SND_SHOT = 1, SND_LAND = 2, SND_HIT_ENEMY = 3, SND_HURT = 4, SND_ITEM = 5, SND_PAUSE = 6,
       SND_DEATH = 7, SND_EXPLODE = 9, SND_CURSOR = 10, SND_CHOSEN = 11, SND_WRONG = 12 };

/* the player's frames (Mm1Frame, code segment); the firing frames follow those up to
   FR_STAND_LAST and FR_LADDER_TOP, and each of the others has its own right after it */
enum {
    FR_STAND = 0x077D, FR_BLINK = 0x078F, FR_STAND_LAST = 0x07A1, FR_STAND_FIRE = 0x07B3,
    FR_CLIMB = 0x07C5, FR_CLIMB2 = 0x07D7, FR_LADDER_TOP = 0x07E9, FR_CLIMB_FIRE = 0x07FB,
    FR_JUMP = 0x0879, FR_HURT = 0x089D,
};
/* screen_state */
#define SCREEN_HELD     0x01            /* the camera does not follow the player up and down */
#define TOUCH_BLOWS_UP  0x20            /* the overlay's doors and items: a thing blows up */
#define SCREEN_MOVES_PLAYER 0x40        /* the transition moves the player too */
#define SCREEN_CHANGING 0x80            /* a screen transition is running */
#define BOSS_BEATEN     0x80            /* boss_state */
#define stage_scroll_fn V16(STAGE_SCROLL)   /* the overlay's transition to run */
/* the energy bars: screen columns */
#define BAR_ENERGY      0x0BD2
#define BAR_WEAPON      0x0BD4
#define sound_ptr       V16(0x0260)     /* next PC speaker divisor in the current sound (0 = silence) */
#define SND_LAST        SND_WRONG

/* ---- plain C (docs/CONVERTING.md) ---- */

/* tile_collision.c: what a scan of the map found */
typedef struct {
    uint8_t flags;              /* the tiles' flags, ORed */
    uint8_t damage;             /* the worst damage of them */
    uint8_t last;               /* the last tile */
    uint16_t end;               /* the map index after it */
} Mm1Scan;
/* what a move through the map did (and what the wrappers leave in the registers) */
typedef struct {
    int16_t move;               /* the move made (also in move_dx or move_dy) */
    int16_t want;               /* the move it tried, after friction or gravity */
    int8_t dir;                 /* the way it scanned the map: 1 right or down, -1 left or up, 0 not */
    uint8_t stopped;            /* it stopped at a wall, landed or bumped its head */
    uint8_t hit;                /* the wall, floor (and ladder top) or ceiling bits of the tiles met */
    uint8_t attr;               /* move_x: the attributes of the ground under it */
    uint8_t ladder;             /* move_x: on a ladder (the ground does not count) */
    uint8_t slowed;             /* move_x: friction slowed it */
    uint16_t edge;              /* the edge of its box that leads */
    uint16_t frame;             /* its frame, and: move_x the box's top, move_y its left */
    uint16_t box;
    Mm1Scan scan;               /* the scan along the leading edge */
} Mm1Move;
uint16_t mm1_map_index(uint16_t x, uint16_t y);
static inline uint8_t mm1_tile_at(uint16_t x, uint16_t y) { return map_cell(mm1_map_index(x, y)); }
Mm1Scan mm1_scan_down(uint16_t x, uint16_t top, uint16_t bottom);
Mm1Scan mm1_scan_across(uint16_t y, uint16_t left, uint16_t right);
Mm1Move mm1_obj_move_x(uint16_t seg, Mm1Obj *o, int16_t step);
Mm1Move mm1_obj_move_y(uint16_t seg, Mm1Obj *o, int16_t across, int16_t step, int8_t pull);
#if GAME_LIFT
void mm1_move_x_regs(const Mm1Move *m, uint8_t phys);  /* the registers the wrappers leave */
void mm1_move_y_regs(const Mm1Move *m, uint8_t phys);
void mm1_scan_regs(Mm1Scan s, int column);          /* (leftovers.c, as the rest of them) */
#endif
/* what a move leaves in ah (was: before it) and bx, which reach the game through the overlays */
uint8_t mm1_move_x_ah(const Mm1Move *m, uint8_t was);
uint16_t mm1_move_x_bx(const Mm1Move *m);
uint8_t mm1_move_y_ah(const Mm1Move *m, uint8_t was);
uint16_t mm1_move_y_bx(const Mm1Move *m);

/* sprite_queue.c: how queueing a sprite went (the shared queue's, game/shared/sprites.h; MM1's
   queue has no clip, so never SQ_CLIPPED) */
enum { QS_FULL = SQ_FULL, QS_RIGHT = SQ_RIGHT, QS_LEFT = SQ_LEFT, QS_BELOW = SQ_BELOW, QS_ABOVE = SQ_ABOVE,
       QS_QUEUED = SQ_QUEUED };    /* the list is full, it is off the screen that way, queued */
typedef ShQueued Mm1Queued;
void mm1_sprites_draw(void);
Mm1Queued mm1_sprite_queue(uint16_t seg, const Mm1Obj *o, uint16_t frame, uint8_t mode);
/* Widescreen "Wide": the view's extension each side for the tests of its edges, 0 the original
   range (wide.c, game/shared/view.h) */
int mm1_view_extra(void);
#if GAME_LIFT
void mm1_queue_regs(const Mm1Queued *r);
#endif
/* what queue_sprite leaves in ax and bx, and its flags (leftovers.c: they reach the game through
   the overlays) */
uint16_t mm1_queue_ax(const Mm1Queued *r);
uint16_t mm1_queue_bx(const Mm1Queued *r);
uint16_t mm1_queue_flags(const Mm1Queued *r);
void mm1_frame_end(void);
void mm1_player_to_start(int refill);
int mm1_sound_start(uint16_t n);
#if GAME_LIFT
void mm1_sound_regs(uint16_t n);
#endif
uint8_t mm1_sound_ah(uint16_t n);                   /* what it leaves in ah */

/* weapons.c */
/* how a shot hit the map (shot_hits_block) */
enum { BH_NONE, BH_BLOCKED, BH_REFUSED, BH_BROKE };  /* no block; an explosion is on; the weapon can't break it; broke it */
typedef struct {
    uint8_t how;                /* BH_* */
    uint16_t col, row, index;   /* where it ended up: the block (BH_REFUSED: the column's top), or the tile under the column */
    uint8_t tile, kind;         /* the tile there, and its kind */
} Mm1BlockHit;
/* firing (fire_weapon, check_fire) */
enum { FIRE_SHOT, FIRE_SHIELD, FIRE_BUSY, FIRE_LOW, FIRE_EMPTY, FIRE_WAIT, FIRE_SET_OFF,
       FIRE_NOT_PRESSED, FIRE_NO_SLOT };
typedef struct { int16_t vx; uint16_t x, y; } Mm1ShotStart;
typedef struct {
    uint8_t how;                /* FIRE_* */
    int8_t slot;                /* the shot slot */
    Mm1ShotStart start;         /* FIRE_SHOT: where it started */
    Mm1BlockHit hit;            /* FIRE_SET_OFF: the bomb's block check */
    uint8_t exploded;           /* FIRE_SET_OFF: it blew up by itself */
} Mm1Fire;
/* a box on the map */
typedef struct { uint16_t left, right, top, bottom; } Mm1Box;
/* what touched the player (collide_with_player) */
enum { TOUCH_NONE, TOUCH_MISSED, TOUCH_TAKEN, TOUCH_HURT, TOUCH_SHIELDED };     /* how the player's part went */
typedef struct {
    uint8_t result;             /* 1 = the item is taken; else the shots that hit it (80h: an explosion piece) */
    uint8_t player;             /* how the player's part went (TOUCH_*) */
    uint8_t shots;              /* shots could hit it */
    uint8_t damage, kind;       /* its arguments */
    Mm1Box box;
    int8_t last_shot;           /* the last shot (or piece) that touched the box (-1: none), */
    uint8_t last_hit;           /* and whether it hit */
} Mm1Touch;
void mm1_explosion_start(uint16_t x, uint16_t y);
Mm1BlockHit mm1_shot_hits_block(Mm1Obj *s, uint16_t x, uint16_t y);
Mm1Fire mm1_weapon_fire(int k);
Mm1Fire mm1_fire_button(void);
void mm1_shots_frame(void);
void mm1_item_take(uint8_t n);
Mm1Touch mm1_collide(uint8_t damage, uint8_t kind, Mm1Box b);
#if GAME_LIFT
void mm1_collide_regs(const Mm1Touch *t);   /* the registers collide_with_player leaves (leftovers.c) */
#endif
uint8_t mm1_collide_ah(const Mm1Touch *t);  /* what it leaves in ah and bx */
uint16_t mm1_collide_bx(const Mm1Touch *t);
Mm1Touch mm1_explosion_frame(void);

/* the stage overlay's entries (STAGE_*), as the game calls them (overlay_common.c: the overlay
   is register code, and these give it its registers and take its results) */
void mm1_stage_start(int afresh, uint16_t *col, uint16_t *row);     /* where the player starts */
/* can the game's weapon break the block shot s hit (map index i at col, row; above: the row
   above was looked at)? 1 if so */
int mm1_stage_can_break(const Mm1Obj *s, uint16_t col, uint16_t row, uint16_t i, uint8_t above);
/* the overlay's doors and items at the player (door: a door tile he touched): what to do next
   (SCREEN_*, or TOUCH_BLOWS_UP: the thing at the far pointer seg:off blows up), and the
   transition to run */
typedef struct { uint8_t state; uint16_t transition, seg, off; } Mm1Touched;
Mm1Touched mm1_stage_touch(uint8_t state, uint16_t door);
/* a step of the screen transition: the screen state (SCREEN_*), the scroll (with
   SCREEN_MOVES_PLAYER the player's move too) and a tile to draw (0: none) at map col, row */
typedef struct { uint8_t state, tile; uint16_t right, down, col, row; } Mm1Transition;
Mm1Transition mm1_stage_scroll(void);
/* the enemies and the boss at the camera: 1 if the boss is beaten, at *x, *y */
int mm1_stage_enemies(uint16_t *x, uint16_t *y);

/* player_update.c: how the player's frame ended */
enum { PLAYER_TOUCHED, PLAYER_CHANGING, PLAYER_BLEW_UP };   /* the overlay's doors and items ran; a transition runs; a thing blew up */
int mm1_player_frame(void);

/* ---- the routines (register wrappers), and the others' ---- */
/* stage_files.c */
void load_block_file(void);
void load_stage_files(void);
void load_stage(void);
/* sprite_queue.c */
void draw_queued_sprites(void);
void queue_sprite(void);
void finish_frame(void);
void place_player_at_start(void);
void play_sound(void);
/* tile_collision.c */
void tile_under(void);
void mm1_apply_friction(void);
void apply_conveyor(void);
void scan_tiles_down_column(void);
void move_object_x(void);
void apply_gravity(void);
void scan_tiles_along_row(void);
void move_object_y(void);
/* player_update.c */
void update_player(void);
/* weapons.c */
void fire_weapon(void);
void check_fire(void);
void start_explosion(void);
void shot_hits_block(void);
void update_shots(void);
void collect_item(void);
void collide_with_player(void);
void update_explosion(void);
/* death_and_victory.c */
void player_death(void);
void mm1_boss_beaten(void);
void weapon_menu(void);
/* setup_text.c */
void print_menu_item(void);
void draw_setup_menu(void);
void password_screen(void);
#endif
