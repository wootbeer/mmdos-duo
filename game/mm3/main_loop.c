/* main_loop.c - Mega Man 3: the program's entry point and main loop (D5B3-D8A0): the setup
 * screen, loading the sprites, the title pictures, the stage select, the stages frame by
 * frame, pause and quit, the ending, and the way out to DOS.
 *
 * It never returns: the game ends with int 21h function 4Ch, after which the host unwinds
 * (longjmp). Its waits call idle(). It calls the menus' plain functions; the game's routines
 * a frame runs go through call_asm (main_loop.h: that is where the verifier checks them); the
 * ones that wait for keys are nocheck. */
#include "main_loop.h"
#include "../shared/vtap.h"

/* the sprite sets loaded at the start: each into a memory block (its segment and size are
   the two words at block), from a list of (file name, record table) pairs ending in 0 */
static const struct { uint16_t block, list; uint8_t disk; } main_sprite_sets[5] = {
    { 0x590E, 0x56C8, DISK_NONE },
    { 0x5912, 0x574B, DISK_1 },
    { 0x5916, 0x5819, DISK_1 },
    { 0x591A, 0x5871, DISK_1 },
    { STAGE_SPRITES, 0x58EA, DISK_1 },
};

static void main_load_sprites(void)
{
    for (int k = 0; k < 5; k++) {
        file_seg_lo = V16(main_sprite_sets[k].block);
        file_seg_hi = V16(main_sprite_sets[k].block + 2);
        file_extra = 0;
        for (uint16_t e = main_sprite_sets[k].list; V16(e) != 0; e += 4)
            sprites_from(V16(e), main_sprite_sets[k].disk, V16(e + 2));
    }
    sprites_end = file_extra;
}

/* show a full-screen picture, then wait for Space (or fire) */
static void main_picture_wait(uint16_t name, uint8_t disk)
{
    picture_from(name, disk);
    frame_end_call();
    wait_for_fire();
    keys_clear();
}

/* F1/F2 slowdown: a delay loop of slowdown * 2000h rounds each frame */
static void main_slow_down(void)
{
    for (uint16_t n = slowdown; n != 0; n--) spend(0x2000 + 4);
    REGS(cx = 0);                           /* (as the original's loop leaves it, for the driver) */
}

/* F9: pause until F9 is let go and then any key; "PAUSE" on the screen meanwhile */
static void main_pause(void)
{
    vtap_hold(1);                           /* (the Enhanced picture: the stage stays under it) */
    if (game_resume_at(MM3_AT_PAUSED)) goto paused;
    game_resume_at(MM3_AT_PAUSE);
#if GAME_LIFT
    while (last_scancode != RELEASED(SC_F9)) {
#else
    while (last_scancode != RELEASED(SC_F9) && last_scancode != RELEASED(SC_ENTER)) {  /* the client: Enter (Start) too */
#endif
        game_safe_point(MM3_AT_PAUSE);
        idle();
    }
    put_message(MSG_PAUSE);
    last_scancode = 0;
paused:
    while (last_scancode == 0) {
        game_safe_point(MM3_AT_PAUSED);
        idle();
    }
    vtap_hold(0);
    last_scancode = 0;
}

/* the game's routines a frame runs (main_loop.h), and what they say */
static int main_dying(void)
{
#if GAME_LIFT
    call_asm(PLAYER_DYING);                 /* cf: game over, al = 1 the stage select */
    if (!get_cf()) return DYING_GOES_ON;
    return al ? DYING_TO_SELECT : DYING_CONTINUE;
#else
    int r;
    CHARGED(player_dying, r = dying_frame());
    return r == DYING_OVER ? DYING_GOES_ON : r;
#endif
}
static int main_boss_beaten(void)
{
#if GAME_LIFT
    call_asm(BOSS_BEATEN);                  /* cf: the stage is over */
    return get_cf() ? BEATEN_STAGE_WON : BEATEN_GOES_ON;
#else
    int r;
    CHARGED(boss_beaten, r = beaten_frame());
    return r == BEATEN_STAGE_WON || r == BEATEN_WILY_DONE ? BEATEN_STAGE_WON : BEATEN_GOES_ON;
#endif
}

/* the original main loop's own instructions in a frame of play (the 21 from D7A4 to D83F
   when no key is down). In CGA the game's speed is the CPU's: nothing else waits for the
   screen. The routines it calls charge their own time (tools/gen_costs.py); this loop never
   returns, so it charges its own here */
#define LOOP_INSNS      21

/* the stage chosen, frame by frame until it is over: returns to go back to the stage
   select (beaten, or S after a game over); does not return when the game ends (quit, or
   the ending after Wily) */
static void main_play_stage(void)
{
    /* a run taken up again from a safe point (game/resume.h) */
    if (game_resume.point == MM3_AT_WEAPONS) goto weapons;
    if (game_resume.point == MM3_AT_PAUSE || game_resume.point == MM3_AT_PAUSED) goto pause;
    game_resume_at(MM3_AT_PLAY);
    for (;;) {
        game_safe_point(MM3_AT_PLAY);
        main_slow_down();
#if GAME_LIFT
        call_asm(drv_entry(DRV_ANIMATE_TILES));
#else
        DRV(DRV_ANIMATE_TILES, animate_tiles());
#endif
        if (player_status & STATUS_DYING) {
            int r = main_dying();
            if (r == DYING_TO_SELECT) return;
            if (r == DYING_CONTINUE) {
                spr_top_used = 0;
                boss_phase = 0;
                VIA(call_asm(STAGE_START), stage_start, stage_begin());
                continue;
            }
        } else {
            VIA(call_asm(PLAYER_UPDATE), player_update, player_frame());
            if (boss_phase & (BOSS_SPARKLED | BOSS_DOWN)) {
                if (main_boss_beaten() == BEATEN_STAGE_WON) {
                    uint8_t bit = stage_bit(stage_index);
                    bosses_beaten |= bit;
                    if (bit != stage_bit(WILY)) return;
                    /* Wily too: the ending, then out */
                    picture_from(PIC_ENDING, DISK_2);
                    frame_end_call();
                    keys_clear();
                    wait_for_fire();
                    last_scancode = 0;
                    quit_code = QUIT_NORMAL;
                    game_quit();
                }
            } else {
                VIA(call_asm(FIRE_BUTTON), fire_button, fire_pressed());
                VIA(call_asm(SHOTS_UPDATE), shots_update, shots_frame());
                objects_frame_end();
                if (last_scancode == SC_ESC) {
                weapons:
                    vtap_hold(1);                   /* (the Enhanced picture: the stage stays under it) */
                    weapon_menu_run();
                    vtap_hold(0);
                }
#if !GAME_LIFT
                if (last_scancode == RELEASED(SC_TAB)) {    /* the client: Tab (right shoulder), the next weapon */
                    last_scancode = 0;
                    weapon_next(1);
                }
#endif
            }
        }
        if (joystick_on) VIA(call_asm(JOY_POLL), joy_poll, sys_joy_poll());
#if GAME_LIFT
        if (last_scancode == SC_F9) {
#else
        if (last_scancode == SC_F9 || last_scancode == SC_ENTER) {     /* the client: Enter (Start) too */
#endif
        pause:
            main_pause();
        }
        if (last_scancode == RELEASED(SC_F10) && quit_asked()) {
            quit_code = QUIT_NORMAL;
            game_quit();
        }
        spend(LOOP_INSNS);
    }
}

/* the program, after its entry (machine.c: mm3_main): install the keyboard and disk-error
   handlers, the setup screen (Esc leaves), the video driver, joystick and timer as chosen, load
   the sprites, three title pictures (each until Space), then stage select and stage, over and
   over */
void mm3_run(void)
{
    /* a run taken up again from a safe point (game/resume.h): straight to the loop it was in */
    if (game_resume.point == MM3_AT_SELECT) goto select;
    if (game_resume.point) goto play;
    VIA(call_asm(KB_INSTALL), kb_install, kb_install());
    VIA(call_asm(DISK_ERROR_INSTALL), disk_error_install, disk_error_install());
    int card = setup_choose();
    if (card == SETUP_ESC) exit_restore();
#if GAME_LIFT
    bx = (uint16_t)(card * 2);              /* (the original's call [bx+VIDEO_INITS]) */
    call_asm(V16(VIDEO_INITS + bx));
#else
    if (!mm3_video_init(V16((uint16_t)(VIDEO_INITS + card * 2)))) mm3_fatal();
#endif
    if (joystick_on) VIA(call_asm(JOY_CALIBRATE), joy_calibrate, sys_joy_calibrate());
    if (sound_on) VIA(call_asm(TIMER_INSTALL), timer_install, timer_install());
    main_load_sprites();

    spr_top_used = 0;
    keys_clear();
    main_picture_wait(PIC_TITLE1, DISK_1);
    main_picture_wait(PIC_TITLE2, DISK_1);
    main_picture_wait(PIC_TITLE3, DISK_1);

    for (;;) {
        spr_top_used = 0;
        boss_phase = 0;
    select:
        if (stage_choose()) game_quit();    /* F10 */
        game_event(GAME_EV_STAGE);          /* (save states: the quick restart's start) */
    play:
        main_play_stage();
    }
}
