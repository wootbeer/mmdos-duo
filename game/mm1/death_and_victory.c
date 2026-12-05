/* death_and_victory.c - Mega Man (MM1): the player's death (and game over), the boss beaten
 * sequence, and the weapon menu. The calls that wait for a key (game over, the weapon got, the
 * weapon menu) can't be checked by the verifier: under -v such a call of player_death or
 * mm1_boss_beaten is reported as not checked and runs as C (the other calls are checked), and
 * the weapon menu is nocheck. They are checked by running them (rig -c). */
#include "menus.h"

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
   when none are left: wait for C to continue, or S for the stage select, not in the intro or
   Wily's stage) and he beams in again (40h frames). cf set to go back to the stage select */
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
            for (;;) {                              /* the CONTINUE / STAGES sign: 8 screen tiles, two rows of 4 */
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
            for (;;) {                              /* C to continue, S for the stage select */
                al = 1;
                if (last_scancode == KEY_C_UP) {
                    last_scancode = 0;
                    place_player_at_start();        /* al = 1: the weapons refilled */
                    death_timer++;                  /* and he beams in */
                    set_cf(0); set_zf(0);
                    return;
                }
                if (!(stage_now & 0xC0) && last_scancode == KEY_S_UP) {   /* not in the intro or Wily's stage */
                    last_scancode = 0;
                    input_bits = 0;
                    screen_state = 0;
                    death_timer = 0;
                    set_cf(1); set_zf(1);
                    return;
                }
                idle();
            }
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
    mm1_wait_for_space();
    last_scancode = 0;
    input_bits = 0;
    if (((bosses_beaten | stage_now) & 7) == 7) {   /* the three beaten: the skull, until Space */
        dx = SEG_CODE0; ds = dx; dx = 0x133F;       /* SKULL.STA */
        call_asm(0x3107);
        ax = SEG_DATA0; ds = ax;
        DATA16(0x8808) = 0; DATA16(0x880E) = 0;
        ax = SEG_CODE0; ds = ax;
        sprq_one_used = 0;
        sprq_a_end = SPRQ_A;
        sprq_b_end = SPRQ_B;
        finish_frame();
        mm1_wait_for_space();
        last_scancode = 0;
        input_bits = 0;
    }
    boss_beaten_done();
    return;

next_frame:
    finish_frame();
    set_cf(0);
}

// @lift 4A67 near nocheck
/* Esc: the weapon menu. Draws it (lives, energy tanks, the energy of each weapon got) and waits
   for a choice: P the buster, S/V/D a weapon got. Meanwhile E uses an energy tank, F10 empties
   the player's energy (!) and F4 recalibrates the joystick (when on). F10 and F4 act again and
   again until another key, as the key stays the last one seen. Returns weapon = the choice */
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

    for (;;) {
        if (joystick_on && last_scancode == KEY_F4_UP) call_asm(0x17C8);   /* joystick_center */
        if (last_scancode == KEY_F10_UP) {
            bx = 0xFC; cx = 0x0C; dx = 3;
            V8(PLAYER + O_ENERGY) = dh;             /* 0 */
            call_asm(VID_BAR_TEXT);
        }
        if (last_scancode == KEY_E_UP) {
            last_scancode = 0;
            if (V8(PLAYER + O_ENERGY) != 0x20 && energy_tanks != 0) {
                energy_tanks--;
                V8(PLAYER + O_ENERGY) = 0x20;
                bx = 0xFC; cx = 0x0C;
                dh = V8(PLAYER + O_ENERGY); dl = 3;
                call_asm(VID_BAR_TEXT);
                bx = 0xC0; cx = 0x11;
                ah = energy_tanks + 0xE8;
                call_asm(VID_CHAR);
            }
        }
        /* the choice: the buster, or a weapon got */
        static const struct { uint8_t key, boss; } choices[4] = {
            { KEY_P_UP, 0 }, { KEY_S_UP, 1 }, { KEY_V_UP, 2 }, { KEY_D_UP, 4 },
        };
        for (int w = 0; w < 4; w++) {
            if (last_scancode == choices[w].key && (w == 0 || (bosses_beaten & choices[w].boss))) {
                ax = w;
                weapon = ax;
                for (int i = 0; i < 3; i++) V8(SHOT0 + OBJ_SIZE * i + O_FLAGS) &= 0x7F;   /* the shots gone */
                set_cf(0); set_zf(V8(SHOT_LAST + O_FLAGS) == 0);
                return;
            }
        }
        idle();
    }
}
