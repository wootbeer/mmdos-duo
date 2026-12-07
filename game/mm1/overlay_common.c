/* overlay_common.c - Mega Man (MM1): what the stage overlays share. Each overlay carries its own
 * copy of these routines (random numbers, item drops, the items, the hoppers, blocks, the tiles
 * that come and go, doors and gates), the same code with its own addresses; the C versions take
 * the addresses. And the game's routines as the overlays call them.
 *
 * Plain C (overlay.h, docs/CONVERTING.md): the routines take objects (Mm1Obj) and their
 * overlay's addresses as parameters and leave the registers the original leaves, which reach
 * the entries' returns. The doors' and the screen transitions' routines answer the game in the
 * registers (overlay.h). */
#define GAME_MACHINE                    /* register code in both builds (overlay.h) */
#include "overlay.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char ovl_name[9];

/* the loader has read an overlay: its name is the stage's file name up to the dot
   (stage_file_off to stage_file_dot, in the code segment). Its converted routines are used from now on */
void ovl_loaded(void)
{
    int n = 0;
    for (uint16_t p = stage_file_off; p < stage_file_dot && n < 8; p++) ovl_name[n++] = (char)V8(p);
    ovl_name[n] = 0;
    lift_overlay(ovl_name);
}

/* the loaded overlay's routines, by their offset (each overlay's table, at its end) */
static const OvlRoutine *ovl_routines(void)
{
    static const struct { const char *name; const OvlRoutine *r; } all[] = {
        { "SECUR", ovl_secur_routines }, { "SONIC", ovl_sonic_routines }, { "VOLT", ovl_volt_routines },
        { "DYNA", ovl_dyna_routines }, { "WILEY", ovl_wily_routines },
    };
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++)
        if (!strcmp(all[i].name, ovl_name)) return all[i].r;
    fprintf(stderr, "overlay %s: no routines\n", ovl_name);
    exit(3);
}

/* the loaded overlay's routine at off, and its record (for its time) */
static void (*ovl_routine(uint16_t off, const Lifted **rec))(void)
{
    static const Lifted *last;
    static void (*last_fn)(void);
    if (last && last->off == off && !strcmp(last->overlay, ovl_name)) { *rec = last; return last_fn; }
    for (int i = 0; i < mm1_nlifted; i++) {
        const Lifted *l = &mm1_lifted[i];
        if (l->overlay && l->off == off && !strcmp(l->overlay, ovl_name)) {
            for (const OvlRoutine *r = ovl_routines(); r->fn; r++)
                if (r->off == off) {
                    last = l; last_fn = r->fn;
                    *rec = l;
                    return r->fn;
                }
        }
    }
    fprintf(stderr, "overlay %s: no C routine at %04X\n", ovl_name, off);
    exit(3);
}

/* run the loaded overlay's routine at off: what call word [var] and jmp bx do with the routine
   pointers the overlays keep in variables and tables. Every such routine is in C */
void ovl_call(uint16_t off)
{
    const Lifted *l;
    void (*fn)(void) = ovl_routine(off, &l);
    lift_call_by(l, fn);
}

/* ---- the overlay's entries, as the game calls them (stage_play.h) ----
   The rig calls them far through the game's table (the verifier checks them there); the client
   calls the routine directly, charged by its record */

static void ovl_entry(uint16_t slot)
{
#if GAME_LIFT
    call_far(M16(SEG_CODE0, slot + 2), V16(slot), 0);
#else
    const Lifted *l;
    void (*fn)(void) = ovl_routine(V16(slot), &l);
    CHARGED_BY(l, fn());
#endif
}

/* al != 0: afresh (the rig's al is the caller's, the same). ds = data, es = cx = the overlay */
void mm1_stage_start(int afresh, uint16_t *col, uint16_t *row)
{
#if !GAME_LIFT
    ax = afresh != 0;
#else
    (void)afresh;
#endif
    ds = SEG_DATA0;
    es = SEG_STAGE_BUF;
    cx = SEG_STAGE_BUF;
    ovl_entry(STAGE_START);
    *col = ax; *row = bx;
}

/* ax = the weapon, bx = above, cx, dx = column and row, di = the map index, si = the shot:
   cf if it breaks */
int mm1_stage_can_break(const Mm1Obj *s, uint16_t col, uint16_t row, uint16_t i, uint8_t above)
{
    si = mm1_obj_off(SEG_CODE0, s);
    ax = weapon; bx = above; cx = col; dx = row; di = i;
    ovl_entry(STAGE_BREAK);
    return get_cf();
}

/* al = the screen state, dx = the door: al, bx = the transition, cx:dx the thing blowing up */
Mm1Touched mm1_stage_touch(uint8_t state, uint16_t door)
{
    al = state;
    dx = door;
    ovl_entry(STAGE_TOUCH);
    return (Mm1Touched){ al, bx, cx, dx };
}

/* ax, bx = the camera's tile, cx, dx = its place next frame: al = the state, ah = the tile,
   bx, cx = the scroll, di, dx = the tile's column and row */
Mm1Transition mm1_stage_scroll(void)
{
    ax = cam_tile_x; bx = cam_tile_y; cx = cam_x_next; dx = cam_y_next;
    ovl_entry(STAGE_SCROLL);
    return (Mm1Transition){ al, ah, bx, cx, di, dx };
}

/* ds = data segment (through ax: ah stays its, as the original has it), al = the screen state,
   bx, cx = the camera's tile: cf when the boss is beaten (ax, bx where) */
int mm1_stage_enemies(uint16_t *x, uint16_t *y)
{
    ax = SEG_DATA0; ds = ax;
    al = screen_state;
    bx = cam_tile_x;
    cx = cam_tile_y;
    ovl_entry(STAGE_ENEMIES);
    *x = ax; *y = bx;
    return get_cf();
}

uint16_t rol16(uint16_t v, int n)
{
    return (uint16_t)(v << n | v >> (16 - n));
}

/* ---- the game's routines, as the overlays call them ---- */

Mm1Queued ovl_queue(Mm1Obj *o, uint16_t frame, uint8_t mode)
{
    si = ovl_off(o); di = frame; al = mode;
    Mm1Queued r = mm1_sprite_queue(OVL_SEG, o, frame, mode);
    mm1_queue_regs(&r);
    return r;
}

Mm1Move ovl_move_x(Mm1Obj *o, int16_t step)
{
    si = ovl_off(o); cx = (uint16_t)step;
    Mm1Move r = mm1_obj_move_x(OVL_SEG, o, step);
    mm1_move_x_regs(&r, o->phys);
    return r;
}

Mm1Move ovl_move_y(Mm1Obj *o, int16_t across, int16_t step, int8_t pull)
{
    si = ovl_off(o); bx = (uint16_t)across; cx = (uint16_t)step; ah = (uint8_t)pull;
    Mm1Move r = mm1_obj_move_y(OVL_SEG, o, across, step, pull);
    mm1_move_y_regs(&r, o->phys);
    return r;
}

void ovl_sound(uint16_t n)
{
    mm1_sound_start(n);
    mm1_sound_regs(n);
}

void ovl_sound_keep_ax(uint16_t n)
{
    uint16_t sax = ax;
    ovl_sound(n);
    ax = sax;
}

/* collide_with_player, al = damage, ah = kind, the box: x cx-dx, y si-di: cl = the shots that
   hit, ah = the weapon if shots could hit it, and the rest as the original leaves them (they
   reach the game: the boss's place when a stage ends) */
static void collide_call(void)
{
    uint16_t sds = ds;
    Mm1Touch t = mm1_collide(al, ah, (Mm1Box){ cx, dx, si, di });
    mm1_collide_regs(&t);
    ds = sds;
}

/* collide_with_player for object o in segment seg (the original reaches it and its frame
   through ds): al = its damage, ah = kind, the box from its frame */
static OvlHit collide_in(uint16_t seg, Mm1Obj *o, uint8_t kind)
{
    uint16_t sdi = di, ssi = si;
    const Mm1Frame *f = mm1_obj_frame(seg, o);
    al = o->damage; ah = kind;
    bx = o->frame;
    cx = (uint16_t)(o->x + f->left);
    dx = (uint16_t)(o->x + f->right);
    si = (uint16_t)(o->y + f->top);
    di = (uint16_t)(o->y + f->bottom);
    collide_call();
    OvlHit h = { cl, ah };
    si = ssi; di = sdi;
    return h;
}

OvlHit ovl_collide_obj(Mm1Obj *o, uint8_t kind)
{
    si = ovl_off(o);
    return collide_in(OVL_SEG, o, kind);
}

void ovl_draw_bar(uint16_t column, uint8_t units, uint8_t colour)
{
    di = column; ch = units; cl = colour;
#if GAME_LIFT
    call_far(ovl_header()->draw_bar.seg, ovl_header()->draw_bar.off, 0);
#else
    DRV_ARG(drv_bar, column, bar(column, units, colour));
#endif
}

OvlSaved ovl_enter(void)
{
    OvlSaved s = { ds, di };
    ax = OVL_SEG;
    ds = ax;
    return s;
}

void ovl_leave(OvlSaved s)
{
    di = s.dst;
    ds = s.seg;
}

void ovl_loop_end(uint16_t first, uint16_t last)
{
    for (si = first; si <= last; si += OBJ_SIZE) ;
    flags_zc(0, 0);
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
    ax = r;                                         /* (as the original leaves it, and cmp ah, 80h) */
    if (r >= 0x8000) { flags_zc(r >> 8 == 0x80, 0); return; }   /* half the time, nothing */
    uint16_t slot = C16(d->next_drop);
    Mm1Obj *it = ovl_obj(slot);
    it->frame = drop_frame((uint8_t)(r >> 8));
    it->flags = it->frame == IT_KIND1 ? OBJ_ACTIVE : OBJ_ACTIVE | ITEM_BLINKS;  /* a life does not blink */
    it->x = o->x;
    it->y = o->y;
    it->anim = ITEM_TIME;
    C16(d->next_drop) += OBJ_SIZE;
    if (slot >= d->items_dropped) C16(d->next_drop) = d->items;
    ax = o->y; bx = slot; cx = it->frame;           /* (as the original leaves them) */
    flags_cmp(slot, d->items_dropped);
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

void ovl_can_break(uint16_t first, uint16_t last)
{
    for (bx = first; bx <= last; bx += sizeof(OvlBlock)) {
        OvlBlock *b = (OvlBlock *)&C8(bx);
        if (b->at != di) continue;
        al = b->damage[ax == W_DYNA ? W_VOLT : ax];
        if (al == 0) { flags_zc(1, 0); return; }
        int8_t left = b->energy, hit = (int8_t)al;
        b->energy -= hit;
        flags_zc(left == hit, left <= hit);         /* sub, jg: cf set when it breaks */
        return;
    }
    flags_zc(0, 0);
}

/* put the tile of the step at si into the map (through the header's pointers to the row table
   and the map: ds is left at the map's segment) and, if it is on the screen (the camera's tile
   in v), draw it, hurt the player there, and play its sound. The registers as the original's,
   which the driver and collide_with_player get */
static void flash_step(OvlFlash *v, uint16_t step)
{
    OvlFlashStep *s = (OvlFlashStep *)&C8(step);
    ah = s->tile;
    di = (uint16_t)(s->row << 1);
    ds = ovl_header()->data.seg; bx = ovl_header()->data.off;
    di = (uint16_t)(M16(ds, bx + di) + s->col);
    ds = ovl_header()->map.seg; bx = ovl_header()->map.off;
    SET8(ds, bx + di, ah);
    di = s->col;
    cx = (uint16_t)(s->col - v->cam_col);
    if ((cx & 0x8000) || cx > 0x14) return;
    bx = s->row;
    cx = (uint16_t)(s->row - v->cam_row);
    if ((cx & 0x8000) || cx > 0x0C) return;
    ovl_draw_tile();
    bx = step;
    if (v->hurts & 1) {                             /* the player there is hurt */
        al = v->damage; ah = 0;
        cx = 0; es = cx;
        cx = (uint16_t)(s->col << 4); dx = (uint16_t)(cx + 0x0F);
        si = (uint16_t)(s->row << 4); di = (uint16_t)(si + 0x0F);
        collide_call();
    }
    si = step;
    ax = s->sound;
    if (ax) {
        ovl_sound(ax);
        sh_sound_at(s->sound, (uint16_t)((s->col << 4) + 8));
    }
}

void ovl_flash_tiles(uint16_t vars)
{
    OvlFlash *v = (OvlFlash *)&C8(vars);
    si = v->at;
    if (si == 0) { flags_zc(1, 0); return; }
    for (;;) {
        al = v->count;
        if (v->count != C8(si)) break;              /* the steps of this count, and no more */
        flash_step(v, si);
        si += sizeof(OvlFlashStep);
        if (C8(si) == 0xFF) si = v->start;          /* round again */
    }
    v->at = si;
    v->count++;
    al = v->wrap;
    v->count &= v->wrap;
    flags_zc(v->count == 0, 0);
}

/* ---- doors and screen transitions ---- */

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

void ovl_draw_tile(void)
{
#if GAME_LIFT
    call_far(ovl_header()->draw_tile.seg, ovl_header()->draw_tile.off, 0);
#else
    DRV(drv_map_tile, map_tile(ah, di, bx));
#endif
}

void ovl_sound_8(void)
{
    ovl_sound_keep_ax(SND_GATE);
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

int ovl_gate_steps(const Gate *g)
{
    GateStep r = gate_step(g);
    uint8_t s = C8(g->step);
    switch (r.what) {
    case GATE_WALK:
        ax = 0xC0; bx = g->walk; cx = 0;
        flags_zc(1, 0);
        return 1;
    case GATE_PAST:
        ax = 0;
        flags_zc(s == 0x10, 0);
        return 0;
    }
    ah = r.tile; di = C16(g->col); dx = r.row;
    al = SCREEN_CHANGING; bx = 0; cx = 0;
    uint8_t moved = s <= 4 ? 2 : 0x0E;              /* the step after which the row moves */
    if (s != moved) flags_zc(0, s < moved);
    else flags_zc(C16(g->row) == 0, 0);
    return 1;
}

/* ---- register-era names (overlay.h) ---- */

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
