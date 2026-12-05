/* death_and_victory.c - Mega Man (MM1): the player's death (and game over), the boss beaten
 * sequence, and the weapon menu. Their waits for a key stay in the original code: the C does
 * everything up to the wait and then goes on in the original's wait loop with jmp_far (a C loop
 * could not see the keys arrive, and the test rig cannot check a routine that waits). */
#include "stage_play.h"

/* death and victory: eight pieces flying out from a point (code segment) */
#define piece_x(i)      V16(0x0B35 + 2 * (i))
#define piece_y(i)      V16(0x0B45 + 2 * (i))
#define piece_dx(i)     V16(0x0B55 + 2 * (i))
#define piece_dy(i)     V16(0x0B65 + 2 * (i))
#define SPRITE_OBJ      0x0A87          /* an object used just to draw a sprite at a place */

/* start the eight pieces at ax, bx (si ends at -2 like the original's loop) */
static void start_pieces(void)
{
    for (si = 0x0E; !(si & 0x8000); si -= 2) {
        V16(0x0B35 + si) = ax;
        V16(0x0B45 + si) = bx;
    }
    death_frame = 2;
    ax = SND_DEATH;
    play_sound();
}

/* move and draw the eight pieces, with a three-frame animation */
static void draw_pieces(void)
{
    si = 0x0E;
    ax = SEG_CODE0; ds = ax;
    do {
        ax = V16(0x0B55 + si) + V16(0x0B35 + si);
        V16(SPRITE_OBJ + O_X) = ax;
        V16(0x0B35 + si) = ax;
        ax = V16(0x0B65 + si) + V16(0x0B45 + si);
        V16(SPRITE_OBJ + O_Y) = ax;
        V16(0x0B45 + si) = ax;
        di = death_frame == 2 ? 0x09BD : death_frame == 1 ? 0x09CF : 0x09E1;
        uint16_t ssi = si;
        si = SPRITE_OBJ;
        al = 2;
        queue_sprite();
        si = ssi;
        si -= 2;
    } while (!(si & 0x8000));
    death_timer++;
    if (--death_frame & 0x8000) death_frame = 2;
}

// @lift 467E near
/* one frame of the player's death: he bursts (40h frames), then a life is taken (game over
   when none are left: wait for C to continue or S for the stage select) and he beams in
   again (40h frames). cf set to go back to the stage select */
void player_death(void)
{
    bx = 0; cx = 0;
    call_asm(VID_SCROLL);
    if (death_timer == 0) {
        ax = V16(PLAYER + O_X);
        bx = V16(PLAYER + O_Y);
        start_pieces();
    }
    if (death_timer < 0x40) {                       /* bursting; the enemies go on */
        draw_pieces();
        ax = SEG_DATA0; ds = ax;
        al = screen_state;
        bx = cam_tile_x;
        cx = cam_tile_y;
        call_far(M16(SEG_CODE0, STAGE_ENEMIES + 2), V16(STAGE_ENEMIES), 0);
        finish_frame();
        set_cf(0);
        return;
    }
    if (death_timer == 0x40) {
        al = 0;
        if (--lives & 0x80) {                       /* game over */
            lives = 2;
            bx = 0xA0;
            si = 0;
            for (;;) {                              /* "GAME" and "OVER", four letters a line */
                cx = 8;
                for (;;) {
                    ah = V8(0x0D76 + si);
                    call_asm(VID_CHAR);
                    cx++;
                    si++;
                    if (si >= 8) goto wait_key;
                    if (si & 3) continue;
                    break;
                }
                bx += 0x20;
            }
wait_key:
            jmp_far(SEG_CODE0, 0x4789);             /* the original waits for C or S */
            return;
        }
        last_scancode = 0;
        place_player_at_start();
        death_timer++;
        set_cf(0); set_zf(0);
        return;
    }
    if (death_timer < 0x80) {                       /* beaming in */
        V16(SPRITE_OBJ + O_X) = V16(PLAYER + O_X);
        ax = V16(PLAYER + O_Y) - 0x40;
        V16(SPRITE_OBJ + O_Y) = ax;
        ax = SEG_CODE0; ds = ax;
        di = 0x0A05;
        si = SPRITE_OBJ;
        al = 2;
        queue_sprite();
        finish_frame();
        death_timer++;
        set_cf(0); set_zf(0);
        return;
    }
    set_cf(0); set_zf(death_timer == 0x80);
    V8(PLAYER + O_ENERGY) = 0x20;
    screen_state = 0;
    death_timer = 0;
}

/* the end of mm1_boss_beaten */
static void boss_beaten_done(void)
{
    V8(PLAYER + O_ENERGY) = 0x20;
    screen_state = 0;
    death_timer = 0;
    set_cf(1);
}

// @lift 481F near
/* one frame after a boss is beaten: he bursts (40h frames), a beam comes down to the player,
   then the weapon got is shown (WPNSCN.STA) until Space, and after the third boss the skull
   (SKULL.STA). cf set when it is over. The intro and Wily stages end at once */
void mm1_boss_beaten(void)
{
    if (stage_now & 0xC0) { set_zf(0); boss_beaten_done(); return; }
    if (death_timer == 0) {
        ax = boss_x;
        bx = boss_y;
        start_pieces();
    }
    if (death_timer < 0x40) {
        draw_pieces();
        goto next_frame;
    }
    if (death_timer == 0x40) {
        V16(SPRITE_OBJ + O_X) = V16(PLAYER + O_X);
        ax = SEG_DATA0; ds = ax;
        ax = cam_y_next;
        V16(SPRITE_OBJ + O_Y) = ax;
        screen_state |= 0x80;
        death_timer++;
    }
    V16(SPRITE_OBJ + O_Y) += 6;                     /* the beam comes down */
    ax = SEG_CODE0; ds = ax;
    di = 0x09F3;
    si = SPRITE_OBJ;
    al = 0x82;
    queue_sprite();
    ax = V16(SPRITE_OBJ + O_Y);
    if (ax < V16(PLAYER + O_Y)) goto next_frame;

    /* the weapon screen */
    dx = SEG_CODE0; ds = dx; dx = 0x1367;           /* SELECT.FRM */
    di = SEG_CODE0; es = di; di = 0x0B80;
    ax = SEG_GFX_BUF; cx = 0xFF00;
    call_asm(0x3165);
    dx = SEG_CODE0; ds = dx; dx = 0x1334;           /* WPNSCN.STA */
    call_asm(0x3107);
    ax = SEG_DATA0; ds = ax;
    scroll_x = 0; scroll_y = 0;
    DATA16(0x8808) = 0; DATA16(0x880E) = 0;
    ax = SEG_CODE0; ds = ax;
    sprq_one_used = 0;
    sprq_a_end = SPRQ_A;
    sprq_b_end = SPRQ_B;
    si = 0x1060;
    di = (stage_now & 1) ? 0x0BEC : (stage_now & 2) ? 0x0C22 : 0x0C58;   /* the boss's picture */
    V16(si + O_X) = 0x22;
    V16(si + O_Y) = 0x12;
    al = 2;
    queue_sprite();
    finish_frame();
    last_scancode = 0;
    input_bits = 0;
    jmp_far(SEG_CODE0, 0x49B6);                     /* the original waits for Space */
    return;

next_frame:
    finish_frame();
    set_cf(0);
}

// @lift 4A67 near nocheck
/* Esc: the weapon menu. Draws it (lives, energy tanks, the energy of each weapon got) and goes
   on in the original, which waits for a choice. not reached by the tests: a test that opens it
   could not be checked, the check never returns */
void weapon_menu(void)
{
    ax = SND_PAUSE;
    play_sound();
    bx = 0x40;
    si = 0;
    for (;;) {                                      /* seven lines of eight characters */
        cx = 0x0B;
        for (;;) {
            ah = V8(0x0D3E + si);
            call_asm(VID_CHAR);
            cx++;
            si++;
            if (si >= 0x38) goto counts;
            if (si & 7) continue;
            break;
        }
        bx += 0x20;
    }
counts:
    bx = 0x80; cx = 0x11;
    ah = lives + 0xE8;                              /* digits */
    call_asm(VID_CHAR);
    bx += 0x40;
    ah = energy_tanks + 0xE8;
    call_asm(VID_CHAR);
    bx = 0xFC; cx = 0x0C;
    dh = V8(PLAYER + O_ENERGY); dl = 3;
    call_asm(VID_BAR_TEXT);
    static const struct { uint8_t boss, index, colour; } bars[3] = { { 4, 2, 9 }, { 1, 0, 0x0D }, { 2, 1, 7 } };
    for (int i = 0; i < 3; i++) {
        cx++;
        if (bosses_beaten & bars[i].boss) {
            dh = weapon_energy(bars[i].index);
            dl = bars[i].colour;
            call_asm(VID_BAR_TEXT);
        }
    }
    jmp_far(SEG_CODE0, 0x4B07);
}
