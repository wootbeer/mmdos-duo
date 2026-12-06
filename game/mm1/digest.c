/* digest.c - Mega Man (MM1)'s state digest (game/digest.h): the parts of its memory that are the
 * game's state at the end of a game frame. From RIG_WRITERS runs over every MM1 script (EGA, CGA,
 * Tandy; docs/ENGINE.md, "State digest"):
 *   data 0000-018F   the map's row table
 *   data 87F0        vflags (the setup's choices)
 *   data 87FE-8837   the pages and the camera, the scroll's copy, edges, tick, phase[4], map size
 *   data 89F4-D8F3   the tile tables and the map
 *   code 0000-1228   the variables, sound_ptr, the sprite queue, the player, his shots, the
 *                    explosion, their frames, ...
 *   code 12E9-13C7   the loader's variables, the driver's table, the overlay's entry points, the
 *                    buffers' segments
 *   code 1668-545F   the rest of the code segment (code; the setup screen keeps a word there)
 *   ovl  0000-3FFF   the stage overlay (2FB0, up to the stack): its code, enemies, items, bosses
 * Left out: the drivers' buffers (data 0190-87EF: CGA tiles and masks, EGA tile masks), the
 * sprite being drawn (data 87F1-87FD), the constant data at 8838-89F3, the file buffer (code
 * 1229-12E8), the drivers' row and mirror tables (code 13C8-1667), the sprite files as the
 * drivers convert them (1540, 1FC0), the stack (33B0) and the drivers' DOS memory. */
#include "object.h"
#include "../digest.h"

void (*mm1_frame_hook)(void);

int mm1_state_regions(StateRegion *r)
{
    static const struct { const char *seg; uint16_t para, off; uint32_t len; } parts[] = {
        { "data", 0x0000, 0x0000, 0x0190 },
        { "data", 0x0000, 0x87F0, 0x0001 },
        { "data", 0x0000, 0x87FE, 0x003A },
        { "data", 0x0000, 0x89F4, 0x4F00 },
        { "code", 0x0FFA, 0x0000, 0x1229 },
        { "code", 0x0FFA, 0x12E9, 0x00DF },
        { "code", 0x0FFA, 0x1668, 0x3DF8 },
        { "ovl",  0x2FB0, 0x0000, 0x4000 },
    };
    int n = (int)(sizeof parts / sizeof parts[0]);
    for (int i = 0; i < n; i++)
        r[i] = (StateRegion){ parts[i].seg, parts[i].off, parts[i].len, LIN(SEG_LOADED + parts[i].para, parts[i].off) };
    return n;
}

uint64_t mm1_state_digest(void)
{
    StateRegion r[STATE_REGIONS_MAX];
    int n = mm1_state_regions(r);
    uint64_t h = STATE_HASH_INIT;
    for (int i = 0; i < n; i++) h = state_hash(h, &cpu.memory[r[i].lin], r[i].len);
    return h;
}
