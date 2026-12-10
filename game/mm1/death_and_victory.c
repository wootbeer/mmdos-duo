/* death_and_victory.c - Mega Man (MM1): the player's death (and game over), the boss beaten
 * sequence, and the weapon menu. The calls that wait for a key (game over, the weapon got, the
 * weapon menu) can't be checked by the verifier: under -v such a call of player_death or
 * mm1_boss_beaten is reported as not checked and runs as C (the other calls are checked), and
 * the weapon menu is nocheck. They are checked by running them (rig -c).
 *
 * Plain C (docs/CONVERTING.md): mm1_death_frame, mm1_boss_frame and mm1_weapon_choose do the
 * work; the @lift functions (the rig's) leave the result in the flags. In the rig the video
 * driver and the overlay are reached as register code: before each call into them the registers
 * are what the original has there (what queue_sprite and play_sound left: mm1_queue_regs,
 * mm1_sound_regs), since they keep some and those are what the routines leave. */
#include <string.h>
#include "menus.h"
#include "input_timer.h"
#include "../shared/vtap.h"

/* death and victory: eight pieces flying out from a point (code segment) */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW { uint16_t x[8], y[8]; int16_t step_x[8], step_y[8]; } Mm1Pieces;
GAME_VIEW_END
_Static_assert(sizeof(Mm1Pieces) == 0x40, "Mm1Pieces");
#define PIECES_AT       0x0B35
#define PIECES          8
#define SPRITE_OBJ      0x0A87          /* an object used just to draw a sprite at a place */
#define FR_PIECE        0x09BD          /* the pieces' three frames, for death_frame 2, 1, 0 */
#define FR_BEAM         0x09F3          /* the beam that comes down to the player */
#define FR_BEAM_IN      0x0A05          /* the player beaming in */
#define BURST_FRAMES    0x40            /* death_timer: bursting until this, then beaming in */
#define DEATH_FRAMES    0x80
#define GAME_OVER_SIGN  0x0D76          /* CONTINUE / STAGES: 2 rows of 4 screen tiles */
#define WEAPON_SIGN     0x0D3E          /* the weapon menu: 7 rows of 8 screen tiles */
#define DIGIT(n)        (uint8_t)(0xE8 + (n))   /* the screen tile of a digit */
#define BAR_COLOUR      3               /* the player's energy bar */

static Mm1Pieces *pieces(void) { return (Mm1Pieces *)VPTR(PIECES_AT); }

/* ---- what the death and the boss share ---- */

/* start the eight pieces at x, y */
static void start_pieces(uint16_t x, uint16_t y)
{
    Mm1Pieces *p = pieces();
    for (int i = 0; i < PIECES; i++) { p->x[i] = x; p->y[i] = y; }
    death_frame = 2;
    mm1_sound_start(SND_DEATH);
    sh_sound_at(SND_DEATH, x);
}

/* move and draw the eight pieces, with a three-frame animation: the last piece's queueing,
   and the frame (*frame) */
static Mm1Queued draw_pieces(uint16_t *frame)
{
    Mm1Pieces *p = pieces();
    Mm1Obj *o = mm1_cobj(SPRITE_OBJ);
    uint16_t f = (uint16_t)(FR_PIECE + (2 - death_frame) * FRAME_SIZE);
    Mm1Queued q;
    for (int i = PIECES - 1; i >= 0; i--) {
        o->x = p->x[i] = (uint16_t)(p->x[i] + p->step_x[i]);
        o->y = p->y[i] = (uint16_t)(p->y[i] + p->step_y[i]);
        q = mm1_sprite_queue(SEG_CODE0, o, f, 2);
    }
    death_timer++;
    if (--death_frame & 0x8000) death_frame = 2;
    *frame = f;
    return q;
}

#if GAME_LIFT
/* the registers the original has after drawing the pieces: queue_sprite's, ds = the code
   segment, si = -2 (its loop's end), di = the frame */
static void pieces_regs(const Mm1Queued *q, uint16_t frame)
{
    mm1_queue_regs(q);
    ds = SEG_CODE0; si = 0xFFFE; di = frame;
}
#endif /* GAME_LIFT */

/* queue the sprite object's frame (mode), and (the rig) the registers as the original has them
   after */
static void queue_sprite_obj(uint16_t frame, uint8_t mode)
{
    Mm1Queued q = mm1_sprite_queue(SEG_CODE0, mm1_cobj(SPRITE_OBJ), frame, mode);
    REGS(mm1_queue_regs(&q); ds = SEG_CODE0; si = SPRITE_OBJ; di = frame);
    (void)q;
}

/* the end of the frame, as finish_frame: (the rig) ds, si, di kept, ax = the page shown */
static void frame_end(void)
{
#if GAME_LIFT
    uint16_t sds = ds, ssi = si, sdi = di;
#endif
    mm1_frame_end();
    REGS(ax = mm1_screen()->shown.mem; ds = sds; si = ssi; di = sdi);
}

/* the player back at the stage's start (the rig's al as the original has it, for the overlay) */
static void back_to_start(int refill)
{
    REGS(al = (uint8_t)refill);
    mm1_player_to_start(refill);
}

/* ---- the player's death ---- */

/* one frame of the player's death: he bursts (40h frames), then a life is taken (game over
   when none are left: wait for C to continue, or S for the stage select, not in the intro or
   Wily's stage) and he beams in again (40h frames). DEATH_* says how it went */
int mm1_death_frame(void)
{
    Mm1Obj *p = mm1_player();
    mm1_vid_scroll(0, 0);
    if (death_timer == 0) start_pieces(p->x, p->y);
    if (death_timer < BURST_FRAMES) {               /* bursting; the enemies go on */
        uint16_t f;
        Mm1Queued q = draw_pieces(&f);
        REGS(pieces_regs(&q, f));
        (void)q;
        uint16_t bx_, by_;                          /* (the boss is not beaten now) */
        mm1_stage_enemies(&bx_, &by_);
        frame_end();
        return DEATH_GOES_ON;
    }
    if (death_timer == BURST_FRAMES) {
        if (!(--lives & 0x80)) {
            last_scancode = 0;
            back_to_start(0);
            death_timer++;
            return DEATH_BACK_IN;
        }
        lives = 2;                                  /* game over */
        for (int i = 0; i < 8; i++)                 /* the CONTINUE / STAGES sign */
            mm1_vid_screen_tile(V8(GAME_OVER_SIGN + i), (uint16_t)(0xA0 + 0x20 * (i / 4)), (uint16_t)(8 + i % 4));
        REGS(si = 8);
        vtap_hold(1);                               /* (the Enhanced picture: the stage stays under the sign) */
        for (;;) {                                  /* C to continue, S for the stage select */
            REGS(al = 1);
#if !GAME_LIFT
            /* the client: a gamepad's A or Start continues, Y (Esc) goes to the stage select */
            if (last_scancode == KEY_J_UP || last_scancode == KEY_ENTER_UP) last_scancode = KEY_C_UP;
            if (last_scancode == KEY_ESC) last_scancode = KEY_S_UP;
#endif
            if (last_scancode == KEY_C_UP) {
                vtap_hold(0);
                last_scancode = 0;
                back_to_start(1);                   /* the weapons refilled */
                death_timer++;                      /* and he beams in */
                return DEATH_BACK_IN;
            }
            if (!(stage_now & (STAGE_INTRO | STAGE_WILY)) && last_scancode == KEY_S_UP) {
                vtap_hold(0);
                last_scancode = 0;
                input_bits = 0;
                screen_state = 0;
                death_timer = 0;
                return DEATH_TO_SELECT;
            }
            idle();
        }
    }
    if (death_timer < DEATH_FRAMES) {               /* beaming in */
        Mm1Obj *o = mm1_cobj(SPRITE_OBJ);
        o->x = p->x;
        o->y = (uint16_t)(p->y - 0x40);
        queue_sprite_obj(FR_BEAM_IN, 2);
        frame_end();
        death_timer++;
        return DEATH_BACK_IN;
    }
    p->energy = ENERGY_FULL;                        /* death_timer is 80h: done */
    screen_state = 0;
    death_timer = 0;
    return DEATH_DONE;
}

#if GAME_LIFT
// @lift 467E near plain=mm1_death_frame
/* cf set to go back to the stage select; zf set when it is over */
void player_death(void)
{
    switch (mm1_death_frame()) {
    case DEATH_GOES_ON:   set_cf(0); break;
    case DEATH_BACK_IN:   set_cf(0); set_zf(0); break;
    case DEATH_DONE:      set_cf(0); set_zf(1); break;
    case DEATH_TO_SELECT: set_cf(1); set_zf(1); break;
    }
}
#endif /* GAME_LIFT */

/* ---- the boss beaten ---- */

/* the end of it: the player's energy full, the screen as usual */
static void boss_done(void)
{
    mm1_player()->energy = ENERGY_FULL;
    screen_state = 0;
    death_timer = 0;
}

/* a picture on the screen, with no camera offset and the sprite queue empty */
static void picture_screen(uint16_t name)
{
    Mm1Screen *v = mm1_screen();
    Mm1SpriteQueue *q = mm1_sprq();
    CHARGED(load_picture, mm1_load_picture(SEG_CODE0, name));
    v->shown.fine_x = 0; v->shown.fine_y = 0;
    q->one_used = 0;
    q->back_end = SPRQ_A;
    q->front_end = SPRQ_B;
}

/* one frame after a boss is beaten: he bursts (40h frames), a beam comes down to the player,
   then the weapon got is shown (WPNSCN.STA) until Space, and after the third boss the skull
   (SKULL.STA). BOSS_OVER when it is over (BOSS_AT_ONCE: the intro and Wily stages end at once) */
int mm1_boss_frame(void)
{
    if (stage_now & (STAGE_INTRO | STAGE_WILY)) { boss_done(); return BOSS_AT_ONCE; }
    if (death_timer == 0) start_pieces(boss_x, boss_y);
    if (death_timer < BURST_FRAMES) {
        uint16_t f;
        Mm1Queued q = draw_pieces(&f);
        REGS(pieces_regs(&q, f));
        (void)q;
        frame_end();
        return BOSS_GOES_ON;
    }
    Mm1Obj *o = mm1_cobj(SPRITE_OBJ);
    if (death_timer == BURST_FRAMES) {
        o->x = mm1_player()->x;
        o->y = cam_y_next;                          /* from the top of the screen */
        screen_state |= SCREEN_CHANGING;
        death_timer++;
    }
    o->y += 6;                                      /* the beam comes down */
    queue_sprite_obj(FR_BEAM, 0x82);
    if (o->y < mm1_player()->y) {
        REGS(ax = o->y);                            /* as the original has it */
        frame_end();
        return BOSS_GOES_ON;
    }

    /* the weapon screen */
    Mm1Loaded frm;
    CHARGED(load_sprites, frm = mm1_load_sprites(SEG_CODE0, FILE_SELECT_FRM, SEG_CODE0, SELECT_FRAMES, SEG_GFX_BUF, GFX_ROOM));
    (void)frm;
    picture_screen(FILE_WPNSCN_STA);
    mm1_screen()->shown.x = 0; mm1_screen()->shown.y = 0;
    o = mm1_cobj(MENU_SPRITE);
    o->x = 0x22; o->y = 0x12;
    uint16_t picture = (stage_now & STAGE_SONIC) ? BOSS_PICTURE_SONIC
                     : (stage_now & STAGE_VOLT) ? BOSS_PICTURE_VOLT : BOSS_PICTURE_DYNA;
    Mm1Queued q = mm1_sprite_queue(SEG_CODE0, o, picture, 2);
    REGS(mm1_queue_regs(&q); ds = SEG_CODE0; si = MENU_SPRITE; di = picture);
    (void)q;
    frame_end();
    last_scancode = 0;
    input_bits = 0;
    mm1_wait_for_space();
    last_scancode = 0;
    input_bits = 0;
    if (((bosses_beaten | stage_now) & STAGE_MASTERS) == STAGE_MASTERS) {  /* the skull, until Space */
        picture_screen(FILE_SKULL_STA);
        frame_end();
        mm1_wait_for_space();
        last_scancode = 0;
        input_bits = 0;
    }
    boss_done();
    return BOSS_OVER;
}

#if GAME_LIFT
// @lift 481F near plain=mm1_boss_frame
/* cf set when it is over (zf clear if at once) */
void mm1_boss_beaten(void)
{
    int r = mm1_boss_frame();
    if (r == BOSS_AT_ONCE) set_zf(0);
    set_cf(r != BOSS_GOES_ON);
}
#endif /* GAME_LIFT */

/* ---- the weapon menu ---- */

/* Esc: the weapon menu. Draws it (lives, energy tanks, the energy of each weapon got) and waits
   for a choice: P the buster, S/V/D a weapon got. Meanwhile E uses an energy tank, F10 empties
   the player's energy (!) and F4 recalibrates the joystick (when on). F10 and F4 act again and
   again until another key, as the key stays the last one seen. Returns the weapon chosen (and
   sets weapon); the shots are gone.
   The client also closes it on Esc pressed again (gamepad Y), the weapon kept: the original has
   no way out but a weapon's letter, which a gamepad cannot press (the rig keeps the original) */
#if !GAME_LIFT
/* the client: the weapon got after (dir 1) or before (-1) this one, round (P, S, V, D: the
   buster, then the weapons of the bosses beaten), its shots gone as the weapon menu leaves them */
void mm1_weapon_next(int dir)
{
    static const uint8_t got_by[4] = { 0, STAGE_SONIC, STAGE_VOLT, STAGE_DYNA };
    uint16_t w = weapon;
    for (int n = 0; n < 4; n++) {
        w = (uint16_t)((w + 4 + dir) % 4);
        if (w == 0 || (bosses_beaten & got_by[w])) break;
    }
    if (w == weapon) return;
    weapon = w;
    for (int i = 0; i < SHOT_COUNT; i++) mm1_shot(i)->flags &= ~OBJ_ACTIVE;
}
#endif

uint16_t mm1_weapon_choose(void)
{
    Mm1Obj *p = mm1_player();
#if !GAME_LIFT
    static int esc_let_go;                          /* the Esc that opened it has been let go */
    static uint8_t down_here[128];                  /* keys pressed since it opened */
#endif
    if (game_resume_at(MM1_AT_WEAPONS)) goto wait;  /* a run taken up again (game/resume.h) */
#if !GAME_LIFT
    esc_let_go = 0;
    memset(down_here, 0, sizeof down_here);
#endif
    mm1_sound_start(SND_PAUSE);
    REGS(mm1_sound_regs(SND_PAUSE));
    for (int i = 0; i < 0x38; i++)                  /* seven lines of eight characters */
        mm1_vid_screen_tile(V8(WEAPON_SIGN + i), (uint16_t)(0x40 + 0x20 * (i / 8)), (uint16_t)(0x0B + i % 8));
    mm1_vid_screen_tile(DIGIT(lives), 0x80, 0x11);
    mm1_vid_screen_tile(DIGIT(energy_tanks), 0xC0, 0x11);
    mm1_vid_screen_bar(0xFC, 0x0C, p->energy, BAR_COLOUR);
    /* the weapons got: their bars, in their colours */
    static const struct { uint8_t boss, index, colour; } bars[3] = {
        { STAGE_DYNA, 2, 9 }, { STAGE_SONIC, 0, 0x0D }, { STAGE_VOLT, 1, 7 },
    };
    for (int i = 0; i < 3; i++)
        if (bosses_beaten & bars[i].boss)
            mm1_vid_screen_bar(0xFC, (uint16_t)(0x0D + i), weapon_energy(bars[i].index), bars[i].colour);

    /* the choice: the buster, or a weapon got */
    static const struct { uint8_t key, boss; } choices[4] = {
        { KEY_P_UP, 0 }, { KEY_S_UP, STAGE_SONIC }, { KEY_V_UP, STAGE_VOLT }, { KEY_D_UP, STAGE_DYNA },
    };
    for (;;) {
    wait:
        game_safe_point(MM1_AT_WEAPONS);
        if (joystick_on && last_scancode == KEY_F4_UP)
            VIA(call_asm(A_JOYSTICK_CENTER), joystick_center, mm1_joystick_center());
        if (last_scancode == KEY_F10_UP) {
            p->energy = 0;
            mm1_vid_screen_bar(0xFC, 0x0C, 0, BAR_COLOUR);
        }
        if (last_scancode == KEY_E_UP) {
            last_scancode = 0;
            if (p->energy != ENERGY_FULL && energy_tanks != 0) {
                energy_tanks--;
                p->energy = ENERGY_FULL;
                mm1_vid_screen_bar(0xFC, 0x0C, p->energy, BAR_COLOUR);
                mm1_vid_screen_tile(DIGIT(energy_tanks), 0xC0, 0x11);
            }
        }
#if !GAME_LIFT
        if (last_scancode != KEY_ESC) esc_let_go = 1;
        else if (esc_let_go) {
            last_scancode = 0;                      /* else the main loop opens it again */
            for (int i = 0; i < SHOT_COUNT; i++) mm1_shot(i)->flags &= ~OBJ_ACTIVE;
            return weapon;
        }
        /* the client: Left/Right (a gamepad's D-pad) choose the weapon got before or after this
           one, Space (B or X) uses an energy tank as E does; each only when pressed here (not a
           key held from play let go) */
        if (last_scancode && !(last_scancode & 0x80)) down_here[last_scancode] = 1;
        int here = last_scancode & 0x80 && down_here[last_scancode & 0x7F];
        if (here && last_scancode == KEY_SPACE_UP) last_scancode = KEY_E_UP;
        if (here && (last_scancode == KEY_LEFT_UP || last_scancode == KEY_RIGHT_UP || last_scancode == KEY_TAB_UP)) {
            int dir = last_scancode == KEY_LEFT_UP ? -1 : 1;
            last_scancode = 0;
            mm1_weapon_next(dir);
            return weapon;
        }
#endif
        for (uint16_t w = 0; w < 4; w++) {
            if (last_scancode == choices[w].key && (w == 0 || (bosses_beaten & choices[w].boss))) {
                weapon = w;
                for (int i = 0; i < SHOT_COUNT; i++) mm1_shot(i)->flags &= ~OBJ_ACTIVE;   /* the shots gone */
                return w;
            }
        }
        idle();
    }
}

#if GAME_LIFT
// @lift 4A67 near nocheck plain=mm1_weapon_choose
/* ax = the weapon chosen; zf: the last shot's flags are 0 */
void weapon_menu(void)
{
    ax = mm1_weapon_choose();
    set_cf(0); set_zf(mm1_shot(SHOT_COUNT - 1)->flags == 0);
}
#endif /* GAME_LIFT */
