/* cga.c - what MM1's CGA driver (vdrv_cga.c) and MM3's (video_cga_p1.c, video_cga_p2.c) do the
 * same way (cga.h). */
#include "cga.h"
#include "screen.h"
#include "vtap.h"

#define VSEG_CGA        0xB800
#define CGA_BANK        0x2000          /* the screen's odd rows */
#define SCREEN_ROW      0x50            /* bytes a row of the screen */
#define ROW             SH_CGA_ROW
#define TILE_ROWS       (16 * ROW)      /* a row of tiles */
#define VIEW_COLS       21

static void vid_copy(uint16_t sseg, uint16_t src, uint16_t dseg, uint16_t dst, uint16_t n)
{
    for (; n; n--) SET8(dseg, dst++, M8(sseg, src++));    /* rep movsb */
}

/* (the time: the original's instructions, 8 a row with the mask, 4 without, and t_tile) */
void sh_cga_tile(const ShCga *g, uint8_t tile, uint16_t seg, uint16_t at)
{
    uint16_t tiles = g->tiles_seg(), src = (uint16_t)(tile * SH_CGA_TILE + g->tiles);
    int masking = !(sh_cga_screen(g)->vflags & SH_VF_NO_MASKING);
    uint16_t at0 = at;
    spend(g->t_tile + 16 * (masking ? 8 : 4));
    for (int r = 0; r < 16; r++, src += 4, at += ROW) {
        if (masking) {
            SET16(seg, (uint16_t)(at + g->page_size), M16(tiles, (uint16_t)(src + SH_CGA_MASKS)));
            SET16(seg, (uint16_t)(at + g->page_size + 2), M16(tiles, (uint16_t)(src + SH_CGA_MASKS + 2)));
        }
        for (int i = 0; i < 4; i++) SET8(seg, (uint16_t)(at + i), M8(tiles, (uint16_t)(src + i)));
    }
    vtap_tile(seg, at0, tile, masking);
}

void sh_cga_view(const ShCga *g, uint16_t seg, uint16_t map, ShTileFn *tile)
{
    uint16_t width = sh_cga_screen(g)->width, at = 0;
    for (int r = 0; r < g->view_rows; r++, at += TILE_ROWS, map += width)
        for (int c = 0; c < VIEW_COLS; c++) tile(sh_byte(g->map, (uint16_t)(map + c)), seg, (uint16_t)(at + 4 * c));
}

/* (the time: the original's instructions, counted on each path; the copies are rep movsb) */
void sh_cga_scroll(const ShCga *g, int16_t right, int16_t down, ShTileFn *tile)
{
    ShScreen *s = sh_cga_screen(g);
    s->edges = 0;
    s->copy_from = 0;
    s->copy_to = 0;
    s->copy_count = g->page_size;
    sh_scroll_track(s, right, down, 4, TILE_ROWS);
    if (g->scroll_split) spend(sh_scroll_insns(s->edges));
    uint16_t from = s->cur.page, to = s->next.page;
    int masking = !(s->vflags & SH_VF_NO_MASKING);
    spend(51 + (g->scroll_split ? 0 : sh_scroll_insns(s->edges)) + s->copy_count);
    vid_copy(from, s->copy_from, to, s->copy_to, s->copy_count);
    vtap_copy(from, to, (s->edges & SH_EDGE_RIGHT) ? 1 : (s->edges & SH_EDGE_LEFT) ? -1 : 0,
              (s->edges & SH_EDGE_DOWN) ? 1 : (s->edges & SH_EDGE_UP) ? -1 : 0, masking);
    if (masking) {                                  /* the masks */
        spend(8 + s->copy_count);
        vid_copy(from, (uint16_t)(s->copy_from + g->page_size), to, (uint16_t)(s->copy_to + g->page_size), s->copy_count);
    }
    uint16_t map = s->next.map_at, at = 0;
    if (s->edges & (SH_EDGE_DOWN | SH_EDGE_UP)) {   /* a row: the bottom or the top */
        spend(3 + VIEW_COLS * 5);
        if (!(s->edges & SH_EDGE_UP)) { map += sh_screen_map(s)->below; at += (g->view_rows - 1) * TILE_ROWS; spend(2); }
        for (int c = 0; c < VIEW_COLS; c++) tile(sh_byte(g->map, (uint16_t)(map + c)), to, (uint16_t)(at + 4 * c));
    }
    map = s->next.map_at; at = 0;
    if (s->edges & (SH_EDGE_RIGHT | SH_EDGE_LEFT)) {    /* a column: the right or the left */
        spend(3 + g->view_rows * 4);
        if (!(s->edges & SH_EDGE_LEFT)) { map += VIEW_COLS - 1; at += 4 * (VIEW_COLS - 1); spend(2); }
        for (int r = 0; r < g->view_rows; r++, map += s->width)
            tile(sh_byte(g->map, map), to, (uint16_t)(at + r * TILE_ROWS));
    }
}

uint16_t sh_cga_bar_at(const ShCga *g, uint16_t col)
{
    const ShView *c = &sh_cga_screen(g)->cur;
    return (uint16_t)(col * 2 + sh_cga_row(g, (uint16_t)(c->fine_y * 2)) + (c->fine_x >> 2 & 3));
}

void sh_cga_bar(const ShCga *g, uint16_t col, uint8_t units)
{
    uint16_t seg = sh_cga_screen(g)->cur.page, at = sh_cga_bar_at(g, col);
    if (VTAP_ON) {
        VtEvent e = { 0 };
        e.op = VT_BAR; e.page = seg; e.x = at % ROW * 4; e.y = at / ROW; e.units = units; e.colour = 3;
        vtap(&e);
    }
    SET8(seg, at, 0);
    SET8(seg, (uint16_t)(at + 1), 0);
    at -= ROW;
    for (int k = 0; k < 32; k++, at -= 2 * ROW) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        for (int b = 0; b < 2; b++) {
            SET8(seg, (uint16_t)(at + b), v);
            SET8(seg, (uint16_t)(at + b - ROW), 0);
        }
    }
}

uint16_t sh_cga_screen_at(const ShCga *g, uint16_t line, uint16_t col)
{
    uint16_t half = line >> 1;                      /* rows of 54h less 2 a row: 50h a row pair */
    return (uint16_t)(sh_cga_row(g, half) - (half << 1) + (col << 2));
}

void sh_cga_tile_shown(const ShCga *g, uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = sh_cga_screen_at(g, line, col), tiles = g->tiles_seg(), src = (uint16_t)(tile * SH_CGA_TILE + g->tiles);
    vtap_foreign(VT_SCREEN);
    for (int k = 0; k < 8; k++, src += 8, at += SCREEN_ROW) {
        vid_copy(tiles, src, VSEG_CGA, at, 4);                                      /* even row */
        vid_copy(tiles, (uint16_t)(src + 4), VSEG_CGA, (uint16_t)(at + CGA_BANK), 4);  /* odd row */
    }
}

void sh_cga_bar_shown(uint16_t at, uint8_t units)
{
    vtap_foreign(VT_SCREEN);
    SET8(VSEG_CGA, at, 0);
    SET8(VSEG_CGA, (uint16_t)(at + 1), 0);
    at += CGA_BANK - SCREEN_ROW;                    /* the odd row above */
    for (int k = 0; k < 32; k++, at -= SCREEN_ROW) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        SET8(VSEG_CGA, at, v);
        SET8(VSEG_CGA, (uint16_t)(at + 1), v);
        SET8(VSEG_CGA, (uint16_t)(at - CGA_BANK), 0);
        SET8(VSEG_CGA, (uint16_t)(at - CGA_BANK + 1), 0);
    }
}
