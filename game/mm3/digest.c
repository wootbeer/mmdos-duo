/* digest.c - Mega Man 3's state digest (game/digest.h): the parts of its memory that make up the
 * game's state at the end of a frame. Left out: decode buffers, the sprite being drawn, the
 * drivers' row and bit tables, CGA's sprite variables, the LZW state, the stack and DOS blocks. */
#include "mm3.h"
#include "../digest.h"

void (*mm3_frame_hook)(void);

int mm3_state_regions(StateRegion *r)
{
    static const StatePart parts[] = {
        { "ds",  0x0000, 0x0000, 0x53C4 },
        { "ds",  0x0000, 0x55C4, 0x0379 },
        { "ds",  0x0000, 0x594A, 0x003F },
        { "ds",  0x0000, 0x5B49, 0x01C0 },
        { "ds",  0x0000, 0x5E09, 0x1ACE },
        { "map", 0x0D8A, 0x0000, 0x7C00 },
    };
    return state_regions_of(r, parts, (int)(sizeof parts / sizeof parts[0]), game_dseg);
}

uint64_t mm3_state_digest(void) { return state_digest_of(cpu.memory, mm3_state_regions); }
