/* digest.c - Mega Man 3's state digest (game/digest.h): the parts of its memory that are the
 * game's state at the end of a game frame. From RIG_WRITERS runs over every MM3 script (EGA, CGA,
 * Tandy; docs/ENGINE.md, "State digest"):
 *   ds  0000-53C3    code and variables: sound_ptr and the ticks, the sprite lists, the player,
 *                    his shots, the debris, the stage's objects, object_count, the setup, ...
 *   ds  55C4-593C    the sprite loader's variables, the memory blocks' segments, the old vectors,
 *                    vflags
 *   ds  594A-5988    the views (camera, pages), the scroll's copy, edges, the animation clock and
 *                    phases, the map's size, rand_seed
 *   ds  5B49-5D08    the map's row table
 *   ds  5E09-78D6    the driver's table (the game patches it), variables, code
 *   map 0000-7BFF    the map and its tile tables (0D8A)
 * Left out: the decoded line or tile (ds 53C4-55C3), the sprite being drawn (593D-5949), the
 * drivers' row table (5989-5B48) and bit table (5D09-5E08), CGA's sprite variables and row table
 * (78D7-7A6C), the code after it with the LZW state (B1E3), the stack, the file read whole, the
 * LZW table, and the sprite and tile buffers in DOS memory. */
#include "mm3.h"
#include "../digest.h"

void (*mm3_frame_hook)(void);

int mm3_state_regions(StateRegion *r)
{
    static const struct { const char *seg; uint16_t para, off; uint32_t len; } parts[] = {
        { "ds",  0x0000, 0x0000, 0x53C4 },
        { "ds",  0x0000, 0x55C4, 0x0379 },
        { "ds",  0x0000, 0x594A, 0x003F },
        { "ds",  0x0000, 0x5B49, 0x01C0 },
        { "ds",  0x0000, 0x5E09, 0x1ACE },
        { "map", 0x0D8A, 0x0000, 0x7C00 },
    };
    int n = (int)(sizeof parts / sizeof parts[0]);
    for (int i = 0; i < n; i++)
        r[i] = (StateRegion){ parts[i].seg, parts[i].off, parts[i].len, LIN(game_dseg + parts[i].para, parts[i].off) };
    return n;
}

uint64_t mm3_state_digest(void)
{
    StateRegion r[STATE_REGIONS_MAX];
    int n = mm3_state_regions(r);
    uint64_t h = STATE_HASH_INIT;
    for (int i = 0; i < n; i++) h = state_hash(h, &cpu.memory[r[i].lin], r[i].len);
    return h;
}
