/* main_loop.h - Mega Man 3: the main loop and the screens that wait for keys (setup, title
 * pictures, stage select, weapon menu, pause, quit question, the ending), main_loop.c and
 * menus.c. Names are ours; the address is where the original keeps it. */
#ifndef MM3_MAIN_LOOP_H
#define MM3_MAIN_LOOP_H
#include "player_control.h"

/* scancodes, as the keyboard handler leaves them in last_scancode. The menus act on a key
   being let go: RELEASED(key) */
#define SC_ESC          0x01
#define SC_W            0x11
#define SC_E            0x12
#define SC_T            0x14
#define SC_Y            0x15
#define SC_O            0x18
#define SC_P            0x19
#define SC_ENTER        0x1C
#define SC_S            0x1F
#define SC_D            0x20
#define SC_F            0x21
#define SC_L            0x26
#define SC_C            0x2E
#define SC_B            0x30
#define SC_N            0x31
#define SC_SPACE        0x39
#define SC_F4           0x3E
#define SC_F9           0x43
#define SC_F10          0x44
#define SC_UP           0x48
#define SC_LEFT         0x4B
#define SC_RIGHT        0x4D
#define SC_DOWN         0x50
#define RELEASED(sc)    ((sc) | 0x80)

/* the setup screen: a (choice, last choice) byte pair per line */
#define setup_card      V8(0x501A)      /* 0 CGA, 1 EGA, 2 Tandy */
#define setup_animation V8(0x5024)      /* 0 on, 1 off */
#define setup_masking   V8(0x502C)
#define setup_sound     V8(0x5034)
#define setup_joystick  V8(0x503C)
#define SETUP_CHOICES   0x5048          /* words: the choice byte of each line */
#define VIDEO_INITS     0x5054          /* words: the driver init for each card */
#define SETUP_LINES     6               /* the last one is "Start Game" */
/* while the setup screen runs, sound_on keeps its hidden keys: 4 F (wait for the retrace),
   1-2 N then D (invincible, shown as "n") */

/* bits of cheats (593C) the setup screen sets */
#define OPT_NO_MASKING   0x01
#define OPT_NO_ANIMATION 0x04
#define OPT_INVINCIBLE   0x08
#define OPT_WAIT_RETRACE 0x20

#define saved_sp        V16(0x5F05)     /* the stack at the start, for the fatal-error exit */
#define spr_top_used    V8(0x0A0E)      /* the one top sprite is taken */
#define sprites_end     V16(0x5894)     /* where the stage's sprites go in the 591E block */
#define player_health   OB(PLAYER, O_HEALTH)
#define FULL_HEALTH     0x20
#define WILY            0x0C            /* stage_index of Wily's stage */
#define ALL_MASTERS     0x3F            /* bosses_beaten with the six robot masters */
#define QUIT_NORMAL     0x58            /* quit_code: leaving without an error */

/* the stage select screen */
#define SELECT_OBJ      0x1929          /* the object the screen's sprites are drawn with */
#define SELECT_X        0x18E1          /* words per stage: the portrait's place */
#define SELECT_Y        0x18EF
#define SELECT_FACE     0x18FD          /* words per stage: the robot master's face */
#define SELECT_WILY_FACE 0x190B
#define SELECT_NAME     0x190D
#define SELECT_BIG      0x191B          /* the chosen one, big in the middle */

/* the weapon menu */
#define MENU_CELLS      0x4E5E          /* 60 bytes: the menu's background cells */
#define DIGIT_FRAMES    0x0EED          /* words: sprite frame of each digit */

/* pictures (level file names) */
#define PIC_TITLE1      0x563C
#define PIC_TITLE2      0x5649
#define PIC_TITLE3      0x5655
#define PIC_ENDING      0x5678

/* messages drawn over the middle of the screen (sprite frames) */
#define MSG_QUIT        0x2221          /* "Exit to DOS? (Y/N)" */
#define MSG_PAUSE       0x2233

/* more video driver entries */
#define VID_ANIMATE     0x5E1F          /* draw the animated tiles */
#define VID_CLEAR       0x5E21          /* fill the draw page */
#define VID_RELEASE     0x5E2D          /* give the driver's memory back to DOS */

/* converted routines this code calls through call_asm, so that the verifier checks each call */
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
#define DRAW_OBJECT     0xB6FB
#define FRAME_END       0xB839
#define PLAY_SOUND      0xBA9B
#define PLAYER_UPDATE   0xC2FA
#define FIRE_BUTTON     0xC816
#define SHOTS_UPDATE    0xC9D4
#define PLAYER_DYING    0xCC36
#define BOSS_BEATEN     0xCDB0
#define SETUP_DRAW      0xD40F
#define STAGE_START     0xD314

/* draw a message sprite straight on the screen, in the middle near the top */
static inline void put_message(uint16_t frame)
{
    cx = 0xA0;
    dx = 0x30;
    di = frame;
    call_vector(VID_PUT_SPRITE);
}

void wait_for_fire(void);
void setup_screen(void);
void stage_select(void);
void mm3_weapon_menu(void);
void quit_prompt(void);
void game_quit(void);
void exit_restore(void);
void exit_to_dos(void);
void mm3_main(void);
#endif
