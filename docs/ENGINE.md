One engine
==========

Step 7 of the plan ([PLAN.md](PLAN.md)): one engine for both games, with better pictures and sound,
every enhancement off by default, and the original behaviour kept. The decomps (`decomp/`) and the
verified C (`game/` at commit `b4ee14a`, called `c-reference` below; tag it locally with `git tag c-reference b4ee14a`) stay as the historical record and as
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
| Speaker | port 61h + PIT 2 → `pc_speaker` → `engine/audio` | |
| BIOS/DOS | files, memory blocks, video mode, text | Small |
| Control flow | the game owns the loop; host called from `spend()`/`idle()` | No per-frame step, so no save states |
| Time | `costs.txt` + `spend()`, 60 Hz retrace | The original's pacing |

Target architecture
-------------------

```
 platform/ (was client/)       SDL2: window, GL picture + filters, audio device, input,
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

- **Original path:** the speaker model → the band-limited square (`engine/audio/speaker.c`). Exact.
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
| Sequencer = speaker | one square voice against the speaker's events, same run (`--seq-check`) | from Phase 2 |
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
| More channels, instruments, envelopes, positional stereo | 2 (done) | the game's single voice stays in its state; see "Phase 2: sound" |
| Locked 60/70 Hz pacing | 3 | after the P0.d data |
| Save states, rewind | 4 | |
| Widescreen: Dimmed sides (scenery + culled sprites, original enemy range) | 2, 5 | view-only |
| Widescreen: Wide (enemy range widened to the wider view) | 5 | changes play; labelled, off by default |
| HUD placement | 5 | |

Phase 0: tools, references, measurements
---------------------------------------

### State digest (P0.a, P0.b)

`mm1_state_digest` / `mm3_state_digest` (`game/mm1/digest.c`, `game/mm3/digest.c`, `game/digest.h`)
hash (FNV-1a, 64 bits) the regions below at the end of every game frame (`mm1_frame_end`, MM3's
`frame_finish`, through a hook pointer that is NULL in the client). `rig -S file` writes
`display-frame game-frame digest` per game frame; `-Sraw file` adds the regions' bytes (as changes
from frame to frame); `tools/statediff.py a b [--raw ra rb]` gives the first differing game frame
and names the differing bytes (struct field from the headers' `GAME_VIEW` structs, a `V8`/`V16`
variable, or region and offset); `--dump raw N` lists the named state at game frame N.

The regions come from `RIG_WRITERS` over every script (original running, EGA, CGA, Tandy;
`tools/writers.py` merges the runs): every byte the game's logic or its loaders write is in; what
only the drivers write is out, except variables the game reads (the camera and page fields of the
screen structs, the driver table, which MM3's game code patches, the block segments).

| Game | In the digest | Left out (who writes it) |
|---|---|---|
| MM1 | data 0000-018F map row table; 87F0 vflags; 87FE-8837 pages, camera, scroll copy, edges, tick, phase[4], map size; 89F4-D8F3 tile tables and map | 0190-87EF CGA tiles and masks, EGA tile masks (drivers); 87F1-87FD the sprite being drawn (drivers); 8838-89F3 never written |
| | code 0000-1228 variables, `sound_ptr`, sprite queue, player, shots, explosion, frames; 12E9-13C7 loader variables, driver table, overlay entry points, buffer segments; 1668-545F (code; the setup and pokes touch a word) | 1229-12E8 file buffer (DOS reads); 13C8-1667 row and mirror tables (driver init) |
| | overlay 2FB0:0000-3FFF (to the stack): its code, enemies, items, bosses | 1540, 1FC0 sprite files (loaded, converted and mirrored in place by the drivers); stack 33B0; DOS blocks (CGA/Tandy buffers) |
| MM3 | ds 0000-53C3 code and variables, `sound_ptr`, ticks, sprite lists, player, shots, debris, objects, breakables; 55C4-593C sprite loader variables, block segments, old vectors, vflags; 594A-5988 views, scroll copy, edges, animation clock and phases, map size, `rand_seed`; 5B49-5D08 map row table; 5E09-78D6 driver table, variables, code | 53C4-55C3 decoded line/tile (LZW, drivers); 593D-5949 the sprite being drawn; 5989-5B48 row table, 5D09-5E08 bit table (driver init); 78D7-7A6C CGA sprite variables and screen row table; code after it with the LZW state at B1E3 |
| | map 0D8A:0000-7BFF tile tables and cells | stack; the file read whole (`file_buf_seg`, DOS reads); LZW table; sprite and tile blocks (converted by the drivers) |

Findings: script pokes run inside whatever routine is running at the frame end, so the rig turns
`RIG_WRITERS` off while it pokes. `-c` against `-v` traces differ from the first game frame, in
`tick_div` only at first: `-v` runs the original's own timing, `-c` the cost tables, so the timer
ticks fall elsewhere (compare those with `--digest-only` only for runs that keep the same pacing).

### Reference results (P0.c)

`tools/reference.py record` runs all 99 scripts with `rig -c -H -S -A` (3 at a time) into `ref/`
(gitignored: state trace, screen hash per display frame, speaker events `time-us on divisor`, the
run's last line, a MANIFEST of SHA-256s); `check` runs them again and names the first difference
in each file. Recorded and checked: 0 of 99 differ. The screen hashes equal those of the rig
before Phase 0, and `-v` gives 0 differ on all 99 scripts. Two scripts quit before a game frame
(`mm1_loop_setup_esc`, `mm3_loop_exit_setup`), so their state traces are empty.

### Measurements (P0.d)

Retraces (60 Hz display frames) per game frame, from the reference state traces
(`tools/reference.py pacing`): 0 is a game frame that ended before the next retrace, 4-8 the
games' own waits (READY, boss intros, deaths); gaps over 8 (menus, loads) are left out.

| Game | Card | Game frames | Retraces per game frame | Mean |
|---|---|---|---|---|
| MM1 | EGA | 28766 | 1: 99.9%, 2: 0.1% | 1.001 |
| MM1 | VGA (EGA driver) | 1163 | 1: 100% | 1.000 |
| MM1 | CGA | 3499 | 0: 34.7%, 1: 65.3% | 0.654 |
| MM1 | Tandy (patched in) | 1546 | 1: 73.3%, 2: 26.5%, 3: 0.2% | 1.269 |
| MM3 | EGA | 62615 | 1: 94.5%, 2: 1.2%, 3: 0.1%, 4-8: 4.2% | 1.239 |
| MM3 | CGA | 6019 | 0: 19.4%, 1: 76.8%, 3: 2.6%, 4-8: 1.2% | 0.893 |
| MM3 | CGA, then Tandy patched in | 4483 | 0: 23.3%, 1: 60.2%, 2: 11.5%, 3: 3.6%, 4-8: 1.4% | 1.002 |

- **EGA is locked to the retrace**: one game frame per retrace in play. MM1 takes two in 0.1% of
  frames (all stages alike, 99.6-100% at one). MM3 in plain stage play (stages 1-6) is at one but
  for its waits; boss fights take two in 5-8% of frames (sprayer 7.7%, twin, runner, rain kills
  ~6%): the original slows down there. MM3's READY at a stage start is ~40 game frames of 6-7
  retraces each (`DRV_WAIT_RETRACES`).
- **CGA does not wait for the retrace** in either game: the game runs as
  fast as the cost tables say, ~1.5 game frames per retrace in MM1 and ~1.1 in MM3. A Locked mode
  would change CGA's speed noticeably; on EGA it changes almost nothing.
- **Tandy** (only reachable by patching, see DRIVERS.md) copies whole pages: MM1 takes two
  retraces in a quarter of its frames.
- So "Locked 60 Hz" is safe to offer for EGA (it equals the original but for MM3's boss
  slowdowns, which it would remove, so keep it optional), and is a different game speed for CGA.

### Driver calls (P0.e)

See [DRIVERS.md](DRIVERS.md).

Phase 1: the engine out of the client
-------------------------------------

The program is now `platform/` (SDL2: window, picture, sound device, input, settings menu, ini,
touch, Android) on `engine/` (C11, no SDL). `make -C platform`, CMake and the Android build take
the engine's sources from `engine/*.c` and `engine/audio/*.c`.

- **P1.a `engine/audio`**: `speaker.c` (the band-limited square from the speaker's changes),
  `effects.c` (soft tone, speaker, bass, chorus, reverb), `mixer.c` (speaker through the effects,
  the music added after them, ducked if asked, then the limiter), `music.c` and `decode.c`
  (custom music, below), `wav_out.c`. The platform pulls samples (`eng_audio_render(now, buf,
  max)`) at each display frame and queues them to SDL; `--wav` writes the same samples.
- **P1.b** `engine/clock` (time, display frames, the frame callback, run a frame), `engine/image`
  (the 1 MB, snapshots, the text cells and the 320x200 picture), `engine/files` (a game file in
  any letter case; `rig/pc.c`'s DOS opens files through it, so the rig links `engine/files.c`):
  thin interfaces over `rig/pc.c`, no change of behaviour.
- **P1.c** `engine/engine.h`: `EngineHost` (the platform's `frame` callback) and `GameModule`
  (`engine/games.c`: id, title, EXE, load, run, step (Phase 4), digest and the game-frame hook,
  video ops (Phase 2), the sound lists and the kind of each sound, the jingles, the context hook,
  the converted routines). `eng_start`, `eng_run`, `eng_leave`, `eng_key`, `eng_joystick`.
- **Volume per kind of sound**: at each speaker change the engine asks the game module which
  sound plays (`sound_now`: the list `sound_ptr` points into; both games have the same 13 lists)
  and scales the square by the volume of its kind (shots, hits, blasts, items, menus, other,
  `engine/games.c`). At 100% the gain is exactly 1 and the output is unchanged.

Checks: `--shot` and `--wav` of the platform against a client built from the starting commit
(`2639381`), byte for byte, on every test script (99) with default settings, and on a set of
scripts of both games and all cards with each sound option and with screen filters (OpenGL under
Xvfb); `tools/reference.py check` 0 of 99 differ; `rig -v` 0 differ on a sample of both games.
`make -C rig`, `make -C platform`, CMake and the Android APK (Gradle, three ABIs) build.

### Custom music

`engine/audio/music.c` plays the player's own tracks, chosen by the screen the game shows. The
screen comes from each game's **context hook** (`game/mm1/context.c`, `game/mm3/context.c`,
`engine/context.h`), which only reads: in the original several screens differ only by where the
program is (the title picture's wait, the stage select's, the weapon menu's, pause), not by any
variable, so the hook is told of each converted routine the game enters (`lift_enter_hook` in
`rig/lift.c`, called from `lift_call` and `CHARGED`; NULL in the rig) and reads the game's
variables at each display frame:

| Screen | MM1 | MM3 |
|---|---|---|
| setup | `draw_setup_menu` | `setup_draw` |
| title, ending, weapon got, Wily intro | `load_picture`, then `file_name_off`: LOGO.STA, CREDITS.STA, WPNSCN.STA, SKULL.STA | `load_picture` with `load_name`: the three title pictures, CREDITS, the message picture, CASTLESC |
| stage select | `load_sprites` of SELECT.FRM with no boss beaten | the driver's `DRV_CLEAR_PAGE` (only the select screen clears) |
| stage | `load_stage`, `update_player`, `player_death`; `stage_now` | `player_update`, `player_dying`, `boss_beaten` (not `stage_start`: the select screen still shows); `stage_index`, `wily_part` |
| boss | the driver's bar at column 0BF5h in the last 8 game frames | the same |
| stage clear, death | `boss_state` 80h; the player's energy 0 | the boss room's 20h/40h; `player_status` 40h |
| weapon menu | `weapon_menu` (CHARGED) | `DRV_DRAW_TILE_SHOWN` |
| pause | no game frame for 20 display frames in play | the PAUSE / "Exit to DOS?" sprite on the screen |
| game over | the driver's screen tiles while the player is dead | the message picture while dying |

`engine/context.c` makes the `[music]` keys of a context (README, "Custom music"); `music.c`
takes the first one mapped, waits for it to hold 6 display frames, then fades between the
tracks; tracks stream from their files (stb_vorbis, dr_mp3, dr_flac, dr_wav in
`engine/audio/vendor/`) and are resampled linearly to 44.1 kHz. `--log-context file` writes the
context and the track at each change. Checks: with music off the output is byte-identical (above)
and the state is never written (the reference check passes with the hook built in); with test
tones mapped, a script's WAV has each tone where its screen is; the `--log-context` of the
scripts of the stage select, the stages, bosses, deaths, game over, the weapon menu, weapons got,
pause, Wily's stages and the endings (with their pokes) shows each screen where its pictures do.

Phase 2: sound (P2.e, P2.f)
---------------------------

**The tap.** `game/shared/sound.h` has a read-only tap, `sh_sound_tap` (NULL in the rig): the
engine hears each sound the game starts (`sh_sound_start`, after it has pointed `sound_ptr` at
the list and turned the speaker on: the number and a pointer to the divisors), each timer tick
(`sh_sound_tick`, after the speaker's work), the speaker turned off for good (`mm1_pit_restore`,
`timer_restore`: `sh_sound_stop`) and where a sound comes from (`sh_sound_at(n, map_x)`, below).
None of these writes memory or a register; the game still drives its speaker and keeps
`sound_ptr`, so the state, the Original path and the verifier are untouched.

**The sequencer** (`engine/audio/sequencer.c`) copies a started sound's divisors (up to the 0)
and steps each voice at the ticks, at their machine time; its voices (`voices.c`) play on the
speaker's timeline (`spk_time_us`), in place of the speaker's square when Enhanced is on, then
through the same options (`fx_run_stereo`: volume, speaker tone, bass per side, chorus and
reverb as before) and the music with its ducking (a voice sounding ducks it, as a speaker note
does; a jingle's voice is muted under a track when asked). With the Enhanced path off the
voices' events are drained and nothing of them is mixed: the output is byte-identical.

- Channels: with one, a new sound cuts the old (as the speaker). With more, a sound takes the
  voice already playing it (restarted), else a free one, else the one started longest ago.
  Jingles (sound 7: the player bursting, a boss beaten) stop the other voices; sounds started
  during a jingle take other voices (on the speaker they would cut it). Sound 0, or a list
  that starts with its 0, stops every voice.
- A voice is silent from a sound's start to the next tick. The speaker, at a start, sounds the
  divisor it was last given until that tick (the blip of the last note): the self-check's model
  keeps that, the voices leave it out.
- Instruments: square, pulse 25%, pulse 12.5% (polyBLEP), triangle, soft (a sine with a little
  third harmonic), with an attack, a decay to a sustain and a release; a new note (from
  silence, or a leap over a semitone after a note held two ticks) starts the attack again, so
  sweeps glide. Defaults: shots pulse 25%, hits and blasts square, items triangle, menus pulse
  12.5%, other soft. Without Instruments each voice is a plain square switched as the speaker.
- Chorus: a second oscillator 8 cents sharp, spread left and right. Positional stereo: the
  voice is panned by its source's screen x (`(x - 160) / 160 * 0.8`, linear, centre at unity).

**Self-check** (`--seq-check file`): a model of the single voice, run from the same starts and
ticks, gives the events the speaker should give; they are compared with the speaker's own
changes in the same run, reduced to what is heard (the state after all changes at one time,
since a divisor is written a byte at a time; only changes; the divisor of an off speaker left
out). Result: **0 mismatches on all 99 scripts, 21201 events compared** (19 scripts have none:
the setup screen and quits). No case needed special handling: the game silences the speaker
only at a list's 0 (stepped by the model too) and when it restores the timer (the stop tap);
a sound cut mid-list is a new start, done the same way; sound starts with the sound off do not
reach the tap (nor the speaker). The check was shown to catch a fault (a wrong divisor at a
start gives mismatches).

**P2.f, positional stereo.** `sh_sound_at(n, map_x)` after a start, at each place that starts
a sound for something on the map; the context hook's `screen_x` makes the map x a screen x
from the camera (MM1 `shown.x`, MM3 `camera_x`). Attributed:

| Game | Sound | Where | x of |
|---|---|---|---|
| MM1 | shot, item, hurt, landing, hurt by tiles | `weapons.c`, `player_update.c` | the player |
| | a shot hits | `weapons.c` `shot_touch` | the shot |
| | explosion | `weapons.c` `mm1_explosion_start` | its place |
| | the player or a boss bursting (jingle) | `death_and_victory.c` `start_pieces` | its place |
| | spawned enemies, bombs, throws, guns, sparks, hums, bolts, rocks, drips, jets, the Wily machine beaten | `overlay_sonic.c`, `overlay_enemies.c`, `overlay_wily.c`, `overlay_dyna.c`, `overlay_volt.c` | the object (the gun's muzzle) |
| | event tiles (gates) | `overlay_common.c` `flash_step` | the tile's column |
| MM3 | shot, item, hurt (by enemies and tiles), landing | `player_weapons.c`, `player_move.c` | the player |
| | a shot hits, a shot clinks | `player_weapons.c` | the enemy, the shot |
| | a block breaks | `player_weapons.c` `debris_burst` | the block |
| | falling blocks land | `enemies.c` | the block |
| | boss shots, a boss beaten (and the rain, the twin's round) | `robot_masters.c` | the boss |
| | the sparkles of a boss beaten (jingle) | `stage_flow.c` `beaten_frame` | the boss |

Left in the middle: the menus and setup screens (MM1 `setup_text.c`, `menus.c`, the weapon
menu's sound in `death_and_victory.c`; MM3 `menus.c`, `disk_errors.c`, `level_begin.c`), the
player's death jingle in MM3 (`stage_flow.c` `dying_frame`, the player's place is the middle
anyway), and MM3's hurt by a platform (`platform_contact.c` only leaves the registers; the
sound comes from `player_hurt`, attributed).

Checks: `--wav` and `--shot` byte-identical to a client built from `7c1dec1` on all 99
scripts with default settings; with every sound option on (Enhanced, 4 channels, instruments,
chorus, positional, stereo, reverb, bass, speaker tone, a kind's volume) the state trace
(`--state`) equals the default run's on all 99; `tools/reference.py check` 0 of 99 differ;
`tools/c_calls.py` unchanged; `rig -v` spot checks of both games pass.

Main risks
----------

- Hidden state in driver memory (sprites mirrored in place, DOS allocation results): P0.b and the digest.
- Pacing fidelity off the PC: port `pc_service`'s semantics, check display-frame alignment.
- Phase 4 is large: split by file, done only after Phase 3 ships.
- One binary for both games: names stay unique (MM1's `mm1_` prefix).
- Parallel agents: shared headers (`x86.h`, `lift.h`, `engine/*.h`) get one owner per phase.
- References depend on the user's game files: no public CI for them; hashes kept locally.
