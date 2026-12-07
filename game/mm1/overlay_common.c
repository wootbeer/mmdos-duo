/* overlay_common.c - Mega Man (MM1): what the stage overlays share. Each overlay carries its own
 * copy of these routines (random numbers, item drops, the items, the hoppers, blocks, the tiles
 * that come and go, doors and gates), the same code with its own addresses; the C versions take
 * the addresses. And the game's routines as the overlays call them, and the overlay's entries
 * as the game calls them.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): the routines take objects (Mm1Obj) and their
 * overlay's addresses as parameters and return what they did; the registers the original
 * leaves (which reach the rig's checked entries) are left in OVL_REGS lines. What reaches the
 * game is carried by value: the events' answers (Mm1Transition), OvlLeft. */
#define GAME_MACHINE                    /* register code in both builds while an overlay is (overlay.h) */
#include "overlay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char ovl_name[9];
OvlLeft ovl_left;

/* the loader has read an overlay: its name is the stage's file name up to the dot
   (stage_file_off to stage_file_dot, in the code segment). Its converted routines are used from now on */
void ovl_loaded(void)
{
    int n = 0;
    for (uint16_t p = stage_file_off; p < stage_file_dot && n < 8; p++) ovl_name[n++] = (char)V8(p);
    ovl_name[n] = 0;
    lift_overlay(ovl_name);
}

/* each overlay's routines by their offset (its table, at its end). A routine found here runs
   charged by its record, as through call_asm: tools/c_calls.py does not follow the lookup (a
   pointer to a compound literal is not a table it reads) */
typedef struct { const char *name; const OvlRoutine *r; } OvlTable;
static const OvlTable *const ovl_tables = (const OvlTable[]){
    { "SECUR", ovl_secur_routines }, { "SONIC", ovl_sonic_routines }, { "VOLT", ovl_volt_routines },
    { "DYNA", ovl_dyna_routines }, { "WILEY", ovl_wily_routines }, { NULL, NULL },
};

/* the loaded overlay's routines */
static const OvlRoutine *ovl_routines(void)
{
    for (const OvlTable *t = ovl_tables; t->name; t++)
        if (!strcmp(t->name, ovl_name)) return t->r;
    fprintf(stderr, "overlay %s: no routines\n", ovl_name);
    exit(3);
}

/* the loaded overlay's routine at off, and its record (for its time) */
static const OvlRoutine *ovl_routine(uint16_t off, const Lifted **rec)
{
    static const Lifted *last;
    static const OvlRoutine *last_r;
    if (last && last->off == off && !strcmp(last->overlay, ovl_name)) { *rec = last; return last_r; }
    for (int i = 0; i < mm1_nlifted; i++) {
        const Lifted *l = &mm1_lifted[i];
        if (l->overlay && l->off == off && !strcmp(l->overlay, ovl_name)) {
            for (const OvlRoutine *r = ovl_routines(); r->off; r++)
                if (r->off == off) {
                    last = l; last_r = r;
                    *rec = l;
                    return r;
                }
        }
    }
    fprintf(stderr, "overlay %s: no C routine at %04X\n", ovl_name, off);
    exit(3);
}

/* run the loaded overlay's routine at off as register code: what call word [var] and jmp bx do
   with the routine pointers the overlays keep in variables and tables (the overlays not plain
   yet) */
void ovl_call(uint16_t off)
{
    const Lifted *l;
    const OvlRoutine *r = ovl_routine(off, &l);
    lift_call_by(l, r->fn);
}

/* A routine reached by its offset runs as lift_call_by runs one, charged by its record; it takes
   a function without parameters, so the plain function's are here while it runs (a routine
   that runs another, an event its end, reads them first) */
static struct { const OvlRoutine *r; Mm1Transition *t; const OvlCamera *cam; OvlStart start; } ovl_now;

static void ovl_now_run(void)
{
    const OvlRoutine *r = ovl_now.r;
    Mm1Transition *t = ovl_now.t;
    const OvlCamera *cam = ovl_now.cam;
    if (r->event) r->event(t, cam);
    else if (r->end) r->end(t);
    else if (r->restart) {
        OvlStart p = r->restart();
        ovl_now.start = p;
    } else {
        fprintf(stderr, "overlay %s: %04X is register code\n", ovl_name, r->off);
        exit(3);
    }
}

static void ovl_run(uint16_t off, Mm1Transition *t, const OvlCamera *cam)
{
    const Lifted *l;
    ovl_now.r = ovl_routine(off, &l);
    ovl_now.t = t;
    ovl_now.cam = cam;
    lift_call_by(l, ovl_now_run);
}

void ovl_run_event(uint16_t off, Mm1Transition *t, const OvlCamera *cam)
{
    ovl_run(off, t, cam);
}

void ovl_run_end(uint16_t off, Mm1Transition *t)
{
    ovl_run(off, t, NULL);
}

OvlStart ovl_run_restart(uint16_t off)
{
    ovl_run(off, NULL, NULL);
    return ovl_now.start;
}

/* ---- the overlay's entries, as the game calls them (stage_play.h) ----
   The rig calls them far through the game's table (the verifier checks them there); the client
   calls the plain function directly, charged by its record (register code for an overlay that
   is not plain yet) */

#if GAME_LIFT
static void ovl_entry(uint16_t slot)
{
    call_far(M16(SEG_CODE0, slot + 2), V16(slot), 0);
}
#else
static const OvlRoutine *ovl_entry(uint16_t slot, const Lifted **l)
{
    return ovl_routine(V16(slot), l);
}
#endif

/* al != 0: afresh (the rig's al is the caller's, the same). ds = data, es = cx = the overlay */
void mm1_stage_start(int afresh, uint16_t *col, uint16_t *row)
{
#if GAME_LIFT
    (void)afresh;
    ds = SEG_DATA0;
    es = SEG_STAGE_BUF;
    cx = SEG_STAGE_BUF;
    ovl_entry(STAGE_START);
    *col = ax; *row = bx;
#else
    const Lifted *l;
    const OvlRoutine *r = ovl_entry(STAGE_START, &l);
    if (r->start) {
        OvlStart p;
        CHARGED_BY(l, p = r->start(afresh));
        *col = p.col; *row = p.row;
        return;
    }
    ax = afresh != 0;
    ds = SEG_DATA0;
    es = SEG_STAGE_BUF;
    cx = SEG_STAGE_BUF;
    CHARGED_BY(l, r->fn());
    *col = ax; *row = bx;
#endif
}

/* ax = the weapon, bx = above, cx, dx = column and row, di = the map index, si = the shot:
   cf if it breaks */
int mm1_stage_can_break(const Mm1Obj *s, uint16_t col, uint16_t row, uint16_t i, uint8_t above)
{
#if GAME_LIFT
    si = mm1_obj_off(SEG_CODE0, s);
    ax = weapon; bx = above; cx = col; dx = row; di = i;
    ovl_entry(STAGE_BREAK);
    return get_cf();
#else
    const Lifted *l;
    const OvlRoutine *r = ovl_entry(STAGE_BREAK, &l);
    if (r->can_break) {
        int b;
        CHARGED_BY(l, b = r->can_break(weapon, i));
        return b;
    }
    si = mm1_obj_off(SEG_CODE0, s);
    ax = weapon; bx = above; cx = col; dx = row; di = i;
    CHARGED_BY(l, r->fn());
    return get_cf();
#endif
}

/* al = the screen state, dx = the door: al, bx = the transition, cx:dx the thing blowing up */
Mm1Touched mm1_stage_touch(uint8_t state, uint16_t door)
{
#if GAME_LIFT
    al = state;
    dx = door;
    ovl_entry(STAGE_TOUCH);
    return (Mm1Touched){ al, bx, cx, dx };
#else
    const Lifted *l;
    const OvlRoutine *r = ovl_entry(STAGE_TOUCH, &l);
    if (r->touch) {
        Mm1Touched t;
        CHARGED_BY(l, t = r->touch(state, door));
        return t;
    }
    al = state;
    dx = door;
    CHARGED_BY(l, r->fn());
    return (Mm1Touched){ al, bx, cx, dx };
#endif
}

/* ax, bx = the camera's tile, cx, dx = its place next frame: al = the state, ah = the tile,
   bx, cx = the scroll, di, dx = the tile's column and row */
Mm1Transition mm1_stage_scroll(void)
{
#if GAME_LIFT
    ax = cam_tile_x; bx = cam_tile_y; cx = cam_x_next; dx = cam_y_next;
    ovl_entry(STAGE_SCROLL);
    return (Mm1Transition){ al, ah, bx, cx, di, dx };
#else
    const Lifted *l;
    const OvlRoutine *r = ovl_entry(STAGE_SCROLL, &l);
    if (r->event) {
        /* what the event does not set is what the game gave it (di: the game's, never read
           back: a tile to draw comes with its column) */
        OvlCamera cam = { cam_tile_x, cam_tile_y, cam_x_next, cam_y_next };
        Mm1Transition t = { (uint8_t)cam.col, (uint8_t)(cam.col >> 8), cam.row, cam.x, 0, cam.y };
        CHARGED_BY(l, r->event(&t, &cam));
        return t;
    }
    ax = cam_tile_x; bx = cam_tile_y; cx = cam_x_next; dx = cam_y_next;
    CHARGED_BY(l, r->fn());
    return (Mm1Transition){ al, ah, bx, cx, di, dx };
#endif
}

/* ds = data segment (through ax: ah stays its, as the original has it), al = the screen state,
   bx, cx = the camera's tile: cf when the boss is beaten (ax, bx where) */
int mm1_stage_enemies(uint16_t *x, uint16_t *y)
{
#if GAME_LIFT
    ax = SEG_DATA0; ds = ax;
    al = screen_state;
    bx = cam_tile_x;
    cx = cam_tile_y;
    ovl_left = (OvlLeft){ ah, bx };
    ovl_entry(STAGE_ENEMIES);
    *x = ax; *y = bx;
    return get_cf();
#else
    const Lifted *l;
    const OvlRoutine *r = ovl_entry(STAGE_ENEMIES, &l);
    if (r->enemies) {
        OvlFrame f;
        ovl_left = (OvlLeft){ (uint8_t)(SEG_DATA0 >> 8), cam_tile_x };
        CHARGED_BY(l, f = r->enemies(screen_state, cam_tile_x, cam_tile_y));
        *x = f.x; *y = f.y;
        return f.over;
    }
    ax = SEG_DATA0; ds = ax;
    al = screen_state;
    bx = cam_tile_x;
    cx = cam_tile_y;
    CHARGED_BY(l, r->fn());
    *x = ax; *y = bx;
    return get_cf();
#endif
}

#if GAME_LIFT
/* ---- the rig's wrappers of the plain routines: the registers the game gives, and what it reads
   back (the other registers are what the plain code left in its REGS lines) ---- */

void ovl_event_regs(OvlEventFn *fn)
{
    OvlCamera cam = { ax, bx, cx, dx };
    Mm1Transition t = { al, ah, bx, cx, di, dx };
    fn(&t, &cam);
    al = t.state;
    if (!(t.state & SCREEN_CHANGING)) return;
    ah = t.tile; bx = t.right; cx = t.down;
    if (t.tile) { di = t.col; dx = t.row; }
}

void ovl_end_regs(OvlEndFn *fn)
{
    Mm1Transition t = { al, ah, bx, cx, di, dx };
    fn(&t);
}

void ovl_touch_regs(Mm1Touched (*fn)(uint8_t state, uint16_t door))
{
    Mm1Touched r = fn(al, dx);
    al = r.state; bx = r.transition;
    if (r.state & TOUCH_BLOWS_UP) { cx = r.seg; dx = r.off; }
}

void ovl_start_regs(OvlStart (*fn)(int afresh))
{
    OvlStart p = fn(al);
    ax = p.col; bx = p.row;
}

void ovl_restart_regs(OvlStart (*fn)(void))
{
    OvlStart p = fn();
    ax = p.col; bx = p.row;
}

void ovl_break_regs(int (*fn)(uint16_t arm, uint16_t at))
{
    set_cf(fn(ax, di));
}

/* (ovl_left starts from the registers: the client's mm1_stage_enemies starts it as the game
   sets them) */
void ovl_enemies_regs(OvlFrame (*fn)(uint8_t screen, uint16_t col, uint16_t row))
{
    ovl_left = (OvlLeft){ ah, bx };
    OvlFrame f = fn(al, bx, cx);
    if (f.over) { ax = f.x; bx = f.y; }
    set_cf(f.over);
}
#endif

uint16_t rol16(uint16_t v, int n)
{
    return (uint16_t)(v << n | v >> (16 - n));
}

/* ---- the game's routines, as the overlays call them ---- */

Mm1Queued ovl_queue(Mm1Obj *o, uint16_t frame, uint8_t mode)
{
    OVL_REGS(si = ovl_off(o); di = frame; al = mode);
    Mm1Queued r = mm1_sprite_queue(OVL_SEG, o, frame, mode);
    OVL_REGS(mm1_queue_regs(&r));
    ovl_left = (OvlLeft){ (uint8_t)(mm1_queue_ax(&r) >> 8), mm1_queue_bx(&r) };
    return r;
}

Mm1Move ovl_move_x(Mm1Obj *o, int16_t step)
{
    OVL_REGS(si = ovl_off(o); cx = (uint16_t)step);
    Mm1Move r = mm1_obj_move_x(OVL_SEG, o, step);
    OVL_REGS(mm1_move_x_regs(&r, o->phys));
    ovl_left = (OvlLeft){ mm1_move_x_ah(&r, ovl_left.ax_high), mm1_move_x_bx(&r) };
    return r;
}

Mm1Move ovl_move_y(Mm1Obj *o, int16_t across, int16_t step, int8_t pull)
{
    OVL_REGS(si = ovl_off(o); bx = (uint16_t)across; cx = (uint16_t)step; ah = (uint8_t)pull);
    Mm1Move r = mm1_obj_move_y(OVL_SEG, o, across, step, pull);
    OVL_REGS(mm1_move_y_regs(&r, o->phys));
    ovl_left = (OvlLeft){ mm1_move_y_ah(&r, (uint8_t)pull), mm1_move_y_bx(&r) };
    return r;
}

void ovl_sound(uint16_t n)
{
    mm1_sound_start(n);
    OVL_REGS(mm1_sound_regs(n));
    ovl_left.ax_high = mm1_sound_ah(n);
}

void ovl_sound_keep_ax(uint16_t n)
{
    uint8_t was = ovl_left.ax_high;
#if GAME_REGS
    uint16_t sax = ax;
#endif
    ovl_sound(n);
    OVL_REGS(ax = sax);
    ovl_left.ax_high = was;
}

/* collide_with_player: the damage, kind and box. Returns its cl (the shots that hit, or 1 an
   item taken) and ah (with shots, the weapon); the registers as the original leaves them (they
   reach the game: OvlLeft). ds kept */
static OvlHit ovl_collide_box(uint8_t damage, uint8_t kind, Mm1Box b)
{
    Mm1Touch t = mm1_collide(damage, kind, b);
#if GAME_REGS
    uint16_t sds = ds;
    mm1_collide_regs(&t);
    ds = sds;
#endif
    uint8_t arm = mm1_collide_ah(&t);
    ovl_left = (OvlLeft){ arm, mm1_collide_bx(&t) };
    return (OvlHit){ t.player == TOUCH_TAKEN ? 1 : t.shots ? t.result : 0, arm };
}

/* collide_with_player for object o in segment seg (the original reaches it and its frame
   through ds): its damage, kind, the box of its frame (and bx its frame); si, di kept */
static OvlHit collide_in(uint16_t seg, Mm1Obj *o, uint8_t kind)
{
    const Mm1Frame *f = mm1_obj_frame(seg, o);
#if GAME_REGS
    uint16_t sdi = di, ssi = si;
#endif
    OvlHit h = ovl_collide_box(o->damage, kind, (Mm1Box){ (uint16_t)(o->x + f->left), (uint16_t)(o->x + f->right),
                                                  (uint16_t)(o->y + f->top), (uint16_t)(o->y + f->bottom) });
    OVL_REGS(si = ssi; di = sdi);
    return h;
}

OvlHit ovl_collide_obj(Mm1Obj *o, uint8_t kind)
{
    OVL_REGS(si = ovl_off(o));
    return collide_in(OVL_SEG, o, kind);
}

void ovl_draw_bar(uint16_t column, uint8_t units, uint8_t colour)
{
#if GAME_LIFT
    di = column; ch = units; cl = colour;
    call_far(ovl_header()->draw_bar.seg, ovl_header()->draw_bar.off, 0);
#else
    OVL_REGS(di = column; ch = units; cl = colour);
    DRV_ARG(drv_bar, column, bar(column, units, colour));
#endif
}

void ovl_draw_tile(uint8_t tile, uint16_t col, uint16_t row)
{
#if GAME_LIFT
    ah = tile; di = col; bx = row;
    call_far(ovl_header()->draw_tile.seg, ovl_header()->draw_tile.off, 0);
#else
    OVL_REGS(ah = tile; di = col; bx = row);
    DRV(drv_map_tile, map_tile(tile, col, row));
#endif
}

OvlSaved ovl_enter(void)
{
    OvlSaved s = { 0, 0 };
#if GAME_REGS
    s = (OvlSaved){ ds, di };
    ax = OVL_SEG;
    ds = ax;
#endif
    ovl_left.ax_high = (uint8_t)(OVL_SEG >> 8);
    return s;
}

void ovl_leave(OvlSaved s)
{
    OVL_REGS(di = s.dst; ds = s.seg);
    (void)s;
}

void ovl_loop_end(uint16_t first, uint16_t last)
{
    OVL_REGS(for (si = first; si <= last; si += OBJ_SIZE) ; flags_zc(0, 0));
    (void)first; (void)last;
}

/* ---- random numbers, drops, bursts ---- */

uint16_t ovl_rand_next(uint16_t seed)
{
    C16(seed) = (uint16_t)(C16(seed) * 0xE51Du + 0x3619);
    return C16(seed);
}

/* the item a drop leaves, by the random number's high byte: big weapon energy (most), small
   energy, big energy, small weapon energy, a life (1 in 64) */
static uint16_t drop_frame(uint8_t r)
{
    return r >= 0x58 ? IT_KIND6 : r >= 0x30 ? IT_KIND4 : r >= 0x18 ? IT_KIND5 : r >= 4 ? IT_KIND3 : IT_KIND1;
}

void ovl_drop(const OvlDrops *d, Mm1Obj *o)
{
    o->flags &= ~OBJ_ACTIVE;
    uint16_t r = ovl_rand_next(d->seed);
    ovl_leaves_ax(r);                               /* (as the original leaves it, and cmp ah, 80h) */
    if (r >= 0x8000) { OVL_REGS(flags_zc(r >> 8 == 0x80, 0)); return; }  /* half the time, nothing */
    uint16_t slot = C16(d->next_drop);
    Mm1Obj *it = ovl_obj(slot);
    it->frame = drop_frame((uint8_t)(r >> 8));
    it->flags = it->frame == IT_KIND1 ? OBJ_ACTIVE : OBJ_ACTIVE | ITEM_BLINKS;  /* a life does not blink */
    it->x = o->x;
    it->y = o->y;
    it->anim = ITEM_TIME;
    C16(d->next_drop) += OBJ_SIZE;
    if (slot >= d->items_dropped) C16(d->next_drop) = d->items;
    ovl_leaves_ax(o->y);                            /* (as the original leaves them) */
    ovl_leaves_bx(slot);
    OVL_REGS(cx = it->frame; flags_cmp(slot, d->items_dropped));
}

int ovl_burst(const OvlDrops *d, Mm1Obj *o)
{
    uint8_t t = --o->timer;
    if (t & 0x80) {
        ovl_drop(d, o);
        return 1;
    }
    if (parity_even(t)) o->frame -= FRAME_SIZE;
    return 0;
}

void ovl_beaten(Mm1Obj *o)
{
    o->energy = 0;
    o->frame = FR_BURST;
    o->timer = BURST_STEPS;
}

/* ---- the items ---- */

/* an item's kind for collide_with_player, from its frame */
static uint8_t item_kind(uint16_t frame)
{
    static const uint16_t frames[5] = { IT_KIND1, IT_KIND2, IT_KIND3, IT_KIND4, IT_KIND5 };
    uint8_t k = 1;
    while (k <= 5 && frame != frames[k - 1]) k++;
    return k;
}

void ovl_update_items(uint16_t first, uint16_t drops_last, uint16_t last, uint16_t screen_var)
{
    OvlSaved s = ovl_enter();
    for (uint16_t off = first; off <= last; off += OBJ_SIZE) {
        Mm1Obj *it = ovl_obj(off);
        if (!(it->flags & OBJ_ACTIVE)) continue;
        uint16_t frame = it->frame;
        if ((it->flags & ITEM_BLINKS) && (it->anim & 2)) frame += FRAME_SIZE;  /* the empty frame after it */
        ovl_queue(it, frame, QUEUE_OPAQUE);
        if (C8(screen_var) & OVL_FROZEN) continue;
        if (off <= drops_last && --it->anim == 0) {     /* a dropped one's time is up */
            it->flags &= ~OBJ_ACTIVE;
            continue;
        }
        it->y += ovl_move_y(it, 0, 0, PULL_ITEM).move;
        if (ovl_collide_obj(it, item_kind(it->frame)).hits) it->flags &= ~OBJ_ACTIVE;   /* taken */
    }
    ovl_loop_end(first, last);
    ovl_leave(s);
}

/* ---- the hoppers ---- */

void ovl_hoppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t move_x, uint16_t stand, uint16_t hop)
{
    OvlSaved s = ovl_enter();
    for (uint16_t off = first; off <= last; off += OBJ_SIZE) {
        Mm1Obj *o = ovl_obj(off);
        if (!(o->flags & OBJ_ACTIVE)) continue;
        ovl_queue(o, o->frame, QUEUE_FRONT);
        if (ovl_frozen(d)) continue;
        if (o->energy == 0) { ovl_burst(d, o); continue; }
        CS16(move_x) = 0;
        CS16(move_x + 2) = 0;
        if (!(o->state & OVL_IN_AIR)) {             /* standing: it hops when its wait is over */
            o->frame = stand;
            if (--o->anim == 0) {
                o->anim = (uint8_t)((rol16(ovl_rand_next(d->seed), 3) & 7) + 8);
                o->frame = hop;
                o->state = OVL_IN_AIR;
                CS16(move_x + 2) = -0x0D;
                o->facing = o->x >= ovl_player()->x ? 0xFF : 0;      /* toward the player */
                if (o->x > o->var[0]) o->facing = 0xFF;             /* but not past its limits */
                else if (o->x <= o->var[1]) o->facing = 0;
            }
        }
        if (o->state & OVL_IN_AIR) CS16(move_x) = (o->facing & 0x80) ? -8 : 8;
        Mm1Move mx = ovl_move_x(o, CS16(move_x));
        o->x += mx.move;
        Mm1Move my = ovl_move_y(o, 0, CS16(move_x + 2), PULL_JUMP);
        o->y += my.move;
        if (my.hit == 0 && mx.hit != 0) o->facing = ~o->facing;     /* a wall, in the air */
        if (ovl_collide_obj(o, HIT_SHOTS).hits) ovl_beaten(o);
    }
    ovl_loop_end(first, last);
    ovl_leave(s);
}

/* ---- blocks, and the tiles that come and go ---- */

int ovl_breaks(uint16_t first, uint16_t last, uint16_t arm, uint16_t at)
{
    uint16_t b;
    for (b = first; b <= last; b += sizeof(OvlBlock)) {
        OvlBlock *k = (OvlBlock *)&C8(b);
        if (k->at != at) continue;
        uint8_t hit = k->damage[arm == W_DYNA ? W_VOLT : arm];
        OVL_REGS(bx = b; al = hit);
        if (hit == 0) { OVL_REGS(flags_zc(1, 0)); return 0; }
        int8_t left = k->energy;
        k->energy -= hit;
        OVL_REGS(flags_zc(left == (int8_t)hit, left <= (int8_t)hit));     /* sub, jg: cf set when it breaks */
        return left <= (int8_t)hit;
    }
    OVL_REGS(bx = b; flags_zc(0, 0));
    return 0;
}

/* step `step` of the script: its tile into the map (through the header's pointers to the row
   table and the map: the rig's ds is left at the map's segment) and, if it is on the screen (the
   camera's tile in v), drawn, hurting the player there, with its sound */
static void flash_step(OvlFlash *v, uint16_t step)
{
    const OvlFlashStep *s = (const OvlFlashStep *)&C8(step);
    MAP8(MAP_ROW(s->row) + s->col) = s->tile;
    ovl_left = (OvlLeft){ s->tile, ovl_header()->map.off };
    uint16_t dcol = (uint16_t)(s->col - v->cam_col), drow = (uint16_t)(s->row - v->cam_row);
    OVL_REGS(ah = s->tile; ds = ovl_header()->map.seg; bx = ovl_header()->map.off; di = s->col; cx = dcol);
    if ((dcol & 0x8000) || dcol > 0x14) return;
    ovl_left.bx_word = s->row;
    OVL_REGS(bx = s->row; cx = drow);
    if ((drow & 0x8000) || drow > 0x0C) return;
    ovl_draw_tile(s->tile, s->col, s->row);
    ovl_leaves_bx(step);
    if (v->hurts & 1) {                             /* the player there is hurt */
        uint16_t x = (uint16_t)(s->col << 4), y = (uint16_t)(s->row << 4);
        ovl_collide_box(v->damage, 0, (Mm1Box){ x, (uint16_t)(x + 0x0F), y, (uint16_t)(y + 0x0F) });
    }
    OVL_REGS(si = step);
    ovl_leaves_ax(s->sound);
    if (s->sound) {
        ovl_sound(s->sound);
        sh_sound_at(s->sound, (uint16_t)((s->col << 4) + 8));
    }
}

void ovl_flash_tiles(uint16_t vars)
{
    OvlFlash *v = (OvlFlash *)&C8(vars);
    uint16_t at = v->at;
    OVL_REGS(si = at);
    if (at == 0) { OVL_REGS(flags_zc(1, 0)); return; }
    while (v->count == C8(at)) {                    /* the steps of this count, and no more */
        flash_step(v, at);
        at += sizeof(OvlFlashStep);
        if (C8(at) == 0xFF) at = v->start;          /* round again */
        OVL_REGS(si = at);
    }
    v->at = at;
    v->count++;
    OVL_REGS(al = v->wrap);
    v->count &= v->wrap;
    OVL_REGS(flags_zc(v->count == 0, 0));
}

/* ---- doors and screen transitions ---- */

Mm1Touched ovl_touched(const OvlDoors *d, uint8_t state, uint16_t door)
{
    OVL_REGS(ah = 0; bx = d->none; si = 0);
    /* none: the transition that does nothing (cx is the game's: it is read back only with
       TOUCH_BLOWS_UP, which no state the game keeps has) */
    if (door == 0) { OVL_REGS(flags_zc(1, 0)); return (Mm1Touched){ state, d->none, 0, 0 }; }
    uint16_t event = d->none, k;
    for (k = 0;; k += 2) {
        if (door == C16(d->tiles + k)) {
            C8(d->step) = 0;
            event = C16(d->events + k);
            state = SCREEN_CHANGING;
            break;
        }
        if (C16(d->tiles + k) == 0xFFFF) break;
    }
    OVL_REGS(si = k; bx = event; al = state);
    /* the registers as the event gets them: ax the state, bx the event, dx the door (cx, di the
       game's, which it does not read back) */
    Mm1Transition t = { state, 0, event, 0, 0, door };
    const OvlCamera cam = { state, event, 0, door };
    ovl_run_event(event, &t, &cam);
    return (Mm1Touched){ t.state, t.right, t.down, t.row };
}

void ovl_none(Mm1Transition *t, const OvlCamera *cam)
{
    (void)cam;
    ovl_answer(t, 0);
    OVL_REGS(flags_zc(1, 0));
}

void ovl_answer(Mm1Transition *t, uint16_t state)
{
    t->state = (uint8_t)state;
    t->tile = (uint8_t)(state >> 8);
    OVL_REGS(ax = state);
}

void ovl_answer_wait(Mm1Transition *t)
{
    t->state = SCREEN_CHANGING;
    t->right = 0;
    t->down = 0;
    OVL_REGS(al = SCREEN_CHANGING; bx = 0; cx = 0);
}

void ovl_answer_tile(Mm1Transition *t, uint8_t tile, uint16_t col, uint16_t row)
{
    ovl_answer_wait(t);
    t->tile = tile;
    t->col = col;
    t->row = row;
    OVL_REGS(ah = tile; di = col; dx = row);
}

void ovl_answer_walk(Mm1Transition *t, uint16_t state, uint16_t right, uint16_t down)
{
    ovl_answer(t, state);
    t->right = right;
    t->down = down;
    OVL_REGS(bx = right; cx = down);
}

/* how a gate's step went: a tile drawn (at the row it had), the player walked, or past them */
enum { GATE_TILE, GATE_WALK, GATE_PAST };
typedef struct { int what; uint8_t tile; uint16_t row; } GateStep;

/* a gate's step: the step on, the row up after the first opening tile and down after the
   first closing one, the sound before it closes */
static GateStep gate_step(const Gate *g)
{
    GateStep r = { GATE_TILE, 0, C16(g->row) };
    uint8_t s = C8(g->step);
    if (s < 4) {                                    /* opening */
        r.tile = !(s & 1) ? g->open_even : !(s & 2) ? g->open_odd : g->open_odd2;
        if (++C8(g->step) == 2) C16(g->row)--;
        return r;
    }
    if (s < 0x0C) {                                 /* the player walks in */
        C8(g->step)++;
        r.what = GATE_WALK;
        return r;
    }
    if (s == 0x0C) ovl_sound_keep_ax(SND_GATE);
    if (s >= 0x10) { r.what = GATE_PAST; return r; }
    r.tile = s & 1 ? g->close_odd : g->close_even;  /* closing */
    if (++C8(g->step) == 0x0E) C16(g->row)++;
    return r;
}

int ovl_gate_step(const Gate *g, Mm1Transition *t)
{
    GateStep r = gate_step(g);
    uint8_t s = C8(g->step);
    switch (r.what) {
    case GATE_WALK:
        ovl_answer_walk(t, 0xC0, g->walk, 0);
        OVL_REGS(flags_zc(1, 0));
        return 1;
    case GATE_PAST:
        ovl_answer(t, 0);
        OVL_REGS(flags_zc(s == 0x10, 0));
        return 0;
    }
    ovl_answer_tile(t, r.tile, C16(g->col), r.row);
    uint8_t moved = s <= 4 ? 2 : 0x0E;              /* the step after which the row moves */
    OVL_REGS(if (s != moved) flags_zc(0, s < moved); else flags_zc(C16(g->row) == 0, 0));
    (void)moved;
    return 1;
}

/* ---- register-era names (overlay.h), for the overlays not plain yet ---- */

/* the registers an event's answer gives back (as ovl_event_regs, in both builds) */
static void answer_regs(const Mm1Transition *t)
{
    al = t->state;
    if (!(t->state & SCREEN_CHANGING)) return;
    ah = t->tile; bx = t->right; cx = t->down;
    if (t->tile) { di = t->col; dx = t->row; }
}

int ovl_gate_steps(const Gate *g)
{
    Mm1Transition t = { al, ah, bx, cx, di, dx };
    int r = ovl_gate_step(g, &t);
    answer_regs(&t);
    return r;
}

void ovl_can_break(uint16_t first, uint16_t last)
{
    set_cf(ovl_breaks(first, last, ax, di));
}

void ovl_touch(uint16_t tiles, uint16_t events, uint16_t none, uint16_t step_var)
{
    ah = 0;
    bx = none;
    si = 0;
    if (dx == 0) { flags_zc(1, 0); return; }
    for (;; si += 2) {
        if (dx == C16(tiles + si)) {
            C8(step_var) = ah;
            bx = C16(events + si);
            al = SCREEN_CHANGING;
            break;
        }
        if (C16(tiles + si) == 0xFFFF) break;
    }
    ovl_call(bx);
}

void ovl_no_transition(void)
{
    ax = 0;
    flags_zc(1, 0);
}

void ovl_rand(uint16_t seed)
{
    uint16_t lo = (uint16_t)(C16(seed) * 0xE51Du);
    ax = ovl_rand_next(seed);
    flags_add(lo, 0x3619);
}

void ovl_drop_item(uint16_t seed, uint16_t next_slot, uint16_t first, uint16_t last)
{
    const OvlDrops d = { seed, next_slot, first, last, 0 };
    ovl_drop(&d, ovl_obj(si));
}

void ovl_collide(void)
{
    collide_in(ds, mm1_obj(ds, si), ah);
}

void ovl_kill(void)
{
    ovl_beaten(ovl_obj(si));
}

int ovl_burst_drop(const OvlDrops *d)
{
    Mm1Obj *o = ovl_obj(si);
    uint8_t t = (uint8_t)(o->timer - 1);
    uint16_t frame = o->frame;
    if (ovl_burst(d, o)) return 1;
    if (parity_even(t)) flags_cmp(frame, FRAME_SIZE);  /* the flags of its sub, or its dec */
    else flags_zc(t == 0, 0);
    return 0;
}
