/* overlay.h - Mega Man (MM1): the stage overlays (SECUR.BIN, SONIC.BIN, VOLT.BIN, DYNA.BIN,
 * WILEY.BIN), loaded at 2FB0 by load_stage_files. Each starts with five entry points the game
 * calls far (start position, can a weapon break a block, doors and items, screen transitions,
 * enemies and boss), then the far pointers to the game's routines it calls back (written in by
 * load_stage), then frames, objects and variables, then code. The overlay's code runs with
 * cs = 2FB0 and mostly ds = cs; its objects have the game's 1Ch-byte layout (O_X, ...).
 * Sources: decomp/mm1/overlays/<NAME>.ASM. */
#ifndef MM1_OVERLAY_H
#define MM1_OVERLAY_H
#include "stage_play.h"

#define OVL_SEG         SEG_STAGE_BUF
/* the overlay's own memory (cs:), as lvalues */
#define C8(o)           (cpu.memory[LIN(OVL_SEG, (uint16_t)(o))])
#define C16(o)          (*(u16a *)&cpu.memory[LIN(OVL_SEG, (uint16_t)(o))])

/* the header: the game's far pointers (offset, then segment) */
#define OVL_PLAYER      0x0A            /* the player object, 0FFA:0A17 */
#define OVL_MAP         0x0E            /* the stage map, 0000:8DF4 */
#define OVL_DATA        0x12            /* the data segment, 0000:0000 */
#define OVL_DRAW_BAR    0x1A            /* the video driver's draw_bar */
#define OVL_DRAW_TILE   0x1E            /* the video driver's draw_tile */

/* an object's fields, by its address in the overlay */
#define OB(o, f)        C8((o) + (f))
#define OW(o, f)        C16((o) + (f))
/* the stage map and its row table, through the header's pointers */
#define MAP8(o)         (cpu.memory[LIN(C16(OVL_MAP + 2), (uint16_t)(C16(OVL_MAP) + (o)))])
#define MAP_ROW(r)      (*(u16a *)&cpu.memory[LIN(C16(OVL_DATA + 2), (uint16_t)(C16(OVL_DATA) + 2 * (r)))])

/* item frames, the same in every overlay (kinds 1-6 for collide_with_player) */
#define O_DAMAGE 7                      /* what touching it costs the player */
enum { IT_KIND1 = 0x32, IT_KIND2 = 0x44, IT_KIND3 = 0x56, IT_KIND4 = 0x7A, IT_KIND5 = 0x9E, IT_KIND6 = 0xC2 };

/* flags as the last instruction left them */
static inline void flags_zc(int z, int c) { set_zf(z); set_cf(c); }
static inline void flags_cmp(uint16_t a, uint16_t b) { set_zf(a == b); set_cf(a < b); }
static inline void flags_add(uint16_t a, uint16_t b) { set_zf((uint16_t)(a + b) == 0); set_cf((uint32_t)a + b > 0xFFFF); }
/* the parity flag of a byte result: set if an even number of bits is set */
static inline int parity_even(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }

/* overlay_common.c */
extern char ovl_name[9];                /* the overlay loaded now ("SONIC") */
void ovl_loaded(void);
void ovl_call(uint16_t off);
void ovl_rand(uint16_t seed);
void ovl_drop_item(uint16_t seed, uint16_t next_slot, uint16_t first, uint16_t last);
void ovl_collide(void);
void ovl_update_items(uint16_t first, uint16_t drops_last, uint16_t last, uint16_t screen_var);
void ovl_touch(uint16_t tiles, uint16_t events, uint16_t none, uint16_t step_var);
void ovl_no_transition(void);
int ovl_bursting(void);
void ovl_kill(void);
void ovl_draw_tile(void);
uint16_t rol16(uint16_t v, int n);
void ovl_can_break(uint16_t first, uint16_t last);
void ovl_sound_8(void);
/* a gate's variables (its event's step, the tile column and row drawn) and tiles: opening
   (even steps, odd steps, odd steps with 2 set), closing (even, odd steps) */
typedef struct { uint16_t step, col, row; uint8_t open_even, open_odd, open_odd2, close_even, close_odd; } Gate;
int ovl_gate_steps(const Gate *g);
void ovl_flash_tiles(uint16_t vars);
/* an overlay's random seed, next drop slot, items (those up to items_dropped are drop slots)
   and the screen state the game passes to its enemies */
typedef struct { uint16_t seed, next_drop, items, items_dropped, screen; } OvlDrops;
int ovl_burst_drop(const OvlDrops *d);
void ovl_hoppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t move_x, uint16_t stand, uint16_t hop);
#endif
