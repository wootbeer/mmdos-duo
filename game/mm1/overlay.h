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
   (even steps, odd steps, odd steps with 2 set), closing (even, odd steps); how far the player
   is walked a frame (8 right, FFF8h left) */
typedef struct { uint16_t step, col, row; uint8_t open_even, open_odd, open_odd2, close_even, close_odd; uint16_t walk; } Gate;
int ovl_gate_steps(const Gate *g);
void ovl_flash_tiles(uint16_t vars);
/* an overlay's random seed, next drop slot, items (those up to items_dropped are drop slots)
   and the screen state the game passes to its enemies */
typedef struct { uint16_t seed, next_drop, items, items_dropped, screen; } OvlDrops;
int ovl_burst_drop(const OvlDrops *d);
void ovl_hoppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t move_x, uint16_t stand, uint16_t hop);

/* overlay_enemies.c: enemies in more than one overlay (Wily's stage has copies of the others') */
/* shots hit enemy si (cl hits, 80h an explosion piece; ah the weapon), after the collision: the
   buster takes a unit a hit, Sonic and explosions destroy it, Volt and Dyna do nothing. 1 if it
   is beaten */
int ovl_hit_sonic_kills(void);
/* the swingers first..last (frames frame, +12h): their speeds swing (by 0Ch and 10h a frame,
   turning at 10 either way), and they drift 2 a frame toward the player; one hit destroys them,
   and they come back 0Ah across */
void ovl_swingers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame);
/* the droppers first..last: fall 8 a frame down to their floor (0Eh), then walk 4 a frame
   (frames frame, +12h), turning at walls; one hit destroys them */
void ovl_droppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame);
/* the carrier and its bomb (frames: the carrier's, +12h; the bomb's, then the pieces' four) */
typedef struct { uint16_t carrier, bomb, frame_carrier, frame_bomb; } OvlCarrier;
/* The bomb flies with the carrier until it is over the player (the same 80h-pixel stretch),
   then falls and bursts where it lands into four pieces that fall away spinning. The carrier
   flies at its speed and is gone A0h past the player; the buster takes a unit a hit, Sonic and
   explosions destroy it (and let its bomb fall). When all are gone it comes again, 0Ch across
   from the player */
void ovl_carrier(const OvlDrops *d, const OvlCarrier *c);
/* vents first..last; their shots (two lots of three from shots); the vent's first frame (it
   grows through three more), how long it is gone after throwing, the shots' frame (and +12h) */
typedef struct { uint16_t first, last, shots, frame; uint8_t again; uint16_t frame_shot; } OvlVents;
/* the vents: after their wait (14h) they grow, and full grown throw three shots (a sound on
   screen) and go for a while. Then the shots: they fly and fall, and are gone where they land or
   off screen */
void ovl_vents(const OvlDrops *d, const OvlVents *v);
/* the bosses, in their stages and again in Wily's. There (pending != 0) a beaten boss bursts,
   and then door tile `tile` runs through the overlay's pending-tile variable at pending (the
   way on opens); in his own stage the enemies' routine returns cf set, ax, bx = where he was */
typedef struct {
    uint16_t boss, waves;                       /* Sonicman and his three sonic waves */
    uint16_t frame_rise, frame_a, frame_b;      /* rising, then falling (two frames) */
    uint16_t top, bottom, throw_y;              /* where he turns, where he throws */
    uint16_t wave_frames;                       /* the waves' frames: a table, or 0: 140h-176h */
    uint16_t pending; uint8_t tile;
} OvlSonicman;
/* Sonicman: faces the player, rises and falls (turning at top and bottom), aiming his move
   across at the player at the top; his energy bar; at throw_y, when his waves are not out, he
   throws three. Explosions take 10h, the buster a unit a hit, Sonic nothing, Volt and Dyna two */
void ovl_sonicman(const OvlDrops *d, const OvlSonicman *b);
typedef struct {
    uint16_t boss, shield;                      /* Voltman, his four bolts and two side shots */
    uint16_t frame_stand, frame_bolt;           /* standing (+12h jumping, +24h throwing); bolts */
    uint16_t pending; uint8_t tile;
} OvlVoltman;
/* Voltman: faces the player; his energy bar. With no shield he jumps up; on the ground behind
   his shield he waits, then jumps about at random, or (his wait run out) throws the shield and
   two shots; landed, he makes a new shield after a while. The shield keeps all hits off; else
   explosions take two units, the buster one a hit, Sonic six. Then his bolts and shots move;
   the shield's bolts stay with him (turning, a sound each round) */
void ovl_voltman(const OvlDrops *d, const OvlVoltman *b);
typedef struct {
    uint16_t boss, bomb, frame_stand;           /* Dynaman (+12h jumping) and his bomb */
    uint16_t pending; uint8_t landed_tile, beaten_tile;   /* beaten_tile 0: his own stage */
} OvlDynaman;
/* Dynaman: faces the player; his energy bar; on the ground he jumps at random every other
   frame (up 7-13, across 4-7 toward the player). Explosions do nothing, the buster takes two
   units a hit, Sonic one, Volt and Dyna six. Then his bomb: when he is low enough (y up to 480h)
   and it is not about it starts where he is and falls; landed, door tile landed_tile has the game
   blow it up, and it comes again after 24h frames. Volt and Dyna destroy it */
void ovl_dynaman(const OvlDrops *d, const OvlDynaman *b);
#endif
