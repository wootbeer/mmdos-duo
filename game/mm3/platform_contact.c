/* platform_contact.c - Mega Man 3: an object (the player) against the moving platforms, the
 * object loop and the restart point's camera (ADA8-AFBE).
 *
 * Plain C, with @lift wrappers for register code (see player_move.c). move_x and move_y
 * (player_move.c) call the platform scans as plain code; the main loop calls the object loop
 * through its wrapper. */
#include "player.h"
#include <stdio.h>
#include <stdlib.h>

#define RAND_NEXT       0x5F0A          /* register code: ax = the next random number */

/* the next platform (OBJ_PLATFORMS) among the stage's objects, from object *i on; 0 if none */
static Mm3Obj *next_platform(int *i)
{
    while (*i < object_count) {
        Mm3Obj *d = stage_obj((*i)++);
        if (d->flags & OBJ_PLATFORMS) return d;
    }
    return 0;
}

/* the object o and the platform d (or what stands for it) mark each other as touched */
static void touch_both(Mm3Obj *o, Mm3Obj *d)
{
    o->flags |= OBJ_TOUCHED;
    d->flags |= OBJ_TOUCHED;
}

/* o stands on the platform d: not in the air or sliding, its feet level with the top, over it */
static int stands_on(const Mm3Obj *o, const Mm3Obj *d)
{
    return !(o->state & 0x1FF) && d->top == o->bottom && d->right >= o->left && d->left <= o->right;
}

/* o is inside the platform d, which does damage: player_damage, as the original calls it */
static void platform_hurts(Mm3Obj *o, const Mm3Obj *d, Mm3Plat *r)
{
    r->how = PLAT_HURT;
    CHARGED(player_damage, r->hurt = (uint8_t)player_hurt(o, d->damage));
}

/* the object o moving across (move_dx): stop at the side of a solid platform (move_dx up to it,
   no x speed), take the damage of one it is inside, or ride along one it stands on (move_dx +=
   its vx; not moving itself, first lined up on its pixel phase). The first platform that does
   something ends the scan */
Mm3Plat platforms_x(Mm3Obj *o)
{
    Mm3Plat r = { 0 };
    r.ran = 1;
    int i = 0;
    Mm3Obj *d;
    while ((d = next_platform(&i)) != 0) {
        r.at = d;
        uint16_t vx = (uint16_t)d->vx;
        if ((d->flags & OBJ_SOLID) && d->top < o->bottom) {
            if (d->bottom < o->top) continue;               /* above */
            if (d->right < o->left) {                       /* to the left: up against it? */
                uint16_t reach = (uint16_t)(d->right + vx - move_dx);
                if (reach < o->left) continue;
                move_dx += (int16_t)(reach - o->left + 1);
            } else if (d->left > o->right) {                /* to the right */
                uint16_t reach = (uint16_t)(d->left + vx - move_dx);
                if (reach > o->right) continue;
                move_dx += (int16_t)(reach - o->right - 1);
            } else {                                        /* inside it */
                if (d->damage == 0) continue;
                platform_hurts(o, d, &r);
                return r;
            }
            o->vx = 0;
            touch_both(o, d);
            r.how = PLAT_WALL;
            return r;
        }
        if (!stands_on(o, d)) continue;
        r.how = PLAT_RIDE;
        if (move_dx == 0) {
            /* line up on the platform's pixel phase. The original keeps the object's phase where
               it kept the platform, so the mark below goes to the byte at (left & 3) + 0Dh */
            move_dx += (int16_t)((d->left & 3) - (o->left & 3));
            d = obj_at(o->left & 3);
            r.how = PLAT_RIDE_LINED_UP;
        }
        move_dx += (int16_t)vx;
        touch_both(o, d);
        return r;
    }
    r.at = 0;
    return r;
}

/* the object o moving up or down (move_dy; across by move_dx): land on a platform (move_dy down
   to it, state STATE_PLATFORM), bump the head on a solid one, take the damage of one it is inside,
   or keep standing on one (move_dy = its vy). Each platform looked at clears STATE_PLATFORM first */
Mm3Plat platforms_y(Mm3Obj *o)
{
    Mm3Plat r = { 0 };
    r.ran = 1;
    int i = 0;
    Mm3Obj *d;
    while ((d = next_platform(&i)) != 0) {
        r.at = d;
        o->state &= ~STATE_PLATFORM;
        uint16_t shift = (uint16_t)(move_dx - d->vx);       /* the move across, against the platform's */
        if ((uint16_t)(o->right + shift) >= d->left && (uint16_t)(o->left + shift) <= d->right) {
            uint16_t vy = (uint16_t)d->vy;
            if (d->top > o->bottom) {                       /* below: land on it? */
                int16_t gap = (int16_t)(d->top + vy - o->bottom);
                if (gap > move_dy) continue;
                move_dy = gap;
                o->vy = 0;
                touch_both(o, d);
                o->state = (o->state & ~STATE_AIR) | STATE_PLATFORM;
                r.how = PLAT_LAND;
                return r;
            }
            if (d->top < o->bottom) {
                if (d->bottom >= o->top) {                  /* inside it */
                    if (d->damage == 0) continue;
                    platform_hurts(o, d, &r);
                    return r;
                }
                if (!(d->flags & OBJ_SOLID)) continue;      /* above: the head bumps it? */
                uint16_t reach = (uint16_t)(d->bottom + vy - move_dy);
                if (reach < o->top) continue;
                move_dy += (int16_t)(reach - o->top + 1);
                o->vy = 0;
                touch_both(o, d);
                if (o->state & 7) o->state = STATE_FALL;
                r.how = PLAT_BUMP;
                return r;
            }
            /* level with it: standing on it? */
        }
        if (!stands_on(o, d)) continue;
        o->vy = 0;
        o->state |= STATE_PLATFORM;
        move_dy = d->vy;
        touch_both(o, d);
        r.how = PLAT_RIDE;
        return r;
    }
    r.at = 0;
    return r;
}

#if GAME_LIFT
/* the registers a platform scan of o leaves: di = the platform it stopped at (past the end of
   the list if none; the byte it marked if it lined up), cx = the objects left, ax as
   player_damage leaves it after a hurt. (bx and dx, what the compares of the last platform
   left, are not set: move_x and move_y set them after) */
void platform_regs(const Mm3Obj *o, const Mm3Plat *r)
{
    if (!r->ran) return;
    if (!r->at) {
        di = (uint16_t)(OBJ_LIST + object_count * OBJ_SIZE);
        cx = 0;
        return;
    }
    di = obj_off(r->at);
    cx = (uint16_t)(object_count - (di - OBJ_LIST) / OBJ_SIZE);
    if (r->how == PLAT_RIDE_LINED_UP) di = o->left & 3;
    if (r->how == PLAT_HURT && r->hurt) sound_regs(SOUND_HURT);
}

// @lift ADA8 near plain=platforms_x
/* si = the object: see platforms_x. Only move_x calls it, as plain code */
void platform_push_x(void)
{
    Mm3Obj *o = obj_at(si);
    Mm3Plat r = platforms_x(o);
    platform_regs(o, &r);
}

// @lift AE7D near plain=platforms_y
/* si = the object: see platforms_y. Only move_y calls it, as plain code */
void platform_push_y(void)
{
    Mm3Obj *o = obj_at(si);
    Mm3Plat r = platforms_y(o);
    platform_regs(o, &r);
}
#endif /* GAME_LIFT */

/* run the object's handler (register code: si = the object, cx = the objects left from it on,
   es = the map; the handlers keep si and cx) */
static void obj_think(Mm3Obj *o, uint16_t left)
{
#if GAME_LIFT
    si = obj_off(o);
    cx = left;
    call_asm(o->handler);
#else
    mm3_handler_cx = left;
    CHARGED_BY(lift_at(lift_code(), o->handler), mm3_handler_run(o));
#endif
}

#if !GAME_LIFT
uint16_t mm3_handler_cx;

/* the handlers as plain C, by the routine's address (each file's table) */
static const Mm3Handler *const mm3_handler_tables[] = {
    mm3_pickups_handlers, mm3_enemies_handlers, mm3_walkers_handlers, mm3_masters_handlers,
    mm3_doors_handlers, mm3_shots_handlers,
};

void mm3_handler_run(Mm3Obj *o)
{
    static const Mm3Handler *last;
    if (!last || last->off != o->handler) {
        last = NULL;
        for (unsigned t = 0; !last && t < sizeof mm3_handler_tables / sizeof mm3_handler_tables[0]; t++)
            for (const Mm3Handler *h = mm3_handler_tables[t]; h->frame && !last; h++)
                if (h->off == o->handler) last = h;
        if (!last) {
            fprintf(stderr, "mm3: no handler at %04X\n", o->handler);
            exit(3);
        }
    }
    last->frame(o);
}
#endif

/* the objects' frame: one random number drawn, then every present object's handler run once.
   1 if a handler said the stage is over (level_done) */
int objects_frame(void)
{
#if GAME_LIFT
    es = map_seg();
    call_asm(RAND_NEXT);
#else
    CHARGED(rand_next, sys_rand_step());
#endif
    uint16_t n = object_count;
    for (uint16_t i = 0; i < n; i++) {
        Mm3Obj *o = stage_obj(i);
        if (o->flags & OBJ_PRESENT) obj_think(o, n - i);
    }
    return level_done != 0;
}

#if GAME_LIFT
// @lift AF83 near plain=objects_frame
/* cf = the stage is over: al = level_done; si kept, cx = 0, es = the map */
void objects_run(void)
{
    uint16_t ssi = si;
    int over = objects_frame();
    cx = 0;
    al = level_done;
    flags_logic(al);
    if (over) set_cf(1);
    si = ssi;
}
#endif /* GAME_LIFT */

/* the camera for the restart point: the tile at its top left */
Mm3Tile restart_view(void)
{
    level_done = 0;
    Mm3Tile t = { (uint16_t)(restart_col - 10), (uint16_t)(restart_row - 7) };
    return t;
}

#if GAME_LIFT
// @lift AFAC near plain=restart_view
/* ax = the column, bx = the row */
void restart_camera(void)
{
    Mm3Tile t = restart_view();
    ax = t.col;
    bx = t.row;
    set_cf(restart_row < 7);
    set_zf(bx == 0);
}
#endif /* GAME_LIFT */
