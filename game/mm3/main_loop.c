/* main_loop.c - Mega Man 3: the program's entry point and main loop (D5B3-D8A0): the setup
 * screen, loading the sprites, the title pictures, the stage select, the stages frame by
 * frame, pause and quit, the ending, and the way out to DOS.
 *
 * It never returns: the game ends with int 21h function 4Ch, after which the host unwinds
 * (longjmp). Its waits call idle(). The routines it runs go through call_asm, so the
 * verifier checks them; the ones that wait for keys are nocheck. */
#include "main_loop.h"

/* the sprite sets loaded at the start: each into a memory block (its segment and size are
   the two words at block), from a list of (file name, record table) pairs ending in 0 */
static const struct { uint16_t block, list; uint8_t kind; } sprite_sets[5] = {
    { 0x590E, 0x56C8, 0 },
    { 0x5912, 0x574B, 1 },
    { 0x5916, 0x5819, 1 },
    { 0x591A, 0x5871, 1 },
    { 0x591E, 0x58EA, 1 },
};

static void load_sprite_sets(void)
{
    for (int k = 0; k < 5; k++) {
        file_seg_lo = V16(sprite_sets[k].block);
        file_seg_hi = V16(sprite_sets[k].block + 2);
        file_extra = 0;
        for (bx = sprite_sets[k].list; (ax = V16(bx)) != 0; bx += 4) {
            load_name = ax;
            load_kind = sprite_sets[k].kind;
            si = V16(bx + 2);
            call_asm(LOAD_SPRITES);
        }
    }
    sprites_end = file_extra;
}

/* show a full-screen picture from the level file name (kind as for LOAD_PICTURE) */
static void show_picture(uint16_t name, uint8_t kind)
{
    load_name = name;
    load_kind = kind;
    call_asm(LOAD_PICTURE);
    call_asm(FRAME_END);
}

static void clear_keys(void)
{
    last_scancode = 0;
    input_bits = 0;
}

/* F1/F2 slowdown: a delay loop of slowdown * 2000h rounds each frame */
static void slow_down(void)
{
    for (uint16_t n = slowdown; n != 0; n--) spend(0x2000 + 4);
    cx = 0;
}

/* F9: pause until F9 is let go and then any key; "PAUSE" on the screen meanwhile */
static void pause_game(void)
{
    while (last_scancode != RELEASED(SC_F9)) idle();
    put_message(MSG_PAUSE);
    last_scancode = 0;
    while (last_scancode == 0) idle();
    last_scancode = 0;
}

// @lift D881 near nocheck
/* leave the game: the video driver's memory back to DOS, then as exit_restore. Also the
   fatal-error screen's way out (jumped to) */
void game_quit(void)
{
    call_vector(VID_RELEASE);
    exit_restore();
}

// @lift D885 near nocheck
/* the timer (if the game took it) and the keyboard back, text mode, and exit to DOS */
void exit_restore(void)
{
    if (sound_on) call_asm(TIMER_RESTORE);
    exit_to_dos();
}

// @lift D88F near nocheck
/* the keyboard back, text mode, and exit to DOS (return code 0). Does not come back */
void exit_to_dos(void)
{
    call_asm(KB_RESTORE);
    ah = 0; al = 3;
    dos_int(0x10);
    ax = 0x4C00;
    dos_int(0x21);
}

/* the original main loop's own instructions in a frame of play (the 21 from D7A4 to D83F
   when no key is down). In CGA the game's speed is the CPU's: nothing else waits for the
   screen. The routines it calls charge their own time (tools/gen_costs.py); this loop never
   returns, so it charges its own here */
#define LOOP_INSNS      21

/* the stage chosen, frame by frame until it is over: returns to go back to the stage
   select (beaten, or S after a game over); does not return when the game ends (quit, or
   the ending after Wily) */
static void play_stage(void)
{
    for (;;) {
        slow_down();
        call_vector(VID_ANIMATE);
        if (player_status & 0x40) {         /* dying */
            call_asm(PLAYER_DYING);
            if (get_cf()) {                 /* game over: S (al = 1) or C */
                if (al != 0) return;
                spr_top_used = 0;
                boss_phase = 0;
                call_asm(STAGE_START);
                continue;
            }
        } else {
            call_asm(PLAYER_UPDATE);
            if (boss_phase & 0x60) {        /* the boss is beaten */
                call_asm(BOSS_BEATEN);
                if (get_cf()) {             /* the stage is won */
                    uint8_t bit = 1 << (stage_index >> 1);
                    bosses_beaten |= bit;
                    if (!(bit & 0x40)) return;
                    /* Wily too: the ending, then out */
                    show_picture(PIC_ENDING, 2);
                    clear_keys();
                    wait_for_fire();
                    last_scancode = 0;
                    quit_code = QUIT_NORMAL;
                    game_quit();
                }
            } else {
                call_asm(FIRE_BUTTON);
                call_asm(SHOTS_UPDATE);
                call_asm(RUN_OBJECTS);
                call_asm(FRAME_END);
                if (last_scancode == SC_ESC) mm3_weapon_menu();
            }
        }
        if (joystick_on) call_asm(JOY_POLL);
        if (last_scancode == SC_F9) pause_game();
        if (last_scancode == RELEASED(SC_F10)) {
            quit_prompt();
            if (get_cf()) {
                quit_code = QUIT_NORMAL;
                game_quit();
            }
        }
        spend(LOOP_INSNS);
    }
}

// @lift D5B3 near nocheck
/* the program: install the keyboard and disk-error handlers, the setup screen (Esc leaves),
   the video driver, joystick and timer as chosen, load the sprites, three title pictures
   (each until Space), then stage select and stage, over and over */
void mm3_main(void)
{
    ax = cpu.s[CS];
    ds = ax;
    saved_sp = sp;
    call_asm(KB_INSTALL);
    call_asm(DISK_ERROR_INSTALL);
    setup_screen();
    if (get_cf()) exit_restore();
    call_asm(V16(VIDEO_INITS + bx));
    if (joystick_on) call_asm(JOY_CALIBRATE);
    if (sound_on) call_asm(TIMER_INSTALL);
    load_sprite_sets();

    spr_top_used = 0;
    clear_keys();
    show_picture(PIC_TITLE1, 1);
    wait_for_fire();
    clear_keys();
    show_picture(PIC_TITLE2, 1);
    wait_for_fire();
    clear_keys();
    show_picture(PIC_TITLE3, 1);
    wait_for_fire();
    clear_keys();

    for (;;) {
        spr_top_used = 0;
        boss_phase = 0;
        stage_select();
        if (get_cf()) game_quit();          /* F10 */
        play_stage();
    }
}
