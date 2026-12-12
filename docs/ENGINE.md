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

**The joystick in MM1.** MM1 times the one-shots with a 255-round loop whose first sample is
not a port read but `al`, the code segment's paragraph's low byte (0FAh where the engine loads
it). Bit 0 (x) clear, x was never counted, so on DOS its joystick worked only when the game was
loaded at a paragraph with both low bits set. The client takes it as such a load (`| 3`, plain
build only; the rig keeps the original's, which its checks compare), and MM1's module gives the
emulated stick a longer travel (`joy_mid` 192, `joy_reach` 168: about 128 counts at rest, 16
and 240 pushed) since its dead zone is 32 counts either side of the centre. MM3 keeps 40 and 30.
The client's MM1 runs with Joystick ON therefore differ from the rig's (`mm1_p1_menu_*`).

**MM1's weapon screen** closes only by a weapon's letter in the original, which a gamepad cannot
press. The client (plain build) also closes it on Esc pressed again once the Esc that opened it
was let go (gamepad Y), the weapon kept (`mm1_weapon_choose`); the rig keeps the original. So
`mm1_loop_weapon_menu`, which presses Esc in the screen, differs in the client.

**MM1's stage select with the joystick** takes the stick's position as the choice (let go: the
middle again), and the button picks, even the press that left the title if it is still down.
The client (plain build, `mm1_stage_choose`) moves the cursor a step at each push and keeps it,
picks only after the button was let go once, and takes Enter too; the rig keeps the original.

**Every screen with a gamepad.** The gamepad (and the touch controls) send fixed keys
(`pad_key` in `platform/main.c`: the D-pad the arrows, A J, B/X Space, Start Enter, Y Esc, the
right shoulder Tab), so a screen that waits for any other key cannot be left with one. The plain
build therefore also takes, in both games (`#if !GAME_LIFT`, the rig keeps the originals):
the setup screen, A or Space steps the line's choice and starts on "Start Game"; the title and
picture waits, J as well as Space (in the joystick's branch too); the stage select, J picks (MM3
with the joystick: a step a push, the original steps again at each redraw while it is held);
in play, Enter pauses as F9 does and again goes on (MM3: the release, then any key), and Tab (a
control of its own, Weapon) changes to the next weapon got (`mm1_weapon_next`, `weapon_next`,
which clear the shots as the weapon menu does); the weapon menu, Left/Right/Tab change to the
weapon got before or after and close it, Space uses an energy tank as E does, each only if
pressed while the menu is open; game over, J or Enter continue (C), Esc goes to the stage select
(S). The client's runs of scripts that press these keys there differ from the rig's.

**Widescreen under the menus.** The weapon menus, the pause, MM1's Continue sign and MM3's "Exit
to DOS" question are drawn straight on the screen, which the scene cannot describe, so the
Enhanced picture used to fall back to the original's 4:3 while they were up. The games mark them
(`vtap_hold`, VT_HOLD: a no-op in the rig) and, while one is up and the scene is not ready, the
client keeps its last Enhanced picture and puts the original's play area (menu and all) in its
middle (`enhanced_picture`): the stage does not change under them. Only what the game's picture
has that its picture of the kept frame has not goes on (`hold_from`, kept with each Enhanced
picture, and where it falls in it: `eng_scene_shift`, smooth scrolling's camera): the menu, a
message, what moved; elsewhere the kept picture stays, with its upscaling and packs. What differs
is closed over gaps of up to 3 pixels (a menu's colour that the stage has too), so it goes on
whole. The game may scroll once more before its screen comes: the move from the kept frame's
picture is found first (`hold_place`, once a hold: the one within 16 by 4 pixels that the most
pixels agree on, none unless clearly better). The bars are noted with the stage around their
own place (`bars_late`); over the pasted picture, where it has a bar (`bar_there`: its rows'
pattern; a menu over that place stays), the stage goes back and the game's bar is put where it
was (`eng_scene_hud_home`), so a moved paste does not move the bars. With HUD Edge the bars at
the edge go on last (over the sides' dimming) and the game's own are not put back, so they stay
at the edge. The frame the screen goes, before the stage is drawn again, is kept too (no 4:3
flash).

**God mode** (the settings, `[game] god`): `GOD_MODE` (`game/shared/shared.h`, 0 in the rig) is
read beside the N, D cheat's flag where the player takes damage (MM1 `player_touch`,
`player_update`; MM3 `player_hurt`, where it also keeps off spikes, and the touch tests).

**Files, folders and the command line** (`engine/osfile.c`, `platform/main.c`). Every file the
program opens goes through `eng_fopen` (UTF-8 paths, so Windows opens folders with any letters;
the music decoders get wide-character paths there). Folders of ours (`gamefiles`, the game's,
`music`, `packs`) are found in any letter case (`eng_path_find`), as the games' own files are
(`eng_file_find`), and paths may use `\` or `/`. `data_find` picks the data folder (settings,
saves, log): next to the program when `portable.txt` or `mmdos-duo.ini` is there, else the current
folder when one is there, else `SDL_GetPrefPath`; `--ini` gives it. Relative `[music] folder` and
`packs_folder` are in it. The ini's lines go through `cfg_apply`, and so do the command line's
settings (`cli_settings`, after the ini: `cfg_ini` and `cfg_cli` keep both, and `cfg_save` writes
the ini's value back for a setting still as the command line left it). The log (`log_open`) takes
SDL_Log's lines, flushed each, and a crash signal; `fatal` puts what stops the program in a
message box. Sound and gamepads are started on their own, so a system without them still plays.

| Video driver interface | `Mm1VideoDriver`, 17 operations | `Mm3VideoDriver`, 19 operations | Same operations |
| Files | `.STA .FRM .BLK .SCN .BIN`, own packing | `.STA .VFR .ZBL .ZSC`, 12-bit LZW | **Different** |
| Main loop | `main_loop.c` | `main_loop.c` | Same shape |

**In short:** about 10-15% of the game logic is shared primitives (scans, friction, sprite queue, frame
end, sound tick, slowdown); the whole presentation layer can be shared (video operations, palettes,
sound, timing, input, files). The engine is one platform, renderer, audio system, clock and a small set
of primitives, with **two game modules** on top. We do not try to merge the players, enemies or loaders.

What the "emulated PC" still does
---------------------------------

No 8086 instruction runs any more, and since Phase 3 the client links nothing from `rig/` (the
machine below is `engine/`; the rig runs the originals on the same files, with its interpreter).
What is left of the PC:

| Part | Where | Note |
|---|---|---|
| Registers as the calling convention | `game/x86.h`, `@lift` wrappers, `*_regs`, `call_asm` | `cpu` is a scratch struct (`engine/cpu.h`); keeps the verifier working |
| 1 MB address space, `LIN(seg, off)` | `engine/image.c` (`cpu.memory`, `V8`/`V16`, `GAME_VIEW`) | Data full of 16-bit offsets; the same segments as the reference |
| EGA planes, latches, CRTC, attribute registers | `engine/display/display.c` | Small; it is the original look |
| CGA/Tandy memory at B800 | plain memory, shown by `engine/display` | |
| PIT, PIC, retrace | `engine/clock.c` (`eng_clock_service`) | Interrupts drive sound, ticks, keys |
| Keyboard, port 201h | `engine/ports.c` | Keys delivered by the clock |
| Speaker | port 61h + PIT 2 → `eng_clock_speaker` → `engine/audio` | |
| BIOS/DOS | `engine/dos.c`: files (`engine/files.c`), memory blocks (`engine/image.c`), video mode, text | Small |
| Control flow | the game owns the loop, on its own stack (`engine/fiber.c`); `eng_frame` runs one display frame | Save states start again at safe points (Phase 4) |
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
   display/  Original path: EGA, CGA, Tandy, text device models (moved from rig/pc.c in Phase 3)
   scene/    scene tap (driver calls + game state) → Enhanced renderer: tiles, sprites,
             HUD, text; any size, aspect and precision; looks (EGA/CGA/Tandy palettes)
   audio/    speaker model (Original), sequencer and voices (Enhanced), mixer, effects
   prims/    (Phase 6) shared scans, friction, sprite queue, frame-end counters
 game/mm1, game/mm3            the two game modules (one source for the rig and the engine)
 rig/                          the 8086 interpreter and the verifier, on engine/'s machine
 decomp/                       unchanged
```

```c
typedef struct GameModule {
    const char *id;                         /* "mm1", "mm3" */
    int  (*load)(Engine *e, const char *dir);
    void (*run)(void);                      /* Phases 1-3: the game's main, never returns */
    void (*main)(void);                     /* Phase 4: its C main, started again at a safe point */
    void (*digest)(EngTrace *t);            /* canonical game state, at each game frame end */
    const EngVideoOps *video;               /* its driver's operations, for the scene tap */
    const uint16_t *sound_table;            /* where its sound lists are */
} GameModule;
```

**Game data, in stages.** Now: typed views over the emulated memory. Phase 3: the same bytes in an
`EngImage` (the game's segments as plain arrays, no PC around them); offsets stay offsets, a snapshot is
a `memcpy`, and in the engine build `cpu` is a scratch struct so the same game source builds for the rig
and the engine. (Done in Phase 3 as the image's 1 MB with the segments where the reference has them,
owned by `engine/image.c`; splitting it into per-segment arrays waits for Phase 4, when the register
layer and `LIN` addressing go.) Phase 5, only where an enhancement needs it: native state, each with a serializer to the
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

- **Original path (default):** the games' own drivers over the device models (moved from `rig/pc.c` in Phase 3) in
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
  two frames' sprite positions (matched by source object) and camera. The two stay latched until the
  next frame is shown (`eng_scene_latch` returns 1 then), and the pictures go between them over all the
  retraces the frame takes, by time (`interp_behind` in `platform/main.c`).
- **The picture:** taken at the end of the retrace, not at its start. MM1 on EGA sets the pel panning
  during the retrace and the start address after it, so a picture taken at the retrace's start paired
  a new start address with an old panning: the screen jumped 4 pixels when scrolling began.
  `eng_picture` runs the game to that point (`eng_clock_picture_arm`, 1.3 ms after the frame end).

### Control flow

Phases 1-3 kept the original's model (the game runs its own main; the clock calls the host at each
display frame end). The plan was to turn the waits into per-frame state machines so a `step()` returns
every frame. Phase 4 does it with the game on a stack of its own instead (`engine/fiber.c`): `eng_frame()`
runs the game until its next display frame ends and returns, wherever the game is (setup, titles, stage
select, weapon menu, pause, death, boss end, ending, disk prompt, quit), and the converted C keeps its
loops. Save states start the C again at a few safe points; see "Phase 4" below.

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

Reference results come from the user's game files and stay local (hashes only). The plan was for the
call-by-call verifier to stop applying when an engine copy of the games dropped the `@lift` wrappers and
the register layer (Phase 4). P4.c kept one tree instead: the client builds `game/` without the wrappers
and registers, the rig builds the same files with them, so the verifier still checks every converted
routine call by call and the state trace is checked on top.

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
*Done*: see "Phase 3: the PC replaced by engine services" below.

**Phase 4: per-frame stepping; the register layer goes (verifier's end).** P4.a MM3 screens as state
machines. P4.b MM1 screens. P4.c drop wrappers and `*_regs`, `call_asm` → direct calls inside `CHARGED`
(cost table by function), split by file; *done as one tree*: the client builds `game/` without the
wrappers and the register layer, the rig builds the same files with them (no `engine/games/` copies;
see "P4.c: one source, two builds"). P4.d save states, rewind, instant restart. *Milestone:* state,
screen and speaker traces match `c-reference` on every script. *New:* save states, rewind, quick restart.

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
  edges where shots vanish. Each such test gets a per-game hook that takes the view's extension (0 in
  every other mode), found and converted one by one; until a stage's tests are all hooked, Wide falls
  back to Dimmed sides in that stage. Checks: with Wide off the state trace is unchanged; with Wide on, a
  set of wide scripts gets reference traces of its own. *Done*: see "Phase 5: widescreen Wide" below.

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
| `ega.c`: mode 0Dh and its tables, a tile (latched) and its mask, a view, the scroll, energy bars, the masked and unmasked blit, drawing a sprite (cut, shifted copy, mirrored), the loaders' shifted copy, tiles and bars straight on the screen | `vdrv_ega.c` | `video_ega.c` | `ShEga`: the screen state and the map (`ShAddr`), the masks' segment, the scene tap's page lookup, the tiles, row and mirror tables, a page's size, the rows in view (13/14), MM3's separately spent scroll, the original's instruction counts |
| `cga.c`: a tile and its mask, a view, the scroll, energy bars, tiles and bars straight on the screen (B800) | `vdrv_cga.c` | `video_cga_p1.c`, `video_cga_p2.c` | `ShCga`: the screen state and the map, the tiles' segment and offset, the row table, a page's size, the rows in view, the split scroll spend, a tile's instructions |
| `tandy.c`: a tile and its mask, a view, the scroll (with the masks), energy bars, tiles and bars straight on the screen (B800, four banks) | `vdrv_tandy.c` | `video_tandy.c` | `ShTandy`: the screen state and the map, the tiles' segment, the row table, whether the time is spent (MM3's Tandy routines spend none) and a tile's instructions |
| `shared.h` (`ShScreenMap`, `ShDrawn`, `ShTileFn`): the map sizes after the screen state, a drawn sprite's result, the tile callback | the drivers | the drivers | |
| `sh_sound_now` (`sound.c`): the sound playing (the context's) | `context.c` | `context.c` | `ShSound` |
| `state_regions_of`, `state_digest_of` (`game/digest.h`): the digest's regions from a table of parts | `digest.c` | `digest.c` | a `StatePart` table and its base (MM1 `SEG_LOADED`, MM3 `game_dseg`) |

Not shared, because the behaviour differs: the moves through the map (`mm1_obj_move_x/y` and
`obj_move_x/y`: MM3 has platforms, slides and other landing rules), the animated tiles (MM1 has a
start phase in the tile's bits, other bit meanings, and MM3's are timed), the joystick (one fixed loop
against four averaged reads), the timer install and restore (MM3 checks the old vector and starts with
another sound pointer), the slowdown delay (spent differently), and the register leftovers of every
wrapper. In the video drivers: showing a page (MM1 rotates three pages with its own retrace wait, MM3
flips two; MM1's CGA copies the page to the screen, MM3's by rows), the clears (colours, sizes and the
pages they touch differ), the loaders' formats (MM1 planar rows and tiles, MM3 a pixel a byte with
nibble swaps; only the shifted sprite copy is shared), the CGA and Tandy sprites (MM3 draws pictures
straight on the screen through its CGA blit and spends other counts at the right edge; MM1's unmasked
Tandy blit differs from MM3's), the menus and setup screens, `wide.c` (overlay names against stage
numbers) and the context's animation and limits (other animation tables, the map height from other
places). The shared drivers call the tiles and sprites through the game's own plain function (a
`ShTileFn` or blit callback the game passes), so `tools/c_calls.py`, which reads only the games'
files, sees the same calls. The wrappers, the plain functions' names and `tools/c_calls.py`'s view stay as they were.

Enhancements at a glance (all off by default, all view-only)
------------------------------------------------------------

| Enhancement | Phase | Notes |
|---|---|---|
| Screen filters, looks, brightness, display modes | done | |
| Volume per kind of sound | 1 | table by sound number |
| Custom music per screen and stage | 1-2 | user's own tracks, ini mapping, loop points, fades, ducking |
| Enhanced renderer (rebuilt from the scene, = Original at 1:1) | 2 (done) | see "Phase 2: video"; pictures and menus stay Original |
| Smooth (1-pixel) scrolling and sprites | 2 (done) | EGA/CGA move in 4-pixel steps |
| Widescreen, dimmed sides | 2 (done) | the map beyond the view; black past the map's edges |
| Look independent of the card | 2 (done) | EGA colours for a CGA run |
| High-refresh interpolation | 2 (done) | camera and sprites between the last two frames, matched by source object |
| Sharper sprites (per layer upscaling, replacement packs) | 2 (done) | Scale2x/3x or nearest per layer, 2-4x on the CPU; PNG packs by image hash, and a dump |
| More channels, instruments, envelopes, positional stereo | 2 (done) | the game's single voice stays in its state; see "Phase 2: sound" |
| Locked 60/70 Hz pacing | 3 | after the P0.d data |
| Save states, rewind, quick restart | 4 (done) | see "Phase 4" |
| Widescreen: Dimmed sides (scenery + culled sprites, original enemy range) | 2, 5 | view-only |
| Widescreen: Wide (enemy range widened to the wider view) | 5 (done) | changes play; labelled, off by default |
| HUD placement (Default, Edge) | 5 (done) | view only |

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
`engine/lift.c` since Phase 3, called from `lift_call` and `CHARGED`; NULL in the rig) and reads the game's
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

Phase 2: video (P2.a-P2.d, P2.g)
--------------------------------

**The tap.** `game/shared/vtap.h` has one read-only hook, `vtap_hook` (NULL in the rig; the
engine sets it in `eng_start`). The plain functions of the drivers (MM1 `vdrv_ega.c`,
`vdrv_cga.c`; MM3 `video_ega.c`, `video_cga_p1.c`, `video_cga_p2.c`, `cga_setup.c`) and the
shared sprite queue (`sprites.c`) report what they do by its meaning:

| Event | When | What |
|---|---|---|
| `VT_MODE`, `VT_PALETTE` | a driver's init | the geometry (tile columns and rows, bytes a row, a tile column, a tile row, a page; the lines shown: MM1 192, MM3 200), the card; EGA's 16 attribute values |
| `VT_TILE_PIX`, `VT_TILE_MASK` | a tile and its mask loaded | 256 pixels of 0-15, decoded from the file's planes or the load buffer before the driver packs them; the mask as 16 rows of 16 bits |
| `VT_SPRITE_PIX` | sprite images loaded | each image decoded to indexed pixels (or clear) **before** the driver converts it in place (MM1 5-byte units, MM3 9-byte groups), keyed by segment:offset of its rows |
| `VT_TILE` | a tile drawn into a page | the page and the byte offset; with its mask |
| `VT_COPY` | the scroll's page copy | from, to, a tile column / row over; masks too |
| `VT_SPRITE`, `VT_BAR` | drawn on a page | the image key, page x, y (4-pixel steps), rows from skip, mirrored, behind the masks; the map x; a bar's units and colour |
| `VT_CULLED` | the queue leaves a sprite out at the side | the image, its map x, y; the source object and its position |
| `VT_SOURCE` | the queue's flush, before each entry is drawn | the object that queued the entry (its address, from the wrappers `mm1_sprite_queue` and MM3's `sprite_queue`) and its map x, y then |
| `VT_SHOW`, `VT_PAN`, `VT_ROWS` | the page shown | EGA: the start address (page, x, y) and the camera, then the panning at the next retrace; CGA copies the page to B800 line by line (`VT_ROWS` after each line) |
| `VT_FOREIGN` | anything else | pictures, the setup screen, text and the weapon menu drawn on the screen, a cleared page: the page (or the screen) is unknown |

Each tap is made right after the memory it describes is written, so a display frame that ends
between two writes sees the scene as the screen does (the scroll copy's tap comes before the
mask copy's time is spent; the bar's panning is a separate event because a frame can end between
the start address and the panning). The decoders read memory directly, never through the video
devices (an `M8` of A000 would load the EGA latches). The game, its timing and the verifier are
untouched: the hook only reads, and `tools/c_calls.py`'s output is unchanged. The client sets
the hook whatever the settings, so the scene is ready when the Renderer is switched on mid-game.

**The scene** (`engine/scene.c`) keeps each page as a grid of tiles (the tile drawn last in each
cell, and the tile whose mask the page's mask copy holds), with the sprites, bars and late tiles
drawn on it in order. A copy moves the grid a tile; cells the copy cannot describe (the edge,
cells with sprites on them) are unknown until a tile is drawn there. A tile drawn over a sprite
is kept in the order drawn. When a page is shown its state is the frame on the screen (CGA: the
lines copied so far, the rest from the frame before). A frame is rebuilt only when every cell it
needs is known, every sprite image is known and nothing has drawn on the shown page since
(EGA); otherwise the Original picture is shown, frame by frame.

**Self-check** (`--selfcheck`, `--selfcheck-dump prefix`): every display frame, the frame rebuilt
at 1:1 (320 across, 4-pixel steps, the card's colours) is compared with the Original path's RGB
over the lines the game shows (MM1 192: the device model shows the 8 lines below from the next
page's memory, which the original's CRTC setting hides; MM3 200). Result: **0 mismatched frames
on all 99 scripts** (table below). Faults it found and that were fixed: the panning a frame
late; a scroll copy into the shown page in MM1's death frame with the tap after the mask copy's
time; MM3 redraws overflowing the overlay list.

What falls back to Original, and why:

- Pictures (the titles, the stage select, the "got weapon" and game over pictures, Wily's castle,
  the endings), the setup screens and the joystick calibration: loaded a row at a time as
  pixels, not tiles.
- The weapon menu and the PAUSE and "Exit to DOS?" messages: tiles, bars and sprites drawn
  straight on the screen.
- The first frames of a stage while its view is drawn, and a page after anything foreign was
  drawn on it, until each cell has had a tile again.
- The Tandy drivers of both games: never used by the games as shipped (the setup screens'
  Tandy choice runs the CGA driver; `mm1_p1_tandy` patches the start-up call, which only the rig
  does), so not tapped.
- Five MM3 scripts (`mm3_loop_ending`, `mm3_loop_exit_select`, `mm3_loop_joystick`,
  `mm3_loop_wily`, `mm3_p1_joystick`) rely on pokes, which only the rig applies: in the client
  they stay on a picture, so 0 frames are rebuilt.

**View options** (`EngSceneView`, platform settings "Enhanced video...", `[video]`; all off by
default and view-only):

- Renderer Enhanced: the rebuilt picture where it can be, else Original.
- Smooth scrolling: the page drawn from the camera's own x (`VT_SHOW`'s map x), sprites at their
  map x; the energy bars stay where the game draws them.
- Widescreen, dimmed sides: 16:9 (53 pixels a side at 4:3, 17 with square pixels). The map
  beyond the page comes from `GameModule.video` (`map_tile`: the map from the view's top left,
  animated tiles at their frame as the counters give it, read only; game/mm1/context.c,
  game/mm3/context.c); `view_limits` gives the map's extent, beyond which the sides are black
  (both games' cameras stop at the map's edges: MM1 `x_max`, `y_max`; MM3 the map's size).
  Sprites the queue left out at the sides (`VT_CULLED`) are drawn there. The game is unchanged:
  it plays as on its 320-pixel screen (what it does not update off the view stays so).
- Colors: EGA's colours for a game run on the CGA driver (tiles and sprites are decoded in 16
  colours before the CGA drivers pack them to 4).

- Interpolation, Upscale, Replacement packs: below ("Phase 2: video extras").

Not done (follow-ups): Tandy.

Checks: `--wav` and `--shot` byte-identical to a client built from `7c1dec1` on all 99 scripts
with default settings; with every view option on (Enhanced, smooth, widescreen, EGA colours) the
state trace (`--state`) equals the default run's on all 99; `tools/reference.py check` 0 of 99
differ; `tools/c_calls.py` unchanged; `tools/check_views.py`, `tools/build.py` match; `rig -v`
spot checks of both games pass; `make -C rig`, `make -C platform` and the CMake build without
warnings.

### Phase 2: video extras (interpolation, upscaling, packs)

All three are view options of the Enhanced picture (`EngSceneView`; settings "Enhanced
video...", `[video]`), off by default; with them off the 1:1 path (`draw()`) runs as before.
With any of them on the scene is drawn by a second path, `hd_draw()` in `engine/scene.c`, straight
to RGB at n output pixels a pixel; at n = 1 with nothing between frames it gives exactly
`draw()`'s picture (`--selfcheck-hd` runs the self-check through it: 0 mismatched frames on all
99 scripts, the same counts as `--selfcheck`).

- **The source of each sprite** (a read-only tap addition): the two queue wrappers name the
  object they queue a sprite for (`vtap_source`, its address); the shared queue keeps it with
  the entry and the flush reports it before the entry is drawn (`VT_SOURCE`), so each sprite
  overlay knows its object and the object's map position. Only C variables of the tap change;
  nothing of the game's memory or time, `tools/c_calls.py`'s output is unchanged.
- **High-refresh interpolation** (`interpolate = 1`, `refresh` to override the rate SDL
  reports). `eng_scene_latch()` at each display frame keeps the frame shown before the one shown
  now (if no new frame was shown, both are this one: nothing moves). `EngSceneView.behind` (0
  now, toward 1 the frame before) draws the camera and each sprite between the two: the camera
  from both frames' map position (`VT_SHOW`'s camera, or the page and panning without Smooth),
  each sprite moved back by its object's move (the k-th sprite of an object matched to the k-th
  of the same object in the frame before, so animation frames' offsets do not wobble). Snaps
  (drawn as now): a camera move over 32 pixels, a redraw, a mode change or anything foreign
  drawn between the frames, CGA's line-by-line copies, an object over 24 pixels away, a sprite
  from another image segment in that slot, a sprite with no match (appeared); a sprite gone is
  not drawn. Energy bars stay where they are. The platform (`interpolate()` in
  `platform/main.c`) draws k - 1 pictures between frames (k = refresh / 60, rounded, at most
  8), each shown at the next vsync (or at its time without vsync), then the frame itself: the
  game's own pacing and the 60 Hz frame loop are unchanged, the picture is a frame behind.
  `--subframes n` draws them without waiting (tests), `--shot-sub k` shots the k-th.
- **Upscale** (`upscale` 2-4; `upscale_sprites`, `upscale_tiles`: `scalenx` or `nearest`):
  `engine/upscale.c` scales colour numbers (Scale2x, Scale3x; 4x is Scale2x twice; or nearest),
  so the picture keeps the card's colours and the scaling is per layer: the view's tiles as one
  image with a 2-pixel margin (so tiles join without seams; the scroll's fraction is a shift of
  whole output pixels), each sprite image on its own with clear pixels as a colour of their own
  (cached by image, scale and filter), each late tile on its own; the masks nearest. Sprites
  then go on as at 1:1 (in the order drawn, behind the masks), at positions in output pixels
  (n times finer steps for Smooth scrolling and interpolation). The platform shows the bigger
  picture as it is (`scr_picture_scaled`: OpenGL, OpenGL ES 2 and SDL_Renderer alike; the
  screen filters get the bigger picture).
- **Replacement packs** (`packs = 1`, `pack_dump = 1`, `packs_folder`): `engine/packs.c`. Each
  image's hash is FNV-1a (64 bits) over its size and colour numbers, made when it is decoded
  (`VT_TILE_PIX`, `VT_SPRITE_PIX`); `<folder>/<game>/<hash>.png` (stb_image, RGBA, any size,
  alpha < 128 clear) replaces it wherever it is drawn: tiles of the view, late tiles, sprites
  (mirrored as the sprite is), at the place the scaled image would take. Looked up once per
  image (a missing file is remembered). The dump writes each image drawn, once, as
  `dump/<hash>.png` at 1:1 in the colours shown (stb_image_write) and lists it in
  `dump/index.txt`. `packs/` is in `.gitignore`: dumps come from the user's game files.

Checks (all 99 scripts, on the merge with Phase 3): with default settings `--shot`, `--wav` and
`--state` byte-identical to a client built from `7ee1eab`; Enhanced, and Enhanced with Smooth,
widescreen and EGA colours, `--shot`/`--wav`/`--state` identical to that client too (297 runs);
`--selfcheck` and `--selfcheck-hd` 0 mismatched frames (246323 frames, 98305 rebuilt); with every
view option on (Enhanced, Smooth, widescreen, EGA colours, Interpolation with `--subframes 3`,
Upscale 3, packs and the dump) the state trace equals the default run's on all 99;
`tools/reference.py check` 0 of 99 differ; `tools/c_calls.py` unchanged; `make -C rig`,
`make -C platform` and CMake without warnings. OpenGL under Xvfb (Mesa) and the SDL_Renderer
fallback both show the options (the scaled picture, the frames between, the replaced images);
the shaders are untouched, so GLES 2 only sees a bigger texture. At 3x with widescreen the
scaled path costs about 1.6 ms a picture on one core here.

Self-check, every display frame of each script (`--selfcheck`, default settings):

| Script | Frames | Enhanced | Original (fallback) | Mismatched |
|---|---|---|---|---|
| `mm1_cga` | 2575 | 487 | 2088 | 0 |
| `mm1_ega` | 2560 | 651 | 1909 | 0 |
| `mm1_loop_ending` | 2160 | 1685 | 475 | 0 |
| `mm1_loop_exit` | 1310 | 835 | 475 | 0 |
| `mm1_loop_exit_select` | 920 | 446 | 474 | 0 |
| `mm1_loop_gameover_c` | 1360 | 885 | 475 | 0 |
| `mm1_loop_gameover_s` | 1560 | 1086 | 474 | 0 |
| `mm1_loop_select_dyna` | 1360 | 885 | 475 | 0 |
| `mm1_loop_select_sonic` | 1360 | 885 | 475 | 0 |
| `mm1_loop_select_volt` | 1360 | 885 | 475 | 0 |
| `mm1_loop_setup_cga` | 1168 | 487 | 681 | 0 |
| `mm1_loop_setup_ega` | 1218 | 786 | 432 | 0 |
| `mm1_loop_setup_esc` | 0 | 0 | 0 | 0 |
| `mm1_loop_setup_tandy` | 1194 | 487 | 707 | 0 |
| `mm1_loop_setup_vga` | 1430 | 650 | 780 | 0 |
| `mm1_loop_weapon_menu` | 1740 | 698 | 1042 | 0 |
| `mm1_ovl_dyna` | 4830 | 861 | 3969 | 0 |
| `mm1_ovl_sonic` | 5430 | 1795 | 3635 | 0 |
| `mm1_ovl_volt` | 4830 | 2187 | 2643 | 0 |
| `mm1_ovl_wily` | 6830 | 1974 | 4856 | 0 |
| `mm1_p1_menu_cga` | 1475 | 663 | 812 | 0 |
| `mm1_p1_menu_ega` | 1460 | 668 | 792 | 0 |
| `mm1_p1_menu_tandy` | 1430 | 663 | 767 | 0 |
| `mm1_p1_tandy` | 2530 | 487 | 2043 | 0 |
| `mm1_p2_blocks` | 2110 | 1636 | 474 | 0 |
| `mm1_p2_boss` | 2260 | 1785 | 475 | 0 |
| `mm1_p2_death` | 1660 | 1186 | 474 | 0 |
| `mm1_p2_drop` | 1260 | 786 | 474 | 0 |
| `mm1_p2_dyna` | 1260 | 786 | 474 | 0 |
| `mm1_p2_sonic` | 1260 | 786 | 474 | 0 |
| `mm1_p2_volt` | 1260 | 786 | 474 | 0 |
| `mm1_tandy` | 2530 | 487 | 2043 | 0 |
| `mm1_vga` | 2545 | 651 | 1894 | 0 |
| `mm3_bitman` | 3192 | 1721 | 1471 | 0 |
| `mm3_cga` | 2992 | 1527 | 1465 | 0 |
| `mm3_gap_cga_weapons` | 3592 | 1967 | 1625 | 0 |
| `mm3_loop_ending` | 3092 | 0 | 3092 | 0 |
| `mm3_loop_exit_select` | 1592 | 0 | 1592 | 0 |
| `mm3_loop_exit_setup` | 0 | 0 | 0 | 0 |
| `mm3_loop_fatal` | 2092 | 621 | 1471 | 0 |
| `mm3_loop_gameover` | 4692 | 1721 | 2971 | 0 |
| `mm3_loop_got_weapon` | 3792 | 2321 | 1471 | 0 |
| `mm3_loop_joystick` | 2702 | 0 | 2702 | 0 |
| `mm3_loop_quit` | 2692 | 1221 | 1471 | 0 |
| `mm3_loop_select` | 2692 | 1169 | 1523 | 0 |
| `mm3_loop_setup` | 2492 | 1119 | 1373 | 0 |
| `mm3_loop_weapons` | 3542 | 1121 | 2421 | 0 |
| `mm3_loop_wily` | 4392 | 0 | 4392 | 0 |
| `mm3_p1_cga_options` | 4492 | 993 | 3499 | 0 |
| `mm3_p1_death` | 3992 | 1219 | 2773 | 0 |
| `mm3_p1_joystick` | 1102 | 0 | 1102 | 0 |
| `mm3_p1_menus` | 3292 | 1621 | 1671 | 0 |
| `mm3_p1_options` | 3162 | 1701 | 1461 | 0 |
| `mm3_p1_tandy` | 4492 | 1005 | 3487 | 0 |
| `mm3_p2_boss_door` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_a` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_a_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_b` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_b_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_c` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_c_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_d` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_jumper_d_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_rain` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_rain_hurt` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_rain_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_runner` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_runner_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_sprayer` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_sprayer_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_twin` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_boss_twin_kill` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_enemies` | 2790 | 1319 | 1471 | 0 |
| `mm3_p2_exit_door` | 2692 | 1221 | 1471 | 0 |
| `mm3_p2_objects` | 3082 | 1611 | 1471 | 0 |
| `mm3_p3_dropping_boss` | 2692 | 1221 | 1471 | 0 |
| `mm3_p3_gameover` | 2392 | 921 | 1471 | 0 |
| `mm3_p3_lobbing_boss` | 2692 | 1221 | 1471 | 0 |
| `mm3_p3_turret_homing` | 2892 | 1291 | 1601 | 0 |
| `mm3_p4_bossend` | 1792 | 321 | 1471 | 0 |
| `mm3_p4_death` | 2092 | 621 | 1471 | 0 |
| `mm3_p4_hurt` | 1994 | 523 | 1471 | 0 |
| `mm3_p4_ladder` | 1992 | 521 | 1471 | 0 |
| `mm3_p4_scroll` | 1892 | 421 | 1471 | 0 |
| `mm3_p4_slide` | 1900 | 429 | 1471 | 0 |
| `mm3_p4_weapon1` | 1992 | 521 | 1471 | 0 |
| `mm3_p4_weapon2` | 1992 | 521 | 1471 | 0 |
| `mm3_p4_weapon3` | 1992 | 521 | 1471 | 0 |
| `mm3_p4_weapon4` | 1992 | 521 | 1471 | 0 |
| `mm3_p4_weapon5` | 1992 | 521 | 1471 | 0 |
| `mm3_p4_weapon6` | 1992 | 521 | 1471 | 0 |
| `mm3_p4_wilypart` | 1792 | 321 | 1471 | 0 |
| `mm3_stage1` | 2992 | 1521 | 1471 | 0 |
| `mm3_stage2` | 2992 | 1473 | 1519 | 0 |
| `mm3_stage3` | 2992 | 1459 | 1533 | 0 |
| `mm3_stage4` | 2992 | 1429 | 1563 | 0 |
| `mm3_stage5` | 2992 | 1391 | 1601 | 0 |
| `mm3_stage6` | 2992 | 1368 | 1624 | 0 |
| `mm3_tandy` | 2962 | 1526 | 1436 | 0 |
| all 99 | 246323 | 98305 | 148018 | 0 |

Phase 3: the PC replaced by engine services
-------------------------------------------

The test rig's PC (`rig/pc.c`, `machine.c`, `nocpu.c`, `lift.c`, `exepack.c`) is now the engine's
machine, one implementation that the client and the rig both link; the client links no `rig/`
file (only the generated tables, `game/<game>/lifted.c`, come from the build), and the rig links
`engine/`'s machine plus its interpreter and checker.

| Package | Files | What |
|---|---|---|
| P3.a | `engine/clock.c`, `engine/machine.h`, `engine/cpu.c` | the virtual clock: time (`eng_icount`, out of `cpu`), the PIT with the speaker's gate, the PIC, the retrace, `eng_clock_service` (the old `pc_service`, line for line), the run loops; the machine's state in one struct (`EngMachine`) for snapshots |
| P3.b | `engine/image.c`, `engine/exepack.c`, `engine/dos.c`, `engine/files.c` | power on, the EXE loader and EXEPACK unpacking, DOS's memory blocks and snapshots in the image; the BIOS and DOS services (ROM stubs, int 21h, 16h, 1Ah, the IRQ handlers); the open files by handle |
| P3.c | `engine/display/display.c`, `engine/ports.c` | the EGA/CGA/Tandy/text device models and the video BIOS; the I/O ports, each to its model; keyboard and joystick. `inb`/`outb` go straight to them |
| P3.d | `engine/cpu.h`, `engine/lift.c`, `rig/verify.c` | `cpu` is registers and flags only (the memory bus goes to the display directly, no hooks); the dispatch of converted routines (`call_asm`, `spend`, `idle`, `CHARGED`) is `engine/lift.c`, the rig's checks (`-v`, `RIG_COV`, `RIG_ASM`, `RIG_MEASURE`, `RIG_WRITERS`, `RIG_TIMECHECK`) are `rig/verify.c` through a `LiftChecker`; the interpreter is `eng_interpreter` (the rig sets it; NULL in the client, where `eng_step` stops at original code) |

Kept as it was: the 1 MB address space with the program at DOS's load segment (the images'
segments are the reference's, so the state digest, `V8`/`V16`, `GAME_VIEW` and the scripts' pokes
are unchanged); the cost tables and every place time is charged; the order of the service's work
(timer, key, interrupt, frame end).

Checks, after each package: the client's `--shot`, `--wav` and `--state` against a client built
from `7ee1eab`, byte for byte, on all 99 scripts; `--selfcheck` the same on all 99 (98305 Enhanced
of 246323 frames, 0 mismatches) and `--seq-check` (21201 events, 0 mismatches); `tools/reference.py
check` 0 of 99 differ (rig screen hashes, state and speaker traces). At the end: `rig -v` with
every call checked (`-n 10000000`) 0 differ on 12 scripts (`mm1_ega`, `mm1_cga`, `mm1_tandy`, the
four `mm1_ovl_*`, `mm3_stage1`, `mm3_cga`, `mm3_tandy`, `mm3_p2_boss_rain`, `mm3_p4_weapon3`; the
same numbers of checks as the `7ee1eab` rig); `RIG_UNPACK_CHECK` 0 differences for both EXEs;
`RIG_ASM` 0 original instructions; `tools/c_calls.py` unchanged; `tools/check_views.py`
and `tools/build.py` pass; no warnings in `make -C rig`, `make -C platform` and CMake; the Android APK
builds (Gradle, three ABIs).

Left for Phase 4: the game still owns its loop (`run`) and the clock calls the host from inside it,
so there is no `step()`, no save states; the register layer (`*_regs`, `call_asm`, interrupt
vectors through the ROM stubs) stays because the verifier needs it.

Phase 4: per-frame stepping and save states
-------------------------------------------

Done: P4.a and P4.b (stepping, for both games' screens), P4.d (save states, rewind, quick restart),
P4.c (the client's game code is plain C without the register layer; see the next section).

### Stepping: the game on its own stack

The two ways the plan allowed: (a) every wait in the games turned into a state machine that
returns each frame, or (b) the game's C on a stack of its own that hands control back at each
frame. **(b) was chosen**, with a little of (a) where save states need it:

- The waits are everywhere and deep: `idle()` and `spend()` loops in the setup, the titles, the
  stage select, the weapon menu, the pause, the death, the boss's end, the ending, MM1's overlays
  and the loaders; a display frame can end inside any of them (and inside a timed routine). As
  state machines, every one of them and every caller up to the main would have to be split at
  each wait, a large rewrite of code the verifier checks call by call, before P4.c removes the
  verifier's reason to keep it as it is. With (b) not a line of the game's logic changes, the rig
  runs the same source, and every screen steps.
- `engine/fiber.c` has two backends: Windows fibers (MSVC and MinGW), and elsewhere (Linux, macOS,
  Android) a second thread with a strict hand-off (mutex and condition
  variable: only one side ever runs, so they share the engine with no locking). The cost is two
  thread switches per display frame, unmeasurable next to a frame's work. A 16 MB stack (the
  converted C nests deeply).
- `eng_frame()`: resumes the game; the clock's frame callback (`eng_display_frame`) yields at
  the end of each display frame. A DOS exit `longjmp`s to the run's base on its own stack
  (`lift_on_exit`); `eng_stop()` unwinds a run that is waiting (it is resumed with an abort flag
  and `longjmp`s out). The platform's loop is `while (eng_frame()) { show, sound, input }`; the
  `EngineHost` callback is gone.

What a snapshot needs to start again is where (b) needs (a): a C call chain cannot be copied, so
a run is started again only where its chain is known, at **safe points** (`game/resume.h`): the
play loop's frame, the weapon menu, the pause (MM3: also the paused wait) and the stage select, in
both games. The game's main is called with `game_resume.point` set and each function on the chain
jumps (`goto`) to where it was; locals that live across frames became file statics in the game's
`saved` list (MM1's `played`); `CHARGED_AT` lets a resume enter a `CHARGED` call without charging
it twice. In the rig nothing listens and nothing changes (`tools/c_calls.py` gives the same output).

### Save states

A state is the game between two display frames, exactly: the run after a load is the run after the
save, frame for frame (`engine/state.c`).

- At the first safe point of each display frame the engine copies the machine (`EngMachine`: the
  1 MB, registers, clock, PIT/PIC, video card, DOS blocks...), the engine's and the games' C
  state (`GameVar` lists: the clock's, `lift`'s overlay, the engine's, MM3's LZW and CGA statics,
  MM1's main and overlay name, the context hooks) and the open files (name, mode, position), and
  logs the input given from then on (key and joystick, with their display frame). At the EXE's
  entry too.
- A state = that snapshot + the input since + the display frame + what is only seen and heard:
  the audio state (speaker, effects, sequencer, voices, mixer, music position) and the Enhanced
  scene (pages, sprites, tiles, the tap's variables), serialized.
- Loading: drop the run (unwound, no code of it runs), put the snapshot back, start the game's
  main at the safe point, run it to the saved display frame with the logged input and the view
  taps off (no sound, no scene, no music, no logs; the state trace counts its frames without
  writing), then put the sound and the scene back. In play that replays less than a frame; on a
  screen with no safe point (setup, titles, death, the ending) it is the time since the last one.
- File: a header (magic `MMDUOST\x1a`, version, game id, the EXE's size and FNV-1a hash,
  `sizeof(EngMachine)`, the frame, the raw and packed sizes), then the state run-length packed
  (170-520 KB). Another game, another EXE or another build's machine layout is refused, with a
  message. Slots: `saves/<game>-<slot>.state` next to the ini.
- Quick restart: the games call `game_event(GAME_EV_STAGE)` when a stage starts; the state at the
  next safe point (its first frame) is kept, F3 loads it.
- Rewind (off by default: `[states] rewind = 1` or the Save states page): a state every 6 display frames into a ring (default 30 seconds, 361 states); the newest is
  kept whole, the older ones as the run-length packed XOR against the next newer one. 18-41 MB for
  30 seconds; about 1 ms per state taken (a load is the same work plus at most a frame's replay).
  Backspace held goes back a state every other frame.
- Controls: F5 save, F7 load, F6/F8 slot, F3 restart, Backspace rewind; gamepad right stick click
  save, left stick click load, left shoulder rewind (only when those buttons are not bound to a
  control); the settings menu's Save states page (also for touch). After a load the keys the game
  holds but the player no longer does are let go.
- Tests: `--save-at F file`, `--load file`, and script lines `<frame> host save|load|restart|back`.

### Checks

- Defaults unchanged: `--shot`, `--wav` and `--state` byte-identical to a client built from
  `1084c58` on all 99 scripts; `--selfcheck` the same (98305 Enhanced of 246323, 0 mismatches),
  `--seq-check` the same (21201 events, 0 mismatches); `tools/reference.py check` 0 of 99
  differ; the rig's `-v -n 10000000` 0 differ on 15 scripts (`mm1_ovl_dyna`, `mm1_ovl_wily`,
  `mm1_cga`, `mm1_tandy`, `mm1_p2_death`, `mm1_loop_weapon_menu`, `mm1_loop_exit`,
  `mm3_p2_boss_rain`, `mm3_cga`, `mm3_tandy`, `mm3_p1_death`, `mm3_loop_weapons`,
  `mm3_p4_weapon3`, `mm3_stage1`, `mm3_p1_menus`); `tools/c_calls.py` unchanged;
  `tools/check_views.py` and `tools/build.py` pass; no warnings in `make -C rig`, `make -C
  platform` and CMake; the Android APK builds.
- The save-state gate: on all 99 scripts, a state saved at three display frames (35%, 70% and 93%
  of the run: on the setup, title and select screens, in stages, in boss fights, in MM1's overlays,
  in CGA and Tandy) and loaded gives the same state trace from that frame on, the same last
  picture and the same sound (the WAV's tail) as the run that was not interrupted; saving changes
  nothing in the run it is taken from. 297 saves: all match, but for the two scripts that leave
  the game on its setup screen (Esc) before 35% of the run (no game to save; checked instead at
  frames 20-60, before they leave). The same on 15 scripts of both games and all cards with the
  Enhanced picture (smooth, widescreen) and Enhanced sound (4 channels, instruments, positional,
  reverb) on (45 saves), and inside the weapon menu and the pause (F9) of both games.

Left: states smaller
than the machine's 1 MB (a rewind ring of deltas is already small).

### P4.c: one source, two builds

The plan moved the games to `engine/games/mm1|mm3`, plain C without the register layer, and kept
`game/` as the verified reference. That would have left two copies of ~26k lines of game code:
every later fix twice, and the copy the client runs would be the one the verifier no longer checks.
**P4.c kept one tree instead.** The same `game/` files build twice:

- the **rig** (`GAME_LIFT`, `rig/Makefile`): the `@lift` wrappers, `call_asm`/`call_far`, the
  register leftovers (`*_regs`) and the driver and overlay calls through the game's tables, exactly
  as before, so `rig -v` still checks every converted routine call by call against the original;
- the **client** (`platform/`, CMake, Android): none of that. A game's header says `GAME_PLAIN`, and
  there the register names do not exist outside `#if GAME_LIFT` (a compile error), so plain C can
  only call plain C. The client's table of converted routines (`lifted.c`) keeps every record (the
  costs) but functions only for the entries the machine enters by address (MM1's keyboard and timer
  interrupts and its start; MM3's four).

Timing stays exact because every call the rig makes through the machine is, in the client, the plain
function inside `CHARGED(routine, call)` or `CHARGED_BY(record, call)`: it charges the routine's
`costs.txt` entry before and after, as the hook did, and services the PIC/PIT afterwards as
`call_asm` did. `VIA(rig_call, routine, plain_call)` writes both sides in one place. The video
drivers are `Mm1VideoDriver`/`Mm3VideoDriver` structs of plain functions, called with `DRV(slot, op)`
charged by the routine the game's driver table has at that slot (EGA, CGA, Tandy: the same costs as
the original's `call [drv_x]`). Register leftovers that plain code read became results: return values,
out-params and small structs (`Mm1Touched`, `Mm1Transition`, `mm1_wait_for_space()`'s buttons, a DOS
open's handle).

What stays register code in the client, in files marked `GAME_MACHINE` (registers in both builds):
the machine's interface (interrupt handlers, the programs' entry and exit, DOS and BIOS calls in
`game/shared/machine.c`, MM3's disk errors and system routines).

MM1's five overlays came last (their entries get what the last enemy left in the registers, and
some of it reaches memory or a decision). They are plain C now in the client: each routine is a
function with parameters and results, and each overlay file ends with the routines the game and
the overlay reach by offset, typed (`.start`, `.can_break`, `.touch`, `.enemies`, `.event`, `.end`,
`.restart`): the five entries call the loaded overlay's function directly and `ovl_run_event`,
`ovl_run_end`, `ovl_run_restart` run the ones its variables point at, each charged by its record.
What carries between routines is named state: an event's answer (`Mm1Transition`, which the event's
end can change), the entries' answers (`OvlStart`, `Mm1Touched`, `OvlFrame`: the boss's place), and
`OvlLeft`, what the original has in ah and bx as the enemies' frame goes on, which reaches the boss's
place at SECUR's and Wily's end and the kind DYNA's rocks and jets collide as (kept from the game
routines' plain results, `game/mm1/leftovers.c`). The `@lift` wrappers and every other leftover
(`REGS` lines, the `*_regs` of `leftovers.c`) are the rig's alone (`#if GAME_LIFT`), so the rig still
checks the five entries call by call. docs/CONVERTING.md, "MM1's overlays", has the details.
Checks (against a client built from `2996192`, the commit before): `--shot`, `--wav` and `--state`
byte-identical on all 99 scripts, default and with the Enhanced picture and sound; `--selfcheck` 0
mismatches (98305 enhanced frames of 246323); `--seq-check` 0 on 99; Wide 0 of 12 differ; the
save-state gate on 17 MM1 scripts (all `mm1_ovl_*` and `mm1_p2_*`, the four cards, the ending) all
51 saves match; `tools/reference.py check` 0 of 99; `rig -v -n 10000000` 0 differ on all 33 MM1
scripts; `RIG_ASM` 0 original instructions on all 33; `tools/c_calls.py` unchanged for both games
(rig and `--client`); `check_views.py`, `build.py` pass; no warnings (make, CMake, the APK).

Checks (against a client built from `2a7019b`, the commit before P4.c): `--shot`, `--wav` and
`--state` byte-identical on all 99 scripts in the default settings and with the Enhanced picture
and sound; `--selfcheck` 0 mismatches (98305 enhanced frames of 246323); `--seq-check` 0
mismatches on 99; Wide (`tools/wide.py check` against that client's traces) 0 of 12 differ; the
save-state gate on 24 scripts of both games and all cards (72 saves) all match;
`tools/reference.py check` 0 of 99 differ; `rig -v` with every call checked 0 differ on 22 MM1
scripts (all four `mm1_ovl_*`, EGA, CGA, Tandy, VGA, death, boss, weapon menu, pause, ending,
game over) and 18 MM3 scripts (CGA, Tandy, death, boss, weapons, pause and menus, Wily, ending);
`RIG_ASM` 0 original instructions; `tools/c_calls.py` unchanged for both games, in the rig's build
and in the client's (`--client`); `tools/check_views.py` and `tools/build.py` pass; no warnings in
`make -C rig`, `make -C platform` and CMake; the Android APK builds; an ASan+UBSan client on 21
scripts finds nothing (the MM3 RNG's signed multiply and an MM1 EGA left shift of a negative value
fixed).

Phase 5: widescreen Wide
------------------------

Widescreen has three settings (`widescreen = 0, 1, 2`; the settings' Enhanced video page): Off,
Dimmed sides (view only, Phase 2) and **Wide** ("Wide (changes play)"), which makes the play area
as wide as the picture: 53 pixels more each side at 4:3, 17 with square pixels (the sides the
picture adds for 16:9). Wide needs the Enhanced renderer; with the Original picture the play stays
the original's. HUD: Default (the energy bars at their 4:3 place) or Edge (at the picture's edge
on their side), view only (`hud`, `EngSceneView.hud_edge`).

### The hook

- `game_view_extra` (`game/shared/view.h`): the pixels the view reaches beyond the original's on
  each side; 0 is the original, and in the rig, which never sets it. The engine takes the
  platform's value (`eng_set_view_extra`) at the game's next safe point (`engine/state.c`
  `safe_point`), so it changes only between frames of play and a snapshot holds the value its
  frame plays with.
- Each game's tests take it through its own function, `mm3_view_extra()` and `mm1_view_extra()`
  (`game/<game>/wide.c`): `game_view_extra`, or 0 where Wide falls back (the stage's flag in the
  table there is 0, or a boss room). Every test computes exactly the original's result with 0:
  the @lift wrappers and the verifier see no difference, `tools/c_calls.py` neither (the hook
  functions are not converted routines and charge no time).
- The renderer asks the game what its tests take now (`EngVideoOps.view_extra`, read only): with
  Wide and a value over 0 the sides are drawn undimmed; where Wide falls back they are dimmed as
  Dimmed sides.

### What decides by the view

**MM3 runs every present object every frame**, wherever it is (`objects_frame`): there is no spawn
window, nothing wakes by the view (all objects are made when the level loads, `objects_from_kinds`
and `placed_from_file`, and each handler sets itself up the first frame). What the view decides
is "on the screen", and that is the sprite queue's answer (`spr_queue`'s cf). **MM1's enemies come
when the player touches a door tile** (the overlays' events, which place them at places of the
map), not by the view; what the view decides is again the queue's answer, plus three distances from
the player that are the screen's half. So the tests are:

| Test | Decides | Hooked |
|---|---|---|
| `game/shared/sprites.c` `sh_sprite_queue` (both games): the left and right clip | on the screen (queued) or not, for every sprite: the answer below | yes (`ShSpriteQueue.view_extra`): wider each side; a sprite in the wider view only is "queued" for the game but takes no entry (the driver draws the original's page), and the Enhanced picture draws it from the tap (`VT_CULLED`, with its mask) |
| MM3 `player_weapons.c` `shot_frame` | the player's shot gone off the screen | yes (the queue) |
| MM3 `enemy_shots.c` `straight_frame`, `mine_frame`, `homing_frame`, `ricochet_frame`, `bouncer_frame`, `lob_frame` | the enemies' shots gone off the screen | yes (the queue) |
| MM3 `enemies.c` `falling_block_frame`, `bouncing_block_frame` | a block's thud heard only on the screen | yes (the queue) |
| MM3 `stage_flow.c` `dying_frame` | the player's burst runs until it is off the screen | yes (the queue) |
| MM3 `robot_masters.c` `outside_view` | a boss winds up an attack far enough off the view's middle | no: bosses only; boss rooms fall back |
| MM3 `stage_flow.c` `camera_centre`, the scroll (`player_move.c`) | the camera follows the player | not a test of the edges: the camera is the original's |
| MM3 `platform_contact.c` `objects_frame`, `level_files.c` `objects_from_kinds`, `placed_from_file` | which objects run | not by the view: every present object, every frame |
| MM1 `weapons.c` `buster_frame`, `sonic_frame` | the player's shots gone off the screen | yes (the queue) |
| MM1 `weapons.c` `far_from_player` | a Sonic shot off the screen gone if over 140h across from the player | yes: 140h + the extension |
| MM1 `overlay_enemies.c` `ovl_vents` (DYNA, WILEY) | the vents' shots gone off the screen; a vent's throw heard on it | yes (the queue) |
| MM1 `overlay_enemies.c` `carrier_flies` (DYNA, WILEY) | the carrier gone A0h past the player (the screen's half) | yes: A0h + the extension |
| MM1 `overlay_enemies.c` `voltman_shots` (VOLT, WILEY) | Voltman's shots gone off the screen | yes (the queue); in boss rooms, which fall back |
| MM1 `overlay_sonic.c` `sonic_spawners_frame` | the spawners' things gone off the screen, their sound when they show | yes (the queue) |
| MM1 `overlay_volt.c` `volt_flier_moves`, `volt_flier_again` | the flier comes again when A0h behind the player, placed 140h ahead | yes: both + the extension (it comes in from beyond the wider view) |
| MM1 `overlay_volt.c` `volt_walkers_frame`, `volt_sparks_frame` | a hum, a spark's sound only on the screen | yes (the queue) |
| MM1 `overlay_volt.c` `volt_bolts_fly` | the runner's bolts gone off the screen | yes (the queue) |
| MM1 `overlay_dyna.c` `dyna_drips_frame`, `dyna_rocks_frame` | a drip's splash, a rock's landing heard on the screen | yes (the queue) |
| MM1 `overlay_wily.c` `wily_shots_frame` | the guns' shots gone off the screen | yes (the queue) |
| MM1 `overlay_common.c` `flash_step` | a tile that comes and goes is drawn into the page (and hurts the player there) only on the screen | no: it draws into the driver's page, which is the original's width; the map is changed anyway and the Enhanced picture draws the sides from the map, and the player is never in the wider part |
| MM1 `overlay_enemies.c` `ovl_carrier` (comes again var[1] across: 280h, -1E0h), the overlays' events (enemies placed at map places when a door tile is touched) | where enemies come in | not tests of the view: far beyond any view, or fixed places of the map (with Wide some come in inside the wider view, as they would on a wider screen) |
| MM1 `overlay_secur.c`, `overlay_sonic.c`, `overlay_volt.c`, `overlay_wily.c`: distances from the player in the enemies' moves (the guard's run and jump, the chasers, the runner's throw, the gun's aim) | how an enemy moves | not tests of the view |
| MM1 the overlays' boss-room walks (`dyna_boss_room`, `volt_boss_room`, `secur_gate_step`, `wily_walk_*`, `wily_exit_walk`) | the camera at a gate | the camera's, not an edge test |

By game and stage: MM3 all seven stages (the six robot masters' and Wily's) hooked; MM1 all five
overlays (SECUR, SONIC, VOLT, DYNA, WILEY) hooked. **No stage falls back** for want of a hook.
**Boss rooms fall back** to the original range (Dimmed sides): MM3 from the boss in its slot
(the boss door puts it there) or the boss room's state (beaten, sparkled, the way out); MM1 while
a boss object of the overlay is active (Sonicman, Voltman, Dynaman, and in WILEY the three again
and Wily's machine) or the boss is beaten. Their arenas are a screen wide and MM3's bosses time
their attacks by the view; past the arena the sides show the map (or black past its edges), as
Dimmed sides.

### What the original assumes about 320 pixels

- The sprite lists (MM1 32 + 32, MM3 48 + 48 entries) keep their sizes: a sprite in the wider
  view only takes no entry, so no list holds more than it did; a full list still makes the queue
  say "full" first, as before. No native list, so nothing to serialize.
- Object slots: unchanged. MM3 runs all its objects anyway; MM1's enemies come by events. Shots
  that now live longer keep their slots longer (the player's, an enemy's own shot slots): a shot
  waits a little longer for a free slot, as it would on a wider screen.
- The camera: unchanged, the original's (its limits at the map's edges, MM3's screen-high
  scrolls, MM1's screen changes at gates). Past the map's edges the sides stay black; enemies
  beyond them do not exist.
- The drivers draw the original's page (336 pixels): nothing beyond it is drawn into video
  memory, so the Original picture and the self-check are untouched.

### Save states

`game_view_extra` is in the snapshot's C state (`eng_vars`; `STATE_VERSION` 2: older files are
refused as "made by another build"). A state of the other mode is converted, not refused: the
snapshot comes back with the value it was taken with, and the game takes the mode set now at its
next safe point (the next frame, in play), as if the setting had been changed then; the platform
says so ("taken with Wide: plays on as set now"). Rewind does the same across a change.

### Tests

- `--pokes` makes the scripts' pokes in the client as the rig does (logged with the input:
  `ENG_IN_POKE8`, `ENG_IN_POKE16`, so a state's replay makes them too), so MM1's overlay scripts
  reach their stages; `--fast` does not wait for each frame's time. Both off by default.
- `tests/wide/`: copies of stage scripts (MM3's six stages and `mm3_p2_enemies`; `mm1_ega` for
  SECUR and the four `mm1_ovl_*`), inputs only. `tools/wide.py record` runs them with Wide on
  (renderer enhanced, `widescreen = 2`, `--pokes`) and keeps the client's own traces in
  `ref/wide/` (local: they come from your game files); `check` compares; `gate` is Phase 4's
  save-state check with Wide on; `crash` runs all the test scripts with Wide on (each must reach
  its last frame with nothing on stderr but SDL's notes and the DOS layer's "cannot open", which
  `mm3_loop_fatal` asks for).

### Checks

On the 99 test scripts, against a client built from the commit before Phase 5 (8c89c22):

- Wide off (no ini): `--shot`, `--wav` and `--state` byte-identical on all 99. The same with the
  Enhanced renderer, sound and Dimmed sides (`renderer = enhanced`, `widescreen = 1`, smooth,
  enhanced sound): 99 of 99.
- `--selfcheck`: 0 mismatches, 98305 of 246323 frames from the Enhanced picture (the same counts
  as before). `--seq-check`: 21201 events the same, 0 mismatches.
- Dimmed sides with every view option (`hud = edge`, EGA card colours, interpolation, upscale 2,
  `--subframes 3`, all of the enhanced sound): the state trace is the default run's on 99 of 99.
- `tools/reference.py check`: 0 of 99 differ. The rig's verifier (every call) on 15 scripts
  (the four `mm1_ovl_*`, `mm1_ega`, `mm1_cga`, `mm1_tandy`, `mm1_p2_death`, `mm3_stage1`,
  `mm3_stage3`, `mm3_stage5`, `mm3_cga`, `mm3_tandy`, `mm3_p2_boss_rain`, `mm3_p4_weapon3`):
  0 differ on each. `tools/c_calls.py` output unchanged; `tools/check_views.py` and
  `tools/build.py` pass.
- Builds: `make -C rig`, `make -C platform`, CMake and the Android APK with no C warnings.
- Wide on: `tools/wide.py check` 0 of 12 differ (against its own recording); `gate` 0 of 12
  differ (36 saves and loads); `crash` 0 of 99 failed. Under AddressSanitizer the wide scripts
  run clean of memory errors (UBSan notes two old arithmetic spots, the same with Wide off).

Main risks
----------

- Hidden state in driver memory (sprites mirrored in place, DOS allocation results): P0.b and the digest.
- Pacing fidelity off the PC: port `pc_service`'s semantics, check display-frame alignment.
- Phase 4 is large: split by file, done only after Phase 3 ships.
- One binary for both games: names stay unique (MM1's `mm1_` prefix).
- Parallel agents: shared headers (`x86.h`, `lift.h`, `engine/*.h`) get one owner per phase.
- References depend on the user's game files: no public CI for them; hashes kept locally.
