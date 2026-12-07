/* overlay.h - Mega Man (MM1): the stage overlays (SECUR.BIN, SONIC.BIN, VOLT.BIN, DYNA.BIN,
 * WILEY.BIN), loaded at 2FB0 by load_stage_files. Each starts with five entry points the game
 * calls far (start position, can a weapon break a block, doors and items, screen transitions,
 * enemies and boss), then the far pointers to the game's data and routines it calls back
 * (written in by load_stage), then frames, objects and variables, then code. The overlay's code
 * runs with cs = 2FB0 and mostly ds = cs. Its objects are Mm1Objs (object.h) in its segment,
 * and their frames are there too. Sources: decomp/mm1/overlays/<NAME>.ASM.
 *
 * Plain C (docs/CONVERTING.md, "MM1's overlays"): an overlay's objects are Mm1Objs (ovl_obj),
 * its routines plain functions with parameters, and each @lift function a thin wrapper. The game
 * calls the entries far and the verifier checks them, and what the original leaves in the
 * registers reaches their return from the last thing the last enemy did, through every object
 * routine and loop. So the overlays call the game's routines through the ovl_* helpers below,
 * which call the plain function and leave the registers its wrapper leaves, and the shared
 * routines here leave the registers the original leaves too. The plain code names a register
 * only for such a leftover, with a comment saying so. */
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

/* the overlay's objects, by their offset; and back (for register code: si) */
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

/* Mm1Obj.flags, the overlays' own bit: an enemy comes (again) when it is gone (woken, or comes
   back); a dropped item blinks, and goes away after a while */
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
/* collide_with_player's kind: shots can hit it; a Volt shot goes through it; else an item (1-6)
   or 0, only the player */
#define HIT_SHOTS       0x80
#define HIT_THROUGH     0x40
/* what shots did (collide_with_player's cl): how many hit, or HIT_BLAST a piece of an explosion */
#define HIT_BLAST       0x80
/* the weapons (the game's weapon; ah after collide_with_player) */
enum { W_BUSTER, W_SONIC, W_VOLT, W_DYNA };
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

/* ---- the registers ----
   Plain code does the work with parameters and results; what the original leaves in the
   registers (which the rig's verifier compares at the entries) is left in REGS(...) lines, the
   rig's alone. Where a leftover reaches the game (its memory or a decision), it is a value the
   plain code carries: an event's answer (Mm1Transition, below), OvlLeft, a parameter.
   OVL_REGS: the shared code's register work, done in the client too while an overlay there is
   still register code (GAME_MACHINE; the others leave it to the rig) */
#if GAME_REGS
#define OVL_REGS(...) do { __VA_ARGS__; } while (0)
#else
#define OVL_REGS(...) ((void)0)
#endif

/* What the original has in ah and bx as an enemies' frame goes on: what the last of the game's
   routines it called left there, or the overlay's own code after it. It reaches the game once:
   the intro's and Wily's stages end with al = 1 from their enemies' routine and ah, bx as they
   are, which the game keeps as the boss's place (boss_x, boss_y: saved and hashed, though not
   used then). So the helpers below keep it, in both builds, from the routines' results
   (leftovers.c: mm1_queue_ax ...), and the overlay's own code with ovl_leaves_* where it leaves
   something there (the rig's registers too). mm1_stage_enemies starts it as the game calls
   the entry (ah of the data segment, bx the camera's column) */
typedef struct { uint8_t ax_high; uint16_t bx_word; } OvlLeft;   /* ah, bx */
extern OvlLeft ovl_left;
static inline void ovl_leaves_ax(uint16_t v) { OVL_REGS(ax = v); ovl_left.ax_high = (uint8_t)(v >> 8); }
static inline void ovl_leaves_ah(uint8_t v) { OVL_REGS(ah = v); ovl_left.ax_high = v; }
static inline void ovl_leaves_bx(uint16_t v) { OVL_REGS(bx = v); ovl_left.bx_word = v; }

/* ---- the game's routines, as the overlays call them (far, through the header) ----
   Each calls the plain function, and (in the rig) leaves the registers its wrapper leaves; the
   inputs the wrapper keeps (si the object, di the frame, ah the pull) are set first. ds = the
   overlay (ovl_enter). */
Mm1Queued ovl_queue(Mm1Obj *o, uint16_t frame, uint8_t mode);       /* queue_sprite: .got QS_QUEUED */
Mm1Move ovl_move_x(Mm1Obj *o, int16_t step);                         /* move_object_x */
Mm1Move ovl_move_y(Mm1Obj *o, int16_t across, int16_t step, int8_t pull);   /* move_object_y */
void ovl_sound(uint16_t n);                                          /* play_sound */
void ovl_sound_keep_ax(uint16_t n);                                  /* the same in push ax, pop ax */
/* what shots did to an object: hits (cl: how many, or HIT_BLAST) and the weapon they were (ah) */
typedef struct { uint8_t hits, arm; } OvlHit;  /* arm: the weapon (weapon is the game's variable) */
/* object o against the player and his shots (kind: HIT_*, or an item's kind 1-6): it calls
   collide_with_player with the box of o's frame (the rig: si, di kept around it) */
OvlHit ovl_collide_obj(Mm1Obj *o, uint8_t kind);
/* the video driver's draw_bar (far): column, units, colour */
void ovl_draw_bar(uint16_t column, uint8_t units, uint8_t colour);
/* the video driver's draw_tile (far): tile at map column col, row, if it is on the screen */
void ovl_draw_tile(uint8_t tile, uint16_t col, uint16_t row);
/* the start and end of an object routine: push ds, di; ds = cs (through ax: OvlLeft's ah) ...
   pop di, ds. Only OvlLeft in the client */
typedef struct { uint16_t seg, dst; } OvlSaved;   /* ds, di */
OvlSaved ovl_enter(void);
void ovl_leave(OvlSaved s);
/* the end of a loop over the objects first..last (add si, 1Ch; cmp si, last; ja): si past the
   last, the flags of the compare (the rig's) */
void ovl_loop_end(uint16_t first, uint16_t last);

/* ---- the entries, and the routines reached by their offset ----
   The game calls an overlay's entries far (STAGE_START ...: overlay_common.c), and the overlay
   keeps routines in variables and tables (the event running now ends through EVENT_END, the
   restart after a death through RESTART, a door's event through DOOR_EVENTS, the transition
   the game runs next). Each overlay lists them by offset at its end (OvlRoutine), with the plain
   function of what each is; they run charged by their records (the original's time). */
/* where the player starts: map column, row (ax, bx) */
typedef struct { uint16_t col, row; } OvlStart;
/* the enemies' frame's answer: over (cf) when the boss is beaten or the stage is over, and x, y
   (ax, bx), which the game keeps as the boss's place */
typedef struct { int over; uint16_t x, y; } OvlFrame;
/* the camera as the game gives it to a screen transition: its tile (ax, bx), its place next
   frame (cx, dx) */
typedef struct { uint16_t col, row, x, y; } OvlCamera;
/* An event: a door's routine, run when the player touches the door (ovl_touched) and then as
   the screen transition (STAGE_SCROLL) each frame while it says the screen changes. It answers
   in *t, which holds what it is given (the registers the game reads back, by what they mean):
   on a touch, state SCREEN_CHANGING, no tile, `right` the event itself (the game keeps it as
   the transition to run) and `row` the door; as the transition, the camera's registers. Each
   event changes what it sets, and so do the event ends it runs (OvlEndFn) */
typedef void OvlEventFn(Mm1Transition *t, const OvlCamera *cam);
typedef void OvlEndFn(Mm1Transition *t);
typedef struct {
    uint16_t off;
    void (*fn)(void);                                   /* register code (an overlay not plain yet) */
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
/* run the loaded overlay's routine at off, charged by its record */
void ovl_run_event(uint16_t off, Mm1Transition *t, const OvlCamera *cam);
void ovl_run_end(uint16_t off, Mm1Transition *t);
OvlStart ovl_run_restart(uint16_t off);
/* an event's answers (and in the rig the registers): ax = state, a = 0 over (nothing more to
   do), 1 the stage is over; al = 80h the game waits, bx = cx = 0 (ah kept: no tile); and a tile
   to draw at col, row; ax = state (80h, C0h: the player is walked too), the scroll right, down */
void ovl_answer(Mm1Transition *t, uint16_t state);
void ovl_answer_wait(Mm1Transition *t);
void ovl_answer_tile(Mm1Transition *t, uint8_t tile, uint16_t col, uint16_t row);
void ovl_answer_walk(Mm1Transition *t, uint16_t state, uint16_t right, uint16_t down);
#if GAME_LIFT
/* the rig's wrappers of an overlay's routines: the registers in, the plain function, what the
   game reads back out (the rest are the leftovers the plain code left) */
void ovl_event_regs(OvlEventFn *fn);
void ovl_end_regs(OvlEndFn *fn);
void ovl_touch_regs(Mm1Touched (*fn)(uint8_t state, uint16_t door));
void ovl_start_regs(OvlStart (*fn)(int afresh));
void ovl_restart_regs(OvlStart (*fn)(void));
void ovl_break_regs(int (*fn)(uint16_t arm, uint16_t at));
void ovl_enemies_regs(OvlFrame (*fn)(uint8_t screen, uint16_t col, uint16_t row));
#endif

/* ---- overlay_common.c: what the overlays share (each has its own copy of the code; these
   take its addresses) ---- */
extern char ovl_name[9];                /* the overlay loaded now ("SONIC") */
void ovl_loaded(void);
/* run the overlay's routine at off as register code (the overlays not plain yet) */
void ovl_call(uint16_t off);
uint16_t rol16(uint16_t v, int n);
/* an overlay's random seed, next drop slot, items (those up to items_dropped are drop slots)
   and the screen state the game passes to its enemies */
typedef struct { uint16_t seed, next_drop, items, items_dropped, screen; } OvlDrops;
static inline int ovl_frozen(const OvlDrops *d) { return (C8(d->screen) & OVL_FROZEN) != 0; }
/* the next random number (the seed word at seed: seed * E51Dh + 3619h) */
uint16_t ovl_rand_next(uint16_t seed);
/* enemy o is gone: switched off, and half the time an item drops where it was, in the next of
   the drop slots (the slot pointer goes round) */
void ovl_drop(const OvlDrops *d, Mm1Obj *o);
/* enemy o, beaten, bursts: its timer counts down, the frame going back one on every other
   count. When it runs out, ovl_drop, and 1 */
int ovl_burst(const OvlDrops *d, Mm1Obj *o);
/* enemy o is beaten: it bursts */
void ovl_beaten(Mm1Obj *o);
/* the items lying about, in the slots first..last (those up to drops_last were dropped by
   enemies: they blink, and go away after a while): drawn, falling, taken by the player.
   Nothing moves during a screen transition (the screen state at screen_var) */
void ovl_update_items(uint16_t first, uint16_t drops_last, uint16_t last, uint16_t screen_var);
/* the hoppers first..last: stand (frame stand), then after a random wait hop (frame hop, 8 a
   frame across, 0Dh up) toward the player, turning back at their limits (var[0] the right one,
   var[1] the left) and at walls; one hit destroys them. move_x, +2: this frame's move across
   and up (the overlay's variables) */
void ovl_hoppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t move_x, uint16_t stand, uint16_t hop);
/* the blocks a weapon breaks, a table of 6-byte entries: where it is in the map, its energy,
   the damage of the buster, Sonic and Volt (Dyna's as Volt's) */
GAME_VIEW_BEGIN
typedef struct GAME_VIEW OvlBlock { uint16_t at; int8_t energy; uint8_t damage[3]; } OvlBlock;
GAME_VIEW_END
_Static_assert(sizeof(OvlBlock) == 6, "OvlBlock");
/* can weapon break the block at map offset at? The blocks first..last take damage until their
   energy is gone: 1 then (cf, the overlay's STAGE_BREAK) */
int ovl_breaks(uint16_t first, uint16_t last, uint16_t arm, uint16_t at);
void ovl_can_break(uint16_t first, uint16_t last);      /* the same in registers: ax, di; cf */
/* tiles that come and go, by a script of steps (FFh at the end): at its count, a tile is put
   at a column and row (and drawn if on screen, hurting the player there), with a sound. The
   variables: the script's start, where it is (0: off), the count and what it goes round at,
   whether the tiles hurt and how much, the camera's tile */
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
/* every step of the script at vars (an OvlFlash) whose count has come. (The rig: ds is left at
   the data segment) */
void ovl_flash_tiles(uint16_t vars);

/* ---- doors and the screen transitions (STAGE_SCROLL: Mm1Transition, the events above) ---- */
/* an overlay's doors: the list of their tiles (FFFFh at the end), their events, the transition
   when there is none, its event's step */
typedef struct { uint16_t tiles, events, none, step; } OvlDoors;
/* the player touches door tile `door` (0: none): find it in the list and run its event, with
   the event's step back at 0 (the game waits: state 80h). Else (and for none) the transition
   that does nothing. The event's answer: the state, and the transition from then on (the event,
   unless its work left another value there) */
Mm1Touched ovl_touched(const OvlDoors *d, uint8_t state, uint16_t door);
void ovl_touch(uint16_t tiles, uint16_t events, uint16_t none, uint16_t step_var);  /* in registers: al, dx */
/* the transition when there is none: over (al = 0) */
void ovl_none(Mm1Transition *t, const OvlCamera *cam);
void ovl_no_transition(void);                           /* in registers */
/* a gate's variables (its event's step, the tile column and row drawn) and tiles: opening
   (even steps, odd steps, odd steps with 2 set), closing (even, odd steps); how far the player
   is walked a frame (8 right, FFF8h left) */
typedef struct { uint16_t step, col, row; uint8_t open_even, open_odd, open_odd2, close_even, close_odd; uint16_t walk; } Gate;
/* steps 1-15 of a gate event (the game waits, al = 80h): it opens (three tiles, the row going
   up after the first), the player is walked in (al = C0h, bx = the gate's walk) for eight
   frames, it closes: the answer in *t. Returns 0 when the step is past them (ax = 0) */
int ovl_gate_step(const Gate *g, Mm1Transition *t);
int ovl_gate_steps(const Gate *g);                      /* in registers */

/* ---- overlay_enemies.c: enemies in more than one overlay (Wily's stage has copies) ---- */
/* the swingers first..last (frames frame, +12h): their speeds swing (by var[1] and var[3] a
   frame, turning at 10 either way), and they drift 2 a frame toward the player; one hit
   destroys them, and they come back var[0] across */
void ovl_swingers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame);
/* the droppers first..last: fall 8 a frame down to their floor (var[2]), then walk 4 a frame
   (frames frame, +12h), turning at walls; one hit destroys them */
void ovl_droppers(const OvlDrops *d, uint16_t first, uint16_t last, uint16_t frame);
/* the carrier and its bomb (frames: the carrier's, +12h; the bomb's, then the pieces' four) */
typedef struct { uint16_t carrier, bomb, frame_carrier, frame_bomb; } OvlCarrier;
/* The bomb flies with the carrier until it is over the player (the same 80h-pixel stretch),
   then falls and bursts where it lands into four pieces that fall away spinning. The carrier
   flies at its speed and is gone A0h past the player; the buster takes a unit a hit, Sonic and
   explosions destroy it (and let its bomb fall). When all are gone it comes again, var[1] across
   from the player */
void ovl_carrier(const OvlDrops *d, const OvlCarrier *c);
/* vents first..last; their shots (two lots of three from shots); the vent's first frame (it
   grows through three more), how long it is gone after throwing, the shots' frame (and +12h) */
typedef struct { uint16_t first, last, shots, frame; uint8_t again; uint16_t frame_shot; } OvlVents;
/* the vents: after their wait they grow, and full grown throw three shots (a sound on screen)
   and go for a while. Then the shots: they fly and fall, and are gone where they land or off
   screen */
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
/* shots that hit enemy o: the buster takes a unit a hit, Sonic and explosions destroy it, Volt
   and Dyna do nothing. 1 if it is beaten. Leaves ah and cx as the original counts them down */
int ovl_hit_sonic_kills_obj(Mm1Obj *o, OvlHit h);

/* ---- register-era names, for the overlays not converted yet (sonic, volt, dyna, wily) ----
   Inputs and results in the registers, as their routines still have them; each is a thin
   wrapper of the plain function named. A converted overlay uses the plain one */
#define OB(o, f)        C8((o) + (f))   /* a field of the object at offset o: ovl_obj(o)->... */
#define OW(o, f)        C16((o) + (f))
#define O_DAMAGE 7                      /* Mm1Obj.damage */
#define OVL_PLAYER      0x0A            /* OvlHeader's far pointers, by offset */
#define OVL_MAP         0x0E
#define OVL_DATA        0x12
#define OVL_DRAW_BAR    0x1A
#define OVL_DRAW_TILE   0x1E
#if GAME_REGS
/* flags as the last instruction left them */
static inline void flags_zc(int z, int c) { set_zf(z); set_cf(c); }
static inline void flags_cmp(uint16_t a, uint16_t b) { set_zf(a == b); set_cf(a < b); }
static inline void flags_add(uint16_t a, uint16_t b) { set_zf((uint16_t)(a + b) == 0); set_cf((uint32_t)a + b > 0xFFFF); }
#endif
/* the parity flag of a byte result: set if an even number of bits is set */
static inline int parity_even(uint8_t v) { v ^= v >> 4; v ^= v >> 2; v ^= v >> 1; return !(v & 1); }
void ovl_rand(uint16_t seed);           /* ovl_rand_next: ax, and the flags of its add */
void ovl_drop_item(uint16_t seed, uint16_t next_slot, uint16_t first, uint16_t last);  /* ovl_drop(si) */
void ovl_collide(void);                 /* ovl_collide_obj(si (ds), ah): cl, ah */
void ovl_kill(void);                    /* ovl_beaten(si) */
int ovl_burst_drop(const OvlDrops *d);  /* ovl_burst(si), and its flags */
int ovl_hit_sonic_kills(void);          /* ovl_hit_sonic_kills_obj(si, cl, ah) */
#endif
