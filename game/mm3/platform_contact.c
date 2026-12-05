/* platform_contact.c - Mega Man 3: the player against moving platforms, and the object loop
   (ADA8-AFBE). */
#include "level_objects.h"

/* one step of the object scans below: next object (the flags are those of the add) */
static void next_object(void)
{
    uint32_t r = (uint32_t)di + OBJ_SIZE;
    di = (uint16_t)r;
    set_cf(r > 0xFFFF); set_zf(di == 0);
}

/* both scans mark the platform and the player when they meet */
static void touched(uint16_t plat)
{
    ME8(O_FLAGS) |= OF_TOUCHED;
    OB8(plat, O_FLAGS) |= OF_TOUCHED;
    flags_logic(OB8(plat, O_FLAGS));
}

/* the player at si stands on the platform at di: level with its top, over it, not jumping.
   dx is left as the original's compares leave it. */
static int stands_on(void)
{
    if (ME16(O_STATE) & 0x1FF) return 0;
    dx = OB16(di, O_TOP);
    if (dx != ME16(O_BOTTOM)) return 0;
    dx = OB16(di, O_RIGHT);
    if (dx < ME16(O_LEFT)) return 0;
    dx = OB16(di, O_LEFT);
    return dx <= ME16(O_RIGHT);
}

// @lift ADA8 near
/* the player (si) moving across: stop at the side of a solid platform (pushing carry_x back),
   take damage from one that hurts, or ride along one he stands on (carry_x += its vx). */
void platform_push_x(void)
{
    di = object_list;
    for (cx = object_count; cx; cx--, next_object()) {
        if (!(OB8(di, O_FLAGS) & OF_PLATFORM)) continue;
        bx = OB16(di, O_VX);
        if (OB8(di, O_FLAGS) & OF_SOLID) {
            dx = OB16(di, O_TOP);
            if (dx < ME16(O_BOTTOM)) {
                dx = OB16(di, O_BOTTOM);
                if (dx < ME16(O_TOP)) continue;           /* above */
                dx = OB16(di, O_RIGHT);
                if (dx < ME16(O_LEFT)) {                  /* to the left */
                    dx = dx + bx - carry_x;
                    if (dx < ME16(O_LEFT)) { dx -= ME16(O_LEFT); continue; }
                    dx = dx - ME16(O_LEFT) + 1;
                    carry_x += dx;
                    ME16(O_VX) = 0;
                    touched(di);
                    return;
                }
                dx = OB16(di, O_LEFT);
                if (dx > ME16(O_RIGHT)) {                 /* to the right */
                    dx = dx + bx - carry_x;
                    if (dx > ME16(O_RIGHT)) { dx -= ME16(O_RIGHT); continue; }
                    dx = dx - ME16(O_RIGHT) - 1;
                    carry_x += dx;
                    ME16(O_VX) = 0;
                    touched(di);
                    return;
                }
                dh = OB8(di, O_DAMAGE);                   /* inside it */
                if (dh == 0) continue;
                call_asm(HURT_PLAYER);
                return;
            }
        }
        if (!stands_on()) continue;
        uint16_t plat = di;
        if (carry_x == 0) {
            /* line up on the platform's pixel phase. The original keeps the player's phase
               in di, so the platform mark below lands at (left & 3) + 0Dh. */
            dx &= 3;
            di = ME16(O_LEFT) & 3;
            dx -= di;
            carry_x += dx;
            plat = di;
        }
        carry_x += bx;
        touched(plat);
        return;
    }
}

// @lift AE7D near
/* the player (si) moving up or down: land on a platform (carry_y up to it, state 8000h),
   bump the head on a solid one, take damage, or keep standing on one (carry_y = its vy). */
void platform_push_y(void)
{
    di = object_list;
    for (cx = object_count; cx; cx--, next_object()) {
        if (!(OB8(di, O_FLAGS) & OF_PLATFORM)) continue;
        ME16(O_STATE) &= 0x7FFF;
        int across = 0;
        dx = ME16(O_RIGHT) + carry_x - OB16(di, O_VX);
        if (dx >= OB16(di, O_LEFT)) {
            dx = ME16(O_LEFT) + carry_x - OB16(di, O_VX);
            across = dx <= OB16(di, O_RIGHT);
        }
        if (across) {
            bx = OB16(di, O_VY);
            dx = OB16(di, O_TOP);
            if (dx > ME16(O_BOTTOM)) {                    /* below the player: land? */
                dx = dx + bx - ME16(O_BOTTOM);
                if ((int16_t)dx > (int16_t)carry_y) continue;
                carry_y = dx;
                ME16(O_VY) = 0;
                ME8(O_FLAGS) |= OF_TOUCHED;
                OB8(di, O_FLAGS) |= OF_TOUCHED;
                ME16(O_STATE) &= 0xFFE0;
                ME16(O_STATE) |= 0x8000;
                flags_logic(ME16(O_STATE));
                return;
            }
            if (dx < ME16(O_BOTTOM)) {
                dx = OB16(di, O_BOTTOM);
                if (dx < ME16(O_TOP)) {                   /* above: the head bumps it */
                    if (!(OB8(di, O_FLAGS) & OF_SOLID)) continue;
                    dx = dx + bx - carry_y;
                    if (dx < ME16(O_TOP)) { dx -= ME16(O_TOP); continue; }
                    dx = dx - ME16(O_TOP) + 1;
                    carry_y += dx;
                    ME16(O_VY) = 0;
                    touched(di);
                    flags_logic(ME16(O_STATE) & 7);
                    if (ME16(O_STATE) & 7) ME16(O_STATE) = 8;
                    return;
                }
                dh = OB8(di, O_DAMAGE);                   /* inside it */
                if (dh == 0) continue;
                call_asm(HURT_PLAYER);
                return;
            }
            /* level with it: fall through to standing */
        }
        if (!stands_on()) continue;
        ME16(O_VY) = 0;
        dx = OB16(di, O_VY);
        ME16(O_STATE) |= 0x8000;
        carry_y = dx;
        touched(di);
        return;
    }
}

// @lift AF83 near
/* run every present object's handler once (es = the map segment, one random number drawn
   first). Returns cf set if the level is over (level_done). */
void objects_run(void)
{
    uint16_t ssi = si;
    es = game_dseg + MAP_SEG_PARA;
    call_asm(RAND_NEXT);
    si = object_list;
    for (cx = object_count; cx; cx--) {
        if (ME8(O_FLAGS) & OF_PRESENT) call_asm(ME16(O_HANDLER));
        si += OBJ_SIZE;
    }
    al = level_done;
    flags_logic(al);
    if (al) set_cf(1);
    si = ssi;
}

// @lift AFAC near
/* the camera's top-left tile for the restart point: ax = across, bx = down */
void restart_camera(void)
{
    level_done = 0;
    ax = restart_tx - 10;
    bx = restart_ty - 7;
    set_cf(restart_ty < 7);
    set_zf(bx == 0);
}
