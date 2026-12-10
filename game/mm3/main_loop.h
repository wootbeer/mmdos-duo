/* main_loop.h - Mega Man 3: the main loop, the screens that wait for keys (setup, title
 * pictures, stage select, weapon menu, pause, quit question, the ending) and the stage flow
 * (dying, a boss beaten, the start of a stage, the setup screen's drawing): main_loop.c,
 * menus.c, stage_flow.c. Names are ours; the address is where the original keeps it. */
#ifndef MM3_MAIN_LOOP_H
#define MM3_MAIN_LOOP_H
#include "player.h"
#include "level_files.h"
#include "../resume.h"

/* the safe points (game/resume.h): a run can start again from each (mm3_main with
   game_resume.point set) */
enum {
    MM3_AT_PLAY = 1,                    /* main_play_stage: the top of a frame of play */
    MM3_AT_WEAPONS,                     /* weapon_menu_run: waiting for a key */
    MM3_AT_PAUSE,                       /* main_pause: waiting for F9 to be let go */
    MM3_AT_PAUSED,                      /*   then for any key */
    MM3_AT_SELECT,                      /* stage_choose: waiting for a move, a choice or a tick */
};

/* scancodes, as the keyboard handler leaves them in last_scancode. The menus act on a key
   being let go: RELEASED(key) */
enum {
    SC_ESC = 0x01, SC_W = 0x11, SC_E = 0x12, SC_T = 0x14, SC_Y = 0x15, SC_O = 0x18,
    SC_P = 0x19, SC_ENTER = 0x1C, SC_S = 0x1F, SC_D = 0x20, SC_F = 0x21, SC_J = 0x24, SC_L = 0x26,
    SC_C = 0x2E, SC_B = 0x30, SC_N = 0x31, SC_SPACE = 0x39, SC_F4 = 0x3E, SC_F9 = 0x43,
    SC_F10 = 0x44, SC_UP = 0x48, SC_LEFT = 0x4B, SC_RIGHT = 0x4D, SC_DOWN = 0x50,
    SC_TAB = 0x0F,                      /* the client's Weapon control (a gamepad's right shoulder) */
};
#define RELEASED(sc)    ((sc) | 0x80)
/* no key and no button pending */
static inline void keys_clear(void) { last_scancode = 0; input_bits = 0; }

/* ---- the setup screen: a (choice, last choice) byte pair per line ---- */
#define setup_card      V8(0x501A)      /* 0 CGA, 1 EGA, 2 Tandy */
#define setup_animation V8(0x5024)      /* 0 on, 1 off */
#define setup_masking   V8(0x502C)
#define setup_sound     V8(0x5034)
#define setup_joystick  V8(0x503C)
#define SETUP_TEXT      0x501A          /* per line: its pair, then pointers to its text and
                                           to each choice's text */
#define SETUP_CHOICES   0x5048          /* words: the pair of each line */
#define SETUP_MARK_F    0x5018          /* the sound line's marks: 'f' or blank, 'n' or blank */
#define SETUP_MARK_N    0x5019
#define VIDEO_INITS     0x5054          /* words: the driver init for each card */
#define SETUP_LINES     6               /* the last one is "Start Game" */
#define setup_line      V8(0x538D)      /* the line picked */
/* while the setup screen runs, sound_on keeps its hidden keys */
#define HIDDEN_RETRACE  0x04            /* F flips it: wait for the retrace */
#define HIDDEN_N        0x02            /* N sets it, D flips both: */
#define HIDDEN_ND       0x03
#define HIDDEN_INVINCIBLE 0x01          /* N then D: invincible, shown as "n" */
/* bits of cheats (593C) the setup screen sets */
#define OPT_NO_MASKING   0x01
#define OPT_NO_ANIMATION 0x04
#define OPT_INVINCIBLE   CHEAT_INVINCIBLE
#define OPT_WAIT_RETRACE 0x20
/* text mode printing (text_print): a string is (column, row, length, characters) */
#define text_col        V8(0x538A)
#define text_row        V8(0x5389)
#define text_len        V8(0x538B)
#define text_attr       V8(0x538C)
#define ATTR_NORMAL     0x07
#define ATTR_LIT        0x70            /* reversed: the line and the choices picked */

/* ---- the game ---- */
#define saved_sp        V16(0x5F05)     /* the stack at the start, for the fatal-error exit */
#define spr_top_used    V8(0x0A0E)      /* the one top sprite is taken */
#define FULL_HEALTH     0x20
#define stage_index     V16(0x1958)     /* 0..10 by 2: the robot masters; WILY */
#define WILY            0x0C
#define bosses_beaten   V8(0x1957)      /* a bit per stage: stage_bit */
#define ALL_MASTERS     0x3F            /* the six robot masters' */
static inline uint8_t stage_bit(uint16_t s) { return (uint8_t)(1 << (s >> 1)); }
#define wily_part       V16(0x1A71)     /* the part of Wily's stage, by 2 */
#define WILY_LAST_PART  0x0E
#define quit_code       V8(0x53C1)
#define QUIT_NORMAL     0x58            /* leaving without an error */
#define boss_phase      V8(0x53BB)      /* door_state (enemy.h): BOSS_* */
#define BOSS_NEXT_PART  0x80            /* Wily: the next part of his stage is loaded */
#define BOSS_SPARKLED   0x40            /* the sparkles are over */
#define BOSS_DOWN       0x20            /* the boss is beaten (DOOR_BOSS_BEATEN) */
#define sequence_step   V16(0x4E0F)     /* dying, boss beaten: the frame of the sequence */
#define sparkle_phase   V16(0x4E11)     /* 2, 1, 0: the sparkles' frame */
#define death_frames    V8(0x0A23)      /* the player's death effect (the top sprite's cut) */
#define DEATH_BURST     0x30
#define STATUS_GIVE_UP  (STATUS_DYING | STATUS_CAMERA_HELD)     /* F10 in the weapon menu */
#define camera_x        V16(0x5962)

/* a boss beaten: eight sparkles fly out from it, each a position and a speed */
#define SPARKLES        8
#define sparkle_x(i)    V16(0x4E13 + 2 * (i))
#define sparkle_y(i)    V16(0x4E23 + 2 * (i))
#define sparkle_vx(i)   V16(0x4E33 + 2 * (i))
#define sparkle_vy(i)   V16(0x4E43 + 2 * (i))
#define SPARKLE_FRAMES  0x40
#define ANIM_SPARKLE2   0x0CE3          /* by sparkle_phase */
#define ANIM_SPARKLE1   0x0CF5
#define ANIM_SPARKLE0   0x0D07

/* sprite modes (spr_queue's al) */
#define DRAW_FRONT      0x02
#define DRAW_TOP        0x40            /* the one top sprite */
#define DRAW_BACK       0x82

/* sounds */
#define SOUND_WEAPON_MENU 6
#define SOUND_DEATH     7               /* also a boss beaten */
#define SOUND_SELECT_MOVE 0x0A
#define SOUND_SELECT    0x0B

/* ---- files (the level loader, level_files.c) ---- */
#define load_name       V16(0x53BD)     /* the file to load */
#define load_disk       V8(0x53BC)      /* the disk it is on, for the prompt on an error */
#define load_name2      V16(0x53BF)     /* map_load: the tiles' file */
#define file_seg_lo     V16(0x55C4)     /* where sprites_load loads to: the block */
#define file_seg_hi     V16(0x55C6)
#define file_extra      V16(0x55C8)     /* and how much of it is used */
#define sprites_end     V16(0x5894)     /* what the sprites loaded at the start use of STAGE_SPRITES */
#define STAGE_SPRITES   0x591E          /* the block (two words) of the stage's sprites */
#define STAGE_SPRITE_FILES 0x58F4       /* words by stage_index (wily_part in Wily's stage) */
#define STAGE_SPRITE_TABLE 0x10D1       /* the records they fill */
#define STAGE_FILES     0x5620          /* two words per stage: the map and the tiles */
#define PIC_TITLE1      0x563C
#define PIC_TITLE2      0x5649
#define PIC_TITLE3      0x5655
#define PIC_MESSAGE     0x565E          /* game over, the weapon got */
#define PIC_WILY        0x566B
#define PIC_ENDING      0x5678
#define DISK_NONE       0               /* load_disk: no prompt */
#define DISK_1          1
#define DISK_2          2

/* messages typed out (text_type_out) with a face */
#define TEXT_GAME_OVER  0x15D8
#define TEXT_GAME_OVER_WILY 0x1647      /* no stage select to offer */
#define TEXT_WEAPON_GOT 0x15CC          /* words by stage_index */
#define FACE_GAME_OVER  0x10BF
#define FACE_WEAPON_GOT 0x10F5

/* ---- the stage select screen ---- */
#define SELECT_OBJ      0x1929          /* the object the screen's sprites are drawn with */
#define SELECT_X        0x18E1          /* words per stage: the portrait's place */
#define SELECT_Y        0x18EF
#define SELECT_FACE     0x18FD          /* words per stage: the robot master's face */
#define SELECT_WILY_FACE 0x190B
#define SELECT_NAME     0x190D
#define SELECT_BIG      0x191B          /* the chosen one, big in the middle */
#define ANIM_SELECT_BACK 0x176B         /* the background pattern */
#define ANIM_PORTRAIT   0x1693          /* a portrait's frame; lit: the next one */
#define ANIM_PORTRAIT_BEATEN 0x16B7

/* ---- the weapon menu ---- */
#define MENU_CELLS      0x4E5E          /* the menu's background tiles, MENU_ROWS of MENU_COLS */
#define MENU_ROWS       6
#define MENU_COLS       10
#define DIGIT_FRAMES    0x0EED          /* words: sprite frame of each digit */
#define ANIM_LETTERS    0x0DCD          /* P B S W O L T, a frame each */
#define ANIM_LIVES      0x0D19
#define ANIM_TANKS      0x0D2B
#define BAR_COLOR_HEALTH 3

/* messages drawn over the middle of the screen (sprite frames) */
#define MSG_QUIT        0x2221          /* "Exit to DOS? (Y/N)" */
#define MSG_PAUSE       0x2233

/* ---- the game's routines the main loop, the menus and the stage flow call. The rig calls
   them through call_asm, as the original's main loop reaches them (there the verifier checks
   each on its own: objects_run, frame_end, player_update, fire_button, shots_update,
   player_dying, boss_beaten from the main loop; joy_poll, sound_play, setup_draw, stage_start,
   the loaders, level_begin, text_type_out from the menus and the stage flow: some only from
   here); the client calls their plain functions, charged the same (VIA, CHARGED) ---- */
#define KB_INSTALL      0x5FBA
#define KB_RESTORE      0x5FE0
#define JOY_POLL        0x6046
#define JOY_CALIBRATE   0x60AC
#define TIMER_INSTALL   0x6124
#define TIMER_RESTORE   0x615F
#define RUN_OBJECTS     0xAF83
#define DISK_ERROR_INSTALL 0xB020
#define LOAD_PICTURE    0xB344
#define LOAD_SPRITES    0xB391
#define LOAD_TILES      0xB4FC
#define LOAD_MAP        0xB625
#define DRAW_OBJECT     0xB6FB
#define FRAME_END       0xB839
#define LEVEL_BEGIN     0xB8A5
#define TYPE_OUT        0xB9CA
#define PLAY_SOUND      0xBA9B
#define PLAYER_UPDATE   0xC2FA
#define FIRE_BUTTON     0xC816
#define SHOTS_UPDATE    0xC9D4
#define PLAYER_DYING    0xCC36
#define BOSS_BEATEN     0xCDB0
#define STAGE_START     0xD314
#define SETUP_DRAW      0xD40F

void frame_finish(void);                /* sprite_list.c: frame_end's work */
/* the ways out (machine.c), where the fatal-error screen jumps */
#define EXIT_RELEASE    0xD881          /* game_quit */
#define EXIT_RESTORE    0xD885          /* exit_restore */
#define EXIT_DOS        0xD88F          /* exit_to_dos */
void mm3_run(void);                     /* main_loop.c: the program, from mm3_main */
#if !GAME_LIFT
void mm3_exit_at(uint16_t to);          /* machine.c: the way out at to, charged as its routine */
void mm3_fatal(void);                   /* disk_errors.c: the jump to the fatal-error screen */
int mm3_video_init(uint16_t at);        /* video_ega.c: the card's set-up at at; 0: the game ends */
int mm3_video_free(void);               /* the driver's memory back; 0: the game ends */
#endif
void sys_joy_poll(void);                /* system.c: joy_poll's work */
void sys_joy_calibrate(void);           /* joy_calibrate's */
/* the machine routines (system.c, disk_errors.c), which the client calls as they are */
void kb_install(void);
void kb_restore(void);
void timer_install(void);
void timer_restore(void);
void disk_error_install(void);
/* the end of a frame: draw the queued sprites and show the frame (frame_end) */
static inline void frame_end_call(void)
{
    VIA(call_asm(FRAME_END), frame_end, frame_finish());
}
/* the frame's end: run the objects (they draw themselves) and show the frame */
static inline void objects_frame_end(void)
{
    VIA(call_asm(RUN_OBJECTS), objects_run, objects_frame());
    frame_end_call();
}
/* load a full-screen picture (frame_end shows it) */
static inline void picture_from(uint16_t name, uint8_t disk)
{
    load_name = name;
    load_disk = disk;
    VIA(call_asm(LOAD_PICTURE), picture_load, picture_from_file());
}
/* load the sprite images of the file name for the records at table (into file_seg_*, from
   file_extra on) */
static inline void sprites_from(uint16_t name, uint8_t disk, uint16_t table)
{
    load_name = name;
    load_disk = disk;
#if GAME_LIFT
    si = table;
    call_asm(LOAD_SPRITES);
#else
    CHARGED(sprites_load, sprites_from_file(table));
#endif
}
/* type out a message at tile column 15h, row 2, with a talking face */
static inline void message_type_out(uint16_t text, uint16_t face)
{
#if GAME_LIFT
    bx = text; cx = 0x15; dx = 2; ax = face;
    call_asm(TYPE_OUT);
#else
    CHARGED(text_type_out, text_type(text, 0x15, 2, face));
#endif
}
/* the player and the camera to the stage's start, or to the restart point */
static inline void level_begin_at(int from_start)
{
#if GAME_LIFT
    al = from_start ? 1 : 0;
    call_asm(LEVEL_BEGIN);
#else
    CHARGED(level_begin, level_start(from_start));
#endif
}
/* a sound (sound_play through call_asm) */
static inline void sound_asm(uint16_t n)
{
#if GAME_LIFT
    ax = n;
    call_asm(PLAY_SOUND);
#else
    CHARGED(sound_play, sound_start(n));
#endif
}
/* scroll the view by x, y (the driver) */
static inline void view_scroll_to(uint16_t x, uint16_t y)
{
#if GAME_LIFT
    bx = x; cx = y;
    call_asm(drv_entry(DRV_SCROLL));
#else
    DRV(DRV_SCROLL, scroll((int16_t)x, (int16_t)y));
#endif
}
/* a sprite drawn straight on the screen at x, y */
static inline void screen_sprite(uint16_t x, uint16_t y, uint16_t frame)
{
#if GAME_LIFT
    cx = x; dx = y; di = frame;
    call_asm(drv_entry(DRV_DRAW_SPRITE_SHOWN));
#else
    DRV_ARG(DRV_DRAW_SPRITE_SHOWN, frame, draw_sprite_shown(frame, x, y));
#endif
}
/* a message sprite straight on the screen, in the middle near the top */
static inline void put_message(uint16_t frame) { screen_sprite(0xA0, 0x30, frame); }

/* ---- plain functions ---- */
/* menus.c */
#define SETUP_ESC       (-1)
void wait_for_fire(void);
int setup_choose(void);                 /* the graphics card chosen, or SETUP_ESC */
int stage_choose(void);                 /* 1: F10 (quit) */
void weapon_menu_run(void);
#if !GAME_LIFT
void weapon_next(int dir);              /* the client: the weapon got after (1) or before (-1) this one */
#endif
int quit_asked(void);                   /* 1: Y */
/* stage_flow.c: how a frame of the sequences ended */
enum { DYING_GOES_ON, DYING_OVER, DYING_CONTINUE, DYING_TO_SELECT };
enum { BEATEN_GOES_ON, BEATEN_STAGE_WON, BEATEN_WILY_DONE, BEATEN_WILY_PART };
int dying_frame(void);
int beaten_frame(void);
int camera_centre(void);                /* 1: centred (and the frame finished) */
void stage_begin(void);
uint16_t setup_lines_draw(void);        /* the setup screen's lines: the address after the last */

/* the routines (wrappers) */
void setup_screen(void);
void stage_select(void);
void mm3_weapon_menu(void);
void quit_prompt(void);
void game_quit(void);
void exit_restore(void);
void exit_to_dos(void);
void mm3_main(void);
void player_dying(void);
void camera_recenter(void);
void boss_beaten(void);
void stage_start(void);
void text_print(void);
void setup_draw(void);
#endif
