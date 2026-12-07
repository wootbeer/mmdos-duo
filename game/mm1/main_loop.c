/* main_loop.c - Mega Man (MM1): the program's entry point. The setup screen, the video driver,
 * the title, then stage after stage until the ending or F10, and back to DOS. It never returns,
 * so the verifier can't check it; it is checked by running it (rig -c) against the original's
 * screens, and what it calls is checked by the verifier through its address (see menus.h). */
#include "menus.h"

/* the original main loop's own instructions in a frame of play (measured: the routines it
   calls charge their own time, see tools/gen_costs.py, but this loop never returns) */
#define LOOP_INSNS      27

/* the CGA init is called through the original's own call instruction (at 5276h, the target
   relative to 5279h): the setup screen never picks the Tandy driver, and the Tandy tests patch
   that call into one to the Tandy init (tests/mm1_p1_tandy.txt). This keeps them working */
#define CGA_INIT_CALL   0x5276
#define ALL_BEATEN      (STAGE_MASTERS | STAGE_INTRO)   /* bosses_beaten before Wily's stage */
#define MEGA_ROOM       0xA800          /* room for MEGA.FRM at 1540 */
#define EXIT_PLAYER     'X'             /* exit_code: the player stopped, nothing to show */

/* the video driver for the card chosen (vid_flags: VF_EGA_DRIVER the EGA driver, VF_ON_VGA
   alone the Tandy one, else CGA); 1 if it is set up. al is the flags, as the original has it */
static int init_video(uint8_t flags)
{
    uint16_t init = (flags & VF_EGA_DRIVER) ? A_EGA_INIT
                  : (flags & VF_ON_VGA) ? A_TANDY_INIT  /* the setup screen never gives this */
                  : (uint16_t)(CGA_INIT_CALL + 3 + V16(CGA_INIT_CALL + 1));
    al = flags;
    return !mm1_call_cf(init);
}

/* how a frame of a stage went */
enum {
    FRAME_ON,                   /* play goes on */
    FRAME_BUSY,                 /* the death or the boss's end goes on: Esc is not looked at */
    FRAME_OVER,                 /* the stage is over: *played says which (1 after a game over) */
};

/* one frame of a stage, after the slowdown and the animated tiles: the player (or his death),
   the boss beaten, his shots and the explosion, the enemies, the end of the frame */
static int stage_frame(uint8_t *played)
{
    if (player_energy == 0) {
        if (!mm1_call_cf(A_PLAYER_DEATH)) return FRAME_BUSY;
        *played = 1;                                /* game over, S */
        return FRAME_OVER;
    }
    call_asm(A_UPDATE_PLAYER);
    if (boss_state & BOSS_BEATEN) {
        if (bosses_beaten != ALL_BEATEN && !mm1_call_cf(A_BOSS_BEATEN))   /* not Wily: the weapon got */
            return FRAME_BUSY;
        *played = stage_now;
        bosses_beaten |= stage_now;
        return FRAME_OVER;
    }
    call_asm(A_CHECK_FIRE);
    call_asm(A_UPDATE_SHOTS);
    call_asm(A_UPDATE_EXPLOSION);
    if (mm1_stage_enemies()) {                      /* the boss is beaten, here */
        boss_state |= BOSS_BEATEN;
        boss_x = ax;
        boss_y = bx;
    }
    call_asm(A_FINISH_FRAME);
    return FRAME_ON;
}

/* the ending: the picture, until Space */
static void ending(void)
{
    Mm1Screen *v = mm1_screen();
    mm1_call_load_picture(FILE_ENDING_STA);
    v->shown.fine_x = 0;
    v->shown.fine_y = 0;
    call_asm(A_FINISH_FRAME);
    last_scancode = 0;
    input_bits = 0;
    mm1_wait_for_space();
}

/* the stage just played (STAGE_WILY: the ending): play's, kept across its frames, so a file
   static (a snapshot holds it: mm1_main_vars) */
static uint8_t played;
const GameVar mm1_main_vars[] = { { &played, sizeof played }, { 0, 0 } };

/* the game proper: the title until Space, then stage after stage. 0 after the ending or F10,
   1 on an error (or F10 on the stage select) */
static int play(void)
{
    /* a run taken up again from a safe point (game/resume.h): straight to the loop it was in */
    if (game_resume.point == MM1_AT_SELECT) goto choose;
    if (game_resume.point == MM1_AT_PAUSE) goto pause;
    if (game_resume.point == MM1_AT_WEAPONS) goto weapons;
    if (game_resume.point == MM1_AT_PLAY) goto frame;
    if (!mm1_call_load_sprites(FILE_MEGA_FRM, FR_STAND, SEG_SPR_BUF, MEGA_ROOM)) return 1;
    if (!mm1_call_load_picture(FILE_TITLE_STA)) return 1;
    call_asm(A_FINISH_FRAME);
    mm1_wait_for_space();
    last_scancode = 0;
    /* the first time, whatever the title left in al, as in the original (never 80h) */
    played = al;
    for (;;) {
        sprq_one_used = 0;
        boss_state = 0;
        if (played == STAGE_WILY) { ending(); return 0; }
    choose:
        if (mm1_stage_choose()) return 1;           /* and the stage loaded */
        game_event(GAME_EV_STAGE);                  /* (save states: the quick restart's start) */
        for (;;) {                                  /* a frame */
        frame:
            game_resume_at(MM1_AT_PLAY);
            game_safe_point(MM1_AT_PLAY);
            if (slowdown) mm1_cpu_delay((uint32_t)slowdown * (0x2000 + 4));   /* F1/F2 */
            call_asm(V16(drv_anim_tiles));
            int r = stage_frame(&played);
            if (r == FRAME_OVER) break;
            if (r == FRAME_ON && last_scancode == KEY_ESC) CHARGED_AT(weapons, weapon_menu, mm1_weapon_choose());
            if (joystick_on) call_asm(A_JOYSTICK_POLL);
            if (last_scancode == KEY_F9) {          /* pause until F9 again */
                last_scancode = 0;
            pause:
                game_resume_at(MM1_AT_PAUSE);
                while (last_scancode != KEY_F9) {
                    game_safe_point(MM1_AT_PAUSE);
                    idle();
                }
                last_scancode = 0;
            }
            if (last_scancode == KEY_F10_UP) return 0;
            spend(LOOP_INSNS);
        }
    }
}

/* the BIOS's video mode */
static void bios_video_mode(uint8_t mode)
{
    ax = mode;
    dos_int(0x10);
}

// @lift 5254 near nocheck
/* the program: the game's keyboard handler, the setup screen, the video driver, the joystick
   and the timer, the game, then all of it undone and back to DOS (exit code 0). A letter at
   the top left of the text screen says why it stopped, if not by the player: A no video
   driver, M the driver's memory, or a load error (O, R, V) with two characters after it */
void mm1_main(void)
{
    int flags = 0;
    if (game_resume.point) goto resume;             /* a run taken up again (game/resume.h) */
    call_asm(A_KEYBOARD_INSTALL);
    ax = SEG_DATA0; ds = ax;
    flags = mm1_setup_run();
    if (flags >= 0) {                               /* not Esc */
        if (!init_video((uint8_t)flags)) exit_code = 'A';
        else {
            if (joystick_on) call_asm(A_JOYSTICK_CENTER);
            if (sound_on) call_asm(A_PIT_INSTALL);
        resume:
            if (!play()) exit_code = EXIT_PLAYER;
            if (sound_on) call_asm(A_PIT_RESTORE);
        }
        if (mm1_call_cf(V16(drv_free))) exit_code = 'M';
    }
    bios_video_mode(3);                             /* 80x25 text */
    if (exit_code != EXIT_PLAYER) {
        SET8(0xB800, 0, exit_code);
        SET8(0xB800, 2, (uint8_t)(load_detail >> 8));
        SET8(0xB800, 4, (uint8_t)load_detail);
    }
    call_asm(A_KEYBOARD_RESTORE);
    ax = 0x4C00;
    dos_int(0x21);                                  /* back to DOS: does not come back */
}
