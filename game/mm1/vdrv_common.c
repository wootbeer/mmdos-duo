/* vdrv_common.c - Mega Man: what the three video drivers share: the animated tiles and the table
 * of the driver's routines. The scroll's bookkeeping, mirroring sprites and DOS memory are the
 * same as in Mega Man 3: game/shared/screen.c (vdrv.h has them under MM1's names). */
#include "vdrv.h"

/* the game's table of the driver's routines, in the order of Mm1VideoDriver.entries */
const uint16_t vdrv_slots[VDRV_ENTRIES] = {
    drv_load_row, drv_prep_sprite, drv_load_tile, drv_load_mask, drv_map_tile, drv_draw_tile,
    drv_scroll, drv_bar, drv_sprite, drv_show, drv_anim_tiles, drv_screen_tile, drv_screen_bar,
    drv_redraw, drv_clear, drv_present, drv_free,
};
#define ENTRY_SHOW      9

/* put a driver's routines in the game's table */
void vdrv_install(const uint16_t *entries)
{
    sh_driver_install(vdrv_slots, VDRV_ENTRIES, entries, 0);
}

const Mm1VideoDriver *mm1_video_driver(void)
{
    static const Mm1VideoDriver *const all[] = { &mm1_vdrv_ega, &mm1_vdrv_cga, &mm1_vdrv_tandy };
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++)
        if (V16(drv_show) == all[i]->entries[ENTRY_SHOW]) return all[i];
    return NULL;
}

/* the init of driver `which` (MM1_EGA, MM1_CGA, MM1_TANDY): 1 if it is set up */
int mm1_video_init(int which)
{
    static const Mm1VideoDriver *const all[] = { &mm1_vdrv_ega, &mm1_vdrv_cga, &mm1_vdrv_tandy };
    return all[which]->init();
}

/* the routine the game's table has at slot (the far ones with their segment after) */
const Lifted *mm1_drv_routine(uint16_t slot)
{
    int far = slot == drv_map_tile || slot == drv_bar;
    return lift_at(far ? V16(slot + 2) : lift_code(), V16(slot));
}

/* is an animated map tile (kind: its Mm1Tiles.kind) drawn this frame, and as which tile?
   TILE_ANIM_ALT: every 4^(kind & 3) frames, alternating between two tiles (with TILE_ANIM_CYCLE:
   cycling through four, the fourth shown as the second), started kind >> 2 frames on.
   TILE_ANIM_CYCLE alone: tile + one of three phases, phase[kind & 3] plus a start phase
   in bits 2-3. Neither: not animated. */
VdrvAnim vdrv_anim_tile(uint8_t tile, uint8_t kind)
{
    const Mm1Screen *s = mm1_screen();
    VdrvAnim a = { 0 };
    uint8_t phase;
    if (kind & TILE_ANIM_ALT) {
        uint8_t tick = s->tick;
        for (int n = (kind & 3) * 2; n; n--) {
            int odd = tick & 1;
            tick >>= 1;
            if (odd) {                              /* not this frame */
                a.ticks = tick;
                return a;
            }
        }
        a.alt = 1;
        phase = (uint8_t)(tick + (kind >> 2));
        if ((kind & TILE_ANIM_CYCLE) && (phase & 3) != 3) phase &= 3;
        else phase &= 1;
    } else {
        if (!(kind & TILE_ANIM_CYCLE)) return a;
        phase = (uint8_t)(((kind >> 2) & 3) + s->phase[kind & 3]);
        if (phase >= 3) phase -= 3;
    }
    a.draw = 1;
    a.tile = (uint8_t)(phase + tile);
    return a;
}

#if GAME_LIFT
// @lift 1901 near plain=vdrv_anim_tile
/* bl = the tile, al = its kind, di = where (ds = data segment): draws it through the driver's
   table if its time has come. di, si, cx are kept; the skip leaves ah = what is left of the
   frame counter, cf set (zf if that is 0); not animated: cf clear, zf set. */
void draw_anim_tile(void)
{
    uint16_t sdi = di, ssi = si, scx = cx;
    uint8_t kind = al;
    VdrvAnim a = vdrv_anim_tile(bl, kind);
    if (a.draw) {
        if (a.alt) cx = (uint8_t)(kind >> 2);
        else si = kind & 3;
        ah = a.tile;
        call_asm(V16(drv_draw_tile));
    } else if (kind & TILE_ANIM_ALT) {
        ah = a.ticks;
        set_cf(1); set_zf(a.ticks == 0);
    } else {
        set_cf(0); set_zf(1);
    }
    di = sdi; si = ssi; cx = scx;
}
#endif /* GAME_LIFT */

/* the driver's draw tile, through the game's table, as draw_anim_tile calls it: tile at
   seg:at, cx = count (the driver keeps it) */
static void vid_draw_tile(uint16_t seg, uint16_t at, uint8_t tile, uint16_t count)
{
#if GAME_LIFT
    ds = DATA_SEG; es = seg; di = at; ah = tile; cx = count;
    call_asm(V16(drv_draw_tile));
#else
    (void)count;
    DRV(drv_draw_tile, draw_tile(seg, tile, at));
#endif
}

/* the count draw_anim_tile has in cx when it draws: an alternating tile's kind >> 2, else the
   view loop's count of the tiles left in the row (c: the column) */
static uint16_t anim_count(const VdrvAnim *a, uint8_t kind, int c)
{
    return a->alt ? (uint8_t)(kind >> 2) : (uint16_t)(21 - c);
}

/* draw the animated tiles of the view (21 x 13 tiles from the map at the shown page's map_at)
   into the page at seg:at: step bytes a tile, row_skip more from a row's end to the next */
void vdrv_anim_view(uint16_t seg, uint16_t at, uint16_t step, uint16_t row_skip)
{
    const Mm1Screen *s = mm1_screen();
    const Mm1Tiles *t = mm1_tiles();
    uint16_t row = s->shown.map_at;
    for (int r = 0; r < 13; r++) {
        for (int c = 0; c < 21; c++) {
            uint8_t tile = D8((uint16_t)(row + c)), kind = t->kind[tile];
            if (kind & (TILE_ANIM_ALT | TILE_ANIM_CYCLE)) {
                VdrvAnim a = vdrv_anim_tile(tile, kind);
                if (a.draw) vid_draw_tile(seg, at, a.tile, anim_count(&a, kind, c));
            }
            at += step;
        }
        at += row_skip;
        row += s->width;
    }
}

#if GAME_LIFT
/* ax and dx as the original's animated tile loop leaves them (the CGA and Tandy drivers; the
   EGA one sets them after): al the last tile's kind, or what drawing it left; ah what the
   last animated tile left; dx what the last draw left: the count in cx (dx_count, CGA) or
   dx_fixed (Tandy). ax0, dx0: the registers before the loop; draw_ax: what the driver's draw
   tile leaves in ax for a tile */
void vdrv_anim_regs(uint16_t ax0, uint16_t dx0, uint16_t (*draw_ax)(uint8_t tile), int dx_count, uint16_t dx_fixed)
{
    const Mm1Screen *s = mm1_screen();
    const Mm1Tiles *t = mm1_tiles();
    uint16_t row = s->shown.map_at, rax = ax0, rdx = dx0;
    for (int r = 0; r < 13; r++, row += s->width)
        for (int c = 0; c < 21; c++) {
            uint8_t tile = D8((uint16_t)(row + c)), kind = t->kind[tile];
            rax = (uint16_t)((rax & 0xFF00) | kind);
            if (!(kind & (TILE_ANIM_ALT | TILE_ANIM_CYCLE))) continue;
            VdrvAnim a = vdrv_anim_tile(tile, kind);
            if (a.draw) {
                rax = draw_ax(a.tile);
                rdx = dx_count ? anim_count(&a, kind, c) : dx_fixed;
            } else if (kind & TILE_ANIM_ALT) rax = (uint16_t)(a.ticks << 8 | kind);
        }
    ax = rax; dx = rdx;
}
#endif /* GAME_LIFT */

