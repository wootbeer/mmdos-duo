/* stage_play.h - Mega Man (MM1): names for the second half of the code segment (0FFA:3274 to the
 * end): stage loading, the sprite queue, tile collision, the player, the weapons, death, the
 * boss-defeated sequence and the setup screen text. Names are ours, addresses the original's.
 * Variables in the code segment are V8/V16; those in the data segment (0000) are DATA8/DATA16. */
#ifndef MM1_STAGE_PLAY_H
#define MM1_STAGE_PLAY_H
#include "mm1.h"

/* segments, as paragraphs (the program's segments relative to where it was loaded) */
#define SEG_LOADED      ((uint16_t)(game_dseg - 0x0FFA))
#define SEG_DATA0       SEG_LOADED                      /* 0000: the stage map, row table, scroll state */
#define SEG_CODE0       game_dseg                       /* 0FFA: code, and the variables below */
#define SEG_STAGE_BUF   ((uint16_t)(SEG_LOADED + 0x2FB0)) /* 2FB0: the stage overlay (.BIN) */
#define SEG_GFX_BUF     ((uint16_t)(SEG_LOADED + 0x1FC0)) /* 1FC0: graphics (.FRM) */
#define SEG_SPR_BUF     ((uint16_t)(SEG_LOADED + 0x1540)) /* 1540: Mega Man's frames (MEGA.FRM) */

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
#define vid_flags       DATA8(0x87F0)   /* setup choices: 8 = invincible (no damage) */
#define scroll_x        DATA16(0x8804)  /* the camera, as drawn this frame */
#define scroll_y        DATA16(0x880A)
#define anim_tick       DATA8(0x8829)   /* counts frames */
#define map_width       DATA16(0x882E)  /* in tiles */
#define map_height      DATA16(0x8832)
#define cam_x_next      DATA16(0x8816)  /* the camera for the next frame */
#define cam_tile_x      DATA16(0x8818)
#define cam_y_next      DATA16(0x881C)
#define cam_tile_y      DATA16(0x881E)

/* ---- code segment 0FFA ---- */
#define sound_on        V8(0x114C)
#define joystick_on     V8(0x1149)
#define input_bits      V8(0x1204)      /* see INPUT_* */
#define last_scancode   V8(0x1205)
#define slowdown        V16(0x1206)     /* F1/F2 */
#define auto_scroll     V16(0x1208)     /* vertical scroll to do, when the player stands near the bottom */
#define move_dx         V16(0x120A)     /* this frame's movement of the object being moved */
#define move_dy         V16(0x120C)
#define door_tile       V16(0x120E)     /* map offset of a door tile touched */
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

/* sprite queue (in the code segment): two lists of 20-byte entries and one single slot */
#define sprq_a_end      V16(0x0764)     /* list from 0264 */
#define sprq_b_end      V16(0x0766)     /* list from 04E4 */
#define sprq_one_used   V8(0x077C)      /* the slot at 0768 */
#define SPRQ_A          0x0264
#define SPRQ_B          0x04E4
#define SPRQ_ONE        0x0768

/* the video routines installed for the card chosen (near unless noted) */
#define VID_READ_TILES  V16(0x1380)
#define VID_READ_TILES2 V16(0x1382)
#define VID_DRAW_TILE   V16(0x1384)     /* far, segment at 1386 */
#define VID_SCROLL      V16(0x138A)
#define VID_DRAW_BAR    V16(0x138C)     /* far, segment at 138E */
#define VID_DRAW_SPRITE V16(0x1390)
#define VID_PRESENT     V16(0x1392)
#define VID_WAIT        V16(0x1394)
#define VID_CHAR        V16(0x1396)
#define VID_BAR_TEXT    V16(0x1398)
#define VID_SHOW_STAGE  V16(0x139A)
#define VID_CLEAR       V16(0x139C)
#define VID_FLIP        V16(0x139E)
/* the stage overlay's entry points (far, segment 2FB0 after each) */
#define STAGE_START     0x13A2          /* returns the start column in ax, row in bx */
#define STAGE_BREAK     0x13A6          /* can weapon ax break a block? cf */
#define STAGE_TOUCH     0x13AA          /* doors and items at the player */
#define STAGE_SCROLL    0x13AE          /* screen transitions */
#define STAGE_ENEMIES   0x13B2          /* runs the enemies and the boss; cf when the boss is beaten */

/* objects: 1Ch bytes each, in the code segment */
#define PLAYER          0x0A17
#define SHOT0           0x0A33          /* three shots; the weapons other than the buster use the first */
#define SHOT_LAST       0x0A6B
#define BLAST0          0x0A87          /* five pieces of an explosion */
#define BLAST_LAST      0x0AF7
#define OBJ_SIZE        0x1C
enum {
    O_X = 0x00, O_Y = 0x02, O_FRAME = 0x04, O_ENERGY = 0x06, O_PHYS = 0x08, O_FLAGS = 0x09,
    O_TIMER = 0x12, O_ANIM = 0x13, O_COUNT = 0x14, O_FACE = 0x15, O_STATE = 0x16, O_VX = 0x18, O_VY = 0x1A,
};
/* a frame: hit box left, right, top, bottom (words), then the sprite's x/y offset, width, data pointer */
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
