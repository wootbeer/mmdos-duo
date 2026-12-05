/* vdrv_common.c - Mega Man: what the three video drivers share. */
#include "vdrv.h"

// @lift 1901 near
/* draw an animated map tile if its time has come: bl = tile, al = its attribute, di = where
   (ds = data segment). Attribute 10h: every 4^(al & 3) frames, alternating between two tiles
   (al bit 20h: or cycling through four, the fourth shown as the second). Attribute 20h alone:
   tile + one of three phases (anim_phase[al & 3] plus a start phase in bits 2-3). The driver
   draws tile bl + phase. di, si, cx are kept. */
void draw_anim_tile(void)
{
    uint16_t sdi = di, ssi = si, scx = cx;
    uint8_t attr = al, phase;
    if (attr & 0x10) {
        uint8_t tick = DS8(anim_tick);
        for (int n = (attr & 3) * 2; n; n--) {
            int out = tick & 1;
            tick >>= 1;
            if (out) {                          /* not this frame */
                ah = tick;
                set_cf(1); set_zf(tick == 0);
                di = sdi; si = ssi; cx = scx;
                return;
            }
        }
        cx = (uint8_t)(attr >> 2);
        phase = tick + cl;
        if ((attr & 0x20) && (phase & 3) != 3) phase &= 3;
        else phase &= 1;
    } else {
        if (!(attr & 0x20)) {
            set_cf(0); set_zf(1);
            di = sdi; si = ssi; cx = scx;
            return;
        }
        si = attr & 3;
        phase = ((attr >> 2) & 3) + DS8(anim_phase + si);
        if (phase >= 3) phase -= 3;
    }
    ah = phase + bl;
    call_asm(V16(drv_draw_tile));
    di = sdi; si = ssi; cx = scx;
}

/* the scroll's bookkeeping, the same in the three drivers (ds = data segment): bx = pixels to
   scroll right, cx = down; si = bytes per tile column in the page, di = bytes per tile row.
   Adds them up, and when a whole tile is crossed moves the map position and sets up the page
   copy one tile over (copy_src, copy_dst, copy_len), with scroll_dirs saying which edges to
   draw. Leaves bx and cx = the whole-tile parts, dx = the map's width. */
void scroll_track(void)
{
    D16(scroll_x_total) += bx;
    D16(scroll_x_frac) += bx;
    bx = D16(scroll_x_frac) & 0xFFF0;
    D16(scroll_x_frac) &= 0xF;
    if (bx) {
        if (bx & 0x8000) { D16(copy_dst) += si; D16(scroll_tile_x)--; D16(map_pos)--; D8(scroll_dirs) |= 2; }
        else { D16(copy_src) += si; D16(scroll_tile_x)++; D16(map_pos)++; D8(scroll_dirs) |= 1; }
        D16(copy_len) -= si;
    }
    dx = D16(map_width);
    D16(scroll_y_total) += cx;
    D16(scroll_y_frac) += cx;
    cx = D16(scroll_y_frac) & 0xFFF0;
    D16(scroll_y_frac) &= 0xF;
    if (cx) {
        if (cx & 0x8000) { D16(copy_dst) += di; D16(scroll_tile_y)--; D16(map_pos) -= dx; D8(scroll_dirs) |= 8; }
        else { D16(copy_src) += di; D16(scroll_tile_y)++; D16(map_pos) += dx; D8(scroll_dirs) |= 4; }
        D16(copy_len) -= di;
    }
}

/* the original's instructions for the tile crossings scroll_track found (scroll_dirs): the
   drivers' scroll routines all do them the same way, 7 for right or down and 6 for left or up */
int scroll_track_insns(uint8_t dirs)
{
    return (dirs & 1 ? 7 : dirs & 2 ? 6 : 0) + (dirs & 4 ? 7 : dirs & 8 ? 6 : 0);
}
