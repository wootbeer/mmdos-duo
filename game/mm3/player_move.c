/* player_move.c - Mega Man 3: sound effects, the map under an object, and the player's
 * movement: running, ice and conveyors, gravity, ladders, sliding, getting hurt, scrolling.
 *
 * Plain C (docs/CONVERTING.md): the work of each routine is a function with parameters and a
 * result, and these call each other directly. The @lift function after each one is the routine
 * for register code: it takes the original's registers, calls the plain function and leaves the
 * registers and flags the original leaves. The ones register code reaches (call_asm, the video
 * drivers) are checked by the verifier and exact; the others only this file calls, so they are
 * never run, and they keep to what their comment says. */
#include "player.h"

/* ---- sound ---- */

#define sound_list(n)   V16(SOUND_LISTS + 2 * (n))     /* sound n: its speaker divisors */

/* start sound effect n on the PC speaker, if the sound is on and there is such a sound.
   1 if it started */
int sound_start(uint16_t n)
{
    return sh_sound_start(&mm3_sound, n);
}

#if GAME_LIFT
/* the registers sound_play leaves for sound n: ax = n, or if it started, ah = the high byte
   of its divisors' address and al = port 61h */
void sound_regs(uint16_t n)
{
    ax = n;
    if (sound_on && n <= SOUND_LAST) ax = (sound_list(n) & 0xFF00) | inb(0x61);
}

// @lift BA9B near plain=sound_start
/* ax = the sound; zf = the sound is off. bx kept */
void sound_play(void)
{
    sound_start(ax);
    sound_regs(ax);
    set_cf(0); set_zf(!sound_on);
}
#endif /* GAME_LIFT */

/* ---- the map ---- */

#define FRICTION_TABLE  0x109D          /* the friction of a kind of tile (kind bits 4-6), 8 words */

/* what moving through the map is in MM3 (the shared code, game/shared/tiles.c): the map and its
   tables in their own segment, the rest in the data segment; the restart tiles remembered; the
   speed limits are variables (the player's state narrows them); a conveyor pushes a sixteenth
   of its speed bits */
static const ShTileRules mm3_tile_rules = {
    .cells_loc = { MAP_PARA, offsetof(Mm3Map, cell) },
    .solid_loc = { MAP_PARA, offsetof(Mm3Map, solid) },
    .harm_loc = { MAP_PARA, offsetof(Mm3Map, harm) },
    .kind_loc = { MAP_PARA, offsetof(Mm3Map, kind) },
    .row_start_loc = { 0, MAP_ROW_STARTS },
    .stride_loc = { 0, MAP_STRIDE },
    .tick_loc = { 0, FRAME_COUNT },
    .mark_loc = { 0, HIT_MAP_INDEX }, .mark_bit = TILE_MARK,
    .conv_bit = KIND_CONVEYOR, .conv_shift = 4,
    .move_dx_loc = { 0, MOVE_DX }, .move_dy_loc = { 0, MOVE_DY },
    .friction_loc = { 0, FRICTION_TABLE },
    .dx_limits = { 0, MOVE_DX + 2 }, .dy_limits = { 0, MOVE_DY + 2 },
};
#define TILE_RULES (&mm3_tile_rules)

/* the map index of the tile at pixel (x, y) */
uint16_t map_index_at(uint16_t x, uint16_t y)
{
    return sh_map_index(TILE_RULES, x, y);
}

#if GAME_LIFT
// @lift BABD near plain=map_index_at
/* bx = x, di = y: di = the map index there, bx = its tile */
void map_tile_at(void)
{
    di = map_index_at(bx, di);
    bx = mm3_map()->cell[di];
    set_cf(0); set_zf(1);                   /* from xor bh,bh */
}
#endif /* GAME_LIFT */

/* a shared scan as MM3 names it */
static Mm3Scan mm3_scan(ShScan s) { return (Mm3Scan){ s.bits, s.damage, s.last, s.end }; }

/* the tiles down the column at x, from the row of top to the row of bottom - 1 */
Mm3Scan scan_down(uint16_t x, uint16_t top, uint16_t bottom)
{
    return mm3_scan(sh_scan_down(TILE_RULES, x, top, bottom));
}

#if GAME_LIFT
// @lift BB90 near plain=scan_down
/* di = x, bx = top, cx = bottom: dl = the solid bits, dh = the worst damage, bx = the last tile */
void scan_column(void)
{
    Mm3Scan s = scan_down(di, bx, cx);
    dl = s.solid; dh = s.damage; bx = s.last; di = s.end; cx = 0;
}
#endif /* GAME_LIFT */

/* the tiles along the row of y, from the column of left to that of right */
Mm3Scan scan_across(uint16_t y, uint16_t left, uint16_t right)
{
    return mm3_scan(sh_scan_across(TILE_RULES, y, left, right));
}

#if GAME_LIFT
// @lift BCA5 near plain=scan_across
/* bx = y, di = left, cx = right: dl, dh, bx as scan_column, al = the kind of the last tile */
void scan_row(void)
{
    Mm3Scan s = scan_across(bx, di, cx);
    dl = s.solid; dh = s.damage; bx = s.last; di = s.end; cx = 0;
    al = mm3_map()->kind[s.last];
    set_cf(0); set_zf(di == 0);
}
#endif /* GAME_LIFT */

/* ---- moving an object through the map ---- */

#if GAME_LIFT
/* the flags the original's clamp leaves: from comparing v, raised to lo, with hi */
static void clamp_flags(int16_t v, int16_t lo, int16_t hi) { flags_cmp16((uint16_t)(v < lo ? lo : v), (uint16_t)hi); }
#endif

/* the object's x speed carries on from frame to frame. This frame's move (move_dx) adds to it,
   within the limits. Without one, or against it, it falls toward 0 by the friction of the tile
   kind under it (one more against a move), but not on a conveyor. o->vx gets the new speed,
   and move_dx too where it changes. Returns 1 if it pushed against a move */
static int obj_friction(Mm3Obj *o, uint8_t kind)
{
    int16_t v = o->vx;
    int against = sh_friction(TILE_RULES, &v, kind, NULL);
    o->vx = v;
    return against;
}

#if GAME_LIFT
// @lift BADC near plain=obj_friction
/* si = the object, ah = the kind of tile under it: cx = its new speed, dl = 1 if it pushed
   against a move */
void apply_friction(void)
{
    dl = (uint8_t)obj_friction(obj_at(si), ah);
    cx = (uint16_t)obj_at(si)->vx;
}
#endif /* GAME_LIFT */

/* a conveyor (kind with KIND_CONVEYOR) pushes this frame's move by its speed (bits 4-6, 4 = none) */
static void obj_conveyor(uint8_t kind)
{
    sh_conveyor(TILE_RULES, kind);
}

#if GAME_LIFT
// @lift BB59 near plain=obj_conveyor
/* ah = the kind of tile under the object */
void conveyor_push(void)
{
    obj_conveyor(ah);
}
#endif /* GAME_LIFT */

/* move the object sideways by step: friction, conveyors and moving platforms first, as its phys
   bits say, then stop at a wall (at the tile's edge) */
Mm3Move obj_move_x(Mm3Obj *o, int16_t step)
{
    Mm3Move r = { 0 };
    move_dx = step;
    if (o->state & STATE_ON_LADDER) { r.move = step; return r; }
    uint8_t kind = kind_at(o->x, o->bottom);
    if (o->phys & PHYS_FRICTION) r.friction = (uint8_t)obj_friction(o, kind);
    if (o->phys & PHYS_CONVEYORS) obj_conveyor(kind);
    if (o->phys & PHYS_PLATFORMS) CHARGED(platform_push_x, r.plat = platforms_x(o));
    r.speed = o->vx;
    if (move_dx != 0) {
        r.dir = move_dx > 0 ? 1 : -1;
        uint16_t edge = r.dir > 0 ? o->right : o->left;
        r.scan = scan_down(edge + move_dx, o->top, o->bottom);
        r.hit = r.scan.solid & (r.dir > 0 ? TILE_WALL_RIGHT : TILE_WALL_LEFT);
        if (r.hit) {                        /* a wall: up to it */
            r.stopped = 1;
            o->vx = 0;
            move_dx = r.dir > 0 ? (edge & 0xF) ^ 0xF : -(edge & 0xF);
        }
    }
    r.move = move_dx;
    return r;
}

#if GAME_LIFT
// @lift BBDD near plain=obj_move_x
/* si = the object, cx = the move: cx = the move made, dh = the damage of the tiles touched,
   dl = the wall bit that stopped it. As the original: ah = the kind of tile under it,
   al = the last tile's solid bits (or the object's phys bits), bx = its speed, di = the wall's
   distance (or the edge, or the map index under it) */
void move_x(void)
{
    obj_move_x_regs(obj_at(si), cx);
}

/* obj_move_x, leaving the registers and flags as move_x does (for move_x, and for register-style
   callers that call it as call_asm did: the enemies). si = the object, as the original has it */
Mm3Move obj_move_x_regs(Mm3Obj *o, int16_t step)
{
    if (o->state & STATE_ON_LADDER) {
        Mm3Move r = obj_move_x(o, step);
        al = o->phys; dx = 0; bx = (uint16_t)o->vx; cx = (uint16_t)r.move;
        set_cf(0); set_zf(0);
        return r;
    }
    /* what the original has in ax and di when it calls the platform code (which may change them) */
    int16_t want = step, speed = o->vx;
    di = map_index_at(o->x, o->bottom);
    ah = mm3_map()->kind[mm3_map()->cell[di]];
    al = o->phys;
    if ((al & PHYS_FRICTION) && speed != 0 && !(want != 0 && (speed ^ want) >= 0) && !(ah & KIND_CONVEYOR))
        al &= ~PHYS_CONVEYORS;              /* its friction code clears it */
    Mm3Move r = obj_move_x(o, want);
    platform_regs(o, &r.plat);
    cx = (uint16_t)r.move; bx = (uint16_t)r.speed;
    if (!r.dir) {
        dx = (o->phys & PHYS_PLATFORMS) ? 0 : r.friction;
        set_cf(0); set_zf(1);
        return r;
    }
    al = mm3_map()->solid[r.scan.last];
    dh = r.scan.damage; dl = r.hit;
    di = r.stopped ? (uint16_t)r.move : r.dir > 0 ? o->right : o->left;
    set_cf(r.stopped && r.move < 0); set_zf(!r.stopped || r.move == 0);
    return r;
}
#endif

/* gravity: the object's y speed grows by pull (and this frame's move_dy), within the limits;
   move_dy gets it too */
static void obj_gravity(Mm3Obj *o, int8_t pull)
{
    o->vy = sh_gravity(TILE_RULES, o->vy, pull);
}

#if GAME_LIFT
// @lift BC79 near plain=obj_gravity
/* si = the object, ah = the pull: bx = the new y speed, dx = ax */
void gravity(void)
{
    Mm3Obj *o = obj_at(si);
    int16_t v = (int16_t)(o->vy + (int8_t)ah + move_dy);
    obj_gravity(o, (int8_t)ah);
    clamp_flags(v, move_dy_min, move_dy_max);
    dx = ax; bx = (uint16_t)o->vy;
}
#endif /* GAME_LIFT */

/* move the object up or down by step (across is its move across, for the box): gravity (by pull) and
   moving platforms first, as its phys bits say, not on a ladder. Then land on a floor (and
   ladder tops) or bump the head on a ceiling, and its state says so */
Mm3Move obj_move_y(Mm3Obj *o, int16_t across, int16_t step, int8_t pull)
{
    Mm3Move r = { 0 };
    move_dx = across;
    move_dy = step;
    if (!(o->state & STATE_ON_LADDER)) {
        if (o->phys & PHYS_GRAVITY) obj_gravity(o, pull);
        if (o->phys & PHYS_PLATFORMS) CHARGED(platform_push_y, r.plat = platforms_y(o));
    }
    r.speed = o->vy;
    uint16_t left = move_dx + o->left, right = move_dx + o->right;
    if (move_dy > 0) {                      /* falling: the row under the feet */
        r.dir = 1;
        uint16_t bottom = o->bottom;
        r.scan = scan_across(bottom + move_dy, left, right);
        r.hit = r.scan.solid & TILE_FLOOR;
        uint16_t state = o->state;
        int land;
        if (!r.hit) {
            land = 0;
            if (!(state & (STATE_PLATFORM | STATE_SLIDE | STATE_ON_LADDER))) state = STATE_FALL;
        } else if (state & STATE_ON_LADDER) {
            land = !(r.scan.solid & TILE_LADDER);   /* climbing down onto a ladder top keeps climbing */
            if (land) state = 0;
        } else {
            land = !(state & STATE_JUMP) || (r.scan.solid & TILE_CEILING);
        }
        if (land) {                         /* stand on the floor; under a low ceiling, slide */
            r.stopped = 1;
            state &= ~STATE_AIR;
            move_dy -= (bottom + move_dy) & 0xF;
            o->vy = 0;
            state |= STATE_SLIDE;
            if ((mm3_map()->kind[r.scan.last] & 0xF) != KIND_LOW_CEILING) state &= ~STATE_SLIDE;
        }
        o->state = state;
    } else if (move_dy < 0) {               /* rising: the row over the head */
        r.dir = -1;
        uint16_t top = o->top;
        r.scan = scan_across(top + move_dy, left, right);
        r.hit = r.scan.solid & TILE_CEILING;
        if (r.hit && !((o->state & STATE_ON_LADDER) && (r.scan.solid & TILE_LADDER))) {
            r.stopped = 1;                  /* bump: stop under the ceiling */
            o->vy = 0;
            if (!(o->state & STATE_SLIDE)) o->state = STATE_FALL;
            move_dy = -(top & 0xF);
        }
    }
    r.move = move_dy;
    return r;
}

#if GAME_LIFT
// @lift BCF6 near plain=obj_move_y
/* si = the object, bx = its x move, cx = the y move, ah = the pull: cx = the move made, dl = 4
   landed / 8 bumped (the bit, if the row has it), dh = the damage of the tiles touched. As the
   original: al = the kind of the last tile (its low bits if it landed), bx = the y speed,
   di = the end of the scan, ax = the move after a bump */
void move_y(void)
{
    obj_move_y_regs(obj_at(si), bx, cx, (int8_t)ah);
}

/* obj_move_y, leaving the registers and flags as move_y does (for move_y, and for the enemies,
   as their call_asm did). si = the object, as the original has it */
Mm3Move obj_move_y_regs(Mm3Obj *o, int16_t across, int16_t step, int8_t pull)
{
    ah = (uint8_t)pull;                     /* kept */
    al = o->phys;
    Mm3Move r = obj_move_y(o, across, step, pull);
    platform_regs(o, &r.plat);
    bx = (uint16_t)r.speed; cx = (uint16_t)r.move;
    if (!r.dir) {
        di = move_dx + o->left; dx = 0;
        set_cf(0); set_zf(1);
        return r;
    }
    di = r.scan.end; dh = r.scan.damage; dl = r.hit;
    uint8_t kind = mm3_map()->kind[r.scan.last];
    set_cf(0);
    if (r.dir > 0 && r.stopped) { al = kind & 0xF; set_zf(al == 0xF || !(o->state >> 8)); }
    else if (r.stopped) { ax = (uint16_t)r.move; set_zf(!(o->state & STATE_SLIDE)); }
    else { al = kind; set_zf(!r.hit); }
    return r;
}
#endif

/* show animation frame anim on the object; a new one moves the top of its box */
void obj_set_anim(Mm3Obj *o, uint16_t anim)
{
    if (o->anim == anim) return;
    o->anim = anim;
    o->top = o->y + frame_at(anim)->top;
}

#if GAME_LIFT
// @lift BDE2 near plain=obj_set_anim
/* si = the object, di = the frame. bx kept */
void set_anim(void)
{
    Mm3Obj *o = obj_at(si);
    uint16_t y = o->y, change = o->anim != di;
    obj_set_anim(o, di);
    if (change) flags_add16(y, (uint16_t)frame_at(di)->top);
    else flags_cmp16(di, di);
}
#endif /* GAME_LIFT */

/* ---- the player ---- */

/* the video driver's scroll: the picture moves by (x, y) */
static void vid_scroll(int16_t x, int16_t y)
{
#if GAME_LIFT
    bx = (uint16_t)x; cx = (uint16_t)y;
    call_asm(drv_entry(DRV_SCROLL));
#else
    DRV(DRV_SCROLL, scroll(x, y));
#endif
}

/* a scripted move of the player (STATUS_AUTO): the move and the scroll come from auto_*.
   1 if it was one */
static int player_auto_move(void)
{
    if (!(player_status & STATUS_AUTO)) return 0;
    move_dx = auto_move_dx;
    move_dy = auto_move_dy;
    vid_scroll(auto_scroll_x, auto_scroll_y);
    return 1;
}

#if GAME_LIFT
// @lift BDF6 near plain=player_auto_move
/* cf = it was a scripted move */
void auto_move(void)
{
    uint16_t sdi = di;
    int r = player_auto_move();
    di = sdi;
    if (r) set_cf(1);
    else { set_cf(0); set_zf(1); }
}
#endif /* GAME_LIFT */

/* a vertical screen change in progress: scroll 16 lines more (scroll_y_left counts up to 0)
   - not reached by the tests */
static void scroll_screen_step(void)
{
    uint16_t left = scroll_y_left, dy = 0xFFF0;
    if (left & 0xF) { dy = left | 0xFFF0; left &= 0xFFF0; }
    scroll_y_left = left + 0x10;
    vid_scroll(0, (int16_t)dy);
}

#if GAME_LIFT
// @lift BE1F near plain=scroll_screen_step
void scroll_step(void)
{
    scroll_screen_step();
}
#endif /* GAME_LIFT */

/* hurt (OBJ_HURT): the player is pushed back for 16 frames, then blinks to the 32nd. 1 while
   pushed back (move_dx set); under a low ceiling the pull becomes -1 */
static int player_knockback(Mm3Obj *p, int8_t *pull)
{
    uint8_t t = ++p->timer;
    if (t & 0x20) { p->flags &= ~OBJ_HURT; return 0; }
    if (t & 0x10) return 0;
    uint16_t anim;
    if (*pull == PULL_LOW_CEILING) { *pull = -1; anim = (t & 2) ? ANIM_HURT_LOW : ANIM_SLIDE; }
    else anim = (t & 2) ? ANIM_HURT_FLASH : ANIM_HURT;
    obj_set_anim(p, anim);
    p->vx = 0;
    move_dx = (p->facing & 0x80) ? 2 : -2;
    return 1;
}

#if GAME_LIFT
// @lift BE3E near plain=player_knockback
/* si = the player, ah = the pull: cf = still pushed back */
void hurt_knockback(void)
{
    int8_t pull = (int8_t)ah;
    set_cf(player_knockback(obj_at(si), &pull));
    ah = (uint8_t)pull;
}
#endif /* GAME_LIFT */

/* what the player's controls work on: the input, the state they change, the pull of the tile */
typedef struct { uint8_t input; uint16_t state; int8_t pull; } PlayerCtl;

/* left or right held: face that way and step 2 */
static void walk_step(Mm3Obj *p, uint8_t input)
{
    if (!(input & INPUT_SIDEWAYS)) return;
    int16_t d = (input & INPUT_RIGHT) ? 2 : -2;
    p->facing = d < 0 ? 0xFF : 0;
    move_dx = d;
}

/* is there a wall (these solid bits) beside the player, side = +16 or -16, at its top or bottom? */
static int wall_beside(Mm3Obj *p, int side, uint8_t bits)
{
    uint16_t x = p->x + side;
    return (solid_at(x, p->top) & bits) || (solid_at(x, p->bottom) & bits);
}

/* up or down at a ladder (by the top or the bottom of the body): line up on it and stop
   falling. 1 if there is one */
static int grab_ladder(Mm3Obj *p, uint8_t input)
{
    if (!(solid_at(p->x, (input & INPUT_UP) ? p->top : p->bottom) & TILE_LADDER)) return 0;
    move_dx = 8 - (p->x & 0xF);
    p->vy = 0;
    return 1;
}

/* on a ladder (state STATE_LADDER or STATE_LADDER_TOP): climb, get off at the top or the
   bottom, jump off sideways, shoot */
static void player_on_ladder(Mm3Obj *p, PlayerCtl *c)
{
    uint8_t in = c->input;
    if (c->state & STATE_LADDER_TOP) {      /* getting on or off at the top, over 4 frames */
        p->vy = 0;
        if (--p->count != 0) return;
        if (c->state & STATE_LADDER) { move_dy = 0x10; obj_set_anim(p, ANIM_CLIMB); }
        else { move_dy = -13; p->step = 0; obj_set_anim(p, ANIM_STAND); }
        return;
    }
    if (in & INPUT_FIRE_HELD) {             /* shooting: turn to the arrow pressed */
        if (in & INPUT_SIDEWAYS) p->facing = (in & INPUT_RIGHT) ? 0 : 0xFF;
        obj_set_anim(p, ANIM_CLIMB_SHOOT);
        return;
    }
    if (in & INPUT_UP) {
        if (solid_at(p->x, p->top) & TILE_LADDER) { move_dy = -4; p->count++; goto climb; }
        c->state = STATE_LADDER_TOP;        /* the ladder ends: climb over the top */
        move_dy = (int16_t)((p->top & 0xFFF0) + 0x10 - p->y);
        p->vy = 0;
        p->count = 4;
        obj_set_anim(p, ANIM_CLIMB_OVER);
        return;
    }
    if (in & INPUT_DOWN) {
        if (solid_at(p->x, p->bottom) & TILE_LADDER) { move_dy = 4; p->count++; goto climb; }
        c->state = STATE_FALL;              /* off the bottom: fall */
        obj_set_anim(p, ANIM_JUMP);
        return;
    }
    if (in & INPUT_JUMP_PRESSED) {          /* jump off, if nothing is in the way */
        if ((in & INPUT_RIGHT) || !(in & INPUT_LEFT)) {   /* (with right held it never jumps: as the original) */
            if (wall_beside(p, 0x10, TILE_WALL_LEFT)) goto climb;
            if (in & INPUT_RIGHT) goto climb;
        }
        if (wall_beside(p, -0x10, TILE_WALL_RIGHT)) goto climb;
        c->state = STATE_FALL;
        move_dy = -12;
        input_bits &= ~INPUT_JUMP_PRESSED;
        walk_step(p, in);
        obj_set_anim(p, ANIM_JUMP);
        return;
    }
climb:
    obj_set_anim(p, (p->count & 4) ? ANIM_CLIMB_ALT : ANIM_CLIMB);
}

#if GAME_LIFT
/* the register wrappers of the controls: si = the player, al = the input, dx = the state,
   ah = the pull: dx = the new state, ah = the new pull */
static void control_regs(void (*control)(Mm3Obj *, PlayerCtl *))
{
    PlayerCtl c = { al, dx, (int8_t)ah };
    control(obj_at(si), &c);
    dx = c.state;
    ah = (uint8_t)c.pull;
}

// @lift BE8E near plain=player_on_ladder
void ladder_control(void)
{
    control_regs(player_on_ladder);
}
#endif /* GAME_LIFT */

/* in the air (state & STATE_AIR): grab a ladder with up or down, steer, shoot; the jump starts
   higher with jump held. Under a low ceiling: slide */
static void player_in_air(Mm3Obj *p, PlayerCtl *c)
{
    uint8_t in = c->input;
    if (c->pull == PULL_LOW_CEILING) {
        c->state = STATE_SLIDE;
        c->pull = -1;
        p->vy = (p->flags & OBJ_HURT) ? 0 : 4;
        return;
    }
    if ((in & INPUT_UPDOWN) && grab_ladder(p, in)) {
        c->state = STATE_LADDER;
        move_dy = 0;
        p->count = 0;
        obj_set_anim(p, ANIM_CLIMB);
        return;
    }
    if (!(c->state & 0x18)) {               /* the jump starts */
        c->state++;
        move_dy = -10;
        p->vy = 0;
        if (!(in & INPUT_JUMP_HELD)) { c->state = (c->state & 0xFF00) | STATE_FALL; move_dy = -6; }
    }
    input_bits &= ~INPUT_JUMP_PRESSED;
    walk_step(p, in);
    obj_set_anim(p, (in & INPUT_FIRE_HELD) ? ANIM_JUMP_SHOOT : ANIM_JUMP);
}

#if GAME_LIFT
// @lift BFD2 near plain=player_in_air
void airborne_control(void)
{
    control_regs(player_in_air);
}
#endif /* GAME_LIFT */

/* sliding (STATE_SLIDE): jump out of it if there is room to stand, grab a ladder, keep going
   while the ceiling is low */
static void player_sliding(Mm3Obj *p, PlayerCtl *c)
{
    uint8_t in = c->input;
    uint16_t anim = ANIM_JUMP;
    if ((in & INPUT_JUMP_PRESSED) && (in & INPUT_UP)) {     /* up + jump: stand up if there is room */
        uint8_t k = kind_at(p->x, p->y - 12) & 0xF;
        if (k != KIND_LOW_CEILING) {
            c->state = (uint8_t)(k - 7);
            p->vy = 0;
            move_dy = -12;
            input_bits &= ~INPUT_JUMP_PRESSED;
            goto walk;
        }
    }
    c->pull = -1;
    if (!(in & INPUT_UPDOWN)) {
        if (p->vy < -1) p->vy++;
    } else {
        move_dy = (in & INPUT_UP) ? -1 : 2;
        if (grab_ladder(p, in)) {
            c->state = STATE_LADDER;
            move_dy = 0;
            p->count = 0;
            obj_set_anim(p, ANIM_CLIMB);
            return;
        }
    }
    if (move_dy <= 0 && (kind_at(p->x, (uint16_t)(p->y + p->vy + move_dy - 1)) & 0xF) != KIND_LOW_CEILING) {
        p->vy = 1;                          /* out from under the low ceiling */
        move_dy = 0;
    }
walk:
    if (in & INPUT_ARROWS) {
        walk_step(p, in);
        if (!(c->state & STATE_AIR)) {
            anim = slide_anim((p->step >> 2) & 3);
            p->step = (p->step + 1) & 0xF;
            if (in & INPUT_FIRE_HELD) anim = ANIM_SLIDE_SHOOT;
        }
    } else {
        p->step = 0;
        if (!(c->state & STATE_AIR)) anim = (in & INPUT_FIRE_HELD) ? ANIM_SLIDE_SHOOT : ANIM_SLIDE;
    }
    obj_set_anim(p, anim);
}

#if GAME_LIFT
// @lift C076 near plain=player_sliding
void slide_control(void)
{
    control_regs(player_sliding);
}
#endif /* GAME_LIFT */

/* on the ground: jump (under a low ceiling: slide), climb onto a ladder, walk, stand */
static void player_on_ground(Mm3Obj *p, PlayerCtl *c)
{
    uint8_t in = c->input;
    uint16_t anim = 0;
    if (in & INPUT_JUMP_PRESSED) {
        input_bits &= ~INPUT_JUMP_PRESSED;
        if (c->pull == PULL_LOW_CEILING) {
            c->state = STATE_SLIDE;
            anim = slide_anim(0);
            c->pull = -1;
        } else {
            c->state = STATE_JUMP;
            anim = ANIM_JUMP;
            if (!(in & INPUT_DOWN)) {
                c->state = (uint8_t)c->pull;
                p->vy = 0;
                move_dy = -12;
            }
        }
    } else if ((in & INPUT_UPDOWN) && grab_ladder(p, in)) {
        if (in & INPUT_UP) {
            c->state = STATE_LADDER;
            move_dy = -4;
            p->count = 0;
            obj_set_anim(p, ANIM_CLIMB);
        } else {                            /* down from a ladder top */
            c->state = STATE_ON_LADDER;
            move_dy = 0xD;
            p->count = 4;
            obj_set_anim(p, ANIM_CLIMB_OVER);
        }
        return;
    }
    if (in & INPUT_SIDEWAYS) {              /* walk */
        walk_step(p, in);
        if (!(c->state & (STATE_SLIDE | STATE_AIR))) {
            anim = walk_anim(p->step >> 2);
            if (++p->step >= 0x14) p->step = 4;
            if (in & INPUT_FIRE_HELD) anim += FRAME_SIZE;
        }
    } else {                                /* stand */
        p->step = 0;
        if (!(c->state & (STATE_SLIDE | STATE_AIR))) {
            if (in & INPUT_FIRE_HELD) anim = ANIM_STAND_SHOOT;
            else anim = (frame_count & 0x3F) <= 6 ? ANIM_BLINK : ANIM_STAND;
        }
    }
    obj_set_anim(p, anim);
}

#if GAME_LIFT
// @lift C194 near plain=player_on_ground
void ground_control(void)
{
    control_regs(player_on_ground);
}
#endif /* GAME_LIFT */

/* the player takes damage (20h and more even while blinking or invincible). Dead at 0.
   1 if it hurt */
int player_hurt(Mm3Obj *p, uint8_t damage)
{
    if (damage < 0x20 && ((p->flags & OBJ_HURT) || (cheats & CHEAT_INVINCIBLE))) return 0;
    if (god_spared()) return 0;             /* (the client's God mode: spikes too, not a pit) */
    sound_start(SOUND_HURT);
    sh_sound_at(SOUND_HURT, p->x);
    p->flags |= OBJ_HURT;
    p->timer = 0;
    if (!(p->state & STATE_SLIDE)) p->state = STATE_JUMP;
    if ((int8_t)p->health <= (int8_t)damage) {
        p->health = 0;
        player_status = STATUS_DEAD;
    } else p->health -= damage;
    return 1;
}

#if GAME_LIFT
// @lift C284 near plain=player_hurt
/* si = the player, dh = the damage */
void player_damage(void)
{
    Mm3Obj *p = obj_at(si);
    uint8_t health = p->health;
    if (!player_hurt(p, dh)) { set_cf(0); set_zf(0); return; }
    sound_regs(SOUND_HURT);
    flags_cmp8(health, dh);
}
#endif /* GAME_LIFT */

/* scroll to follow the player: x by this frame's move, y when the feet leave the band 40h..80h
   below the top of the screen. Standing on a passage down (pull > 0), that starts a screen change */
static void player_scroll(Mm3Obj *p, int8_t pull)
{
    int16_t sx = 0, sy = 0;
    if (!(player_status & STATUS_CAMERA_HELD)) {
        sy = (int16_t)(p->bottom + move_dy - camera_y - 0x40);
        if (sy >= 0) {
            sy -= 0x40;
            if (sy < 0) {
                if (pull > 0 && !(p->state & (STATE_PLATFORM | STATE_SLIDE | 0x7F))) scroll_y_left = (uint16_t)sy;
                sy = 0;
            }
        }
        sx = move_dx;
    }
    vid_scroll(sx, sy);
}

#if GAME_LIFT
// @lift C2BF near plain=player_scroll
/* si = the player, ah = the pull */
void scroll_follow(void)
{
    player_scroll(obj_at(si), (int8_t)ah);
}
#endif /* GAME_LIFT */

/* the controls: read the input and, by the state, act on it; then move through the map, take
   the damage of the tiles touched, scroll */
static void player_control(Mm3Obj *p)
{
    PlayerCtl c = { input_bits, p->state, (int8_t)((kind_at(p->x, p->y) & 0xF) - 7) };
    if (!((p->flags & OBJ_HURT) && player_knockback(p, &c.pull))) {
        if (c.state & STATE_AIR) player_in_air(p, &c);
        else if (c.state & STATE_ON_LADDER) player_on_ladder(p, &c);
        else if (c.state & STATE_SLIDE) {
            player_sliding(p, &c);
            move_dy_min = -4; move_dy_max = 4;
            move_dx_min = -6; move_dx_max = 6;
        } else {
            player_on_ground(p, &c);
            if (c.pull == PULL_LOW_CEILING) { move_dx_min = -4; move_dx_max = 4; }
        }
    }
    p->state = c.state;
    Mm3Move mx = obj_move_x(p, move_dx);
    uint16_t was = p->state;
    Mm3Move my = obj_move_y(p, move_dx, move_dy, c.pull);
    if (!(p->flags & OBJ_HURT) && (was & 0x18) && !(p->state & 0x18)) {
        sound_start(SOUND_LAND);
        sh_sound_at(SOUND_LAND, p->x);
    }
    uint8_t damage = mx.scan.damage > my.scan.damage ? mx.scan.damage : my.scan.damage;
    god_pit_frame(my.scan.damage >= 0x20 && my.dir > 0 && !my.stopped);    /* a pit? (shared.h) */
    if (damage) player_hurt(p, damage);
    player_scroll(p, c.pull);
}

/* the player's frame: the controls and the moves (or a scripted move, or a screen change),
   then draw the player and the energy bars */
void player_frame(void)
{
    Mm3Obj *p = player_obj();
    hit_map_index = 0;
    move_dx = 0; move_dy = 0;
    move_dx_min = -8; move_dx_max = 8;
    move_dy_min = -15; move_dy_max = 15;
    if (player_auto_move()) ;
    else if (scroll_y_left != 0) scroll_screen_step();
    else player_control(p);
    if ((p->state & STATE_LADDER_TOP) && p->anim != ANIM_CLIMB_OVER) {
        p->state &= ~STATE_LADDER_TOP;
        p->vy = 0;
    }
    /* hurt: blink, drawn every other frame from the 16th */
    if (!(p->flags & OBJ_HURT) || !(p->timer & 0x10) || (p->timer & 1)) obj_draw(p, p->anim, 0x40);
    player_prev_x = p->x; player_prev_y = p->y;
    p->left += move_dx; p->x += move_dx; p->right += move_dx;
    p->top += move_dy; p->y += move_dy; p->bottom += move_dy;
    vid_draw_bar(BAR_HEALTH, p->health, 3);
    if (weapon != 0) vid_draw_bar(BAR_WEAPON, weapon_energy(weapon), weapon_color(weapon));
    if (!(player_status & (STATUS_AUTO | STATUS_DYING))) VIA(call_asm(ASM_HIT_TILE), hit_tile_locate, restart_track());
}

#if GAME_LIFT
// @lift C2FA near plain=player_frame
void player_update(void)
{
    es = map_seg();                         /* the register code it calls has these */
    si = PLAYER;
    player_frame();
    /* as the original leaves them: di from its test of the weapon (the bar drawing keeps di),
       al = the status it tests last (unless the hit tile code ran) */
    if (weapon == 0) di = 0xFFFF;
    if (player_status & (STATUS_AUTO | STATUS_DYING)) { al = player_status; set_cf(0); set_zf(0); }
}
#endif /* GAME_LIFT */
