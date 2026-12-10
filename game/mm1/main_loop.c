/* main_loop.c - Mega Man (MM1): the program (machine.c enters it): the setup screen, the video
 * driver, the title, then stage after stage until the ending or F10. It never returns, so the
 * verifier can't check it; it is checked by running it (rig -c) against the original's screens,
 * and what it calls the rig calls through its address, for the verifier (see menus.h). */
#include "menus.h"
#include "input_timer.h"
#include "../shared/vtap.h"

/* the original main loop's own instructions in a frame of play (measured: the routines it
   calls charge their own time, see tools/gen_costs.py, but this loop never returns) */
#define LOOP_INSNS      27

/* the CGA init is called through the original's own call instruction (at 5276h, the target
   relative to 5279h): the setup screen never picks the Tandy driver, and the Tandy tests patch
   that call into one to the Tandy init (tests/mm1_p1_tandy.txt). This keeps them working */
#define CGA_INIT_CALL   0x5276
#define ALL_BEATEN      (STAGE_MASTERS | STAGE_INTRO)   /* bosses_beaten before Wily's stage */
#define MEGA_ROOM       0xA800          /* room for MEGA.FRM at 1540 */

/* the video driver for the card chosen (vid_flags: VF_EGA_DRIVER the EGA driver, VF_ON_VGA
   alone the Tandy one, else CGA); 1 if it is set up. al is the flags, as the original has it */
static int init_video(uint8_t flags)
{
    uint16_t init = (flags & VF_EGA_DRIVER) ? A_EGA_INIT
                  : (flags & VF_ON_VGA) ? A_TANDY_INIT  /* the setup screen never gives this */
                  : (uint16_t)(CGA_INIT_CALL + 3 + V16(CGA_INIT_CALL + 1));
#if GAME_LIFT
    al = flags;
    return !mm1_call_cf(init);
#else
    int ok;
    CHARGED_BY(lift_at(lift_code(), init), ok = mm1_video_init(init == A_EGA_INIT ? MM1_EGA : init == A_TANDY_INIT ? MM1_TANDY : MM1_CGA));
    return ok;
#endif
}

/* the video driver's memory back to DOS (free): 1 if DOS refused */
static int free_video(void)
{
#if GAME_LIFT
    return mm1_call_cf(V16(drv_free));
#else
    if (!V16(drv_free)) return 0;                   /* (no driver: not reached) */
    int ok;
    DRV_GET(drv_free, ok, free());
    return !ok;
#endif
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
#if GAME_LIFT
        if (!mm1_call_cf(A_PLAYER_DEATH)) return FRAME_BUSY;
#else
        int r;
        CHARGED(player_death, r = mm1_death_frame());
        if (r != DEATH_TO_SELECT) return FRAME_BUSY;
#endif
        *played = 1;                                /* game over, S */
        return FRAME_OVER;
    }
    VIA(call_asm(A_UPDATE_PLAYER), update_player, mm1_player_frame());
    if (boss_state & BOSS_BEATEN) {
        if (bosses_beaten != ALL_BEATEN) {          /* not Wily: the weapon got */
#if GAME_LIFT
            if (!mm1_call_cf(A_BOSS_BEATEN)) return FRAME_BUSY;
#else
            int r;
            CHARGED(mm1_boss_beaten, r = mm1_boss_frame());
            if (r == BOSS_GOES_ON) return FRAME_BUSY;
#endif
        }
        *played = stage_now;
        bosses_beaten |= stage_now;
        return FRAME_OVER;
    }
    VIA(call_asm(A_CHECK_FIRE), check_fire, mm1_fire_button());
    VIA(call_asm(A_UPDATE_SHOTS), update_shots, mm1_shots_frame());
    VIA(call_asm(A_UPDATE_EXPLOSION), update_explosion, mm1_explosion_frame());
    uint16_t x, y;
    if (mm1_stage_enemies(&x, &y)) {                /* the boss is beaten, here */
        boss_state |= BOSS_BEATEN;
        boss_x = x;
        boss_y = y;
    }
    VIA(call_asm(A_FINISH_FRAME), finish_frame, mm1_frame_end());
    return FRAME_ON;
}

/* the ending: the picture, until Space */
static void ending(void)
{
    Mm1Screen *v = mm1_screen();
    mm1_call_load_picture(FILE_ENDING_STA);
    v->shown.fine_x = 0;
    v->shown.fine_y = 0;
    VIA(call_asm(A_FINISH_FRAME), finish_frame, mm1_frame_end());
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
    VIA(call_asm(A_FINISH_FRAME), finish_frame, mm1_frame_end());
    int buttons = mm1_wait_for_space();
    last_scancode = 0;
    /* the first time, whatever the title left in al, as in the original: the page shown
       (finish_frame's ax), or the joystick's buttons last read; never 80h, the ending */
#if GAME_LIFT
    (void)buttons;
    played = al;
#else
    played = buttons >= 0 ? (uint8_t)buttons : (uint8_t)mm1_screen()->shown.mem;
#endif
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
#if GAME_LIFT
            call_asm(V16(drv_anim_tiles));
#else
            DRV(drv_anim_tiles, anim_tiles());
#endif
            int r = stage_frame(&played);
            if (r == FRAME_OVER) break;
            if (r == FRAME_ON && last_scancode == KEY_ESC) {
                vtap_hold(1);                       /* (the Enhanced picture: the stage stays under it) */
                CHARGED_AT(weapons, weapon_menu, mm1_weapon_choose());
                vtap_hold(0);
            }
#if !GAME_LIFT
            if (r == FRAME_ON && last_scancode == KEY_TAB_UP) {     /* the client: Tab (right shoulder), the next weapon */
                last_scancode = 0;
                mm1_weapon_next(1);
            }
#endif
            if (joystick_on) VIA(call_asm(A_JOYSTICK_POLL), joystick_poll, mm1_joystick_read());
#if GAME_LIFT
            if (last_scancode == KEY_F9) {          /* pause until F9 again */
#else
            if (last_scancode == KEY_F9 || last_scancode == KEY_ENTER) {    /* the client: Enter (Start) too */
#endif
                last_scancode = 0;
            pause:
                game_resume_at(MM1_AT_PAUSE);
                vtap_hold(1);
#if GAME_LIFT
                while (last_scancode != KEY_F9) {
#else
                while (last_scancode != KEY_F9 && last_scancode != KEY_ENTER) {
#endif
                    game_safe_point(MM1_AT_PAUSE);
                    idle();
                }
                vtap_hold(0);
                last_scancode = 0;
            }
            if (last_scancode == KEY_F10_UP) return 0;
            spend(LOOP_INSNS);
        }
    }
}

/* the program after the keyboard's handler is in: the setup screen, the video driver, the
   joystick and the timer, the game, then the timer and the driver's memory back (machine.c,
   mm1_main, does the rest). exit_code says why it stopped if not by the player: A no video
   driver, M the driver's memory, or a load error (O, R, V) */
void mm1_run(void)
{
    int flags = 0;
    if (game_resume.point) goto resume;             /* a run taken up again (game/resume.h) */
    flags = mm1_setup_run();
    if (flags >= 0) {                               /* not Esc */
        if (!init_video((uint8_t)flags)) exit_code = 'A';
        else {
            if (joystick_on) VIA(call_asm(A_JOYSTICK_CENTER), joystick_center, mm1_joystick_center());
            if (sound_on) VIA(call_asm(A_PIT_INSTALL), pit_install, mm1_pit_install());
        resume:
            if (!play()) exit_code = EXIT_PLAYER;
            if (sound_on) VIA(call_asm(A_PIT_RESTORE), pit_restore, mm1_pit_restore());
        }
        if (free_video()) exit_code = 'M';
    }
}
