One engine
==========

Step 7 of the plan ([PLAN.md](PLAN.md)): one engine for both games, with better pictures and sound,
every enhancement off by default, and the original behaviour kept. The decomps (`decomp/`) and the
verified C (`game/`, tag `c-reference` once Phase 0 is done) stay as the historical record and as
the reference the engine is checked against.

Ground rules:

- **Default is the original.** With default settings the engine gives the same game state at every
  game frame, the same 320x200 picture at every display frame and the same speaker output as the
  reference build (`rig -c`) over every test script.
- **Enhancements only change what is shown and heard**, with one labelled exception (Widescreen
  "Wide", below). The check: with every view-only enhancement on, the state trace is identical to a run
  with defaults. Options that change play are marked as such in the menu and kept out of that gate. Gameplay extras like
  Operation Carnage's (explosions, gore, scorch marks, shake) are out of scope. What fits from that
  port: Display, Widescreen (with the limits below), HUD, screen filters, colour looks, brightness,
  volume per kind of sound, more channels, positional stereo, reverb, bass, accessibility.
- **Every phase ships.** At the end of each phase the client works and plays as before by default.

What the two games share
------------------------

They are one engine, one revision apart. MM1 keeps its variables in its code segment with far
buffers; MM3 is one DS = CS segment. Few routines are byte-identical ([NOTES.md](NOTES.md)), but the
drawing path's data structures are laid out identically and the movement primitives are the same
algorithm.

| Part | MM1 | MM3 | Verdict |
|---|---|---|---|
| Animation frame, 12h bytes | `Mm1Frame` (`game/mm1/object.h`) | `Mm3Frame` + `Mm3FrameSprite` (`object.h`, `video.h`) | Same layout |
| Sprite image header, 5 bytes | `Mm1SpriteData` | `Mm3SpriteImage` | Same |
| Sprite queue entry, 14h bytes | `Mm1Sprite` | `Mm3Sprite` | Same layout |
| Sprite queue | back 32, one, front 32 (`sprite_queue.c`) | back 48, top, front 48, plus clip (`sprite_list.c`) | Same design, other sizes |
| Frame end | `mm1_frame_end` | `frame_finish` (B839) | Same |
| Screen/camera | `Mm1Screen` 48h | `Mm3Screen` 40h | Same up to width; MM1 has a few more fields |
| Tile tables | kind/flags/damage/attr + map, row table | breaks/solid/harm/kind + cells, row table | Same shape; **bit meanings differ** |
| Tile scans | `mm1_scan_*`, `mm1_map_index` (`tile_collision.c`) | `scan_*`, `map_index_at` (`player_move.c`) | Same algorithm |
| Friction, conveyor | clamp to 8 | clamp to move_dx_min/max | Same but limits |
| Moving through the map | `mm1_obj_move_x/y(seg, o, ...)` | `obj_move_x/y(o, ...)` + moving platforms | Close; MM3 adds platforms |
| Object | `Mm1Obj` 1Ch | `Mm3Obj` 2Eh (handler, home, box, area) | Same concepts, other layout and state bits |
| Enemies, stage logic | per-stage overlays (`overlay_*.c`) | a handler per object (`objects_frame`, `enemies.c`, ...) | **Different** |
| Player, weapons | `player_update.c`, `weapons.c` | `player_move.c`, `player_weapons.c` | **Different code**, same feel |
| Sound | divisor list stepped by `pit_isr` at 72.8 Hz, 13 effects | `sys_tick`, `sound_start`, 13 effects | **Identical mechanism**; one voice, no music |
| Timer, keyboard, joystick | PIT 72.8 Hz, port 201h | the same | Same |
| Video driver interface | `Mm1VideoDriver`, 17 operations | `Mm3VideoDriver`, 19 operations | Same operations |
| Files | `.STA .FRM .BLK .SCN .BIN`, own packing | `.STA .VFR .ZBL .ZSC`, 12-bit LZW | **Different** |
| Main loop | `main_loop.c` | `main_loop.c` | Same shape |

**In short:** about 10-15% of the game logic is shared primitives (scans, friction, sprite queue, frame
end, sound tick, slowdown); the whole presentation layer can be shared (video operations, palettes,
sound, timing, input, files). The engine is one platform, renderer, audio system, clock and a small set
of primitives, with **two game modules** on top. We do not try to merge the players, enemies or loaders.

What the "emulated PC" still does
---------------------------------

No 8086 instruction runs any more (`rig/nocpu.c`). What is left:

| Part | Where | Note |
|---|---|---|
| Registers as the calling convention | `game/x86.h`, `@lift` wrappers, `*_regs`, `call_asm` | Keeps the verifier working |
| 1 MB address space, `LIN(seg, off)` | `cpu.memory`, `V8`/`V16`, `GAME_VIEW` | Data full of 16-bit offsets |
| EGA planes, latches, CRTC, attribute registers | `rig/pc.c` | Small; it is the original look |
| CGA/Tandy memory at B800 | plain memory | |
| PIT, PIC, keyboard, port 201h | `pc_service`, `in8`/`out8` | Interrupts drive sound, ticks, keys |
| Speaker | port 61h + PIT 2 → `pc_speaker` → `client/sound.c` | |
| BIOS/DOS | files, memory blocks, video mode, text | Small |
| Control flow | the game owns the loop; host called from `spend()`/`idle()` | No per-frame step, so no save states |
| Time | `costs.txt` + `spend()`, 60 Hz retrace | The original's pacing |

Target architecture
-------------------

```
 platform/ (today's client/)   SDL2: window, GL picture + filters, audio device, input,
                               settings menu, ini, touch, Android
        │  EngineHost: present(image|scene), audio pull, input
 engine/  (C11, no SDL)
   clock     virtual time, cost charges, timer ticks, retraces, pacing modes
   image     the games' memory (segments), snapshot/restore, state digest and traces
   input     buttons → each game's keys (through its own key handler)
   files     game files (any case), DOS-style open/read for the loaders
   display/  Original path: EGA, CGA, Tandy, text device models moved from rig/pc.c
   scene/    scene tap (driver calls + game state) → Enhanced renderer: tiles, sprites,
             HUD, text; any size, aspect and precision; looks (EGA/CGA/Tandy palettes)
   audio/    speaker model (Original), sequencer and voices (Enhanced), mixer, effects
   prims/    (Phase 6) shared scans, friction, sprite queue, frame-end counters
 game/mm1, game/mm3            the two game modules (one source for the rig and the engine)
 rig/                          the reference PC and the verifier, unchanged
 decomp/                       unchanged
```

```c
typedef struct GameModule {
    const char *id;                         /* "mm1", "mm3" */
    int  (*load)(Engine *e, const char *dir);
    void (*run)(void);                      /* Phases 1-3: the game's main, never returns */
    int  (*step)(const EngInput *in);       /* Phase 4 on: one display frame; 0 = left */
    void (*digest)(EngTrace *t);            /* canonical game state, at each game frame end */
    const EngVideoOps *video;               /* its driver's operations, for the scene tap */
    const uint16_t *sound_table;            /* where its sound lists are */
} GameModule;
```

**Game data, in stages.** Now: typed views over the emulated memory. Phase 3: the same bytes in an
`EngImage` (the game's segments as plain arrays, no PC around them); offsets stay offsets, a snapshot is
a `memcpy`, and in the engine build `cpu` is a scratch struct so the same game source builds for the rig
and the engine. Phase 5, only where an enhancement needs it: native state, each with a serializer to the
original layout so the digest still compares.

**State digest:** the canonical state at every game frame end (variables, objects, map and tile tables,
camera and screen state, sprite queue, `sound_ptr`, random seed, overlay segment), not driver-owned
buffers, video memory, stack, LZW table or file buffers. Driver-owned regions are found with a rig tool
(`RIG_WRITERS=1`) that tracks which routine wrote each byte.

### Rendering

What the drivers do that must be reproduced: EGA mode 0Dh with 16 of 64 colours through the attribute
controller; 42-byte rows; 192 visible lines; tiles kept in video memory and copied with the latches; two
or three pages; scrolling by copying whole tiles and drawing the new edges, fine scroll through the start
address and attribute panning (**4-pixel steps** horizontally, any row vertically); sprites with a copy
shifted 4 pixels, mirrored in place, drawn behind foreground tiles through tile masks unless masking is
off; animated tiles paced by `phase[4]`; energy bars and tiles straight onto the shown page; CGA mode 4
from main-memory buffers copied to interleaved banks; MM1's Tandy mode 9; the setup screen in text mode.

- **Original path (default):** the games' own drivers over the device models moved from `rig/pc.c` to
  `engine/display`. Exact by construction.
- **Enhanced path:** a scene tap records each driver call with its meaning (picture rows, sprites decoded
  to 8-bit indexed pixels *before* the driver converts them in place, tiles and masks, map tiles, scroll,
  bars, sprite entries with their source object, show, animated tiles, palette). The renderer rebuilds
  the picture from the map, camera, tile tables and sprite lists. **Self-check:** at 1:1 (320x192,
  4-pixel steps, the card's palette) it must give exactly the Original path's picture, compared in the
  same run every frame. A quirk it misses gets a fix or a documented per-screen fallback to the Original
  path; titles, pictures and menus can stay on the Original path for good.
- **Looks** become a palette and quantize pass (EGA 64 colours, CGA palette 1, Tandy), whatever card the
  setup chose.

### Sound

- **Original path:** the speaker model → the band-limited square (`client/sound.c`). Exact.
- **Enhanced path:** a sequencer taps `sound_start(n)` / `mm1_sound_start` and plays the same divisor lists
  at 72.8 Hz of virtual time on mixer voices; the game still writes `sound_ptr`, so state is untouched.
  Self-check: one square voice gives the same event stream as the Original path. Then: more channels (a new
  sound gets a free voice), instruments (square, pulse 25%/12.5%, triangle, soft) with note envelopes,
  volume per kind of sound, positional stereo (`sound_at(n, x)` site by site), reverb, chorus, bass.
- **Music:** the games have none, only effects and jingles; "richer instruments" applies to those.
- **Custom music (view-only, off by default):** the user assigns their own tracks to each game's
  screens: title, setup, stage select, each stage (and its boss, Wily's parts), weapon menu, game over,
  ending. Tracks are files in a `music/` folder next to the game files (OGG Vorbis, MP3, FLAC, WAV;
  decoded with single-file public-domain decoders such as stb_vorbis and dr_mp3/dr_flac, so no new
  dependency), mapped in a `[music]` section of the ini (`mm3.stage.sparkman = spark.ogg`), with an
  optional loop point, fade in/out between screens, and its own volume level. The engine learns which
  screen is showing from a per-game *context* hook read from the game state (the stage number, the
  screen being run, a boss being fought), so it never changes play. Options: duck the music under
  sound effects, and mute the game's own jingles while a track plays. Android: tracks come in with the
  folder picker. Needs the Phase 1 mixer and the context hooks; it does not wait for the later phases.

### Timing

- **Original (default):** a virtual clock replaces PIT, PIC and retrace: `spend(n)` adds instructions, the
  timer tick's plain work runs at 72.8 Hz of virtual time, keys come at display-frame boundaries as
  `pc_service` delivers them, retraces at 60 Hz, costs from `costs.txt`.
- **Locked:** one game frame per refresh at 60 (or 70) Hz. Offered only after Phase 0 measures how often
  the original takes more than one retrace a frame. Changes speed, not logic.
- **Display:** shown at the game's rate; Enhanced can interpolate to the monitor's refresh from the last
  two frames' sprite positions (matched by source object) and camera.

### Control flow

Phases 1-3 keep today's model (the game runs its own main; the clock calls the host at each display frame
end). Phase 4 turns the waits into per-frame state machines so `step()` returns every frame (setup, titles,
stage select, weapon menu, pause, death, boss end, ending, disk prompt, quit): needed for save states,
rewind and web ports.

Correctness
-----------

| Check | What | Applies |
|---|---|---|
| Call by call (`tools/verify.sh`) | each converted routine against the original | while game code is shared with the rig build (until Phase 4); `c-reference` keeps it for good |
| State trace | digest at each game frame end + display frame number, engine vs `rig -c` (`tools/statediff.py`) | every phase, every script |
| Screen hash | 320x200 indexed + palette each display frame, Original path vs `rig -c -H` | every phase |
| Enhanced = Original at 1:1 | same run, every frame | from Phase 2 |
| Speaker stream | (time, on, divisor) events; the WAV byte for byte at defaults | every phase |
| Enhancements are view-only | everything on: state trace equals the default run | from Phase 2 |
| Pacing | each game frame on the same display frame as the reference | Original timing |

Reference results come from the user's game files and stay local (hashes only). The call-by-call verifier
stops applying when the engine tree drops the `@lift` wrappers and the register layer (Phase 4); from then
on the state trace is the contract, and the rig plus `game/` at `c-reference` stay buildable as the
reference.

Phases
------

Packages (P*n*.*x*) in a phase run in parallel unless an arrow says otherwise; shared headers get one
owner per phase.

**Phase 0: references and measurements (tools only).** P0.a state digest per game, rig `-S file`,
`tools/statediff.py`. P0.b `RIG_WRITERS=1`. P0.c reference results (state, screen, speaker) for every script
in EGA, CGA and Tandy; tag `c-reference`. P0.d pacing survey (retraces per game frame by card, stage,
script). P0.e write down both games' driver calls and quirks. *Milestone:* references reproduce on two runs.
*Risk:* state missing from the digest (fallback: whole-segment diff).

**Phase 1: engine library out of the client.** P1.a `engine/audio` from `client/sound.c` (`--wav`
byte-identical). P1.b `engine/clock`, `image`, `files` as thin interfaces over today's `pc.c`. P1.c
`EngineHost` and `GameModule`; `client/` becomes `platform/` (Android too). *Milestone:* `--shot` and `--wav`
unchanged on every script. *New:* volume per sound.

**Phase 2: scene tap, Enhanced renderer, sequencer (PC still underneath).** P2.a tap hooks in both games'
driver wrappers, shared `EngVideoOps` (→ b-d). P2.b sprite and tile decoders to indexed atlases. P2.c
Enhanced renderer at 1:1 for MM1 EGA; P2.d the same for MM3; then CGA and Tandy looks. P2.e sequencer and
voices with the event-stream self-check, then channels and instruments. P2.f `sound_at` sites, one agent per
game. P2.g settings: Look, Smooth scrolling, Interpolation, Sound. *Milestone:* Enhanced = Original at 1:1 on
every script; the view-only gate passes. *New:* smooth 1-pixel scrolling and sprites, high-refresh
interpolation, look switching, sharper sprites (xBR/HQ per layer, replacement packs keyed by image hash),
more channels, instruments, positional stereo, volume per kind, widescreen scenery (dimmed sides). *Risks:* driver quirks
the renderer misses (per-screen fallback); decode before in-place conversion.

**Phase 3: replace the PC with engine services.** P3.a virtual clock in place of PIT, PIC, retrace. P3.b
files and memory blocks into the image (same segments as the reference). P3.c device models to
`engine/display`; video and speaker port writes go straight to them. P3.d `cpu` as a scratch struct; `pc.c`
no longer linked in the client. *Milestone:* the client links no `rig/` file but the generated tables; all
references match. *Risk:* pacing drift (port `pc_service` line for line, use the pacing check).

**Phase 4: per-frame stepping; the register layer goes (verifier's end).** P4.a MM3 screens as state
machines. P4.b MM1 screens. P4.c drop wrappers and `*_regs`, `call_asm` → direct calls inside `CHARGED`
(cost table by function), split by file across agents; engine game trees move to `engine/games/mm1|mm3`,
`game/` stays as the verified reference. P4.d save states, rewind, instant restart. *Milestone:* state,
screen and speaker traces match `c-reference` on every script. *New:* save states, rewind, quick restart; a
web build becomes possible.

**Phase 5: native data where needed; widescreen.** Larger sprite lists, objects outside the view, native
asset tables, each with a serializer to the original layout. Widescreen has three settings:

- **Off** (default): 4:3.
- **Dimmed sides** (view-only): the map beyond the original 320-pixel view, at full width, with the
  areas outside the original view dimmed (amount adjustable). Objects the game simulates but the sprite
  queue culls are drawn there from a side list the tap fills. Enemies wake and leave at the original
  edges, so play is exactly the original; it passes the view-only gate. Outside the camera limits
  (room edges, MM3's screen-high scrolls, MM1's overlay screen changes) stays masked.
- **Wide** (changes play, labelled so): the play area is the full widescreen width. Enemies wake, are
  culled and are judged on screen against the wider view: the camera's view width in each game's
  activation and cull tests (MM3's object spawn window from the map and its "on screen" checks; MM1's
  per-overlay spawn and despawn edges, which are coded per stage), the sprite queue's clip, and the
  edges where shots vanish. Each such test gets a per-game hook that takes the view width (320 in every
  other mode), found and converted one by one; until a stage's tests are all hooked, Wide falls back to
  Dimmed sides in that stage. Checks: with Wide off the state trace is unchanged; with Wide on, a set of
  wide scripts gets reference traces of its own.

HUD: Default (bars at their 4:3 place) or Edge. Both modes reuse the same rendering; only Wide touches
game logic.

**Phase 6: shared code (runs alongside the other phases, starting now).** Where the two games do exactly
the same thing, one shared function does it for both, with the differences as parameters: map index,
tile scans and friction with a per-game `TileRules` (flag bits, friction limits, table addresses), the
sprite queue (list sizes as parameters), frame-end counters, the sound tick, then the video operations
that match. Gameplay is preserved exactly: each game keeps its `@lift` wrappers, which call the shared
function, so the call-by-call verifier still checks every call of both games against their originals,
and the state traces (once Phase 0 has them) must stay identical. Code that only looks alike but
differs in behaviour (players, weapons, enemies, loaders) stays per game. Shared code lives in
`game/shared/` until `engine/prims` exists.

*Done so far* (`game/shared/`, `sh_` names, a rules struct per game with the differences; places in
memory as a `ShAddr`, a paragraph from `game_dseg` and an offset, since MM1 keeps the map and the
screen state in segment 0000 and MM3 the map in a segment of its own):

| Shared | MM1 calls it from | MM3 calls it from | Parameters |
|---|---|---|---|
| `tiles.c`: map index, column and row scans, friction, conveyor, gravity | `tile_collision.c` | `player_move.c` | `ShTileRules`: the tables, the remembered bit (door / restart tile), friction table, limits (fixed 8/15 or MM3's variables), the conveyor's shift (3 or 4) |
| `sprites.c`: the sprite queue and its flush | `sprite_queue.c` | `sprite_list.c` | `ShSpriteQueue`: lists and their lengths, view height (208/224), MM3's top-sprite clip |
| `screen.c`: frame end, scroll bookkeeping, mirroring in place, DOS memory, driver table | `sprite_queue.c`, `vdrv.h`, `vdrv_common.c` | `sprite_list.c`, `video_ega.c` | the screen state (`ShScreen`, the same layout up to the width), the flip table, the table's slots |
| `sound.c`: starting a sound, the timer tick's speaker work | `sprite_queue.c`, `input_timer.c` | `player_move.c`, `system.c` | `ShSound`: where the lists and variables are, MM3's tick count and cli |
| `keyboard.c`: a key to input_bits and the slowdown, the handler's acknowledge | `input_timer.c` | `system.c` | `ShKeys`: where the variables are |

Not shared, because the behaviour differs: the moves through the map (`mm1_obj_move_x/y` and
`obj_move_x/y`: MM3 has platforms, slides and other landing rules), the animated tiles (MM1 has a
start phase in the tile's bits, other bit meanings, and MM3's are timed), the joystick (one fixed loop
against four averaged reads), the timer install and restore (MM3 checks the old vector and starts with
another sound pointer), the slowdown delay (spent differently), and the register leftovers of every
wrapper. The wrappers, the plain functions' names and `tools/c_calls.py`'s view stay as they were.

Enhancements at a glance (all off by default, all view-only)
------------------------------------------------------------

| Enhancement | Phase | Notes |
|---|---|---|
| Screen filters, looks, brightness, display modes | done | |
| Volume per kind of sound | 1 | table by sound number |
| Custom music per screen and stage | 1-2 | user's own tracks, ini mapping, loop points, fades, ducking |
| Smooth (1-pixel) scrolling and sprites | 2 | EGA/CGA move in 4-pixel steps, Tandy 2 |
| High-refresh interpolation | 2 | |
| Look independent of the card | 2 | |
| Sharper sprites (xBR/HQ per layer, replacement packs) | 2 | |
| More channels, instruments, envelopes, positional stereo | 2 | the game's single voice stays in its state |
| Locked 60/70 Hz pacing | 3 | after the P0.d data |
| Save states, rewind | 4 | |
| Widescreen: Dimmed sides (scenery + culled sprites, original enemy range) | 2, 5 | view-only |
| Widescreen: Wide (enemy range widened to the wider view) | 5 | changes play; labelled, off by default |
| HUD placement | 5 | |

Main risks
----------

- Hidden state in driver memory (sprites mirrored in place, DOS allocation results): P0.b and the digest.
- Pacing fidelity off the PC: port `pc_service`'s semantics, check display-frame alignment.
- Phase 4 is large: split by file, done only after Phase 3 ships.
- One binary for both games: names stay unique (MM1's `mm1_` prefix).
- Parallel agents: shared headers (`x86.h`, `lift.h`, `engine/*.h`) get one owner per phase.
- References depend on the user's game files: no public CI for them; hashes kept locally.
