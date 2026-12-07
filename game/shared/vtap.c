/* vtap.c - the scene tap's hook (vtap.h) and the decoders both games' drivers share: the
 * sprite formats as the loaders leave them, before a driver converts them in place. They only
 * read the game's memory (never through the video devices) and run only when the hook is set. */
#define GAME_PLAIN                      /* plain C: no registers in the client (game/x86.h) */
#include "vtap.h"
#include "../x86.h"
#include <stdlib.h>

void (*vtap_hook)(const VtEvent *e);

static uint8_t *vtap_buf(int n)
{
    static uint8_t *b;
    static int size;
    if (n > size) { free(b); size = n * 2; b = (uint8_t *)malloc((size_t)size); }
    return b;
}

static void vtap_sprite_pix(uint32_t key, int w, int h, const uint8_t *pix)
{
    VtEvent e = { 0 };
    e.op = VT_SPRITE_PIX; e.key = key; e.w = w; e.h = h; e.pix = pix;
    vtap_hook(&e);
}

void vtap_sprite_units(uint16_t seg, uint16_t off, int cols, int rows)
{
    if (!vtap_hook || cols <= 0 || rows <= 0) return;
    int w = cols * 8;
    uint8_t *pix = vtap_buf(w * rows);
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            const uint8_t *u = &cpu.memory[LIN(seg, (uint16_t)(off + (r * cols + c) * 5))];
            for (int b = 0; b < 8; b++) {
                int bit = 7 - b, v = 0;
                for (int p = 0; p < 4; p++) v |= (u[1 + p] >> bit & 1) << p;
                pix[r * w + c * 8 + b] = (u[0] >> bit & 1) ? (uint8_t)v : VT_CLEAR;
            }
        }
    vtap_sprite_pix((uint32_t)seg << 16 | off, w, rows, pix);
}

void vtap_sprite_groups(uint16_t seg, uint16_t off, int cols, int rows)
{
    if (!vtap_hook || cols <= 0 || rows <= 0) return;
    int w = cols * 8;
    uint8_t *pix = vtap_buf(w * rows);
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            const uint8_t *g = &cpu.memory[LIN(seg, (uint16_t)(off + (r * cols + c) * 9))];
            for (int b = 0; b < 8; b++)
                pix[r * w + c * 8 + b] = (g[0] >> (7 - b) & 1) ? (uint8_t)(g[1 + b] & 15) : VT_CLEAR;
        }
    vtap_sprite_pix((uint32_t)seg << 16 | off, w, rows, pix);
}

void vtap_tile_planar(int tile, const uint8_t *buf)
{
    if (!vtap_hook) return;
    uint8_t pix[256];
    for (int r = 0; r < 16; r++)
        for (int x = 0; x < 16; x++) {
            int v = 0;
            for (int plane = 0; plane < 4; plane++) v |= (buf[r * 8 + plane * 2 + x / 8] >> (7 - x % 8) & 1) << plane;
            pix[r * 16 + x] = (uint8_t)v;
        }
    VtEvent e = { 0 };
    e.op = VT_TILE_PIX; e.tile = tile; e.pix = pix;
    vtap_hook(&e);
}

void vtap_tile_mask(int tile, const uint8_t *mask)
{
    if (!vtap_hook) return;
    VtEvent e = { 0 };
    e.op = VT_TILE_MASK; e.tile = tile; e.pix = mask;
    vtap_hook(&e);
}

void vtap_show(uint16_t page, int x, int y, int rows, int mx, int my)
{
    if (!vtap_hook) return;
    VtEvent e = { 0 };
    e.op = VT_SHOW; e.page = page; e.x = x; e.y = y; e.rows = rows; e.flags = VT_F_LINES;
    e.mx = mx; e.my = my; e.sx = mx & 0xFFF0; e.sy = my & 0xFFF0;
    vtap_hook(&e);
}

void vtap_rows(int rows)
{
    if (!vtap_hook) return;
    VtEvent e = { 0 };
    e.op = VT_ROWS; e.rows = rows;
    vtap_hook(&e);
}

/* the sprite queue's entries and the objects that queued them (by the entry's offset) */
static uint32_t vtap_pending;
static struct { uint16_t slot, x, y; uint32_t obj; } vtap_slots[256];
const GameVar vtap_vars[] = { { &vtap_pending, sizeof vtap_pending }, { vtap_slots, sizeof vtap_slots }, { 0, 0 } };

void vtap_source(uint32_t obj) { if (vtap_hook) vtap_pending = obj; }

uint32_t vtap_take_source(void)
{
    uint32_t o = vtap_pending;
    vtap_pending = 0;
    return o;
}

void vtap_queued(uint16_t slot, uint32_t obj, uint16_t x, uint16_t y)
{
    if (!vtap_hook) return;
    int i = (slot >> 1) & 255;
    vtap_slots[i].slot = slot; vtap_slots[i].obj = obj; vtap_slots[i].x = x; vtap_slots[i].y = y;
}

void vtap_drawing(uint16_t slot)
{
    if (!vtap_hook) return;
    int i = (slot >> 1) & 255;
    VtEvent e = { 0 };
    e.op = VT_SOURCE;
    if (vtap_slots[i].slot == slot) { e.key = vtap_slots[i].obj; e.mx = (int16_t)vtap_slots[i].x; e.my = (int16_t)vtap_slots[i].y; }
    vtap_slots[i].slot = 0xFFFF;
    vtap_hook(&e);
}
