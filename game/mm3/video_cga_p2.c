/* video_cga_p2.c - the second half of Mega Man 3's CGA driver (7A6D-7E8D): sprites, showing the
 * page, animated tiles, drawing straight on the screen, and freeing the memory; and the driver
 * (mm3_video_cga). The init at 7EFA (cga_setup.c) puts these in the driver table at 5E19-5E2D.
 *
 * Pages are 336x224 buffers in main memory (84 bytes a row) with their background copy at
 * +4980h; the screen at B800 is 320x200, 80 bytes a row, even rows at 0 and odd rows at 2000h.
 * Sprites are a mask byte and a pixel byte for each 4 pixels. */
#include "video.h"
#include "../shared/vtap.h"

static Mm3Screen *scr(void) { return mm3_screen(); }

/* ---- sprites ---- */

static int cga_sprite_masked(void) { return !(scr()->vflags & (VF_NO_MASKING | VF_OPAQUE)); }

/* the bank step after a row on the screen: from an odd row back to the even bank, or on */
#define CGA_TO_ODD      0x1FB0
#define CGA_TO_EVEN     0xE000

/* blit the sprite set up in spr from seg:src to at on the draw page. On a page with masking on,
   only where the background copy (+4980h) lets it; on the screen (the draw page is B800) the
   rows alternate between the banks. (The time: the original's instructions, 13 or 9 a byte
   and some a row) */
static void cga_sprite_put(uint16_t seg, uint16_t src, uint16_t at)
{
    Mm3Screen *s = scr();
    Mm3SpriteDraw *d = &s->spr;
    uint16_t page = s->cur.page;
    int cols = d->cols ? d->cols : 256, nrows = d->rows ? d->rows : 256;
    d->src_skip = (uint16_t)(((d->stride & 0xFF00) | (uint8_t)(d->stride - d->cols)) << 1);
    d->dst_skip = (uint16_t)((sprite_row_bytes & 0xFF00) | (uint8_t)(sprite_row_bytes - d->cols));
    uint8_t rows = d->rows;
    if (page == VSEG_CGA) {
        int odd = sprite_line & 2;
        uint16_t bank = odd ? CGA_TO_EVEN : CGA_TO_ODD;
        spend(11 + 3 + (odd ? 1 : 0) + nrows * (6 + 9 * cols) + 1);
        do {
            for (int c = 0; c < cols; c++, src += 2, at++)
                SET8(page, at, (uint8_t)((M8(seg, src) & M8(page, at)) | M8(seg, (uint16_t)(src + 1))));
            src += d->src_skip;
            at += d->dst_skip + bank;
            bank ^= 0xFFB0;
        } while (--rows);
        return;
    }
    int masked = cga_sprite_masked();
    spend(15 + nrows * (4 + (masked ? 13 : 9) * cols));
    do {
        for (int c = 0; c < cols; c++, src += 2, at++) {
            uint8_t v;
            if (masked) {
                uint8_t back = M8(page, (uint16_t)(at + CGA_PAGE_SIZE));
                v = (uint8_t)(((uint8_t)~back | M8(seg, src)) & M8(page, at));
                v |= back & M8(seg, (uint16_t)(src + 1));
            } else {
                v = (uint8_t)((M8(seg, src) & M8(page, at)) | M8(seg, (uint16_t)(src + 1)));
            }
            SET8(page, at, v);
        }
        src += d->src_skip;
        at += d->dst_skip;
    } while (--rows);
}

#if GAME_LIFT
/* what the blit leaves, from where it started on page: al the last byte written (and with the mask,
   ah its background and pixels), bx, cx, si, di, the flags */
static void cga_blit_regs(uint16_t seg, uint16_t src, uint16_t at, int masked, uint16_t page)
{
    const Mm3SpriteDraw *d = &scr()->spr;
    uint16_t rows = d->rows ? d->rows : 0x100, cols = d->cols ? d->cols : 0x100;
    int screen = page == VSEG_CGA;
    uint16_t bank = (sprite_line & 2) ? CGA_TO_EVEN : CGA_TO_ODD, last_src = src, last_at = at;
    for (uint16_t r = 0; r < rows; r++) {
        last_src = (uint16_t)(src + 2 * (cols - 1));
        last_at = (uint16_t)(at + cols - 1);
        src += 2 * cols + d->src_skip;
        at += cols + d->dst_skip;
        if (screen) { flags_logic(0xFFFF); at += bank; bank ^= 0xFFB0; }
        else flags_add16((uint16_t)(at - d->dst_skip), d->dst_skip);
    }
    al = M8(page, last_at);
    if (!screen && masked) ah = M8(page, (uint16_t)(last_at + CGA_PAGE_SIZE)) & M8(seg, (uint16_t)(last_src + 1));
    bx = screen ? bank : CGA_PAGE_SIZE;
    si = src; di = at; cx = 0;
}

// @lift 7A6D near timed plain=cga_sprite_put
/* ds:si = the rows, es:di = where (es = the draw page). Only the sprite draw calls it, as C. */
void cga_put_sprite(void)
{
    uint16_t src = si, at = di;
    int masked = cga_sprite_masked();
    cga_sprite_put(ds, src, at);
    cga_blit_regs(ds, src, at, masked, scr()->cur.page);
}

/* where mirroring the image left its last swap: the two bytes (the same at a row's middle) */
static void cga_mirror_last(uint16_t data, uint16_t height, uint16_t span, uint16_t *a, uint16_t *b)
{
    uint16_t row = (uint16_t)(data + (uint16_t)(height - 1) * (span + 2));
    *a = (uint16_t)(row + 1);
    *b = (uint16_t)(row + 1 + span);
    while ((uint16_t)(*a + 2) <= (uint16_t)(*b - 2)) { *a += 2; *b -= 2; }
}
#endif /* GAME_LIFT */

/* draw a sprite list entry on the draw page (or the screen, see cga_picture_show): cut at the
   left and right edges, its image mirrored in place when it faces the other way. (The time:
   the original's instructions on each path) */
static VideoSprite cga_entry_draw(const Mm3Sprite *q)
{
    Mm3Screen *s = scr();
    Mm3SpriteDraw *d = &s->spr;
    VideoSprite r = { 0 };
    spend(31 + 6 + 5);
    s->vflags |= q->vflags;
    d->mirror = q->facing;
    d->cols = q->cols;
    d->rows = q->rows;
    d->stride = q->stride;
    d->height = q->height;
    d->shift = q->shift;
    uint16_t seg = q->data_seg, src = q->data, skip = q->skip;
    d->mirror ^= M8(seg, (uint16_t)(src - 1));  /* the way the image faces now */
    uint16_t data = src;
    sprite_line = q->line;
    uint16_t at = V16((uint16_t)(sprite_row_table + q->line));
    if (skip) spend(2 + 3 * skip);
    src += (uint16_t)(skip * d->stride * 2);    /* the rows above the screen */

    int16_t col = (int16_t)(q->x - (s->cur.x & 0xFFF0)) >> 2;   /* in bytes */
    if (col < 0) {                              /* off the left edge */
        uint16_t cut = (uint16_t)-col;
        uint8_t w = d->cols;
        d->cols = (uint8_t)(w - cut);
        spend(3);
        if (!((int8_t)w > (int8_t)cut)) {       /* all of it: not reached by the tests */
            spend(1);
            r.cut = cut; r.at = at; r.src = src;
            goto done;
        }
        spend(3);
        src += cut << 1;
        col = 0;
    }
    at += (uint16_t)col;
    uint16_t width = (uint16_t)(d->cols + col);
    spend(6 + 2);
    if ((int16_t)width > (int16_t)sprite_row_bytes) {   /* off the right edge */
        d->cols -= (uint8_t)(width - sprite_row_bytes);
        spend(1);
    }
    r.over = (uint16_t)(width - sprite_row_bytes);
    if (d->mirror & SPR_MIRROR) {               /* each row's bytes reversed, and their pixels */
        r.mirrored = 1;
        video_mirror(seg, data, d->stride, d->height, 2, 11 + 2, 2 + 4, 2 + 5, 11);
    }
    spend(2);
    r.drawn = 1;
    r.masked = (uint8_t)cga_sprite_masked();
    r.src = src;
    r.at = at;
    cga_sprite_put(seg, src, at);
    if (VTAP_ON && s->cur.page == VSEG_CGA) vtap_foreign(VT_SCREEN);    /* a picture */
    else if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_SPRITE; e.page = s->cur.page; e.key = (uint32_t)seg << 16 | q->data;
        e.x = (int16_t)(q->x - (s->cur.x & 0xFFF0)) & ~3; e.y = q->line / 2; e.skip = q->skip; e.rows = d->rows;
        e.mx = q->x; e.sx = s->cur.x & 0xFFF0;
        e.flags = ((q->facing & SPR_MIRROR) ? VT_F_MIRROR : 0) | (r.masked ? VT_F_MASK : 0);
        vtap(&e);
    }
done:
    s->vflags &= ~VF_OPAQUE;
    return r;
}

#if GAME_LIFT
/* what drawing a sprite on page leaves (es0: es at the start), but for bx, si and ds, which
   it keeps */
static void cga_entry_regs(const VideoSprite *r, const Mm3Sprite *q, uint16_t es0, uint16_t page)
{
    const Mm3Screen *s = scr();
    if (!r->drawn) {
        es = es0;
        cx = r->cut; di = r->at; dx = 0;
        ax = s->cur.x & 0xFFF0;
        return;
    }
    es = page;
    ax = r->over;
    dx = 0;
    if (r->mirrored) {
        uint16_t span = (uint16_t)((s->spr.stride - 1) * 2), a, b;
        cga_mirror_last(q->data, s->spr.height, span, &a, &b);
        ax = (uint16_t)(M8(q->data_seg, b) << 8 | M8(q->data_seg, a));
        dx = span;
    }
    cga_blit_regs(q->data_seg, r->src, r->at, r->masked, page);
}

// @lift 7B2E near timed plain=cga_entry_draw
/* 5E19: bx = the entry. ds, si, bx kept; zf if no flags are left */
void cga_draw_sprite(void)
{
    uint16_t sds = ds, ssi = si, sbx = bx;
    const Mm3Sprite *q = sprite_at(bx);
    VideoSprite r = cga_entry_draw(q);
    cga_entry_regs(&r, q, sds, scr()->cur.page);
    bx = sbx; si = ssi;
    flags_logic(scr()->vflags);
}
#endif /* GAME_LIFT */

/* ---- the screen ---- */

/* wait for n vertical retraces (the start, then the end); the last status read */
static uint8_t cga_retraces_wait(uint16_t n)
{
    uint16_t status = vid_status_port();
    uint8_t v;
    spend(7);                                   /* the reads at the original's instruction counts */
    for (;;) {
        while (!((v = inb(status)) & STATUS_VRETRACE)) spend(3);   /* the start */
        spend(3);
        while ((v = inb(status)) & STATUS_VRETRACE) spend(3);      /* the end */
        if (!--n) break;
        spend(4);
    }
    return v;
}

#if GAME_LIFT
// @lift 7C28 near plain=cga_retraces_wait
/* 5E1B: cx = how many; cx = 0, al = the last status; dx kept */
void cga_wait_retraces(void)
{
    al = cga_retraces_wait(cx);
    cx = 0;
    set_cf(0); set_zf(1);
}
#endif /* GAME_LIFT */

/* where the shown part of the draw page starts */
static uint16_t cga_show_from(void)
{
    const Mm3View *c = &scr()->cur;
    return (uint16_t)((c->fine_x >> 2 & 3) + row_offset(c->fine_y * 2));
}

static uint8_t cga_last_status;                 /* what the wait for the retrace's end read last */
const GameVar mm3_cga_vars[] = { { &cga_last_status, sizeof cga_last_status }, { 0, 0 } };   /* (save states) */

/* copy the draw page to the screen from the fine scroll, once the retrace is over: 200 rows of
   80 bytes into the two banks. Returns the draw page. */
static uint16_t cga_page_show(void)
{
    uint16_t page = scr()->cur.page, src = cga_show_from(), status = vid_status_port(), dst = 0;
    uint8_t v;
    spend(15);                                  /* the reads at the original's instruction counts */
    while ((v = inb(status)) & STATUS_VRETRACE) spend(3);
    cga_last_status = v;
    spend(2 + 4);
    if (VTAP_ON) vtap_show(page, src % CGA_ROW * 4, src / CGA_ROW, 0, scr()->cur.x, scr()->cur.y);
    for (int k = 0; k < 100; k++) {             /* an even row, then an odd one */
        spend(2);                               /* the time row by row after each copy (rep movsw), */
        vid_copy(page, src, VSEG_CGA, dst, CGA_SCREEN_ROW);    /* so a frame that ends during it */
        vtap_rows(2 * k + 1);
        spend(41 + 3);                          /* shows what the original's would */
        src += CGA_ROW;
        dst += CGA_SCREEN_ROW + CGA_BANK - CGA_SCREEN_ROW;
        vid_copy(page, src, VSEG_CGA, dst, CGA_SCREEN_ROW);
        vtap_rows(2 * k + 2);
        spend(41 + 4);
        src += CGA_ROW;
        dst = (uint16_t)(dst + CGA_SCREEN_ROW - CGA_BANK);
    }
    spend(3);
    return page;
}

#if GAME_LIFT
// @lift 7C46 near timed plain=cga_page_show
/* 5E1D: bx = the draw page. ds kept; al = the last status read */
void cga_show_page(void)
{
    uint16_t src = cga_show_from();
    bx = cga_page_show();
    al = cga_last_status;
    es = VSEG_CGA;
    si = (uint16_t)(src + 200 * CGA_ROW);
    di = 100 * CGA_SCREEN_ROW;
    cx = 0; dx = 1;
    flags_sub16(100 * CGA_SCREEN_ROW + CGA_BANK, CGA_BANK);
}
#endif /* GAME_LIFT */

/* the animated tiles of the view on the draw page (unless Animation is off). (The time: the
   original's instructions, 7 a tile, 8 a row and 12) */
static void cga_tiles_animate(void)
{
    if (scr()->vflags & VF_NO_ANIMATION) { spend(3); return; }
    spend(12 + CGA_VIEW_ROWS * (8 + VIEW_COLS * 7));
    video_anim_view(scr()->cur.page, 0, CGA_VIEW_ROWS, 4, CGA_TILE_ROWS, 1);
}

#if GAME_LIFT
// @lift 7CA2 near timed plain=cga_tiles_animate
/* 5E1F: ds kept; bx = the last tile of the view; ax, dx as the tiles left them (ah from the
   map's segment, dx as it was, when none was drawn) */
void cga_animate_tiles(void)
{
    uint16_t sds = ds;
    const Mm3Screen *s = scr();
    if (s->vflags & VF_NO_ANIMATION) { cga_tiles_animate(); set_cf(0); set_zf(0); return; }
    ax = MAP_SEG;
    cga_tiles_animate();
    video_anim_regs(CGA_VIEW_ROWS);
    uint16_t last = (uint16_t)(s->cur.map_at + (CGA_VIEW_ROWS - 1) * s->width);
    es = s->cur.page;
    di = CGA_VIEW_ROWS * CGA_TILE_ROWS;
    si = (uint16_t)(last + s->width);
    bx = map_byte(last + VIEW_COLS - 1);
    cx = 0;
    flags_add16(last, s->width);
    ds = sds;
}
#endif /* GAME_LIFT */

/* where row line / 2 (even), tile column col is on the screen: rows of 54h less 2 a row, 50h a
   row pair */
static uint16_t cga_shown_at(uint16_t line, uint16_t col)
{
    uint16_t half = line >> 1;
    return (uint16_t)(row_offset(half) - (half << 1) + (col << 2));
}

/* tile straight on the screen at row line / 2 (even), tile column col */
static void cga_tile_put_shown(uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = cga_shown_at(line, col), src = (uint16_t)(tile * CGA_TILE_BYTES);
    vtap_foreign(VT_SCREEN);
    for (int k = 0; k < 8; k++, src += 8, at += CGA_SCREEN_ROW) {
        vid_copy(cga_tiles_seg, src, VSEG_CGA, at, 4);                      /* even row */
        vid_copy(cga_tiles_seg, (uint16_t)(src + 4), VSEG_CGA, (uint16_t)(at + CGA_BANK), 4);  /* odd row */
    }
}

#if GAME_LIFT
// @lift 7CE6 near plain=cga_tile_put_shown
/* 5E23: ah = the tile, bx = row (row_offset index), cx = column. ds, bx, cx, si kept */
void cga_draw_tile_shown(void)
{
    uint16_t at = cga_shown_at(bx, cx);
    cga_tile_put_shown(ah, bx, cx);
    es = VSEG_CGA;
    ax = (uint16_t)(ah * CGA_TILE_BYTES);
    di = (uint16_t)(at + 8 * CGA_SCREEN_ROW);
    flags_sub16((uint16_t)(at + 7 * CGA_SCREEN_ROW + CGA_BANK + 4), CGA_BANK - CGA_SCREEN_ROW + 4);
}
#endif /* GAME_LIFT */

/* an energy bar straight on the screen at row line / 2, column col: units of 32, from the
   bottom a lit row and a dark row (the colour is 3) */
static void cga_bar_put_shown(uint16_t line, uint16_t col, uint8_t units, uint8_t colour)
{
    (void)colour;
    uint16_t at = (uint16_t)(screen_row_offset(line) + (col << 2) + 3);
    vtap_foreign(VT_SCREEN);
    SET8(VSEG_CGA, at, 0);
    SET8(VSEG_CGA, (uint16_t)(at + 1), 0);
    at += CGA_BANK - CGA_SCREEN_ROW;            /* the odd row above */
    for (int k = 0; k < 32; k++, at -= CGA_SCREEN_ROW) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        SET8(VSEG_CGA, at, v);
        SET8(VSEG_CGA, (uint16_t)(at + 1), v);
        SET8(VSEG_CGA, (uint16_t)(at - CGA_BANK), 0);
        SET8(VSEG_CGA, (uint16_t)(at - CGA_BANK + 1), 0);
    }
}

#if GAME_LIFT
// @lift 7D29 near plain=cga_bar_put_shown
/* 5E25: bx = row, cx = column, dh = units (counted down by 32). bx kept */
void cga_draw_bar_shown(void)
{
    uint16_t at = (uint16_t)(screen_row_offset(bx) + (cx << 2) + 3 + CGA_BANK - CGA_SCREEN_ROW);
    cga_bar_put_shown(bx, cx, dh, dl);
    dh -= 32;
    di = (uint16_t)(at - 32 * CGA_SCREEN_ROW);
    flags_sub16((uint16_t)(di + CGA_SCREEN_ROW), CGA_SCREEN_ROW);
}
#endif /* GAME_LIFT */

/* draw the sprite of a frame at (x, y) plus its offsets straight on the screen, opaque: on
   B800 with the screen's rows */
static VideoSprite cga_picture_show(uint16_t frame, uint16_t x, uint16_t y)
{
    Mm3Screen *s = scr();
    Mm3Sprite *e = video_shown_entry(frame, x, y);
    uint16_t sx = s->cur.x, spage = s->cur.page;
    s->cur.page = VSEG_CGA;
    s->cur.x = 0;
    sprite_row_bytes = CGA_SCREEN_ROW;
    sprite_row_table = SCREEN_ROW_OFFSET;
    VideoSprite r = cga_entry_draw(e);
    sprite_row_table = ROW_OFFSET;
    sprite_row_bytes = CGA_ROW;
    s->cur.page = spage;
    s->cur.x = sx;
    return r;
}

#if GAME_LIFT
// @lift 7D72 near plain=cga_picture_show
/* 5E27: di = a frame, cx, dx = the position. ds, es, bx, si kept */
void cga_draw_sprite_shown(void)
{
    uint16_t sds = ds, ses = es, sbx = bx, ssi = si;
    VideoSprite r = cga_picture_show(di, cx, dx);
    const Mm3Sprite *e = &mm3_sprites()->shown;
    cga_entry_regs(&r, e, ses, VSEG_CGA);
    if (!r.drawn) ax = 0;                       /* the camera at 0 while it drew */
    ds = sds; es = ses; bx = sbx; si = ssi;
    flags_logic(scr()->vflags);
}
#endif /* GAME_LIFT */

/* fill the draw page (and its background copy) with colour 1 */
static void cga_page_clear(void)
{
    uint16_t seg = scr()->cur.page;
    vtap_foreign(seg);
    for (uint16_t at = 0; at < 2 * 0x20D0; at += 2) SET16(seg, at, 0x5555);
}

#if GAME_LIFT
// @lift 7E03 near plain=cga_page_clear
/* 5E21 */
void cga_clear_page(void)
{
    cld();
    cga_page_clear();
    es = scr()->cur.page;
    ax = 0x5555;
    di = 2 * 0x20D0;
    cx = 0;
}
#endif /* GAME_LIFT */

/* back to the first pages, and all the tiles of the view on the draw page */
static void cga_screen_draw(void)
{
    Mm3Screen *s = scr();
    s->cur.page = cga_page0;
    s->next.page = cga_page1;
    uint16_t at = 0, map = s->cur.map_at;
    for (int r = 0; r < CGA_VIEW_ROWS; r++, at += CGA_TILE_ROWS, map += s->width)
        for (int c = 0; c < VIEW_COLS; c++) cga_tile_put(map_byte(map + c), s->cur.page, (uint16_t)(at + 4 * c));
}

#if GAME_LIFT
// @lift 7E13 near plain=cga_screen_draw
/* 5E29: ds kept */
void cga_draw_screen(void)
{
    const Mm3Screen *s = scr();
    cga_screen_draw();
    uint16_t last = (uint16_t)(s->cur.map_at + (CGA_VIEW_ROWS - 1) * s->width);
    uint8_t tile = map_byte(last + VIEW_COLS - 1);
    es = s->cur.page;
    ax = cga_tile_ax(tile);
    si = (uint16_t)(tile * CGA_TILE_BYTES + CGA_TILE_BYTES);
    dx = 1;
    di = CGA_VIEW_ROWS * CGA_TILE_ROWS;
    bx = (uint16_t)(last + s->width);
    cx = 0;
    flags_add16(last, s->width);
}
#endif /* GAME_LIFT */

/* does nothing. The bytes after the original's ret (7E57-7E8C, never jumped to) are a disabled
   routine that copied 192 rows of the draw page to the screen. */
static void cga_spare_entry(void)
{
}

#if GAME_LIFT
// @lift 7E56 near plain=cga_spare_entry
/* 5E2B */
void cga_copy_page_disabled(void)
{
    cga_spare_entry();
}
#endif /* GAME_LIFT */

/* the blocks the CGA driver frees, in order */
static const uint16_t cga_freed[] = {
    BLOCK_590A, BLOCK_590E, BLOCK_5912, BLOCK_5916, BLOCK_591A, BLOCK_591E, BUF_592A, BUF_592C, BUF_592E, BLOCK_590C,
};

/* give the driver's memory back to DOS; 0 if it refused */
static int cga_memory_free(void)
{
    for (unsigned i = 0; i < sizeof cga_freed / sizeof cga_freed[0]; i++)
        if (video_dos_free(V16(cga_freed[i]))) return 0;  /* not reached by the tests */
    return 1;
}

#if GAME_LIFT
// @lift 7E8D near plain=cga_memory_free
/* 5E2D: if DOS refuses, the game ends with an error */
void cga_free_memory(void)
{
    if (!cga_memory_free()) {
        exit_error = 1;
        jmp_far(game_dseg, EXIT_WITH_ERROR);
    }
}
#endif /* GAME_LIFT */

const Mm3VideoDriver mm3_video_cga = {
    "CGA", mm3_cga_entries, cga_mode_setup, cga_memory_free, cga_row_put, cga_sprites_convert,
    cga_tile_store, cga_tile_mask_store, cga_map_tile_put, cga_tile_put, cga_scroll_view,
    cga_bar_put, cga_entry_draw, cga_retraces_wait, cga_page_show, cga_tiles_animate,
    cga_page_clear, cga_tile_put_shown, cga_bar_put_shown, cga_picture_show, cga_screen_draw,
    cga_spare_entry,
};
