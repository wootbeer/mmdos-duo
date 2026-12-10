/* stage_flow.c - Mega Man 3: the player dying and game over, a boss beaten, the start of a
 * stage, and the text-mode setup screen's drawing (CC36-CF0B, D314-D47A).
 *
 * The main loop reaches these through call_asm, so their wrappers are checked and leave the
 * original's registers: the plain functions' last calls are to register code (frame_end,
 * spr_queue, level_begin, the loaders) whose registers reach the return as the original's
 * do, and the wrappers add the results (cf, al) and the flags of the original's own last
 * test. Some wait for a key (game over, the weapon got, Wily's stage): there the loop calls
 * idle(). The verifier can't run those waits (no keys come while it runs the original), so
 * such a call is reported as not checked and runs as C; the other calls are checked. */
#include "main_loop.h"

/* sound n, as sound_play called as C: leaving its registers (ax) */
static void flow_sound(uint16_t n)
{
    sound_start(n);
    REGS(sound_regs(n));
}

/* the player sprite with its death effect (death_frames): 1 if it is on the screen */
static int flow_draw_dying(void)
{
    Mm3Obj *p = player_obj();
    return obj_draw(p, p->anim, DRAW_TOP);
}

/* ---- dying ---- */

/* one frame of the player dying (sequence_step): the sound, the burst until it has left the
   screen, then a life lost and the stage restarted (the stage comes back as death_frames
   counts down: DYING_OVER), or game over: wait for C (DYING_CONTINUE) or S (DYING_TO_SELECT,
   not in Wily's stage) */
int dying_frame(void)
{
    view_scroll_to(0, 0);
    switch (sequence_step) {
    case 0:
        flow_sound(SOUND_DEATH);
        sequence_step++;
        break;
    case 1:
        death_frames++;
        if (flow_draw_dying()) break;
        death_frames = DEATH_BURST;
        flow_sound(SOUND_DEATH);
        sequence_step++;
        break;
    case 2:
        if ((int8_t)--lives >= 0) {
            last_scancode = 0;
            level_begin_at(0);              /* at the restart point */
            sequence_step++;
            break;
        }
        lives = 2;
        picture_from(PIC_MESSAGE, DISK_2);
        message_type_out(stage_index == WILY ? TEXT_GAME_OVER_WILY : TEXT_GAME_OVER, FACE_GAME_OVER);
        keys_clear();
        int r;
        for (;;) {
#if !GAME_LIFT
            /* the client: a gamepad's A or Start continues, Y (Esc) goes to the stage select */
            if (last_scancode == RELEASED(SC_J) || last_scancode == RELEASED(SC_ENTER)) last_scancode = RELEASED(SC_C);
            if (last_scancode == SC_ESC) last_scancode = RELEASED(SC_S);
#endif
            if (last_scancode == RELEASED(SC_C)) { r = DYING_CONTINUE; break; }
            if (stage_index != WILY && last_scancode == RELEASED(SC_S)) { r = DYING_TO_SELECT; break; }
            idle();
        }
        player_status = 0;
        keys_clear();
        death_frames = 0;
        sequence_step = 0;
        energy_tanks = 0;
        return r;
    default:
        death_frames--;
        flow_draw_dying();
        if (death_frames != 0) break;
        keys_clear();
        player_status = 0;
        sequence_step = 0;
        return DYING_OVER;
    }
    objects_frame_end();
    return DYING_GOES_ON;
}

#if GAME_LIFT
// @lift CC36 near plain=dying_frame
/* cf = game over chosen (al = 0 continue, 1 the stage select) */
void player_dying(void)
{
    switch (dying_frame()) {
    case DYING_GOES_ON: set_cf(0); break;
    case DYING_OVER: set_zf(1); set_cf(0); break;           /* cmp death_frames, 0 */
    case DYING_CONTINUE: al = 0; set_zf(1); set_cf(1); break;   /* the cmp that found the key */
    case DYING_TO_SELECT: al = 1; set_zf(1); set_cf(1); break;
    }
}
#endif /* GAME_LIFT */

/* ---- a boss beaten ---- */

/* the scroll that brings the distance d from the view's edge to centre, in steps of up to 8
   (0 there); also what the original leaves in ax (d when there) */
typedef struct { uint16_t step, ax_left; } FlowStep;
static FlowStep flow_recenter_step(uint16_t d, uint16_t centre)
{
    if (d == centre) return (FlowStep){ 0, d };
    uint16_t s = d > centre ? (uint16_t)(((d & 7) ^ 7) + 1) : (uint16_t)-((d & 7) ? (d & 7) : 8);
    return (FlowStep){ s, s };
}

#if GAME_LIFT
/* the registers camera_recenter leaves when the player is not centred yet */
static void flow_centre_regs(void)
{
    Mm3Obj *p = player_obj();
    FlowStep sx = flow_recenter_step((uint16_t)(p->x - camera_x), 0xA0);
    FlowStep sy = flow_recenter_step((uint16_t)(p->bottom - camera_y), 0x80);
    ax = sy.ax_left;
    bx = sx.step | sy.step;
    cx = sy.step;
}
#endif /* GAME_LIFT */

/* scroll the screen until the player is in the middle (between Wily stage parts): the
   scripted move scrolls by auto_scroll_x, y. 1 when there (and the frame finished) - not
   reached by the tests */
int camera_centre(void)
{
    Mm3Obj *p = player_obj();
    auto_move_dx = 0;
    auto_move_dy = 0;
    auto_scroll_x = (int16_t)flow_recenter_step((uint16_t)(p->x - camera_x), 0xA0).step;
    auto_scroll_y = (int16_t)flow_recenter_step((uint16_t)(p->bottom - camera_y), 0x80).step;
    if (auto_scroll_x || auto_scroll_y) return 0;
    objects_frame_end();
    return 1;
}

#if GAME_LIFT
// @lift CD44 near plain=camera_centre
/* cf = there */
void camera_recenter(void)
{
    if (camera_centre()) { set_cf(1); return; }
    flow_centre_regs();
    set_zf(0); set_cf(0);
}
#endif /* GAME_LIFT */

/* the sparkles' frame by sparkle_phase */
static uint16_t flow_sparkle_anim(void)
{
    return sparkle_phase == 2 ? ANIM_SPARKLE2 : sparkle_phase == 1 ? ANIM_SPARKLE1 : ANIM_SPARKLE0;
}

/* one frame of a boss beaten (sequence_step): SPARKLE_FRAMES frames of sparkles flying out
   from it (BOSS_SPARKLED after), then the weapon got screen until Space (a robot master:
   BEATEN_STAGE_WON), or in Wily's stage the end (BEATEN_WILY_DONE) or the camera to the
   middle and the next part of the stage (BEATEN_WILY_PART) */
int beaten_frame(void)
{
    if (sequence_step == 0) {               /* the sparkles start at the boss */
        uint16_t x = stage_obj(0)->x, y = stage_obj(0)->y;   /* the boss */
        for (int i = SPARKLES - 1; i >= 0; i--) {
            sparkle_x(i) = x;
            sparkle_y(i) = y;
        }
        REGS(bx = y);                       /* (as the original leaves it) */
        sparkle_phase = 2;
        flow_sound(SOUND_DEATH);
        sh_sound_at(SOUND_DEATH, x);
    }
    if (sequence_step < SPARKLE_FRAMES) {
        Mm3Obj *d = debris_obj(0);          /* draws them */
        for (int i = SPARKLES - 1; i >= 0; i--) {
            d->x = sparkle_x(i) += sparkle_vx(i);
            d->y = sparkle_y(i) += sparkle_vy(i);
            REGS(ax = d->y);                /* (as the original leaves it) */
            obj_draw(d, flow_sparkle_anim(), DRAW_FRONT);
        }
        REGS(si = 0xFFFE);                  /* (the original's loop count, past the last) */
        if (++sequence_step >= SPARKLE_FRAMES) boss_phase = BOSS_SPARKLED;
        if ((int16_t)--sparkle_phase < 0) sparkle_phase = 2;
        objects_frame_end();
        return BEATEN_GOES_ON;
    }
    if (stage_index < WILY) {               /* "you got ...": wait for Space */
        picture_from(PIC_MESSAGE, DISK_2);
        message_type_out(V16(TEXT_WEAPON_GOT + stage_index), FACE_WEAPON_GOT);
        keys_clear();
        wait_for_fire();
        keys_clear();
        player_status = 0;
        sequence_step = 0;
        boss_phase = 0;
        return BEATEN_STAGE_WON;
    }
    if (wily_part >= WILY_LAST_PART) {      /* Wily beaten: the end */
        player_status = 0;
        sequence_step = 0;
        boss_phase = 0;
        return BEATEN_WILY_DONE;
    }
    if (!camera_centre()) {
        REGS(flow_centre_regs());           /* (camera_recenter's, as the original leaves them) */
        objects_frame_end();
        return BEATEN_GOES_ON;
    }
    if (!(player_status & STATUS_AUTO)) {
        objects_frame_end();
        return BEATEN_GOES_ON;
    }
    /* load the next part of Wily's stage - not reached by the tests */
    file_seg_lo = V16(STAGE_SPRITES);
    file_seg_hi = V16(STAGE_SPRITES + 2);
    file_extra = sprites_end;
    wily_part += 2;
    uint16_t name = V16(STAGE_SPRITE_FILES + wily_part);
    REGS(bx = wily_part; ax = name);        /* (sprites_load keeps bx) */
    sprites_from(name, DISK_2, STAGE_SPRITE_TABLE);
    boss_phase = BOSS_NEXT_PART;
    sequence_step = 0;
    player_status = 0;
    return BEATEN_WILY_PART;
}

#if GAME_LIFT
// @lift CDB0 near plain=beaten_frame
/* cf = the stage is over */
void boss_beaten(void)
{
    switch (beaten_frame()) {
    case BEATEN_GOES_ON: case BEATEN_WILY_PART: set_cf(0); break;
    case BEATEN_STAGE_WON: set_zf(!joystick_on); set_cf(1); break;  /* the wait's last test */
    case BEATEN_WILY_DONE: flags_cmp16(wily_part, WILY_LAST_PART); set_cf(1); break;
    }
}
#endif /* GAME_LIFT */

/* ---- the start of a stage ---- */

/* load the stage chosen (stage_index): its sprites, map and tiles; Wily's stage shows a
   picture first and waits for Space. Then the player at the stage's start */
void stage_begin(void)
{
    keys_clear();
    file_seg_lo = V16(STAGE_SPRITES);
    file_seg_hi = V16(STAGE_SPRITES + 2);
    file_extra = sprites_end;
    wily_part = stage_index < WILY ? stage_index : 0;
    sprites_from(V16(STAGE_SPRITE_FILES + wily_part), DISK_2, STAGE_SPRITE_TABLE);
    load_name = V16(STAGE_FILES + 2 * stage_index);
    load_disk = DISK_2;
    load_name2 = V16(STAGE_FILES + 2 * stage_index + 2);
    VIA(call_asm(LOAD_MAP), map_load, map_from_file());
    VIA(call_asm(LOAD_TILES), tiles_load, tiles_from_file());
    if (stage_index >= WILY) {
        picture_from(PIC_WILY, DISK_2);
        frame_end_call();
        wait_for_fire();
        keys_clear();
    }
    keys_clear();
    player_status = 0;
    scroll_y_left = 0;
    hit_map_index = 0;
    REGS(ah = 0);                           /* (the original's xor ax, ax) */
    level_begin_at(1);
}

#if GAME_LIFT
// @lift D314 near plain=stage_begin
void stage_start(void)
{
    stage_begin();
}
#endif /* GAME_LIFT */

/* ---- the setup screen's drawing ---- */

/* print a string in text mode with attribute text_attr: str points at (column, row, length,
   the characters). Returns the address after it */
static uint16_t text_put(uint16_t str)
{
    text_col = V8(str);
    text_row = V8(str + 1);
    text_len = V8(str + 2);
    str += 3;
    do {
        sh_bios_cursor(text_row, text_col);
        sh_bios_char(V8(str), text_attr);   /* a character and its attribute */
        str++;
        text_col++;
    } while (--text_len);
    return str;
}

#if GAME_LIFT
// @lift D3C9 near plain=text_put
/* bx points at a pointer to the string: bx moves to the next pointer, si past the text */
void text_print(void)
{
    uint16_t str = V16(bx);
    bx += 2;
    uint16_t sbx = bx, scx = cx, sdx = dx;
    si = text_put(str);
    set_zf(1);
    dx = sdx; cx = scx; bx = sbx;
}
#endif /* GAME_LIFT */

/* the setup screen's lines, from SETUP_TEXT: each line's text (the one at setup_line lit),
   then each of its choices (the one chosen lit); the sound line shows its hidden marks.
   Returns the address after the last text */
uint16_t setup_lines_draw(void)
{
    V8(SETUP_MARK_F) = sound_on & HIDDEN_RETRACE ? 'f' : ' ';
    V8(SETUP_MARK_N) = (sound_on & HIDDEN_ND) == HIDDEN_INVINCIBLE ? 'n' : ' ';
    uint16_t p = SETUP_TEXT, end = 0;
    for (int line = 0; line < SETUP_LINES; line++) {
        uint8_t chosen = V8(p), last = V8(p + 1);
        p += 2;
        text_attr = line == setup_line ? ATTR_LIT : ATTR_NORMAL;
        end = text_put(V16(p));
        p += 2;
        if (last) {
            for (int c = 0; c <= last; c++) {
                text_attr = c == chosen ? ATTR_LIT : ATTR_NORMAL;
                end = text_put(V16(p));
                p += 2;
            }
        }
    }
    sh_bios_cursor(0, 0);                   /* the cursor to the top left */
    return end;
}

#if GAME_LIFT
// @lift D40F near plain=setup_lines_draw
/* draw the setup screen; the cursor to the top left after. bx kept */
void setup_draw(void)
{
    uint16_t sbx = bx;
    si = setup_lines_draw();
    /* cx as the original's loops leave it: ch the lines, cl past the last line with choices */
    for (int line = 0, p = SETUP_TEXT; line < SETUP_LINES; line++) {
        uint8_t last = V8(p + 1);
        if (last) cl = (uint8_t)(last + 1);
        p += 4 + (last ? 2 * (last + 1) : 0);
    }
    ch = SETUP_LINES;
    bx = sbx;
}
#endif /* GAME_LIFT */
