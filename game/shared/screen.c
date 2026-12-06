/* screen.c - the frame end and the video drivers' helpers that MM1 (sprite_queue.c,
 * vdrv_common.c) and MM3 (sprite_list.c, video_ega.c) share (screen.h). */
#include "screen.h"

void sh_frame_end(ShScreen *s, void (*flush)(void), uint16_t (*show)(void))
{
    flush();
    s->tick++;
    for (int i = 0; i < 4; i++) {
        if ((int8_t)--s->phase[i] >= 0) break;
        s->phase[i] = 2;
    }
    uint16_t page = show();
    ShView *c = &s->cur;
    const ShView *n = &s->next;
    c->x = n->x; c->fine_x = n->fine_x; c->col = n->col;
    c->y = n->y; c->fine_y = n->fine_y; c->row = n->row;
    c->map_at = n->map_at;
    c->page = n->page;                              /* the page drawn is shown */
    s->next.page = page;
}

void sh_scroll_track(ShScreen *s, int16_t right, int16_t down, uint16_t col_bytes, uint16_t row_bytes)
{
    ShView *n = &s->next;
    n->x += (uint16_t)right;
    n->fine_x += (uint16_t)right;
    uint16_t whole = n->fine_x & 0xFFF0;
    n->fine_x &= 0xF;
    if (whole) {
        if (!(whole & 0x8000)) { s->copy_from += col_bytes; n->col++; n->map_at++; s->edges |= SH_EDGE_RIGHT; }
        else { s->copy_to += col_bytes; n->col--; n->map_at--; s->edges |= SH_EDGE_LEFT; }
        s->copy_count -= col_bytes;
    }
    n->y += (uint16_t)down;
    n->fine_y += (uint16_t)down;
    whole = n->fine_y & 0xFFF0;
    n->fine_y &= 0xF;
    if (whole) {
        if (!(whole & 0x8000)) { s->copy_from += row_bytes; n->row++; n->map_at += s->width; s->edges |= SH_EDGE_DOWN; }
        else { s->copy_to += row_bytes; n->row--; n->map_at -= s->width; s->edges |= SH_EDGE_UP; }
        s->copy_count -= row_bytes;
    }
}

int sh_scroll_insns(uint8_t edges)
{
    return (edges & SH_EDGE_RIGHT ? 7 : edges & SH_EDGE_LEFT ? 6 : 0)
         + (edges & SH_EDGE_DOWN ? 7 : edges & SH_EDGE_UP ? 6 : 0);
}

void sh_mirror(uint16_t seg, uint16_t data, uint16_t cols, uint16_t rows, int unit, uint16_t flip,
               int t_start, int t_row, int t_part, int t_swap)
{
    SET8(seg, (uint16_t)(data - 1), (uint8_t)~M8(seg, (uint16_t)(data - 1)));
    uint16_t span = (uint16_t)(cols * unit - unit), row = data;
    spend(t_start);
    do {
        spend(t_row);
        for (int part = 0; part < unit; part++) {
            uint16_t a = (uint16_t)(row + part), b = (uint16_t)(row + part + span);
            spend(t_part);
            do {
                spend(t_swap);
                uint8_t va = M8(seg, a), vb = M8(seg, b);
                SET8(seg, a, V8((uint16_t)(flip + vb)));
                SET8(seg, b, V8((uint16_t)(flip + va)));
                a += unit; b -= unit;
            } while (a <= b);
        }
        row += span + unit;
    } while (--rows);
}

int sh_dos_free(uint16_t seg)
{
    ah = 0x49; es = seg;
    dos_int(0x21);
    return get_cf();
}

int sh_dos_alloc(uint16_t paras, uint16_t *seg)
{
    ah = 0x48; bx = paras;
    dos_int(0x21);
    if (get_cf()) return 0;
    *seg = ax;
    return 1;
}

void sh_driver_install(const uint16_t *slots, int n, const uint16_t *entries, int skip_zero)
{
    for (int i = 0; i < n; i++)
        if (entries[i] || !skip_zero) V16(slots[i]) = entries[i];
}
