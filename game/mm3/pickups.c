/* pickups.c - Mega Man 3: the shared object helpers (hit box, damage, item drops), the
 * energy items, breakable blocks, the restart point and a few empty handlers (80F0-8338).
 *
 * Plain C, with @lift wrappers for register code (see player_move.c). The enemies (register
 * code still) call the wrappers; the object loop runs the item handler through its wrapper. */
#include "player.h"

#define RAND_NEXT       0x5F0A          /* register code: ax = the next random number */

#if GAME_LIFT
/* the flags of the last add or sub of the original's box routine (8143), for the wrappers */
void obj_box_flags(const Mm3Obj *o, uint16_t anim)
{
    const Mm3Frame *f = frame_at(anim);
    if (!(o->facing & 0x80)) flags_add16(o->x, (uint16_t)f->right);
    else flags_cmp16(o->x, (uint16_t)f->left);
}
#endif

/* ---- breakable blocks ---- */

/* the tile at map index cell, as the original reads it (the offset into the map's segment
   wraps at 64K: the test that makes breakable_hit a handler gives it any index) */
static uint8_t block_tile(uint16_t cell)
{
    return M8(map_seg(), (uint16_t)(offsetof(Mm3Map, cell) + cell));
}

/* a shot hit the breakable block at map index cell: if it is one of the blocks that take more
   than one hit, it loses one. 1 if it breaks now (and if its tile has BREAK_COUNTED,
   breakables_done counts it). The tests reach it only as an object handler (mm3_p2_objects) */
int breakable_hits(uint16_t cell)
{
    uint16_t n = breakables_n;
    for (uint16_t k = 0; k < n; k++) {
        Mm3Breakable *b = breakable_at(k);
        if (b->cell != cell) continue;
        int8_t was = b->hits;
        b->hits = (int8_t)(was - 1);
        if (was > 1) return 0;
        if (mm3_map()->breaks[block_tile(cell)] & BREAK_COUNTED) breakables_done++;
        return 1;
    }
    return 0;
}

#if GAME_LIFT
// @lift 80F0 near plain=breakable_hits
/* di = the map index (es = the map): cf = it breaks. As the original: bx = its tile if it broke,
   else the entry it counted down or the end of the list (unless the list is empty); zf from the
   last count */
void breakable_hit(void)
{
    uint16_t n = breakables_n, k = 0;
    while (k < n && breakable_at(k)->cell != di) k++;
    int broke = breakable_hits(di);
    if (n == 0) { set_cf(0); return; }                      /* zf as it came */
    if (k == n) { bx = (uint16_t)(BREAKABLES + 3 * n); set_zf(bx == 0); set_cf(0); return; }
    if (!broke) { bx = (uint16_t)(BREAKABLES + 3 * k); set_zf(0); set_cf(0); return; }
    bx = block_tile(di);
    if (mm3_map()->breaks[bx] & BREAK_COUNTED) set_zf(breakables_done == 0);
    else set_zf(1);
    set_cf(1);
}
#endif /* GAME_LIFT */

/* ---- the restart point ---- */

/* the last marked tile the player touched (hit_map_index), when it is a new one, becomes the
   restart point: its column and row. 1 if it did. Called after the player's frame; the player
   touches no new marked tile in the tests */
int restart_track(void)
{
    uint16_t i = hit_map_index;
    if (i == 0 || i == restart_cell) return 0;
    restart_cell = i;
    restart_col = i % map_stride;
    restart_row = i / map_stride;
    return 1;
}

#if GAME_LIFT
// @lift 8121 near plain=restart_track
/* ax = hit_map_index; if it split it: ax = the row, dx = the column. zf set, cf clear (from
   or ax,ax, cmp or the xor dx,dx before the div) */
void hit_tile_locate(void)
{
    ax = hit_map_index;
    if (restart_track()) { ax = restart_row; dx = restart_col; }
    set_cf(0); set_zf(1);
}

// @lift 813F near
/* an empty handler that clears ax. Nothing calls it; mm3_p2_objects makes it an object handler to check it */
void handler_zero_ax(void)
{
    ax = 0;
    flags_logic(0);
}

// @lift 8142 near
/* an empty handler. Nothing calls it; mm3_p2_objects makes it an object handler to check it */
void handler_nothing(void)
{
}
#endif /* GAME_LIFT */

/* ---- the hit box ---- */

/* set the object's hit box from its position and animation frame (mirrored when it faces left) */
void obj_box_from_frame(Mm3Obj *o, uint16_t anim)
{
    const Mm3Frame *f = frame_at(anim);
    o->top = o->y + f->top;
    o->bottom = o->y + f->bottom;
    if (!(o->facing & 0x80)) {
        o->left = o->x + f->left;
        o->right = o->x + f->right;
    } else {
        o->left = o->x - f->right;
        o->right = o->x - f->left;
    }
}

#if GAME_LIFT
// @lift 8143 near plain=obj_box_from_frame
/* si = the object, di = the frame. ax, bx kept */
void obj_set_box(void)
{
    obj_box_from_frame(obj_at(si), di);
    obj_box_flags(obj_at(si), di);
}
#endif /* GAME_LIFT */

/* ---- items ---- */

/* the items' frames, by what the player gets (enemy_touch's item numbers, ITEM_*) */
#define ANIM_ITEM_LIFE          0x0D19
#define ANIM_ITEM_TANK          0x0D2B
#define ANIM_ITEM_HEALTH_BIG    0x0D3D
#define ANIM_ITEM_HEALTH        0x0D61
#define ANIM_ITEM_ENERGY_BIG    0x0D85
#define ANIM_ITEM_ENERGY        0x0DA9
#define ITEM_HANDLER            0x81E9  /* item_run */
#define ITEM_TIME               0x80    /* frames until a dropped item vanishes (in step) */
/* an item's flags; the energy ones have two frames, shown in turn; placed in the stage, it
   stays until collected */
#define ITEM_FLAGS              (OBJ_ACTIVE | OBJ_PRESENT)
#define ITEM_TWO_FRAMES         OBJ_GONE
#define ITEM_STAYS              OBJ_TOUCHED

/* the next random number (register code) */
static uint16_t random_word(void)
{
#if GAME_LIFT
    call_asm(RAND_NEXT);
    return ax;
#else
    uint16_t r;
    CHARGED(rand_next, r = sys_rand_step());
    return r;
#endif
}

/* the object (an enemy just destroyed) may turn into an item: one time in two nothing (it goes),
   otherwise a random one, rarer for the better ones, that vanishes after ITEM_TIME frames */
void item_drop(Mm3Obj *o)
{
    uint8_t r = (uint8_t)(random_word() >> 8);
    if (r >= 0x80) { o->flags &= ~ITEM_FLAGS; return; }
    uint16_t anim = r >= 0x58 ? ANIM_ITEM_ENERGY : r >= 0x30 ? ANIM_ITEM_HEALTH
                  : r >= 0x18 ? ANIM_ITEM_ENERGY_BIG : r >= 0x04 ? ANIM_ITEM_HEALTH_BIG : ANIM_ITEM_LIFE;
    o->flags = ITEM_FLAGS | (anim == ANIM_ITEM_LIFE ? 0 : ITEM_TWO_FRAMES);
    o->phys = PHYS_GRAVITY;
    o->facing = 0;
    o->anim = anim;
    o->step = ITEM_TIME;
    o->handler = ITEM_HANDLER;
    obj_box_from_frame(o, anim);
}

#if GAME_LIFT
/* the registers item_drop's routine leaves, after the random number in ax: al = the flags and
   di = the frame if it made an item */
static void drop_regs(Mm3Obj *o)
{
    if (ah >= 0x80) { flags_logic(o->flags); return; }
    al = o->flags;
    di = o->anim;
    obj_box_flags(o, di);
}

// @lift 8176 near plain=item_drop
/* si = the object */
void drop_item(void)
{
    Mm3Obj *o = obj_at(si);
    item_drop(o);                           /* the random number stays in ax */
    drop_regs(o);
}
#endif /* GAME_LIFT */

/* the object takes hits (0 is 65536) of the damage the current weapon does to it, from its table
   (at that offset, a byte per weapon). 1 if that destroys it: an enemy may leave an item, the
   boss in slot 0 not */
int obj_hit(Mm3Obj *o, uint16_t table, uint16_t hits)
{
    uint8_t damage = V8((uint16_t)(table + weapon));
    o->timer = 10;                          /* blinks */
    do {
        int left = (int8_t)o->health - (int8_t)damage;
        o->health -= damage;
        if (left <= 0) {
            o->health = 0;
            if (o != stage_obj(0)) item_drop(o);
            return 1;
        }
    } while (--hits);
    return 0;
}

#if GAME_LIFT
// @lift 81C5 near plain=obj_hit
/* si = the object, bx = its damage table, cl = the hits: cf = destroyed. As the original:
   bx = the table's entry, cx = the hits it had left to count (0 if it lived), al = the damage
   (or as drop_item leaves it) */
void obj_take_damage(void)
{
    obj_hit_regs(obj_at(si), bx, cl);
}

/* obj_hit, leaving the registers and flags as obj_take_damage does (for it, and for the enemies,
   which call it as their register-style C did) */
int obj_hit_regs(Mm3Obj *o, uint16_t table, uint16_t hits)
{
    uint8_t damage = V8((uint16_t)(table + weapon));
    uint16_t left = hits;                   /* the original's loop count */
    for (int8_t h = (int8_t)o->health;; h = (int8_t)(h - damage))
        if (h - (int8_t)damage <= 0 || --left == 0) break;
    al = damage;
    int dead = obj_hit(o, table, hits);
    bx = (uint16_t)(table + weapon);
    cx = left;
    if (!dead) { set_zf(0); set_cf(0); return 0; }
    if (o == stage_obj(0)) set_zf(1);
    else drop_regs(o);
    set_cf(1);
    return 1;
}
#endif

/* how an item's frame went */
enum { ITEM_OFF, ITEM_FROZEN, ITEM_VANISHED, ITEM_FELL };

/* an item's frame up to the player: draw it, count its time down (vanish at 0, unless it stays)
   and let it fall */
static int item_fall(Mm3Obj *o)
{
    if (!(o->flags & OBJ_ACTIVE)) return ITEM_OFF;
    uint16_t anim = o->anim;
    if ((o->flags & ITEM_TWO_FRAMES) && (o->step & 2)) anim += FRAME_SIZE;
    obj_draw(o, anim, 2);
    if (player_status & (STATUS_AUTO | STATUS_DYING)) return ITEM_FROZEN;
    o->step--;
    if (!(o->flags & ITEM_STAYS) && o->step == 0) {
        o->flags &= ~ITEM_FLAGS;
        return ITEM_VANISHED;
    }
    move_dy_min = -6; move_dy_max = 6;
    Mm3Move m;
    CHARGED(move_y, m = obj_move_y(o, 0, 0, 3));
    o->top += m.move; o->y += m.move; o->bottom += m.move;
    return ITEM_FELL;
}

/* what the player gets for the item (ITEM_*), by its frame */
static uint8_t item_type(const Mm3Obj *o)
{
    switch (o->anim) {
    case ANIM_ITEM_LIFE: return ITEM_LIFE;
    case ANIM_ITEM_TANK: return ITEM_TANK;
    case ANIM_ITEM_HEALTH_BIG: return ITEM_HEALTH_BIG;
    case ANIM_ITEM_HEALTH: return ITEM_HEALTH;
    case ANIM_ITEM_ENERGY_BIG: return ITEM_ENERGY_BIG;
    default: return ITEM_ENERGY;
    }
}

/* an item's frame (its handler): draw, vanish when its time is up, fall; the player touching it
   picks it up and it goes */
void item_frame(Mm3Obj *o)
{
    if (item_fall(o) != ITEM_FELL) return;
    uint8_t got;
    CHARGED(enemy_touch, got = touch_player(o, item_type(o)));
    if (got) o->flags &= ~ITEM_FLAGS;
}

#if GAME_LIFT
// @lift 81E9 near plain=item_frame
/* si = the item. cx, di kept; the other registers as the sprite code or enemy_touch leave them */
void item_run(void)
{
    uint16_t sdi = di, scx = cx;
    Mm3Obj *o = obj_at(si);
    int r = item_fall(o);
    if (r == ITEM_FELL) {                   /* item_frame's touch, with enemy_touch's registers */
        uint8_t got;
        CHARGED(enemy_touch, got = touch_player_regs(o, item_type(o)));
        if (got) o->flags &= ~ITEM_FLAGS;
        flags_logic(got ? o->flags : 0);
    } else if (r == ITEM_VANISHED) flags_logic(o->flags);
    else flags_logic(r == ITEM_FROZEN);
    cx = scx; di = sdi;
}
#endif /* GAME_LIFT */

/* an item placed in the stage, standing where the stage put it */
void item_put(Mm3Obj *o, uint16_t anim, uint8_t flags)
{
    o->handler = ITEM_HANDLER;
    o->flags = flags;
    o->phys = PHYS_GRAVITY;
    o->facing = 0;
    o->anim = anim;
    o->x = o->home_x;
    o->y = o->home_y - frame_at(anim)->bottom;
    obj_box_from_frame(o, anim);
}

/* the items placed in the stage (the placing routines' work) */
static int item_tank_put(Mm3Obj *o) { item_put(o, ANIM_ITEM_TANK, ITEM_FLAGS | ITEM_STAYS); return 0; }
static int item_life_put(Mm3Obj *o) { item_put(o, ANIM_ITEM_LIFE, ITEM_FLAGS | ITEM_STAYS); return 0; }
static int item_health_put(Mm3Obj *o) { item_put(o, ANIM_ITEM_HEALTH_BIG, ITEM_FLAGS | ITEM_STAYS | ITEM_TWO_FRAMES); return 0; }
static int item_energy_put(Mm3Obj *o) { item_put(o, ANIM_ITEM_ENERGY_BIG, ITEM_FLAGS | ITEM_STAYS | ITEM_TWO_FRAMES); return 0; }

#if GAME_LIFT
/* the placing routines: si = the object. cx, di kept; ax = its y */
static void item_place(int (*put)(Mm3Obj *o))
{
    Mm3Obj *o = obj_at(si);
    put(o);
    ax = o->y;
    obj_box_flags(o, o->anim);
}

// @lift 8284 near plain=item_tank_put
/* a tank placed in the stage: it stays until collected */
void item_kind2_place(void) { item_place(item_tank_put); }

// @lift 82B1 near plain=item_life_put
/* a life placed in the stage */
void item_kind1_place(void) { item_place(item_life_put); }

// @lift 82DE near plain=item_health_put
/* big health placed in the stage */
void item_kind3_place(void) { item_place(item_health_put); }

// @lift 830B near plain=item_energy_put
/* big weapon energy placed in the stage */
void item_kind5_place(void) { item_place(item_energy_put); }

// @lift 8338 near
/* object type 3: does nothing */
void handler_none(void)
{
}
#endif /* GAME_LIFT */

#if !GAME_LIFT
/* the handlers here as plain C (the client's, object.h) */
static int item_handler(Mm3Obj *o) { item_frame(o); return 0; }
static int nothing_handler(Mm3Obj *o) { (void)o; return 0; }
const Mm3Handler mm3_pickups_handlers[] = {
    { 0x81E9, item_handler },
    { 0x813F, nothing_handler },        /* handler_zero_ax (only its ax) */
    { 0x8142, nothing_handler },        /* handler_nothing */
    { 0x8338, nothing_handler },        /* handler_none */
    { 0x8284, item_tank_put }, { 0x82B1, item_life_put }, { 0x82DE, item_health_put }, { 0x830B, item_energy_put },
    { 0, 0 },
};
#endif
