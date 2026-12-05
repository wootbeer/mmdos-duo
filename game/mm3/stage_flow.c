/* stage_flow.c - Mega Man 3: the player dying and game over, a boss beaten, the start of a
 * stage, and the text-mode setup screen's drawing.
 *
 * The loops that wait for a key stay in the original code: in the test rig keys arrive
 * only while original code runs between frames, so where a routine waits for one, its C
 * jumps into the original's wait loop (continue_in_original), which finishes the routine.
 * The waiting routines themselves (setup screen D47B, stage select D160, weapon menu CF0C,
 * quit question D132) and the main loop (start) are left in assembly for that reason.
 */
#include "player_control.h"

/* go on in the original code at off: the rest of this routine is a loop waiting for a
   key, which only the original can run in the test rig (see above) */
static void continue_in_original(uint16_t off)
{
    jmp_far(cpu.s[CS], off);
}

/* the frame's end: draw the objects and show the frame */
static void finish_frame(void)
{
    call_asm(0xAF83);
    call_asm(0xB839);
}

/* the player sprite with its death effect (death_frames) */
static void draw_player_dying(void)
{
    si = PLAYER;
    di = OW(si, O_ANIM);
    al = 0x40;
    call_asm(0xB6FB);
}

// @lift CC36 near
/* one frame of the player dying (sequence_step): the sound, the burst, then a life
   lost and the stage restarted, or game over. cf = game over chosen (al = 0 continue,
   1 stage select) */
void player_dying(void)
{
    bx = 0; cx = 0;
    call_vector(VID_SCROLL);
    switch (sequence_step) {
    case 0:
        ax = 7;
        sound_play();
        sequence_step++;
        break;
    case 1:                                 /* until the burst has left the screen */
        death_frames++;
        draw_player_dying();
        if (get_cf()) break;
        death_frames = 0x30;
        ax = 7;
        sound_play();
        sequence_step++;
        break;
    case 2:
        if ((int8_t)--lives >= 0) {         /* restart the stage */
            al = 0;
            last_scancode = 0;
            call_asm(0xB8A5);
            sequence_step++;
            break;
        }
        /* game over: show the screen and wait for C (continue) or S (stage select)
           - not reached by the tests (the verifier can't run the wait) */
        lives = 2;
        load_name = 0x565E;
        load_kind = 2;
        call_asm(0xB344);
        bx = stage_index == 0xC ? 0x1647 : 0x15D8;
        cx = 0x15; dx = 2; ax = 0x10BF;
        call_asm(0xB9CA);
        last_scancode = 0;
        input_bits = 0;
        continue_in_original(0xCCC5);
        return;
    default:                                /* the stage comes back, death_frames down to 0 */
        death_frames--;
        draw_player_dying();
        if (death_frames != 0) break;
        last_scancode = 0;
        input_bits = 0;
        player_status = 0;
        sequence_step = 0;
        set_zf(1); set_cf(0);
        return;
    }
    finish_frame();
    set_cf(0);
}

/* how far to scroll to bring a distance from the screen edge to the centre, in steps of
   up to 8: d below centre gives -(d & 7, or 8), above gives 8 - (d & 7) */
static uint16_t recenter_step(uint16_t d, uint16_t centre, uint16_t *left)
{
    if (d == centre) { *left = d; return 0; }
    if (d > centre) { *left = ((d & 7) ^ 7) + 1; return *left; }
    d &= 7;
    if (d == 0) d = 8;
    *left = -d;
    return -d;
}

// @lift CD44 near
/* scroll the screen until the player is in the middle (between Wily stage parts).
   cf = there (the frame was finished) - not reached by the tests */
void camera_recenter(void)
{
    uint16_t a;
    auto_move_dx = 0;
    auto_move_dy = 0;
    bx = recenter_step(OW(PLAYER, O_X) - camera_x, 0xA0, &a);
    cx = recenter_step(OW(PLAYER, O_BOTTOM) - camera_y, 0x80, &a);
    ax = a;
    auto_scroll_x = bx;
    auto_scroll_y = cx;
    bx |= cx;
    if (bx) { set_zf(0); set_cf(0); return; }
    finish_frame();
    set_cf(1);
}

// @lift CDB0 near
/* one frame of a boss beaten (sequence_step): 40h frames of sparkles flying out from it,
   then the weapon got screen (a robot master), or on to the next part of Wily's stage.
   cf = the stage is over */
void boss_beaten(void)
{
    if (sequence_step == 0) {               /* eight sparkles start at the boss */
        ax = V16(0x2817);
        bx = V16(0x281D);
        for (si = 0xE; !(si & 0x8000); si -= 2) {
            V16(0x4E13 + si) = ax;
            V16(0x4E23 + si) = bx;
        }
        sparkle_phase = 2;
        ax = 7;
        sound_play();
    }
    if (sequence_step < 0x40) {
        for (si = 0xE; !(si & 0x8000); si -= 2) {
            ax = V16(0x4E33 + si) + V16(0x4E13 + si);       /* x += speed */
            OW(DEBRIS, O_X) = ax;
            V16(0x4E13 + si) = ax;
            ax = V16(0x4E43 + si) + V16(0x4E23 + si);       /* y += speed */
            OW(DEBRIS, O_Y) = ax;
            V16(0x4E23 + si) = ax;
            di = sparkle_phase == 2 ? 0xCE3 : sparkle_phase == 1 ? 0xCF5 : 0xD07;
            uint16_t k = si;
            si = DEBRIS;
            al = 2;
            call_asm(0xB6FB);
            si = k;
        }
        if (++sequence_step >= 0x40) boss_phase = 0x40;
        if ((int16_t)--sparkle_phase < 0) sparkle_phase = 2;
        finish_frame();
        set_cf(0);
        return;
    }
    if (stage_index < 0xC) {                /* "you got ...": wait for Enter
                                               - not reached by the tests (the wait) */
        load_name = 0x565E;
        load_kind = 2;
        call_asm(0xB344);
        bx = V16(0x15CC + stage_index);
        cx = 0x15; dx = 2; ax = 0x10F5;
        call_asm(0xB9CA);
        last_scancode = 0;
        input_bits = 0;
        continue_in_original(0xCE7C);
        return;
    }
    flags_cmp16(wily_part, 0xE);
    if (wily_part >= 0xE) {                 /* Wily beaten: the end */
        player_status = 0;
        sequence_step = 0;
        boss_phase = 0;
        set_cf(1);
        return;
    }
    camera_recenter();
    if (!get_cf() || !(player_status & 0x80)) { finish_frame(); set_cf(0); return; }
    /* load the next part of Wily's stage - not reached by the tests */
    file_seg_lo = V16(0x591E);
    file_seg_hi = V16(0x5920);
    file_extra = V16(0x5894);
    wily_part += 2;
    bx = wily_part;
    ax = V16(0x58F4 + bx);
    load_name = ax;
    load_kind = 2;
    si = 0x10D1;
    call_asm(0xB391);
    boss_phase = 0x80;
    sequence_step = 0;
    player_status = 0;
    set_cf(0);
}

// @lift D314 near
/* load the stage chosen (stage_index) and start it; Wily's stage shows a screen first
   and waits for Enter (not reached by the tests: the wait). The stage select (D160)
   ends by running into this */
void stage_start(void)
{
    last_scancode = 0;
    input_bits = 0;
    file_seg_lo = V16(0x591E);
    file_seg_hi = V16(0x5920);
    file_extra = V16(0x5894);
    ax = stage_index;
    wily_part = ax;
    if (ax >= 0xC) wily_part = 0;
    bx = wily_part;
    ax = V16(0x58F4 + bx);
    load_name = ax;
    load_kind = 2;
    si = 0x10D1;
    call_asm(0xB391);
    bx = stage_index * 2;
    ax = V16(0x5620 + bx);
    load_name = ax;
    load_kind = 2;
    ax = V16(0x5622 + bx);
    load_name2 = ax;
    call_asm(0xB625);
    call_asm(0xB4FC);
    if (stage_index >= 0xC) {
        load_name = 0x566B;
        load_kind = 2;
        call_asm(0xB344);
        call_asm(0xB839);
        continue_in_original(0xD38E);
        return;
    }
    ax = 0;
    input_bits = 0;
    last_scancode = 0;
    player_status = 0;
    scroll_y_left = 0;
    hit_map_index = 0;
    al = 1;
    call_asm(0xB8A5);
}

// @lift D3C9 near
/* print a string in text mode: bx points at a pointer to (column, row, length, text);
   bx moves to the next pointer, si past the text. Attribute text_attr */
void text_print(void)
{
    si = V16(bx);
    bx += 2;
    uint16_t sbx = bx, scx = cx, sdx = dx;
    text_col = V8(si);
    text_row = V8(si + 1);
    text_len = V8(si + 2);
    si += 3;
    do {
        bh = 0;
        dh = text_row; dl = text_col;
        ah = 2;                             /* cursor */
        dos_int(0x10);
        bh = 0;
        bl = text_attr;
        cx = 1;
        al = V8(si);
        ah = 9;                             /* character and attribute */
        dos_int(0x10);
        si++;
        text_col++;
    } while (--text_len);
    set_zf(1);
    dx = sdx; cx = scx; bx = sbx;
}

// @lift D40F near
/* draw the setup screen: six lines (the one at setup_line highlighted), each with its
   choices, the one chosen highlighted. The sound line shows its f/n marks */
void setup_draw(void)
{
    uint16_t sbx = bx;
    ah = sound_on;                          /* during setup: the choices made, bits */
    V8(0x5018) = (ah & 4) ? 'f' : ' ';
    ah &= 3;
    V8(0x5019) = ah == 1 ? 'n' : ' ';
    bx = 0x501A;
    for (ch = 0; ch <= 5; ch++) {
        dl = V8(bx);                        /* choice made */
        dh = V8(bx + 1);                    /* last choice */
        bx += 2;
        text_attr = ch == setup_line ? 0x70 : 7;
        text_print();
        if (dh) {
            cl = 0;
            do {
                text_attr = cl == dl ? 0x70 : 7;
                text_print();
                cl++;
            } while (cl <= dh);
        }
    }
    bh = 0;
    dx = 0;
    ah = 2;
    dos_int(0x10);
    bx = sbx;
}
