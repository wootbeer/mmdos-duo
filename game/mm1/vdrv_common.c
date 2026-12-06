/* vdrv_common.c - Mega Man: what the three video drivers share: the animated tiles, the scroll's
 * bookkeeping, and the table of the driver's routines. */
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
    for (int i = 0; i < VDRV_ENTRIES; i++) V16(vdrv_slots[i]) = entries[i];
}

const Mm1VideoDriver *mm1_video_driver(void)
{
    static const Mm1VideoDriver *const all[] = { &mm1_vdrv_ega, &mm1_vdrv_cga, &mm1_vdrv_tandy };
    for (unsigned i = 0; i < sizeof all / sizeof all[0]; i++)
        if (V16(drv_show) == all[i]->entries[ENTRY_SHOW]) return all[i];
    return NULL;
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

/* the driver's draw tile, through the game's table, as draw_anim_tile calls it: tile at
   seg:at, cx = count (the driver keeps it) */
static void vid_draw_tile(uint16_t seg, uint16_t at, uint8_t tile, uint16_t count)
{
    ds = DATA_SEG; es = seg; di = at; ah = tile; cx = count;
    call_asm(V16(drv_draw_tile));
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

/* the data of all its frames mirrored in place, at seg:base: each row's units reversed and
   their pixels flipped (unit bytes a unit), and its mirrored flag before it toggled. Timed with
   the costs of the original's loop: init and row, part, swap */
void vdrv_mirror(uint16_t seg, uint16_t base, uint16_t units, uint16_t rows, int unit,
                        int t_init, int t_row, int t_part, int t_swap)
{
    SET8(seg, (uint16_t)(base - 1), (uint8_t)~M8(seg, (uint16_t)(base - 1)));
    uint16_t len = (uint16_t)(units * unit - unit), lo = base;
    spend(t_init);
    do {
        spend(t_row);
        for (int part = 0; part < unit; part++) {
            uint16_t a = (uint16_t)(lo + part), b = (uint16_t)(lo + len + part);
            spend(t_part);
            do {
                spend(t_swap);
                uint8_t x = M8(seg, a), y = M8(seg, b);
                SET8(seg, a, vid_flip(y));
                SET8(seg, b, vid_flip(x));
                a += unit; b -= unit;
            } while (a <= b);
        }
        lo += len + unit;
    } while (--rows);
}

/* the scroll's bookkeeping, the same in the three drivers: the camera of the back page moves
   right and down by so many pixels; when a whole tile is crossed the map position moves and the
   page copy (copy_from, copy_to, copy_count) is set one tile over, col_bytes (a tile column in
   the page) or row_bytes (a tile row), with edges saying which edges to draw */
void vdrv_scroll_track(int16_t right, int16_t down, uint16_t col_bytes, uint16_t row_bytes)
{
    Mm1Screen *s = mm1_screen();
    Mm1Page *p = &s->back;
    p->x += (uint16_t)right;
    p->fine_x += (uint16_t)right;
    uint16_t whole = p->fine_x & 0xFFF0;
    p->fine_x &= 0xF;
    if (whole) {
        if (whole & 0x8000) { s->copy_to += col_bytes; p->col--; p->map_at--; s->edges |= 2; }
        else { s->copy_from += col_bytes; p->col++; p->map_at++; s->edges |= 1; }
        s->copy_count -= col_bytes;
    }
    p->y += (uint16_t)down;
    p->fine_y += (uint16_t)down;
    whole = p->fine_y & 0xFFF0;
    p->fine_y &= 0xF;
    if (whole) {
        if (whole & 0x8000) { s->copy_to += row_bytes; p->row--; p->map_at -= s->width; s->edges |= 8; }
        else { s->copy_from += row_bytes; p->row++; p->map_at += s->width; s->edges |= 4; }
        s->copy_count -= row_bytes;
    }
}

/* DOS: free the memory at seg (ah = 49h; the registers as DOS leaves them); 0 if refused */
int vdrv_dos_free(uint16_t seg)
{
    ah = 0x49; es = seg;
    dos_int(0x21);
    return !get_cf();
}

/* DOS: allocate paras paragraphs (ah = 48h, bx); 0 if there is not that much */
int vdrv_dos_alloc(uint16_t paras, uint16_t *seg)
{
    ah = 0x48; bx = paras;
    dos_int(0x21);
    if (get_cf()) return 0;
    *seg = ax;
    return 1;
}

/* the original's instructions for the tile crossings vdrv_scroll_track found (edges): the
   drivers' scroll routines all do them the same way, 7 for right or down and 6 for left or up */
int scroll_track_insns(uint8_t dirs)
{
    return (dirs & 1 ? 7 : dirs & 2 ? 6 : 0) + (dirs & 4 ? 7 : dirs & 8 ? 6 : 0);
}
