/* menus.h - Mega Man (MM1): the screens that wait for the player (the setup screen, the stage
 * select, the waits for Space, the weapon menu, game over) and the main loop (menus.c,
 * main_loop.c, death_and_victory.c, setup_text.c).
 *
 * The screens that wait for keys can't be compared with the original by the verifier (it runs
 * the original with interrupts off and the key never comes): they are nocheck, and checked by
 * running them (rig -c) and comparing the screens with the original's. Their work is plain C;
 * the converted routines they call that the verifier only sees from here (the player's frame,
 * the shots, the loaders, the joystick, the setup screen's text) are still called through
 * their address (call_asm/call_far), so that under -v each of those calls is checked; so are
 * the video driver's, through the game's table. The routines that are checked elsewhere
 * anyway, or nocheck themselves, are called as plain C (CHARGED: with their time). */
#ifndef MM1_MENUS_H
#define MM1_MENUS_H
#include "stage_play.h"
#include "files.h"
#include "../resume.h"

/* the safe points (game/resume.h): a run can start again from each (mm1_main with
   game_resume.point set) */
enum {
    MM1_AT_PLAY = 1,                    /* play: the top of a frame of a stage */
    MM1_AT_PAUSE,                       /* play: paused, waiting for F9 */
    MM1_AT_WEAPONS,                     /* mm1_weapon_choose: waiting for a key */
    MM1_AT_SELECT,                      /* mm1_stage_choose: waiting for a move or a choice */
};
extern const GameVar mm1_main_vars[];   /* main_loop.c's statics a snapshot holds */

/* keyboard scancodes as last_scancode holds them: make codes, and release codes (80h set) */
enum {
    KEY_ESC = 0x01, KEY_F9 = 0x43,
    KEY_UP_UP = 0xC8, KEY_DOWN_UP = 0xD0, KEY_LEFT_UP = 0xCB, KEY_RIGHT_UP = 0xCD,
    KEY_ENTER_UP = 0x9C, KEY_SPACE_UP = 0xB9, KEY_F4_UP = 0xBE, KEY_F10_UP = 0xC4,
    KEY_C_UP = 0xAE, KEY_S_UP = 0x9F, KEY_V_UP = 0xAF, KEY_D_UP = 0xA0, KEY_P_UP = 0x99,
    KEY_E_UP = 0x92, KEY_N_UP = 0xB1,
};

/* the converted routines, by their address (see above) */
enum {
    A_KEYBOARD_INSTALL = 0x1708, A_KEYBOARD_RESTORE = 0x172C, A_JOYSTICK_POLL = 0x173C,
    A_JOYSTICK_CENTER = 0x17C8, A_PIT_INSTALL = 0x183B, A_PIT_RESTORE = 0x1874,
    A_EGA_INIT = 0x207B, A_TANDY_INIT = 0x2929, A_LOAD_PICTURE = 0x3107, A_LOAD_SPRITES = 0x3165,
    A_DRAW_QUEUED_SPRITES = 0x3486, A_QUEUE_SPRITE = 0x34DB /* far */, A_FINISH_FRAME = 0x3601,
    A_PLAY_SOUND = 0x3747 /* far */, A_UPDATE_PLAYER = 0x3A85, A_CHECK_FIRE = 0x40C1,
    A_UPDATE_SHOTS = 0x4217, A_UPDATE_EXPLOSION = 0x45F6, A_PLAYER_DEATH = 0x467E,
    A_BOSS_BEATEN = 0x481F, A_WEAPON_MENU = 0x4A67, A_LOAD_STAGE = 0x4BD9,
    A_DRAW_SETUP_MENU = 0x4F6B,
};

/* the setup screen's table: per line, the choice and the last choice (see setup_text.c) */
#define SETUP_LINES         6               /* the last is "start" */
#define setup_cursor        V8(0x11F6)      /* the line the cursor is on */
#define setup_choice_ptr(l) V16(0x113D + 2 * (l))   /* per line: where its choice byte is */
#define setup_card          V8(0x110D)      /* 0 CGA, 1 EGA, 2 VGA, 3 Tandy */
#define setup_animation_off V8(0x1119)      /* "Animation: OFF": vid_flags 4 */
#define setup_masking_off   V8(0x1121)      /* "Masking: OFF": vid_flags 1 */
#define setup_sound_off     V8(0x1129)
#define setup_joystick_off  V8(0x1131)
enum { CARD_CGA, CARD_EGA, CARD_VGA, CARD_TANDY };
/* vid_flags as the setup screen sets them (vdrv.h has the drivers' own) */
#define VF_EGA_DRIVER       0x80
#define VF_ON_VGA           0x40            /* with VF_EGA_DRIVER; alone: the Tandy driver */
#define VF_NO_ANIMATION     0x04
#define VF_MASKING_OFF      0x01

/* stages (stage_now, bosses_beaten) */
#define STAGE_SONIC         0x01
#define STAGE_VOLT          0x02
#define STAGE_DYNA          0x04
#define STAGE_MASTERS       0x07            /* the three robot masters */
#define STAGE_INTRO         0x40
#define STAGE_WILY          0x80
#define stage_cursor        V16(0x0D3C)     /* stage select: 0 Sonicman, 6 Voltman, 0Ch Dynaman */
#define player_energy       V8(PLAYER + O_ENERGY)
#define ENERGY_FULL         0x20
#define load_detail         V16(0x12ED)     /* after a load error: two characters shown with exit_code */

/* a sprite to show at a place, as the screens keep them (frame, x, y) */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW { uint16_t frame, x, y; } Mm1Placed;
GAME_VIEW_END
_Static_assert(sizeof(Mm1Placed) == 6, "Mm1Placed");
static inline const Mm1Placed *mm1_placed(uint16_t off) { return (const Mm1Placed *)VPTR(off); }
#define MENU_SPRITE         0x1060          /* an object used just to draw a sprite at a place */
#define BOSS_PICTURE_SONIC  0x0BEC          /* SELECT.FRM: each boss big (and his name before it) */
#define BOSS_PICTURE_VOLT   0x0C22
#define BOSS_PICTURE_DYNA   0x0C58
/* files (code segment) */
#define FILE_MEGA_FRM       0x135E
#define FILE_SELECT_FRM     0x1367
#define FILE_TITLE_STA      0x132B
#define FILE_WPNSCN_STA     0x1334
#define FILE_SKULL_STA      0x133F
#define FILE_ENDING_STA     0x1349
#define FILE_PASS_FRM       0x1355
#define SELECT_FRAMES       0x0B80          /* SELECT.FRM's frames */
#define GFX_ROOM            0xFF00          /* room in the graphics buffer (1FC0) */

/* ---- register code the screens call ---- */

/* the video driver, through the game's table (drv_* in mm1.h) */
static inline void mm1_vid_screen_tile(uint8_t tile, uint16_t line, uint16_t col)
{
    ah = tile; bx = line; cx = col;
    call_asm(V16(drv_screen_tile));
}
static inline void mm1_vid_screen_bar(uint16_t line, uint16_t col, uint8_t filled, uint8_t colour)
{
    bx = line; cx = col; dh = filled; dl = colour;
    call_asm(V16(drv_screen_bar));
}
static inline void mm1_vid_clear(uint16_t how)
{
    cx = how;
    call_asm(V16(drv_clear));
}
static inline void mm1_vid_present(void) { call_asm(V16(drv_present)); }
static inline void mm1_vid_scroll(uint16_t x, uint16_t y)
{
    bx = x; cx = y;
    call_asm(V16(drv_scroll));
}
/* the stage overlay's enemies and boss, at the camera: 1 if the boss is beaten (at ax, bx).
   ah stays the data segment's, as the original has it */
static inline int mm1_stage_enemies(void)
{
    ax = SEG_DATA0; ds = ax;
    al = screen_state;
    bx = cam_tile_x;
    cx = cam_tile_y;
    call_far(M16(SEG_CODE0, STAGE_ENEMIES + 2), V16(STAGE_ENEMIES), 0);
    return get_cf();
}
/* a checked routine with no inputs, by its address: its cf */
static inline int mm1_call_cf(uint16_t a)
{
    call_asm(a);
    return get_cf();
}

/* ---- plain C ---- */

/* menus.c */
int mm1_setup_run(void);                /* the vid_flags chosen, or -1 on Esc */
int mm1_stage_choose(void);             /* 0, or 1 on F10 or a load error */
void mm1_wait_for_space(void);
void mm1_cpu_delay(uint32_t instructions);
void mm1_queue_sprite_at(uint16_t frame, uint16_t x, uint16_t y);
/* load_sprites and load_picture through their address (checked): 1 if loaded */
int mm1_call_load_sprites(uint16_t name, uint16_t frames, uint16_t to, uint16_t room);
int mm1_call_load_picture(uint16_t name);
/* death_and_victory.c: how a frame of them ended */
enum { DEATH_GOES_ON, DEATH_DONE, DEATH_BACK_IN, DEATH_TO_SELECT };
int mm1_death_frame(void);
enum { BOSS_GOES_ON, BOSS_OVER, BOSS_AT_ONCE };
int mm1_boss_frame(void);
uint16_t mm1_weapon_choose(void);
/* setup_text.c */
void mm1_setup_menu_draw(void);

/* the routines */
void mm1_setup_screen(void);
void mm1_stage_select(void);
void mm1_main(void);
#endif
