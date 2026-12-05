/* menus.h - Mega Man (MM1): the screens that wait for the player (the setup screen, the stage
 * select, the waits for Space) and the main loop (menus.c, main_loop.c).
 *
 * These routines wait for keys or never return, so the verifier can't compare them with the
 * original (it runs the original with interrupts off and the key never comes). The converted
 * routines they call are called through call_asm/call_far at the original's address, not as
 * plain C, so that under -v each of those calls is still checked. */
#ifndef MM1_MENUS_H
#define MM1_MENUS_H
#include "stage_play.h"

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
    A_EGA_INIT = 0x207B, A_LOAD_PICTURE = 0x3107, A_LOAD_SPRITES = 0x3165,
    A_DRAW_QUEUED_SPRITES = 0x3486, A_QUEUE_SPRITE = 0x34DB /* far */, A_FINISH_FRAME = 0x3601,
    A_PLAY_SOUND = 0x3747 /* far */, A_UPDATE_PLAYER = 0x3A85, A_CHECK_FIRE = 0x40C1,
    A_UPDATE_SHOTS = 0x4217, A_UPDATE_EXPLOSION = 0x45F6, A_PLAYER_DEATH = 0x467E,
    A_BOSS_BEATEN = 0x481F, A_WEAPON_MENU = 0x4A67, A_LOAD_STAGE = 0x4BD9,
    A_DRAW_SETUP_MENU = 0x4F6B,
};

/* the setup screen's table: per line, the choice and the last choice (see setup_text.c) */
#define setup_cursor        V8(0x11F6)      /* the line the cursor is on (0-5; 5 is "start") */
#define setup_choice_ptr(l) V16(0x113D + 2 * (l))   /* per line: where its choice byte is */
#define setup_card          V8(0x110D)      /* 0 CGA, 1 EGA, 2 VGA, 3 Tandy */
#define setup_animation_off V8(0x1119)      /* "Animation: OFF": vid_flags 4 */
#define setup_masking_off   V8(0x1121)      /* "Masking: OFF": vid_flags 1 */
#define setup_sound_off     V8(0x1129)
#define setup_joystick_off  V8(0x1131)

#define stage_cursor        V16(0x0D3C)     /* stage select: 0 Sonicman, 6 Voltman, 0Ch Dynaman */
#define player_energy       V8(PLAYER + O_ENERGY)
#define load_detail         V16(0x12ED)     /* after a load error: two characters shown with exit_code */

/* menus.c */
void mm1_setup_screen(void);
void mm1_stage_select(void);
void mm1_wait_for_space(void);
void mm1_cpu_delay(uint32_t instructions);
void mm1_queue_sprite_at(uint16_t frame, uint16_t x, uint16_t y);
/* main_loop.c */
void mm1_main(void);
#endif
