/* overlay.h - Mega Man (MM1): the stage overlays (SECUR, SONIC, VOLT, DYNA, WILEY .BIN), loaded at
 * 2FB0. Each has a header of five far entry points and the game's far pointers (filled in by
 * load_stage), then frames, objects, variables and code (cs = 2FB0, mostly ds = cs).
 * Sources: decomp/mm1/overlays/<NAME>.ASM. See docs/CONVERTING.md, "MM1's overlays".
 * The verifier checks the registers at each entry's return, so the ovl_* helpers and REGS lines
 * keep the original's leftovers in the rig. Leftovers that reach the game are carried as values
 * (Mm1Transition, OvlStart, Mm1Touched, OvlFrame, OvlLeft). */
#ifndef MM1_OVERLAY_H
#define MM1_OVERLAY_H
#include "stage_play.h"

#define OVL_SEG         SEG_STAGE_BUF

/* ---- the overlay's memory ---- */

/* the header: the entry points (near offsets, called far), then the game's far pointers */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW OvlFar { uint16_t off, seg; } OvlFar;
typedef struct GAME_VIEW OvlHeader {
    uint16_t start_position, can_break, touch, scroll, enemies;  /* 00 */
    OvlFar player;              /* 0A the player object, 0FFA:0A17 */
    OvlFar map;                 /* 0E the stage map, 0000:8DF4 */
    OvlFar data;                /* 12 the data segment (the map's row table), 0000:0000 */
    OvlFar queue_sprite, draw_bar, draw_tile, move_x, move_y, collide, play_sound;  /* 16 */
} OvlHeader;
GAME_VIEW_END
_Static_assert(sizeof(OvlHeader) == 0x32, "OvlHeader");
static inline OvlHeader *ovl_header(void) { return (OvlHeader *)&cpu.memory[LIN(OVL_SEG, 0)]; }

/* the overlay's objects, by their offset; and back (the rig's si) */
static inline Mm1Obj *ovl_obj(uint16_t off) { return mm1_obj(OVL_SEG, off); }
static inline uint16_t ovl_off(const Mm1Obj *o) { return mm1_obj_off(OVL_SEG, o); }
/* the player, as the overlays see him: through the header's pointer */
static inline Mm1Obj *ovl_player(void) { return mm1_obj(ovl_header()->player.seg, ovl_header()->player.off); }
/* a variable of the overlay's (cs:), as an lvalue */
#define C8(o)           (cpu.memory[LIN(OVL_SEG, (uint16_t)(o))])
#define C16(o)          (*(u16a *)&cpu.memory[LIN(OVL_SEG, (uint16_t)(o))])
#define CS16(o)         (*(s16a *)&cpu.memory[LIN(OVL_SEG, (uint16_t)(o))])
/* the stage map and its row table, through the header's pointers */
#define MAP8(o)         (cpu.memory[LIN(ovl_header()->map.seg, (uint16_t)(ovl_header()->map.off + (o)))])
#define MAP_ROW(r)      (*(u16a *)&cpu.memory[LIN(ovl_header()->data.seg, (uint16_t)(ovl_header()->data.off + 2 * (r)))])

/* ---- names ---- */

/* Mm1Obj.flags, the overlays' own bit: an enemy comes back when gone; a dropped item blinks and
   goes away after a while */
#define OBJ_AGAIN       0x40
#define ITEM_BLINKS     0x40
/* Mm1Obj.state of the overlays' enemies: in the air (jumping, hopping), or 0 on the ground */
#define OVL_IN_AIR      STATE_FALL
/* the item frames, the same in every overlay (kinds 1-6 for collide_with_player) */
enum { IT_KIND1 = 0x32, IT_KIND2 = 0x44, IT_KIND3 = 0x56, IT_KIND4 = 0x7A, IT_KIND5 = 0x9E, IT_KIND6 = 0xC2 };
#define ITEM_TIME       0x80            /* how long a dropped item stays (Mm1Obj.anim) */
/* the burst every enemy shows when beaten (frames going down from here), and its time */
#define FR_BURST        0x010A
#define BURST_STEPS     5
/* queue_sprite's modes besides QUEUE_ONE and QUEUE_BACK: list B; drawn without its mask */
#define QUEUE_FRONT     0x00
#define QUEUE_OPAQUE    0x02            /* VF_OPAQUE */
/* collide_with_player's kind: shots can hit it; a Volt shot goes through it. Else an item (1-6),
   or 0 for the player only */
#define HIT_SHOTS       0x80
#define HIT_THROUGH     0x40
/* what shots did (collide_with_player's cl): how many hit, or HIT_BLAST a piece of an explosion */
#define HIT_BLAST       0x80
/* the weapons (the game's weapon; ah after collide_with_player) */
enum { W_PLASMA, W_SONIC, W_VOLT, W_DYNA };
/* move_object_y's pull (added to the fall each frame): items 3, jumping enemies 2, others 1 */
#define PULL_ITEM       3
#define PULL_JUMP       2
#define PULL_SLOW       1
/* the screen state the game gives the enemies: a transition runs, nothing moves */
#define OVL_FROZEN      SCREEN_CHANGING
/* sounds of the overlays' own */
#define SND_GATE        8
#define SND_THROW       10
#define SND_TURN        12
/* draw_bar: the bosses' bar */
#define BAR_BOSS        0x0BF5

/* ---- the registers ---- */

/* The ah and bx the original has during an enemies' frame. They reach the game in both builds:
   DYNA's rocks and jets collide with the kind in ah (xor ah, C0h), and the intro and Wily's stage
   end with ah, bx as they are, which the game stores as boss_x, boss_y (saved and hashed, though
   unused). The helpers track them from the routines' results (leftovers.c) and ovl_leaves_*.
   mm1_stage_enemies seeds them (ah of the data segment, bx the camera's column). The driver's
   bar and tile also change them, per card; not tracked, since nothing reads them before a
   helper sets them again. */
typedef struct { uint8_t ax_high; uint16_t bx_word; } OvlLeft;   /* ah, bx */
extern OvlLeft ovl_left;
static inline void ovl_leaves_ax(uint16_t v) { REGS(ax = v); ovl_left.ax_high = (uint8_t)(v >> 8); }
static inline void ovl_leaves_ah(uint8_t v) { REGS(ah = v); ovl_left.ax_high = v; }
static inline void ovl_leaves_bx(uint16_t v) { REGS(bx = v); ovl_left.bx_word = v; }

/* ---- the game's routines, as the overlays call them (far, through the header) ----
   In the rig each also sets the inputs its wrapper keeps (si, di, ah) and leaves its registers. */
Mm1Queued ovl_queue(Mm1Obj *o, uint16_t frame, uint8_t mode);       /* queue_sprite: .got QS_QUEUED */
/* the flags a pushf right after queue_sprite saves: its last compare's, IF, and the 8086's
   always-set bits 15-12 and 1 */
uint16_t ovl_queue_pushf(const Mm1Queued *q);
Mm1Move ovl_move_x(Mm1Obj *o, int16_t step);                         /* move_object_x */
Mm1Move ovl_move_y(Mm1Obj *o, int16_t across, int16_t step, int8_t pull);   /* move_object_y */
void ovl_sound(uint16_t n);                                          /* play_sound */
void ovl_sound_keep_ax(uint16_t n);                                  /* the same in push ax, pop ax */
/* what shots did to an object: hits (cl: how many, or HIT_BLAST) and the weapon they were (ah) */
typedef struct { uint8_t hits, arm; } OvlHit;  /* arm: the weapon (weapon is the game's variable) */
/* collide_with_player for object o's box (kind: HIT_*, or an item's kind 1-6) */
OvlHit ovl_collide_obj(Mm1Obj *o, uint8_t kind);
/* the video driver's draw_bar (far): column, units, colour */
void ovl_draw_bar(uint16_t column, uint8_t units, uint8_t colour);
/* the video driver's draw_tile (far): tile at map column col, row, if it is on the screen */
void ovl_draw_tile(uint8_t tile, uint16_t col, uint16_t row);
/* an object routine's push ds, di; ds = cs (through ax, so OvlLeft's ah) ... pop di, ds */
typedef struct { uint16_t seg, dst; } OvlSaved;   /* ds, di */
OvlSaved ovl_enter(void);
void ovl_leave(OvlSaved s);
/* the end of a loop over the objects (add si, 1Ch; cmp si, last; ja), for the rig's registers */
void ovl_loop_end(uint16_t first, uint16_t last);

/* ---- the entries, and the routines reached by their offset ----
   Overlays keep routine offsets in variables and tables (EVENT_END, RESTART, DOOR_EVENTS, the
   next transition). Each overlay lists them at its end (OvlRoutine) with their plain functions. */
/* where the player starts: map column, row (ax, bx) */
typedef struct { uint16_t col, row; } OvlStart;
/* the enemies' frame's answer: over (cf) when the boss is beaten or the stage ends; x, y (ax, bx)
   become the boss's place */
typedef struct { int over; uint16_t x, y; } OvlFrame;
/* the camera given to a screen transition: its tile (ax, bx), its next place (cx, dx) */
typedef struct { uint16_t col, row, x, y; } OvlCamera;
/* An event: a door's routine, run when the player touches the door (ovl_touched) and then each
   frame as the screen transition (STAGE_SCROLL). *t starts as the registers it is given: on a
   touch, SCREEN_CHANGING, no tile, `right` = the event itself and `row` = the door; as a
   transition, the camera. The event and its ends (OvlEndFn) change what they set. */
typedef void OvlEventFn(Mm1Transition *t, const OvlCamera *cam);
typedef void OvlEndFn(Mm1Transition *t);
typedef struct {
    uint16_t off;
    OvlStart (*start)(int afresh);                      /* the entries */
    int (*can_break)(uint16_t arm, uint16_t at);
    Mm1Touched (*touch)(uint8_t state, uint16_t door);
    OvlFrame (*enemies)(uint8_t screen, uint16_t col, uint16_t row);
    OvlEventFn *event;                                  /* a door's event, or a transition */
    OvlEndFn *end;                                      /* an event's end (EVENT_END) */
    OvlStart (*restart)(void);                          /* after a death (RESTART) */
} OvlRoutine;
extern const OvlRoutine ovl_secur_routines[], ovl_sonic_routines[], ovl_volt_routines[],
                        ovl_dyna_routines[], ovl_wily_routines[];
/* run the loaded overlay's routine at off, charged with the original's time */
void ovl_run_event(uint16_t off, Mm1Transition *t, const OvlCamera *cam);
void ovl_run_end(uint16_t off, Mm1Transition *t);
OvlStart ovl_run_restart(uint16_t off);
/* an event's answers: ax = state (0 done, 1 stage over); wait (al = 80h, bx = cx = 0, ah kept:
   no tile); a tile to draw at col, row; state 80h or C0h (player walked too) with a scroll */
void ovl_answer(Mm1Transition *t, uint16_t state);
void ovl_answer_wait(Mm1Transition *t);
void ovl_answer_tile(Mm1Transition *t, uint8_t tile, uint16_t col, uint16_t row);
void ovl_answer_walk(Mm1Transition *t, uint16_t state, uint16_t right, uint16_t down);
#if GAME_LIFT
/* the rig's wrappers of an overlay's routines: registers in, plain function, registers out */
void ovl_event_regs(OvlEventFn *fn);
void ovl_end_regs(OvlEndFn *fn);
void ovl_touch_regs(Mm1Touched (*fn)(uint8_t state, uint16_t door));
void ovl_start_regs(OvlStart (*fn)(int afresh));
void ovl_restart_regs(OvlStart (*fn)(void));
void ovl_break_regs(int (*fn)(uint16_t arm, uint16_t at));
void ovl_enemies_regs(OvlFrame (*fn)(uint8_t screen, uint16_t col, uint16_t row));
#endif

/* ---- overlay_common.c: code every overlay has its own copy of (these take its addresses) ---- */
extern char ovl_name[9];                /* the overlay loaded now ("SONIC") */
void ovl_loaded(void);
uint16_t rol16(uint16_t v, int n);
/* an overlay's random seed, next drop slot, items (up to items_dropped are drop slots) and the
   screen state given to its enemies */
typedef struct { uint16_t seed, next_drop, items, items_dropped, screen; } OvlDrops;
static inline int ovl_frozen(const OvlDrops *d) { return (C8(d->screen) & OVL_FROZEN) != 0; }
/* the next random number: seed = seed * E51Dh + 3619h */
uint16_t ovl_rand_next(uint16_t seed);
/* enemy o is gone: switch it off; half the time an item drops there, in the next drop slot */
void ovl_drop(const OvlDrops *d, Mm1Obj *o);
/* a beaten enemy's burst: the frame steps back every other count. When done, ovl_drop and 1 */
int ovl_burst(const OvlDrops *d, Mm1Obj *o);
void ovl_beaten(Mm1Obj *o);
/* the items in slots first..last: drawn, falling, taken. Those up to drops_last were dropped by
   enemies: they blink and time out. Nothing moves during a screen transition. */
void ovl_update_items(uint16_t first, uint16_t drops_last, uint16_t last, uint16_t screen_var);
/* the frogbots: after a random wait, hop toward the player (8 across, 0Dh up a frame), turning at
   their limits (var[0] right, var[1] left) and at walls; one hit kills. move_x, +2: the
   overlay's variables for this frame's move */
void ovl_frogbots(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t move_x, uint16_t stand, uint16_t hop);
/* a breakable block: map offset, energy, damage from the plasma cannon, Sonic and Volt (Dyna as
   Volt) */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW OvlBlock { uint16_t at; int8_t energy; uint8_t damage[3]; } OvlBlock;
GAME_VIEW_END
_Static_assert(sizeof(OvlBlock) == 6, "OvlBlock");
/* damage the block at map offset `at`; 1 (cf) when its energy is gone (STAGE_BREAK) */
int ovl_breaks(uint16_t first, uint16_t last, uint16_t arm, uint16_t at);
/* tiles that come and go, by a script (FFh ends it): at each step's count a tile is put at
   col, row (drawn if on screen, hurting the player there) with a sound. OvlFlash: the script's
   start and position (0: off), count and wrap, hurts and damage, the camera's tile */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW OvlFlashStep { uint8_t count, tile; uint16_t col, row, sound; } OvlFlashStep;
typedef struct GAME_VIEW OvlFlash {
    uint16_t start, at;
    uint8_t count, wrap, hurts, damage;
    uint16_t cam_col, cam_row;
} OvlFlash;
GAME_VIEW_END
_Static_assert(sizeof(OvlFlashStep) == 8, "OvlFlashStep");
_Static_assert(sizeof(OvlFlash) == 12, "OvlFlash");
/* run the steps of the script at vars (an OvlFlash) whose count has come */
void ovl_flash_tiles(uint16_t vars);

/* ---- doors and the screen transitions (STAGE_SCROLL: Mm1Transition, the events above) ---- */
/* an overlay's doors: their tiles (FFFFh ends), their events, the no-op transition, the step */
typedef struct { uint16_t tiles, events, none, step; } OvlDoors;
/* the player touches door tile `door` (0: none): run its event from step 0 (state 80h, the
   game waits), else the no-op transition. Returns the state and the next transition. */
Mm1Touched ovl_touched(const OvlDoors *d, uint8_t state, uint16_t door);
/* the transition when there is none: over (al = 0) */
void ovl_none(Mm1Transition *t, const OvlCamera *cam);
/* a gate: its step and tile position, its opening and closing tiles by step, and how far the
   player is walked a frame (8 right, FFF8h left) */
typedef struct { uint16_t step, col, row; uint8_t open_even, open_odd, open_odd2, close_even, close_odd; uint16_t walk; } Gate;
/* steps 1-15 of a gate event: open (three tiles), walk the player in for eight frames
   (al = C0h), close. Returns 0 past the last step (ax = 0) */
int ovl_gate_step(const Gate *g, Mm1Transition *t);

/* ---- overlay_enemies.c: enemies in more than one overlay (Wily's stage has copies) ---- */
/* the bees: speeds swing by var[1] and var[3] (turning at 10 either way) while they drift
   2 a frame toward the player; one hit kills; they come back var[0] across */
void ovl_bees(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame);
/* the spyders: fall 8 a frame to their floor (var[2]), then walk 4 a frame, turning at walls;
   one hit kills */
void ovl_spyders(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame);
/* the assembler and its bomb (frames: the assembler's, +12h; the bomb's, then the pieces' four) */
typedef struct { uint16_t assembler, bomb, frame_assembler, frame_bomb; } OvlAssembler;
/* The assembler holds its bomb until over the player (same 80h-pixel stretch); the bomb falls and
   bursts into four spinning pieces. The assembler is gone A0h past the player. The plasma cannon
   takes a unit a hit; Sonic and explosions kill it (dropping the bomb). It comes back var[1]
   across. */
void ovl_assembler(const OvlDrops *d, const OvlAssembler *c);
/* vents; their shots (two sets of three); the first of four growing frames; the wait after a
   throw; the shots' frame */
typedef struct { uint16_t first, last, shots, frame; uint8_t again; uint16_t frame_shot; } OvlVents;
/* the vents grow, throw three shots, and rest; the shots fly and fall until they land or leave
   the screen */
void ovl_vents(const OvlDrops *d, const OvlVents *v);
/* The bosses, in their stages and again in Wily's. In Wily's (pending != 0) a beaten boss
   bursts, then door tile `tile` is set at pending to open the way. In his own stage the frame
   ends with his place (OvlFrame). */
typedef struct {
    uint16_t boss, waves;                       /* Sonicman and his three sonic waves */
    uint16_t frame_rise, frame_a, frame_b;      /* rising, then falling (two frames) */
    uint16_t top, bottom, throw_y;              /* where he turns, where he throws */
    uint16_t wave_frames;                       /* the waves' frames: a table, or 0: 140h-176h */
    uint16_t pending; uint8_t tile;
} OvlSonicman;
/* Sonicman rises and falls, aiming at the player at the top, and throws three waves at
   throw_y. Damage: explosions 10h, plasma cannon 1, Sonic 0, Volt and Dyna 2 */
OvlFrame ovl_sonicman(const OvlDrops *d, const OvlSonicman *b);
typedef struct {
    uint16_t boss, shield;                      /* Voltman, his four bolts and two side shots */
    uint16_t frame_stand, frame_bolt;           /* standing (+12h jumping, +24h throwing); bolts */
    uint16_t pending; uint8_t tile;
} OvlVoltman;
/* Voltman waits behind his shield, jumps at random, then throws the shield and two shots; on
   landing he makes a new shield after a while. The shield blocks all hits. Damage: explosions 2,
   plasma cannon 1, Sonic 6 */
OvlFrame ovl_voltman(const OvlDrops *d, const OvlVoltman *b);
typedef struct {
    uint16_t boss, bomb, frame_stand;           /* Dynaman (+12h jumping) and his bomb */
    uint16_t pending; uint8_t landed_tile, beaten_tile;   /* beaten_tile 0: his own stage */
} OvlDynaman;
/* Dynaman jumps at random (up 7-13, across 4-7 toward the player). Damage: explosions 0,
   plasma cannon 2, Sonic 1, Volt and Dyna 6. When low enough (y up to 480h) he drops a bomb; landed,
   door tile landed_tile makes the game blow it up, and it returns after 24h frames. Volt and
   Dyna destroy it. */
OvlFrame ovl_dynaman(const OvlDrops *d, const OvlDynaman *b);
/* hits on enemy o: plasma cannon 1 unit, Sonic and explosions kill, Volt and Dyna nothing. 1 if
   beaten. Leaves ah and cx as the original counts them down */
int ovl_hit_sonic_kills_obj(Mm1Obj *o, OvlHit h);

/* ---- the registers (the rig's REGS lines and wrappers) ---- */
#if GAME_LIFT
/* flags as the last instruction left them */
static inline void flags_zc(int z, int c) { set_zf(z); set_cf(c); }
static inline void flags_cmp(uint16_t a, uint16_t b) { set_zf(a == b); set_cf(a < b); }
static inline void flags_add(uint16_t a, uint16_t b) { set_zf((uint16_t)(a + b) == 0); set_cf((uint32_t)a + b > 0xFFFF); }
#endif
/* the parity flag of a byte result: set if an even number of bits is set */
static inline int parity_even(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }
#if GAME_LIFT
void ovl_rand(uint16_t seed);           /* the rand wrappers: ovl_rand_next in ax, and the flags of its add */
#endif
#endif
