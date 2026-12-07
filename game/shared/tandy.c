/* tandy.c - what MM1's Tandy driver (vdrv_tandy.c) and MM3's (video_tandy.c) do the same way
 * (tandy.h). */
#include "tandy.h"
#include "screen.h"

#define VSEG_CGA        0xB800
#define BANK            0x2000          /* the screen's rows go round four banks */
#define SCREEN_ROW      0xA0            /* bytes a row of the screen */
#define ROW             SH_TANDY_ROW
#define TILE_ROWS       (16 * ROW)      /* a row of tiles */
#define PAGE_SIZE       0x8880          /* 208 rows */
#define VIEW_COLS       21
#define VIEW_ROWS       13

static void vid_copy(uint16_t sseg, uint16_t src, uint16_t dseg, uint16_t dst, uint16_t n)
{
    for (; n; n--) SET8(dseg, dst++, M8(sseg, src++));    /* rep movsb */
}
static uint16_t row_at(const ShTandy *g, uint16_t line) { return V16((uint16_t)(g->rows + line)); }
static void timed(const ShTandy *g, int n) { if (g->timed) spend(n); }

void sh_tandy_tile(const ShTandy *g, uint8_t tile, uint16_t seg, uint16_t at, uint16_t back)
{
    uint16_t tiles = g->tiles_seg(), src = (uint16_t)(tile * SH_TANDY_TILE);
    int masking = !(sh_tandy_screen(g)->vflags & SH_VF_NO_MASKING);
    timed(g, g->t_tile[masking]);
    for (int r = 0; r < 16; r++, src += 8, at += ROW) {
        if (masking)
            for (int k = 0; k < 8; k += 2) SET16(back, (uint16_t)(at + k), M16(tiles, (uint16_t)(src + SH_TANDY_MASKS + k)));
        for (int k = 0; k < 8; k++) SET8(seg, (uint16_t)(at + k), M8(tiles, (uint16_t)(src + k)));
    }
}

void sh_tandy_view(const ShTandy *g, uint16_t seg, uint16_t map, ShTileFn *tile)
{
    uint16_t width = sh_tandy_screen(g)->width, at = 0;
    for (int r = 0; r < VIEW_ROWS; r++, at += TILE_ROWS, map += width)
        for (int c = 0; c < VIEW_COLS; c++) tile(sh_byte(g->map, (uint16_t)(map + c)), seg, (uint16_t)(at + 8 * c));
}

/* (timed: the original's instructions, counted on each path; the copies are rep movsb) */
void sh_tandy_scroll(const ShTandy *g, int16_t right, int16_t down, ShTileFn *tile)
{
    ShScreen *s = sh_tandy_screen(g);
    s->edges = 0;
    s->copy_from = 0;
    s->copy_to = 0;
    s->copy_count = PAGE_SIZE;
    sh_scroll_track(s, right, down, 8, TILE_ROWS);
    timed(g, 50 + sh_scroll_insns(s->edges) + s->copy_count);
    vid_copy(s->cur.page, s->copy_from, s->next.page, s->copy_to, s->copy_count);
    if (!(s->vflags & SH_VF_NO_MASKING)) {          /* the masks */
        timed(g, 8 + s->copy_count);
        vid_copy(s->cur.aux, s->copy_from, s->next.aux, s->copy_to, s->copy_count);
    }
    uint16_t map = s->next.map_at, at = 0;
    if (s->edges & (SH_EDGE_DOWN | SH_EDGE_UP)) {   /* a row: the bottom or the top */
        timed(g, 3 + VIEW_COLS * 5);
        if (!(s->edges & SH_EDGE_UP)) { map += sh_screen_map(s)->below; at += (VIEW_ROWS - 1) * TILE_ROWS; timed(g, 2); }
        for (int c = 0; c < VIEW_COLS; c++) tile(sh_byte(g->map, (uint16_t)(map + c)), s->next.page, (uint16_t)(at + 8 * c));
    }
    map = s->next.map_at; at = 0;
    if (s->edges & (SH_EDGE_RIGHT | SH_EDGE_LEFT)) {    /* a column: the right or the left */
        timed(g, 3 + VIEW_ROWS * 4);
        if (!(s->edges & SH_EDGE_LEFT)) { map += VIEW_COLS - 1; at += 8 * (VIEW_COLS - 1); timed(g, 2); }
        for (int r = 0; r < VIEW_ROWS; r++, map += s->width)
            tile(sh_byte(g->map, map), s->next.page, (uint16_t)(at + r * TILE_ROWS));
    }
}

uint16_t sh_tandy_bar_at(const ShTandy *g, uint16_t col)
{
    const ShView *c = &sh_tandy_screen(g)->cur;
    return (uint16_t)(col * 4 + row_at(g, (uint16_t)(c->fine_y * 2)) + (c->fine_x >> 1 & 6));
}

void sh_tandy_bar(const ShTandy *g, uint16_t col, uint8_t units)
{
    uint16_t seg = sh_tandy_screen(g)->cur.page, at = sh_tandy_bar_at(g, col);
    for (int k = 0; k < 4; k++) SET8(seg, (uint16_t)(at + k), 0);
    at -= ROW;
    for (int u = 0; u < 32; u++, at -= 2 * ROW) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        for (int k = 0; k < 4; k++) SET8(seg, (uint16_t)(at + k), v);
        for (int k = 0; k < 4; k++) SET8(seg, (uint16_t)(at - ROW + k), 0);
    }
}

uint16_t sh_tandy_screen_at(const ShTandy *g, uint16_t line, uint16_t col)
{
    uint16_t quarter = line >> 2;                   /* rows of A8h less 4 a row: A0h a row in each bank */
    return (uint16_t)(row_at(g, quarter) - (quarter << 2) + (col << 3));
}

void sh_tandy_tile_shown(const ShTandy *g, uint8_t tile, uint16_t line, uint16_t col)
{
    uint16_t at = sh_tandy_screen_at(g, line, col), tiles = g->tiles_seg(), src = (uint16_t)(tile * SH_TANDY_TILE);
    for (int k = 0; k < 4; k++, at += SCREEN_ROW)
        for (int bank = 0; bank < 4; bank++, src += 8)
            vid_copy(tiles, src, VSEG_CGA, (uint16_t)(at + bank * BANK), 8);
}

uint16_t sh_tandy_banks_up(uint16_t at, uint16_t by)
{
    at -= by;
    if (at & 0x8000) at = (uint16_t)((at - SCREEN_ROW) & 0x7FFF);
    return at;
}

uint16_t sh_tandy_bar_shown_at(const ShTandy *g, uint16_t line, uint16_t col)
{
    uint16_t quarter = line >> 2, back = (uint16_t)(quarter << 2), at = row_at(g, (uint16_t)(quarter & 0xFFFE));
    if (back & 4) {                                 /* an odd row: the next bank */
        back &= 0xFFF8;
        at += 2 * BANK;
    }
    return (uint16_t)(at - back + (col << 3) + 2);
}

void sh_tandy_bar_shown(const ShTandy *g, uint16_t line, uint16_t col, uint8_t units)
{
    uint16_t at = sh_tandy_bar_shown_at(g, line, col);
    for (int k = 0; k < 4; k++) SET8(VSEG_CGA, (uint16_t)(at + k), 0);
    at = sh_tandy_banks_up(at, BANK);               /* the row above */
    for (int u = 0; u < 32; u++) {
        units--;
        uint8_t v = (units & 0x80) ? 0 : 0xFF;
        for (int k = 0; k < 4; k++) SET8(VSEG_CGA, (uint16_t)(at + k), v);
        for (int k = 0; k < 4; k++) SET8(VSEG_CGA, (uint16_t)(at - BANK + k), 0);
        at = sh_tandy_banks_up(at, 2 * BANK);
    }
}
