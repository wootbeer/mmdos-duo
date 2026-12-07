/* video_cga_p1.c - the first routines of Mega Man 3's CGA driver (75C5-7889; its init is at
 * 7EFA, cga_setup.c). 320x200 in 4 colours, four pixels a byte. Pages are 336x224 buffers in
 * main memory (84 bytes a row), each with its background copy 4980h bytes further in the same
 * segment. The setup screen's Tandy choice uses this driver too.
 *
 * Plain C: a function per operation (mm3_video_cga, video_cga_p2.c), each followed by the
 * routine for register code. All are reached through the game's table, so the wrappers are
 * exact. */
#include "video.h"
#include "../shared/vtap.h"

static Mm3Screen *scr(void) { return mm3_screen(); }
static int cga_masking(void) { return !(scr()->vflags & VF_NO_MASKING); }

/* ---- loading ---- */

/* a row of 320 pixels from load_buf (a pixel a byte, low 2 bits) to the draw page at load_ptr,
   and load_ptr a row down. The buffer's bytes are left rotated right by 2. */
void cga_row_put(void)
{
    uint16_t seg = scr()->cur.page, at = load_ptr;
    vtap_foreign(seg);
    for (int k = 0; k < 80; k++) {
        uint8_t out = 0;
        for (int px = 3; px >= 0; px--)          /* pixel 0 ends in the top bits */
            for (int b = 0; b < 2; b++) {
                uint8_t v = load_buf(k * 4 + px);
                load_buf(k * 4 + px) = (uint8_t)(v >> 1 | v << 7);
                out = (uint8_t)(out >> 1 | (v & 1) << 7);
            }
        SET8(seg, at++, out);
    }
    load_ptr += CGA_ROW;
}

#if GAME_LIFT
// @lift 75C5 near plain=cga_row_put
/* 5E09. di, cx kept; al = the last byte */
void cga_put_row(void)
{
    uint16_t at = load_ptr;
    cga_row_put();
    es = scr()->cur.page;
    si = LOAD_BUF + 320;
    al = M8(es, (uint16_t)(at + 79));
    flags_add16(at, CGA_ROW);
}
#endif /* GAME_LIFT */

/* the sprites loaded at seg:load_ptr: load_count groups of a mask byte and 8 pixels (a byte
   each) become 4 bytes, the mask and the pixels of the left 4 pixels, then the right; the flag
   byte before them (5 back) doubled. (The time: the original's instructions, 105 a group) */
void cga_sprites_convert(uint16_t seg)
{
    uint16_t n = load_count;
    spend(12 + 105 * (n ? n : 0x10000));
    vtap_sprite_groups(seg, load_ptr, load_cols, load_frames);
    uint16_t s = load_ptr, d = s;
    SET8(seg, (uint16_t)(s - 5), (uint8_t)(M8(seg, (uint16_t)(s - 5)) << 1));
    do {
        uint8_t m = M8(seg, s);
        uint16_t mask = 0, pix = 0;
        for (int k = 0; k < 8; k++)              /* each mask bit covers a pixel: 2 bits */
            mask = (uint16_t)(mask >> 2 | (m >> k & 1 ? 0xC000 : 0));
        mask = (uint16_t)~mask;
        for (int k = 8; k >= 1; k--)             /* the pixels from the last */
            pix = (uint16_t)(pix >> 2 | (M8(seg, (uint16_t)(s + k)) & 3) << 14);
        s += 9;
        SET8(seg, d++, (uint8_t)(mask >> 8));
        SET8(seg, d++, (uint8_t)(pix >> 8));
        SET8(seg, d++, (uint8_t)mask);
        SET8(seg, d++, (uint8_t)pix);
    } while (--n);
    load_ptr = d;
}

#if GAME_LIFT
// @lift 7609 near timed plain=cga_sprites_convert
/* 5E0B: es = the sprites' segment. si, di, cx kept; bx = the last group's mask, ax its
   pixels, dl its first pixel byte shifted right by 2 */
void cga_convert_sprites(void)
{
    uint16_t start = load_ptr, n = load_count;
    uint16_t last = (uint16_t)(start + 9 * (uint16_t)(n - 1));  /* the last group */
    uint8_t first = M8(es, (uint16_t)(last + 1));               /* read before it is written over */
    cga_sprites_convert(es);
    uint16_t d = load_ptr;
    bx = (uint16_t)(M8(es, (uint16_t)(d - 4)) << 8 | M8(es, (uint16_t)(d - 2)));
    ax = (uint16_t)(M8(es, (uint16_t)(d - 3)) << 8 | M8(es, (uint16_t)(d - 1)));
    dl = first >> 2;
    set_cf((uint32_t)last + 9 > 0xFFFF);        /* the last add si, 9 */
    set_zf(d == 0);                             /* the last inc di */
}
#endif /* GAME_LIFT */

/* a 16x16 tile from load_buf (a pixel a byte) to the tiles' block at at, 4 bytes a row;
   returns where the next goes */
uint16_t cga_tile_store(uint16_t at)
{
    if (VTAP_ON) {
        uint8_t pix[256];
        for (int k = 0; k < 256; k++) pix[k] = load_buf(k) & 15;
        VtEvent e = { 0 };
        e.op = VT_TILE_PIX; e.tile = at / CGA_TILE_BYTES; e.pix = pix;
        vtap(&e);
    }
    for (int k = 0; k < CGA_TILE_BYTES; k++) {
        uint16_t lo = V16(LOAD_BUF + k * 4), hi = V16(LOAD_BUF + k * 4 + 2);
        SET8(cga_tiles_seg, at++, (uint8_t)((lo & 3) << 6 | (lo >> 8 & 3) << 4 | (hi & 3) << 2 | (hi >> 8 & 3)));
    }
    return at;
}

#if GAME_LIFT
// @lift 765C near plain=cga_tile_store
/* 5E0D: di = where, moves on 64. si, cx kept; ah = the last pixel, dx and bx the last two
   pixel words shifted right by 2 (each byte), al the last byte */
void cga_store_tile(void)
{
    di = cga_tile_store(di);
    uint16_t lo = V16(LOAD_BUF + 252), hi = V16(LOAD_BUF + 254);
    es = cga_tiles_seg;
    ax = (uint16_t)((hi & 0xFF00) | M8(es, (uint16_t)(di - 1)));
    dx = (uint16_t)((lo >> 2 & 0x3F00) | (uint8_t)(lo & 0xFF) >> 2);
    bx = (uint16_t)((hi >> 2 & 0x3F00) | (uint8_t)(hi & 0xFF) >> 2);
    set_cf(0); set_zf(di == 0);
}
#endif /* GAME_LIFT */

/* with masking on, the tile's mask from load_buf, each bit a pixel of 2 bits, to the tiles'
   block at at + 4000h; returns where the next goes. (The time: the original's instructions) */
uint16_t cga_tile_mask_store(uint16_t at)
{
    int masking = cga_masking();
    spend(masking ? 1293 : 7);
    if (!masking) return at;
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_TILE_MASK; e.tile = at / CGA_TILE_BYTES; e.pix = &load_buf(0);
        vtap(&e);
    }
    for (int k = 0; k < 32; k++, at += 2) {
        uint8_t m = load_buf(k);
        uint16_t w = 0;
        for (int b = 0; b < 8; b++)              /* each mask bit covers a pixel: 2 bits */
            w = (uint16_t)(w >> 2 | (m >> b & 1 ? 0xC000 : 0));
        SET16(cga_tiles_seg, (uint16_t)(at + CGA_TILE_MASKS), (uint16_t)(w << 8 | w >> 8));
    }
    return at;
}

#if GAME_LIFT
// @lift 76A4 near timed plain=cga_tile_mask_store
/* 5E0F: di = where, moves on 64 (with masking). si, cx kept; ax = the last word, bl = 0 */
void cga_store_tile_mask(void)
{
    di = cga_tile_mask_store(di);
    if (!cga_masking()) { set_cf(0); set_zf(0); return; }
    es = cga_tiles_seg;
    ax = M16(es, (uint16_t)(di + CGA_TILE_MASKS - 2));
    bl = 0;
    flags_sub16((uint16_t)(di + CGA_TILE_MASKS), CGA_TILE_MASKS);
}
#endif /* GAME_LIFT */

/* ---- tiles ---- */

/* tile at seg:at (a page), and with masking on its mask in the page's background copy.
   (The time: the original's instructions, 8 a row with the mask, 4 without, and 15) */
void cga_tile_put(uint8_t tile, uint16_t seg, uint16_t at)
{
    uint16_t src = (uint16_t)(tile * CGA_TILE_BYTES);
    int masking = cga_masking();
    uint16_t at0 = at;
    spend(15 + 16 * (masking ? 8 : 4));
    for (int row = 0; row < 16; row++, src += 4, at += CGA_ROW) {
        if (masking) {
            SET16(seg, (uint16_t)(at + CGA_PAGE_SIZE), M16(cga_tiles_seg, (uint16_t)(src + CGA_TILE_MASKS)));
            SET16(seg, (uint16_t)(at + CGA_PAGE_SIZE + 2), M16(cga_tiles_seg, (uint16_t)(src + CGA_TILE_MASKS + 2)));
        }
        for (int k = 0; k < 4; k++) SET8(seg, (uint16_t)(at + k), M8(cga_tiles_seg, (uint16_t)(src + k)));
    }
    vtap_tile(seg, at0, tile, masking);
}

/* what the tile draw leaves in ax: the last mask word, without masking the tile's offset */
uint16_t cga_tile_ax(uint8_t tile)
{
    uint16_t src = (uint16_t)(tile * CGA_TILE_BYTES);
    return cga_masking() ? M16(cga_tiles_seg, (uint16_t)(src + 15 * 4 + CGA_TILE_MASKS + 2)) : src;
}

#if GAME_LIFT
/* what the tile draw leaves, for tile at at: ax, si past the tile, di 16 rows down, dx = cx */
static void cga_tile_regs(uint8_t tile, uint16_t at)
{
    ax = cga_tile_ax(tile);
    si = (uint16_t)(tile * CGA_TILE_BYTES + CGA_TILE_BYTES);
    di = (uint16_t)(at + CGA_TILE_ROWS);
    dx = cx;
    flags_add16((uint16_t)(at + 15 * CGA_ROW + 4), CGA_ROW - 4);
}

// @lift 76D8 near timed plain=cga_tile_put
/* 5E13: tile ah at es:di (a page). ds, cx kept */
void cga_draw_tile(void)
{
    uint8_t tile = ah;
    uint16_t at = di;
    cga_tile_put(tile, es, at);
    cga_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* the next page's offset of map column col, row row */
static uint16_t cga_map_at(uint16_t col, uint16_t row)
{
    const Mm3View *n = &scr()->next;
    return (uint16_t)((col - n->col) * 4 + row_offset((uint16_t)((row - n->row) << 5)));
}

/* map tile tile at map column col, row row on the next page (when a shot breaks a block) */
void cga_map_tile_put(uint8_t tile, uint16_t col, uint16_t row)
{
    cga_tile_put(tile, scr()->next.page, cga_map_at(col, row));
}

#if GAME_LIFT
// @lift 7721 near plain=cga_map_tile_put
/* 5E11: ah = the tile, di = map column, bx = row; es kept */
void cga_draw_map_tile(void)
{
    uint8_t tile = ah;
    uint16_t col = di, row = bx, at = cga_map_at(col, row);
    cga_map_tile_put(tile, col, row);
    bx = (uint16_t)((row - scr()->next.row) << 5);
    cga_tile_regs(tile, at);
}
#endif /* GAME_LIFT */

/* ---- scrolling ---- */

/* scroll the next view by right pixels across and down, as ega_scroll_by does, on the CGA
   pages. (The time: the original's instructions, counted on each path; the copies are rep movsb) */
void cga_scroll_view(int16_t right, int16_t down)
{
    Mm3Screen *s = scr();
    s->edges = 0;
    s->copy_from = 0;
    s->copy_to = 0;
    s->copy_count = CGA_PAGE_SIZE;
    video_scroll_track(right, down, 4, CGA_TILE_ROWS, 1);
    uint16_t from = s->cur.page, to = s->next.page;
    spend(51 + s->copy_count);
    vid_copy(from, s->copy_from, to, s->copy_to, s->copy_count);
    vtap_copy(from, to, (s->edges & SCROLL_RIGHT) ? 1 : (s->edges & SCROLL_LEFT) ? -1 : 0,
              (s->edges & SCROLL_DOWN) ? 1 : (s->edges & SCROLL_UP) ? -1 : 0, cga_masking());
    if (cga_masking()) {                        /* the background copies */
        spend(8 + s->copy_count);
        vid_copy(from, (uint16_t)(s->copy_from + CGA_PAGE_SIZE), to, (uint16_t)(s->copy_to + CGA_PAGE_SIZE), s->copy_count);
    }
    uint16_t map = s->next.map_at, at = 0;
    if (s->edges & (SCROLL_DOWN | SCROLL_UP)) {     /* a row: the bottom or the top */
        spend(3 + VIEW_COLS * 5);
        if (!(s->edges & SCROLL_UP)) { map += map_bottom_ofs; at += (CGA_VIEW_ROWS - 1) * CGA_TILE_ROWS; spend(2); }
        for (int c = 0; c < VIEW_COLS; c++) cga_tile_put(map_byte(map + c), to, (uint16_t)(at + 4 * c));
    }
    map = s->next.map_at; at = 0;
    if (s->edges & (SCROLL_RIGHT | SCROLL_LEFT)) {  /* a column: the right or the left */
        spend(3 + CGA_VIEW_ROWS * 4);
        if (!(s->edges & SCROLL_LEFT)) { map += VIEW_COLS - 1; at += 4 * (VIEW_COLS - 1); spend(2); }
        for (int r = 0; r < CGA_VIEW_ROWS; r++, map += s->width)
            cga_tile_put(map_byte(map), to, (uint16_t)(at + r * CGA_TILE_ROWS));
    }
}

#if GAME_LIFT
// @lift 7745 near timed plain=cga_scroll_view
/* 5E15: bx = pixels across, cx = down. ds, es, si, di kept; cx = 0; ax, dx as the last tile
   drawn leaves them (else ax = ds, dx = the map's width) */
void cga_scroll(void)
{
    uint16_t sds = ds;
    cga_scroll_view((int16_t)bx, (int16_t)cx);
    const Mm3Screen *s = scr();
    uint16_t map = s->next.map_at;
    if (s->edges & (SCROLL_RIGHT | SCROLL_LEFT)) {
        ax = cga_tile_ax(map_byte(map + (s->edges & SCROLL_LEFT ? 0 : VIEW_COLS - 1) + (CGA_VIEW_ROWS - 1) * s->width));
        dx = 1;
    } else if (s->edges & (SCROLL_DOWN | SCROLL_UP)) {
        ax = cga_tile_ax(map_byte(map + (s->edges & SCROLL_UP ? 0 : map_bottom_ofs) + VIEW_COLS - 1));
        dx = 1;
    } else {
        ax = sds;
        dx = s->width;
    }
    cx = 0;
    video_scroll_regs(CGA_VIEW_ROWS);
}
#endif /* GAME_LIFT */

/* ---- energy bars ---- */

/* where a bar at column col (2 bytes) starts on the draw page */
static uint16_t cga_bar_at(uint16_t col)
{
    const Mm3View *c = &scr()->cur;
    return (uint16_t)(col * 2 + row_offset(c->fine_y * 2) + (c->fine_x >> 2 & 3));
}

/* an energy bar on the draw page at column col, units of 32, in colour 3 (colour: not used):
   from the bottom, a lit row and a dark row a unit */
void cga_bar_put(uint16_t col, uint8_t units, uint8_t colour)
{
    (void)colour;
    uint16_t seg = scr()->cur.page, at = cga_bar_at(col);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_BAR; e.page = seg; e.x = at % CGA_ROW * 4; e.y = at / CGA_ROW; e.units = units; e.colour = 3;
        vtap(&e);
    }
    SET8(seg, at, 0);
    SET8(seg, (uint16_t)(at + 1), 0);
    at -= CGA_ROW;
    for (int k = 0; k < 32; k++, at -= 2 * CGA_ROW) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        for (int b = 0; b < 2; b++) {
            SET8(seg, (uint16_t)(at + b), v);
            SET8(seg, (uint16_t)(at + b - CGA_ROW), 0);
        }
    }
}

#if GAME_LIFT
// @lift 7889 near plain=cga_bar_put
/* 5E17: di = column, ch = units. es, di kept; cl = 0, bx = the last unit's (FFh lit) */
void cga_draw_bar(void)
{
    uint16_t at = cga_bar_at(di);
    uint8_t units = ch;
    cga_bar_put(di, units, cl);
    ax = scr()->cur.fine_x >> 2 & 3;
    bx = (uint8_t)(units - 32) & 0x80 ? 0 : 0xFF;
    ch = (uint8_t)(units - 32);
    cl = 0;
    set_cf((uint16_t)(at - CGA_ROW - 31 * 2 * CGA_ROW + 1) < 2 * CGA_ROW + 1);   /* the last move up */
    set_zf(1);
}
#endif /* GAME_LIFT */
