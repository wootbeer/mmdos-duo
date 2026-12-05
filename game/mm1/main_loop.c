/* main_loop.c - Mega Man (MM1): the program's entry point. The setup screen, the video driver,
 * the title, then stage after stage until the ending or F10, and back to DOS. It never returns,
 * so the verifier can't check it; it is checked by running it (rig -c) against the original's
 * screens, and what it calls is checked by the verifier through call_asm (see menus.h). */
#include "menus.h"

/* The original's work for a frame takes about 16000 instructions (measured in the rig: 80% of
   a frame is the wait for the retrace). The frame ends with a wait for the vertical retrace,
   which lasts 1.3 ms, about 6500 instructions: the original is always out of it again when it
   comes back to wait for the next. The converted routines take no time, so without this the
   game would run two frames in each retrace, at twice the speed. (With the CGA driver the
   original's frame takes longer than a frame of the screen, so there the C still runs faster.) */
#define FRAME_WORK      16000

/* the CGA init is called through the original's own call instruction (at 5276h, the target
   relative to 5279h): the setup screen never picks the Tandy driver, and the Tandy tests patch
   that call into one to the Tandy init (tests/mm1_p1_tandy.txt). This keeps them working */
#define CGA_INIT_CALL   0x5276

/* the video driver for the card chosen (al = vid_flags: 80h the EGA driver). cf on error */
static void init_video(void)
{
    if (al & 0x80) call_asm(A_EGA_INIT);
    else if (al & 0x40) call_asm(0x2929);           /* Tandy: the setup screen never gives this */
    else call_asm((uint16_t)(CGA_INIT_CALL + 3 + V16(CGA_INIT_CALL + 1)));
}

/* one frame of a stage, after the slowdown and the animated tiles; returns 1 if the stage is
   over: player_death or mm1_boss_beaten said so, al = the stage just played (or 1 for the
   stage select after a game over). 0 to go on, skip_esc set when Esc isn't looked at */
static int stage_frame(int *skip_esc)
{
    *skip_esc = 0;
    if (player_energy == 0) {
        call_asm(A_PLAYER_DEATH);
        if (!get_cf()) { *skip_esc = 1; return 0; }
        return 1;                                   /* game over, S: al = 1 */
    }
    call_asm(A_UPDATE_PLAYER);
    if (boss_state & 0x80) {
        if (bosses_beaten != 0x47) {                /* not Wily: the weapon got, maybe the skull */
            call_asm(A_BOSS_BEATEN);
            if (!get_cf()) { *skip_esc = 1; return 0; }
        }
        al = stage_now;
        bosses_beaten |= al;
        return 1;
    }
    call_asm(A_CHECK_FIRE);
    call_asm(A_UPDATE_SHOTS);
    call_asm(A_UPDATE_EXPLOSION);
    ax = SEG_DATA0; ds = ax;                        /* ah stays the segment's: the overlay gets it */
    al = screen_state;
    bx = cam_tile_x;
    cx = cam_tile_y;
    call_far(M16(SEG_CODE0, STAGE_ENEMIES + 2), V16(STAGE_ENEMIES), 0);   /* the enemies, the boss */
    if (get_cf()) {                                 /* the boss is beaten, here */
        boss_state |= 0x80;
        boss_x = ax;
        boss_y = bx;
    }
    call_asm(A_FINISH_FRAME);
    return 0;
}

/* the ending: the picture, until Space */
static void ending(void)
{
    ds = SEG_CODE0; dx = 0x1349;                    /* the ending's .STA */
    call_asm(A_LOAD_PICTURE);
    ax = SEG_DATA0; ds = ax;
    DATA16(0x8808) = 0;
    DATA16(0x880E) = 0;
    call_asm(A_FINISH_FRAME);
    last_scancode = 0;
    input_bits = 0;
    mm1_wait_for_space();
}

/* the game proper: the title until Space, then stage after stage. Returns at the end of the
   game: cf set on an error (or F10 on the stage select), clear after the ending or F10 */
static void play(void)
{
    ds = SEG_CODE0; dx = 0x135E;                    /* MEGA.FRM, Mega Man's frames */
    es = SEG_CODE0; di = 0x077D;
    ax = SEG_SPR_BUF; cx = 0xA800;
    call_asm(A_LOAD_SPRITES);
    if (get_cf()) return;
    ds = SEG_CODE0; dx = 0x132B;                    /* the title picture */
    call_asm(A_LOAD_PICTURE);
    if (get_cf()) return;
    call_asm(A_FINISH_FRAME);
    mm1_wait_for_space();
    last_scancode = 0;

    /* al: the stage just played (80h: Wily's, so the ending). The first time, whatever the
       title left in al */
    for (;;) {
        bx = SEG_CODE0; ds = bx;
        sprq_one_used = 0;
        boss_state = 0;
        if (al == 0x80) { ending(); set_cf(0); return; }
        mm1_stage_select();                         /* and the stage loaded */
        if (get_cf()) return;
        for (;;) {                                  /* a frame */
            if (slowdown) mm1_cpu_delay((uint32_t)slowdown * (0x2000 + 4));   /* F1/F2 */
            mm1_cpu_delay(FRAME_WORK);
            call_asm(VID_WAIT);                     /* the animated tiles */
            int skip_esc;
            if (stage_frame(&skip_esc)) break;
            if (!skip_esc && last_scancode == KEY_ESC) call_asm(A_WEAPON_MENU);
            if (joystick_on) call_asm(A_JOYSTICK_POLL);
            if (last_scancode == KEY_F9) {          /* pause until F9 again */
                last_scancode = 0;
                while (last_scancode != KEY_F9) idle();
                last_scancode = 0;
            }
            if (last_scancode == KEY_F10_UP) { set_cf(0); return; }
        }
    }
}

// @lift 5254 near nocheck
/* the program: the game's keyboard handler, the setup screen, the video driver, the joystick
   and the timer, the game, then all of it undone and back to DOS (exit code 0). A letter at
   the top left of the text screen says why it stopped, if not by the player: A no video
   driver, M the driver's memory, or a load error (O, R, V) with two characters after it */
void mm1_main(void)
{
    call_asm(A_KEYBOARD_INSTALL);
    ax = SEG_DATA0; ds = ax;
    mm1_setup_screen();                             /* cf: Esc */
    if (get_cf()) goto text_mode;
    init_video();
    if (get_cf()) { exit_code = 'A'; goto free_driver; }
    if (joystick_on) call_asm(A_JOYSTICK_CENTER);
    if (sound_on) call_asm(A_PIT_INSTALL);
    play();
    if (!get_cf()) exit_code = 'X';                 /* the player stopped */
    if (sound_on) call_asm(A_PIT_RESTORE);
free_driver:
    call_asm(V16(0x13A0));                          /* the driver frees its memory */
    if (get_cf()) exit_code = 'M';
text_mode:
    ax = 0x0003;
    dos_int(0x10);                                  /* 80x25 text */
    ax = load_detail;
    bl = exit_code;
    if (bl != 'X') {
        ds = 0xB800;
        SET8(0xB800, 0, bl);
        SET8(0xB800, 2, ah);
        SET8(0xB800, 4, al);
    }
    call_asm(A_KEYBOARD_RESTORE);
    ax = 0x4C00;
    dos_int(0x21);                                  /* back to DOS: does not come back */
}
