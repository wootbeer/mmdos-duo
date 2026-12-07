/* weapons.c - Mega Man (MM1): firing and moving the shots of the four weapons (the buster and
 * the three bosses' weapons), blocks that shots break, explosions, items, and what touches the
 * player. The shots and the explosion's pieces are objects in the code segment (object.h).
 *
 * Plain C (docs/CONVERTING.md): the work of each routine is a function with parameters and a
 * result, and the @lift function after it is the routine for register code. check_fire,
 * update_shots and update_explosion (the main loop) and collide_with_player (the overlays) are
 * reached by register code, so their wrappers are exact: they set the registers the original
 * leaves from how the work went (the results of the routines it calls: mm1_queue_regs and the
 * like), step by step where the original's last steps are a loop. The stage overlay (can a
 * weapon break a block) and the video driver (draw a map tile) are still register code. */
#include "stage_play.h"

/* the shots' frames */
enum {
    FR_BUSTER = 0x08AF, FR_SONIC = 0x08C1, FR_SONIC_UP = 0x08F7, FR_SONIC_DOWN = 0x092D,
    FR_VOLT = 0x0963, FR_VOLT_LAST = 0x0987, FR_DYNA = 0x0999, FR_DYNA2 = 0x09AB,
};
#define blast_frame(i)  V16(0x0B76 + 2 * (i))      /* the explosion's frames, by its time (0-9) */

/* collide_with_player's arguments, kept in the code segment */
#define touch_damage    V8(0x1372)      /* then: the shots that hit */
#define touch_kind      V8(0x1373)
#define touch_left      V16(0x1374)
#define touch_right     V16(0x1376)
#define touch_top       V16(0x1378)
#define touch_bottom    V16(0x137A)
#define TOUCH_ITEM      0x3F            /* touch_kind: an item's kind (1-6) */
#define TOUCH_THROUGH   0x40            /* a Volt shot goes through it */
#define TOUCH_SHOTS     0x80            /* shots can hit it */

/* ---- register code this file calls ---- */

/* the overlay: can the weapon break the blocks of the column at map index i (the column col,
   row row; above the top one is tile `above`)? cf. si = the shot, as the original has it */
static int stage_can_break(const Mm1Obj *s, uint16_t col, uint16_t row, uint16_t i, uint8_t above)
{
    si = mm1_obj_off(SEG_CODE0, s);
    ax = weapon; bx = above; cx = col; dx = row; di = i;
    call_far(M16(SEG_CODE0, STAGE_BREAK + 2), V16(STAGE_BREAK), 0);
    return get_cf();
}

/* the driver draws map tile t (map index i, of kind k) at column col, row row. The original
   keeps cx, dx, di, si, ds, es around it */
static void vid_map_tile(uint8_t t, uint8_t k, uint16_t col, uint16_t row, uint16_t i)
{
    cx = col; dx = row; di = i;
    uint16_t scx = cx, sdx = dx, sdi = di, ssi = si, sds = ds, ses = es;
    al = k; ah = t; di = col; bx = row;
    call_far(M16(SEG_CODE0, drv_map_tile + 2), V16(drv_map_tile), 0);
    es = ses; ds = sds; si = ssi; di = sdi; dx = sdx; cx = scx;
}

/* ---- an explosion ---- */

/* an explosion at (x, y): five pieces flying out from it, and its sound */
void mm1_explosion_start(uint16_t x, uint16_t y)
{
    static const int8_t at_x[BLAST_PIECES] = { -5, 5, -5, 5, 0 }, at_y[BLAST_PIECES] = { -5, 5, 5, -5, 0 };
    explode_timer = 0x1C;
    for (int i = 0; i < BLAST_PIECES; i++) mm1_blast(i)->flags = OBJ_ACTIVE;
    for (int i = 0; i < BLAST_PIECES; i++) mm1_blast(i)->damage = 1;
    for (int i = 0; i < BLAST_PIECES; i++) {
        mm1_blast(i)->x = (uint16_t)(x + at_x[i]);
        mm1_blast(i)->y = (uint16_t)(y + at_y[i]);
    }
    mm1_sound_start(SND_EXPLODE);
    sh_sound_at(SND_EXPLODE, x);
}

// @lift 40FC near plain=mm1_explosion_start
/* at object si (ds): ax as play_sound leaves it */
void start_explosion(void)
{
    mm1_explosion_start(M16(ds, si), M16(ds, si + 2));
    mm1_sound_regs(SND_EXPLODE);
}

/* ---- blocks ---- */

/* shot s at pixel (x, y): a breakable block there breaks if the weapon can break it (the
   overlay says; not while an explosion is on), with the blocks above and below it in the same
   column, a step of breaking each; the shot ends at it. The result: how it went, and where */
Mm1BlockHit mm1_shot_hits_block(Mm1Obj *s, uint16_t x, uint16_t y)
{
    Mm1Tiles *t = mm1_tiles();
    Mm1BlockHit h = { 0 };
    h.col = x >> 4; h.row = y >> 4;
    h.index = (uint16_t)(h.col + map_row_start(h.row));     /* (worked out in place, as the original) */
    h.tile = map_cell(h.index);
    if (!(t->kind[h.tile] & TILE_BREAKABLE)) { h.how = BH_NONE; return h; }
    h.how = BH_BLOCKED;
    if (explode_timer == 0) {
        uint8_t above;
        do {                                        /* up to the top of the blocks */
            h.index -= map_width; h.row--;
            above = map_cell(h.index);
        } while (t->kind[above] & TILE_BREAKABLE);
        h.index += map_width; h.row++;
        h.how = BH_REFUSED;
        if (stage_can_break(s, h.col, h.row, h.index, above)) {
            h.how = BH_BROKE;
            mm1_explosion_start(s->x, s->y);
            for (;;) {                              /* down the column */
                h.tile = map_cell(h.index);
                h.kind = t->kind[h.tile];
                if (!(h.kind & TILE_BREAKABLE)) break;
                uint8_t to = (uint8_t)(h.tile + 1 + ((h.kind & TILE_BREAKS_2) ? 1 + ((h.kind & TILE_BREAKS_3) ? 1 : 0) : 0));
                map_cell(h.index) = to;
                vid_map_tile(to, h.kind, h.col, h.row, h.index);
                h.index += map_width; h.row++;
            }
        }
    }
    s->flags &= ~OBJ_ACTIVE;
    return h;
}

/* the registers shot_hits_block leaves (with the register code it ran): cx, dx = the column
   and row, di = the map index, bx = the tile; after breaking blocks, al = that tile's kind.
   zf = the shot is gone */
static void block_regs(const Mm1BlockHit *h, const Mm1Obj *s)
{
    if (h->how != BH_REFUSED) {                     /* (refused: as the overlay left them) */
        cx = h->col; dx = h->row; di = h->index; bx = h->tile;
        if (h->how == BH_BROKE) al = h->kind;
    }
    set_cf(0); set_zf(!(s->flags & OBJ_ACTIVE));
}

// @lift 4170 near plain=mm1_shot_hits_block
/* shot si (ds = code segment) at pixel di (x), bx (y): zf = the shot is gone */
void shot_hits_block(void)
{
    Mm1Obj *s = mm1_cobj(si);
    Mm1BlockHit h = mm1_shot_hits_block(s, di, bx);
    block_regs(&h, s);
}

/* ---- firing ---- */

/* where a shot starts, in front of the player (higher in the air), and its speed */
static Mm1ShotStart shot_start(const Mm1Obj *p, int16_t speed)
{
    int16_t ahead = 0x18, up = (p->state & 0x3FF) ? -8 : -4;
    if (p->facing & 0x80) { speed = (int16_t)-speed; ahead = (int16_t)-ahead; }
    return (Mm1ShotStart){ speed, (uint16_t)(p->x + ahead), (uint16_t)(p->y + up) };
}
static void shot_put(Mm1Obj *s, Mm1ShotStart st)
{
    s->facing = st.vx < 0 ? 0xFF : 0;
    s->vx = st.vx;
    s->y = st.y;
    s->x = st.x;
}

/* fire the weapon in use from the player into free shot slot k: the buster into any, the
   others into the first only (Sonic: 3 units, bouncing; Volt: a shield, let go by firing
   again; Dyna: a bomb, 4 units, set off by firing again while it is out). The result says how */
Mm1Fire mm1_weapon_fire(int k)
{
    Mm1Obj *p = mm1_player(), *s = mm1_shot(0);
    Mm1Fire f = { 0 };
    f.slot = (int8_t)k;
    switch (weapon) {
    case 0:                                         /* the buster */
        s = mm1_shot(k);
        s->flags |= OBJ_ACTIVE;
        s->phys = 0;
        f.start = shot_start(p, 0x0C);
        shot_put(s, f.start);
        s->frame = FR_BUSTER;
        f.how = FIRE_SHOT;
        break;
    case 1:                                         /* Sonic */
        if (k != 0) { f.how = FIRE_BUSY; return f; }
        if (weapon_energy(0) < 3) { f.how = FIRE_LOW; return f; }
        weapon_energy(0) -= 3;
        s->flags |= OBJ_ACTIVE;
        s->phys = 0;
        f.start = shot_start(p, 0x0C);
        shot_put(s, f.start);
        s->frame = FR_SONIC;
        s->vy = 0;
        s->anim = 2;
        s->count = 4;                               /* bounces */
        f.how = FIRE_SHOT;
        break;
    case 2:                                         /* Volt */
        f.how = FIRE_SHIELD;
        if (k != 0) s->flags &= ~OBJ_ACTIVE;        /* fire again: let it go */
        else {
            if (weapon_energy(1) == 0) { f.how = FIRE_EMPTY; return f; }
            s->flags |= OBJ_ACTIVE;
            s->facing = 0;
            s->count = 1;
            s->frame = FR_VOLT;
        }
        break;
    default:                                        /* Dyna */
        if (k != 0) {                               /* the bomb is out: set it off */
            if (s->count > 0x50) { f.how = FIRE_WAIT; return f; }
            s->count = 1;
            f.how = FIRE_SET_OFF;
            f.hit = mm1_shot_hits_block(s, (uint16_t)(s->x + ((s->facing & 0x80) ? -0x10 : 0x10)), s->y);
            if (s->flags & OBJ_ACTIVE) {
                f.exploded = 1;
                mm1_explosion_start(s->x, s->y);
                s->flags &= ~OBJ_ACTIVE;
            }
            return f;
        }
        if (s->count != 0) {
            if (explode_timer != 0) { f.how = FIRE_WAIT; return f; }
            s->count = 0;
        }
        if (weapon_energy(2) < 4) { f.how = FIRE_LOW; return f; }
        weapon_energy(2) -= 4;
        s->flags |= OBJ_ACTIVE;
        s->phys = PHYS_GRAVITY;
        f.start = shot_start(p, 4);
        shot_put(s, f.start);
        s->frame = FR_DYNA;
        s->vy = -6;
        s->state = STATE_JUMP;
        s->anim = 0;
        s->count = 0x60;                            /* the fuse */
        f.how = FIRE_SHOT;
        break;
    }
    mm1_sound_start(SND_SHOT);
    sh_sound_at(SND_SHOT, p->x);
    return f;
}

/* ax as fire_weapon has it from the start: the weapon less 1 (the buster), 2 (Sonic) or 3 */
static uint16_t fire_ax(void)
{
    return (uint16_t)(weapon - (weapon == 0 ? 1 : weapon == 1 ? 2 : 3));
}

/* the registers fire_weapon leaves (ax = fire_ax() before it): bx, cx, dx = the shot's speed,
   y and x; ax and the flags from the sound, or the flags of why it did not fire */
static void fire_regs(const Mm1Fire *f)
{
    switch (f->how) {
    case FIRE_SHOT:
        bx = (uint16_t)f->start.vx; cx = f->start.y; dx = f->start.x;
        /* fall through */
    case FIRE_SHIELD: mm1_sound_regs(SND_SHOT); break;
    case FIRE_BUSY: case FIRE_WAIT: set_cf(0); set_zf(0); break;
    case FIRE_LOW: set_cf(1); set_zf(0); break;
    case FIRE_EMPTY: set_cf(0); set_zf(1); break;
    case FIRE_SET_OFF:
        block_regs(&f->hit, mm1_shot(0));
        if (f->exploded) {
            mm1_sound_regs(SND_EXPLODE);
            set_cf(0); set_zf(mm1_shot(0)->flags == 0);
        }
        break;
    }
}

// @lift 3F0D near plain=mm1_weapon_fire
/* si = the player, di = a free shot slot (ds = code segment) */
void fire_weapon(void)
{
    uint16_t ssi = si, sdi = di;
    ax = fire_ax();
    Mm1Fire f = mm1_weapon_fire((di - SHOT0) / OBJ_SIZE);
    fire_regs(&f);
    si = ssi; di = sdi;                             /* (setting the bomb off keeps them) */
}

/* fire was pressed: fire into the first free shot slot (not while knocked back) */
Mm1Fire mm1_fire_button(void)
{
    Mm1Fire f = { 0 };
    f.slot = -1;
    if (!(input_bits & INPUT_FIRE)) { f.how = FIRE_NOT_PRESSED; return f; }
    input_bits &= ~INPUT_FIRE;
    Mm1Obj *p = mm1_player();
    if ((p->flags & OBJ_HURT) && !(p->timer & 0x10)) { f.how = FIRE_NOT_PRESSED; return f; }
    for (int k = 0; k < SHOT_COUNT; k++)
        if (!(mm1_shot(k)->flags & OBJ_ACTIVE)) return mm1_weapon_fire(k);
    f.how = FIRE_NO_SLOT;
    return f;
}

// @lift 40C1 near plain=mm1_fire_button
/* ds kept; si = the player and di = the slot when it looked for one */
void check_fire(void)
{
    uint16_t sds = ds;
    ds = SEG_CODE0;
    ax = fire_ax();                                 /* what fire_weapon has, if it is reached */
    Mm1Fire f = mm1_fire_button();
    if (f.how == FIRE_NOT_PRESSED) { ax = SEG_CODE0; set_cf(0); set_zf(1); }
    else if (f.how == FIRE_NO_SLOT) {
        ax = SEG_CODE0; si = PLAYER; di = SHOT0 + SHOT_COUNT * OBJ_SIZE;
        set_cf(0); set_zf(0);
    } else {
        fire_regs(&f);
        si = PLAYER; di = (uint16_t)(SHOT0 + f.slot * OBJ_SIZE);
    }
    ds = sds;
}

/* ---- the shots ---- */

/* off the screen, far from the player: more than 140h across or C8h up or down. The original
   compares with the limits (from 0) in ax and bx: lo, hi get the last ones compared. Widescreen
   "Wide": the view's extension further across */
static int far_from_player(const Mm1Obj *s, uint16_t *lo, uint16_t *hi)
{
    const Mm1Obj *p = mm1_player();
    uint16_t across = (uint16_t)(0x140 + mm1_view_extra());
    *lo = (uint16_t)(p->x - across) & 0x8000 ? 0 : (uint16_t)(p->x - across);
    *hi = p->x;
    if (*lo >= s->x) return 1;
    *hi += across;
    if (*hi <= s->x) return 1;
    *lo = (uint16_t)(p->y - 0xC8) & 0x8000 ? 0 : (uint16_t)(p->y - 0xC8);
    *hi = p->y;
    if (*lo >= s->y) return 1;
    *hi += 0xC8;
    return *hi <= s->y;
}

/* how a shot's frame ended, and what its steps did: the wrappers set the registers from it */
enum {
    SF_IDLE,                    /* not out */
    SF_OFF,                     /* off the screen: gone */
    SF_WALL_END,                /* Sonic: its last bounce, at a wall */
    SF_MAP,                     /* gone at a block (shot_hits_block) */
    SF_FLOOR_END,               /* Sonic: its last bounce, at a floor or ceiling */
    SF_ON,                      /* goes on */
    SF_END,                     /* Volt: out of energy */
    SF_BLOWN,                   /* Dyna: blew up */
};
typedef struct {
    uint8_t end;                /* SF_* */
    Mm1Queued q;                /* drawing it */
    uint8_t far;                /* Sonic, not drawn: the far check ran; its limits */
    uint16_t lo, hi;
    Mm1Move mx, my;             /* moving it */
    uint16_t vx;                /* Sonic: the x speed before the move */
    uint8_t bounced;            /* Sonic: back from a wall, and its block check */
    Mm1BlockHit hit;
    uint16_t vy_was, vy;        /* the y speed before the move, and after a bounce */
    uint8_t anim;               /* Sonic: its animation step, counted down (before going back to 2) */
} ShotFrame;

/* the shot is gone */
static void shot_end(Mm1Obj *s) { s->flags &= ~OBJ_ACTIVE; }

/* a buster shot: flies straight, gone off the screen or at a block */
static ShotFrame buster_frame(Mm1Obj *s)
{
    ShotFrame t = { 0 };
    if (!(s->flags & OBJ_ACTIVE)) return t;
    t.end = SF_OFF;
    t.q = mm1_sprite_queue(SEG_CODE0, s, FR_BUSTER, 0);
    if (t.q.got != QS_QUEUED) { shot_end(s); return t; }
    t.end = SF_MAP;
    t.hit = mm1_shot_hits_block(s, s->x, s->y);
    if (!(s->flags & OBJ_ACTIVE)) return t;
    t.end = SF_ON;
    s->x += s->vx;
    return t;
}

/* a Sonic shot: bounces off walls, floors and ceilings, four times (up, after the first wall);
   gone off the screen far from the player, or at a block */
static ShotFrame sonic_frame(Mm1Obj *s)
{
    ShotFrame t = { 0 };
    if (!(s->flags & OBJ_ACTIVE)) return t;
    t.end = SF_OFF;
    t.q = mm1_sprite_queue(SEG_CODE0, s, s->frame, 0);
    if (t.q.got != QS_QUEUED) {
        t.far = 1;
        if (far_from_player(s, &t.lo, &t.hi)) { shot_end(s); return t; }
    }
    t.vx = (uint16_t)s->vx;
    t.mx = mm1_obj_move_x(SEG_CODE0, s, s->vx);
    s->x += t.mx.move;
    if (t.mx.hit) {                                 /* a wall: back */
        t.end = SF_WALL_END;
        if ((int8_t)--s->count < 0) { shot_end(s); return t; }
        s->vx = (int16_t)-t.vx;                     /* (the move stopped it: its speed before) */
        s->facing = s->vx < 0 ? 0xFF : 0;
        if (s->count == 3) s->vy = -12;
        t.end = SF_MAP;
        t.bounced = 1;
        t.hit = mm1_shot_hits_block(s, (uint16_t)(s->x - s->vx), s->y);
        if (!(s->flags & OBJ_ACTIVE)) return t;
    }
    t.vy = t.vy_was = (uint16_t)s->vy;
    t.my = mm1_obj_move_y(SEG_CODE0, s, 0, s->vy, 0);
    s->y += t.my.move;
    if (t.my.hit) {                                 /* a floor or a ceiling: back */
        t.end = SF_FLOOR_END;
        if ((int8_t)--s->count < 0) { shot_end(s); return t; }
        s->vy = (int16_t)-t.vy_was;
        t.vy = (uint16_t)s->vy;
    }
    t.end = SF_ON;
    /* the frame by the way it goes, three steps of animation */
    uint16_t frame = s->vy == 0 ? FR_SONIC : s->vy < 0 ? FR_SONIC_UP : FR_SONIC_DOWN;
    t.anim = --s->anim;
    if (t.anim != 1) {
        frame += FRAME_SIZE;
        if (t.anim != 0) { frame += FRAME_SIZE; s->anim = 2; }
    }
    s->frame = frame;
    return t;
}

/* the Volt shield: on the player, uses a unit of energy every five frames; gone without */
static ShotFrame volt_frame(Mm1Obj *s)
{
    ShotFrame t = { 0 };
    if (!(s->flags & OBJ_ACTIVE)) return t;
    t.end = SF_ON;
    s->x = prev_x; s->y = prev_y;
    t.q = mm1_sprite_queue(SEG_CODE0, s, s->frame, 0);
    s->frame = s->frame + FRAME_SIZE > FR_VOLT_LAST ? FR_VOLT : (uint16_t)(s->frame + FRAME_SIZE);
    if (--s->count) return t;
    s->count = 5;
    if (--weapon_energy(1)) return t;
    t.end = SF_END;
    shot_end(s);
    return t;
}

/* a Dyna bomb: falls and bounces along (a bit lower each time); at the end of its fuse it
   blows up the blocks in front of it, or just blows up */
static ShotFrame dyna_frame(Mm1Obj *s)
{
    ShotFrame t = { 0 };
    if (!(s->flags & OBJ_ACTIVE)) return t;
    t.end = SF_ON;
    t.q = mm1_sprite_queue(SEG_CODE0, s, s->frame, 0);
    t.mx = mm1_obj_move_x(SEG_CODE0, s, s->vx);
    s->x += t.mx.move;
    t.vy = t.vy_was = (uint16_t)s->vy;
    t.my = mm1_obj_move_y(SEG_CODE0, s, 0, 0, 1);
    s->y += t.my.move;
    if (t.my.hit) {
        if ((int16_t)t.vy > 1) {                    /* bounce, a bit lower */
            t.vy = (uint16_t)-(t.vy - 1);
            s->vy = (int16_t)t.vy;
            s->state = STATE_JUMP;
        } else s->vx = 0;                           /* stops */
    }
    s->frame = (--s->anim & 4) ? FR_DYNA2 : FR_DYNA;
    if (--s->count > 1) return t;
    t.end = SF_MAP;
    t.hit = mm1_shot_hits_block(s, (uint16_t)(s->x + ((s->facing & 0x80) ? -0x10 : 0x10)), s->y);
    if (!(s->flags & OBJ_ACTIVE)) return t;
    t.end = SF_BLOWN;
    mm1_explosion_start(s->x, s->y);
    shot_end(s);
    return t;
}

/* move and draw the shots of the weapon in use */
void mm1_shots_frame(void)
{
    switch (weapon) {
    case 0: for (int k = 0; k < SHOT_COUNT; k++) buster_frame(mm1_shot(k)); break;
    case 1: sonic_frame(mm1_shot(0)); break;
    case 2: volt_frame(mm1_shot(0)); break;
    default: dyna_frame(mm1_shot(0)); break;
    }
}

/* the flags a shot's end leaves (and_ flags: zf when they are all clear) */
static void shot_end_flags(const Mm1Obj *s) { set_cf(0); set_zf(s->flags == 0); }

// @lift 4217 near plain=mm1_shots_frame
/* leaves ds = code segment, es = data segment, and the registers as the original's last
   steps leave them. A block's breaking runs register code (the overlay, the driver), which
   sets them all: then only what comes after it is set here */
void update_shots(void)
{
    ds = SEG_CODE0; es = SEG_DATA0;
    ax = fire_ax();
    if (weapon == 0) {
        for (si = SHOT0; si <= SHOT_LAST; si += OBJ_SIZE) {
            Mm1Obj *s = mm1_cobj(si);
            ShotFrame t = buster_frame(s);
            if (t.end == SF_IDLE) continue;
            if (!(t.end >= SF_MAP && t.hit.how >= BH_REFUSED)) { mm1_queue_regs(&t.q); di = FR_BUSTER; }
            if (t.end == SF_OFF) continue;
            block_regs(&t.hit, s);
            if (t.end == SF_ON) ax = (uint16_t)s->vx;
        }
        set_cf(0); set_zf(0);
        return;
    }
    si = SHOT0;
    Mm1Obj *s = mm1_shot(0);
    uint16_t frame = s->frame;
    uint8_t phys = s->phys;
    ShotFrame t = weapon == 1 ? sonic_frame(s) : weapon == 2 ? volt_frame(s) : dyna_frame(s);
    if (t.end == SF_IDLE) { set_cf(0); set_zf(1); return; }
    int code = (t.end == SF_MAP || t.end == SF_BLOWN) && t.hit.how >= BH_REFUSED;
    if (!code) { mm1_queue_regs(&t.q); di = frame; }
    if (weapon == 2) {                              /* Volt */
        bx = s->frame;
        set_cf((uint16_t)(frame + FRAME_SIZE) < FR_VOLT_LAST);
        if (t.end == SF_END) shot_end_flags(s);
        else set_zf(0);
        return;
    }
    if (weapon == 1) {                              /* Sonic */
        if (t.far && !code) { ax = t.lo; bx = t.hi; }
        if (t.end == SF_OFF) { shot_end_flags(s); return; }
        if (!code) { mm1_move_x_regs(&t.mx, phys); cx = t.vx; }
        if (t.end == SF_WALL_END) { shot_end_flags(s); return; }
        if (t.bounced) block_regs(&t.hit, s);
        if (t.end == SF_MAP) return;
        mm1_move_y_regs(&t.my, phys);
        cx = t.vy_was;
        if (t.end == SF_FLOOR_END) { shot_end_flags(s); return; }
        cx = t.vy;
        bx = s->frame;
        ax = (uint16_t)((t.vy & 0xFF00) | t.anim);
        set_cf(0); set_zf(t.anim <= 1);
        return;
    }
    if (!code) {                                    /* Dyna */
        mm1_move_x_regs(&t.mx, phys);
        ah = 1;                                     /* its pull */
        mm1_move_y_regs(&t.my, phys);
        cx = t.vy;
        bx = s->frame;
    }
    if (t.end == SF_ON) { set_cf(0); set_zf(0); return; }
    block_regs(&t.hit, s);
    if (t.end == SF_BLOWN) { mm1_sound_regs(SND_EXPLODE); shot_end_flags(s); }
}

/* ---- items, and what touches the player ---- */

/* the player picks up item n (collide_with_player's kind byte): 1 a life, 2 an energy tank (8
   at most), 3/4 big/small energy, 5/6 big/small weapon energy for the weapon in use (20h at
   most). Not reached by the tests (no item is picked up) */
void mm1_item_take(uint8_t n)
{
    uint8_t *e = NULL, add = 0;
    switch (n) {
    case 1: if (lives < 8) lives++; break;
    case 2: if (energy_tanks < 8) energy_tanks++; break;
    case 3: e = &mm1_player()->energy; add = 0x0A; break;
    case 4: e = &mm1_player()->energy; add = 2; break;
    default:
        if (weapon == 0) break;                     /* the buster has no energy */
        e = &weapon_energy(weapon - 1);
        add = n == 5 ? 0x0A : 2;
        break;
    }
    if (e) {
        *e += add;
        if (*e > 0x20) *e = 0x20;
    }
    mm1_sound_start(SND_ITEM);
    sh_sound_at(SND_ITEM, mm1_player()->x);
}

// @lift 441A near plain=mm1_item_take
/* al = the item: ax as play_sound leaves it, di kept */
void collect_item(void)
{
    mm1_item_take(al);
    mm1_sound_regs(SND_ITEM);
}

/* an object's box: its frame's box at its place (the object and its frame in the code segment) */
static Mm1Box obj_box(const Mm1Obj *o)
{
    const Mm1Frame *f = mm1_obj_frame(SEG_CODE0, o);
    return (Mm1Box){ (uint16_t)(o->x + f->left), (uint16_t)(o->x + f->right),
                     (uint16_t)(o->y + f->top), (uint16_t)(o->y + f->bottom) };
}
/* the registers the original's box code leaves */
static void box_regs(Mm1Box b, const Mm1Obj *o) { ax = b.left; bx = b.right; cx = b.top; dx = b.bottom; di = o->frame; }

/* does box b overlap the one given to collide_with_player? */
static int box_touches(Mm1Box b)
{
    return !(b.left > touch_right || b.right < touch_left || b.top > touch_bottom || b.bottom < touch_top);
}

/* how the player's part went */
enum { TOUCH_NONE, TOUCH_MISSED, TOUCH_TAKEN, TOUCH_HURT, TOUCH_SHIELDED };

/* collide_with_player's arguments go to its variables */
static void touch_args(uint8_t damage, uint8_t kind, Mm1Box b)
{
    touch_damage = damage; touch_kind = kind;
    touch_left = b.left; touch_right = b.right; touch_top = b.top; touch_bottom = b.bottom;
}

/* the player against the box: an item is taken; else, unless he is invincible or blinking,
   he is hurt (but not behind the Volt shield) */
static int player_touch(void)
{
    Mm1Obj *p = mm1_player();
    if (!(touch_kind & TOUCH_ITEM) && ((vid_flags & VF_INVINCIBLE) || (p->flags & OBJ_HURT))) return TOUCH_NONE;
    if (!box_touches(obj_box(p))) return TOUCH_MISSED;
    if (touch_kind & TOUCH_ITEM) { mm1_item_take(touch_kind); return TOUCH_TAKEN; }
    if (weapon == 2 && (mm1_shot(0)->flags & OBJ_ACTIVE)) return TOUCH_SHIELDED;
    mm1_sound_start(SND_HURT);
    sh_sound_at(SND_HURT, p->x);
    p->state = STATE_JUMP;
    p->timer = 0;
    p->flags |= OBJ_HURT;
    p->energy -= touch_damage;
    if (p->energy & 0x80) p->energy = 0;
    return TOUCH_HURT;
}

/* the registers after the player's part (bx = the code segment unless his box was worked out) */
static void player_touch_regs(int how)
{
    if (how == TOUCH_NONE) return;
    box_regs(obj_box(mm1_player()), mm1_player());
    if (how == TOUCH_TAKEN) mm1_sound_regs(SND_ITEM);
    if (how == TOUCH_HURT) { mm1_sound_regs(SND_HURT); al = touch_damage; }
}

/* shot or explosion piece k (0-7) against the box, if shots can hit it: it hits (and ends,
   unless it is the Volt shield and the thing lets it through) */
static int shot_touch(int k)
{
    Mm1Obj *s = mm1_shot(k);
    if (!(s->flags & OBJ_ACTIVE) || (s->phys & PHYS_GRAVITY)) return TOUCH_NONE;
    if (!box_touches(obj_box(s))) return TOUCH_MISSED;
    if (!(k == 0 && weapon == 2 && !(touch_kind & TOUCH_THROUGH))) s->flags &= ~OBJ_ACTIVE;
    mm1_sound_start(SND_HIT_ENEMY);
    sh_sound_at(SND_HIT_ENEMY, s->x);
    touch_damage++;                                 /* (counts the hits now) */
    if (k >= SHOT_COUNT) { touch_damage--; touch_damage |= 0x80; }
    return TOUCH_HURT;
}

/* an enemy (or an item) with box b against the player and his shots. damage: what touching
   it costs; kind: TOUCH_ITEM bits an item's kind, TOUCH_SHOTS shots can hit it, TOUCH_THROUGH
   a Volt shot goes through it. The result: 1 = the item is taken; else the shots that hit it
   (80h: a piece of an explosion) */
Mm1Touch mm1_collide(uint8_t damage, uint8_t kind, Mm1Box b)
{
    Mm1Touch t = { 0 };
    t.damage = damage; t.kind = kind; t.box = b;
    touch_args(damage, kind, b);
    t.player = (uint8_t)player_touch();
    if (t.player == TOUCH_TAKEN) { t.result = 1; return t; }
    if (!(kind & TOUCH_SHOTS)) return t;
    t.shots = 1;
    touch_damage = 0;
    for (int k = 0; k < SHOT_COUNT + BLAST_PIECES; k++) shot_touch(k);
    t.result = touch_damage;
    return t;
}

/* the registers collide_with_player leaves when shots could not hit (cl = the result) */
static void touch_regs(const Mm1Touch *t)
{
    al = t->damage; ah = t->kind;                   /* its arguments, as they came */
    cx = t->box.left; dx = t->box.right; di = t->box.bottom;
    es = SEG_DATA0; bx = SEG_CODE0;
    player_touch_regs(t->player);
    si = PLAYER;
    cl = t->result;
    if (t->player != TOUCH_TAKEN) { set_cf(0); set_zf(1); }
}

// @lift 44B5 far plain=mm1_collide
/* al = damage, ah = kind, the box: x cx-dx, y si-di. Returns cl, and ah = the weapon if shots
   could hit it; es = data segment, si = the player or past the explosion's pieces */
void collide_with_player(void)
{
    uint16_t sds = ds;
    Mm1Box b = { cx, dx, si, di };
    uint8_t kind = ah;
    touch_args(al, kind, b);
    es = SEG_DATA0; bx = SEG_CODE0; ds = bx;
    si = PLAYER;
    int how = player_touch();
    player_touch_regs(how);
    if (how == TOUCH_TAKEN) { cl = 1; ds = sds; return; }
    cl = 0;
    if (!(kind & TOUCH_SHOTS)) { set_cf(0); set_zf(1); ds = sds; return; }
    touch_damage = 0;
    for (int k = 0; k < SHOT_COUNT + BLAST_PIECES; k++) {
        si = (uint16_t)(SHOT0 + k * OBJ_SIZE);
        Mm1Obj *s = mm1_shot(k);
        int r = shot_touch(k);
        if (r == TOUCH_NONE) continue;
        box_regs(obj_box(s), s);
        if (r == TOUCH_HURT) mm1_sound_regs(SND_HIT_ENEMY);
    }
    set_cf(0); set_zf(0);
    cl = touch_damage;
    ah = (uint8_t)weapon;
    ds = sds;
}

/* ---- the explosion ---- */

/* the explosion: move and draw its five pieces (each from its own time), they hurt what they
   touch in a box around the middle one, and count it down. The result: what touched the player */
Mm1Touch mm1_explosion_frame(void)
{
    Mm1Touch t = { 0 };
    if (explode_timer == 0) {
        for (int i = 0; i < BLAST_PIECES; i++) mm1_blast(i)->flags &= ~OBJ_ACTIVE;
        t.player = 0xFF;
        return t;
    }
    for (int i = 0; i < BLAST_PIECES; i++) {
        Mm1Obj *b = mm1_blast(i);
        uint8_t at = (uint8_t)(explode_timer - b->phys);
        if (at & 0x80) {
            at += 0x0A;
            if (at & 0x80) continue;                /* not yet */
            if (at == 9) { b->x += b->step_x; b->y += b->step_y; }  /* flying out */
        }
        if (at > 9) continue;
        mm1_sprite_queue(SEG_CODE0, b, blast_frame(at >> 1), 2);
    }
    Mm1Obj *mid = mm1_blast(BLAST_PIECES - 1);
    t = mm1_collide(4, 0, (Mm1Box){ (uint16_t)(mid->x - 0x14), (uint16_t)(mid->x + 0x14),
                                   (uint16_t)(mid->y - 0x14), (uint16_t)(mid->y + 0x14) });
    explode_timer--;
    return t;
}

// @lift 45F6 near plain=mm1_explosion_frame
/* ds = code segment; the registers of collide_with_player, zf = it is over */
void update_explosion(void)
{
    ds = SEG_CODE0;
    ax = SEG_CODE0;
    Mm1Touch t = mm1_explosion_frame();
    if (t.player == 0xFF) {                         /* none */
        al = 0x7F;
        set_cf(0); set_zf(mm1_blast(BLAST_PIECES - 1)->flags == 0);
        return;
    }
    touch_regs(&t);
    set_zf(explode_timer == 0);
}
