# The engine

The program is `platform/` (SDL2) on `engine/` (C11, no SDL), with the two games' C (`game/`) on
top. No original instruction runs. The rig (`rig/`) builds the same `game/` files on the same
engine, adds an 8086 interpreter and checks the C against the original call by call.

Ground rules:

- **Default is the original.** With default settings the program gives the same game state at
  every game frame, the same 320x200 picture at every display frame and the same speaker output as
  `rig -c`, on every test script.
- **Extras only change what is seen and heard.** With every view option on, the state trace is
  the same as with defaults. The one exception is Widescreen "Wide", which is labelled as changing
  play.
- Gameplay extras (explosions, shake and so on) are out of scope.

## Parts

```
platform/   SDL2: window, GL picture and filters, audio device, input, settings menu, ini,
            touch, Android
engine/     (C11, no SDL)
  clock     virtual time, cost charges, timer ticks, retraces
  image     the games' memory, snapshots, the text cells and the 320x200 picture
  cpu, lift registers as a scratch struct; calling converted routines and charging their time
  fiber     the game on a stack of its own
  dos, files, osfile, exepack   BIOS and DOS services, game files, our own files, the EXE loader
  ports     I/O ports, keyboard, joystick
  display/  EGA, CGA, Tandy and text device models (the Original picture)
  scene     the scene tap and the Enhanced renderer; upscale, packs
  audio/    speaker model, sequencer and voices, effects, mixer, custom music
  state     save states, quick restart, rewind
  context   which screen is showing (custom music)
  games     the two GameModules
game/mm1, game/mm3   the two games (one source for the rig and the program)
game/shared          code the two games share
rig/        the 8086 interpreter and the verifier, on engine/'s machine
decomp/     the assembly, made from the game files (tools/build.py), not committed
```

`make -C platform`, CMake and the Android build take the engine from `engine/*.c`,
`engine/audio/*.c` and `engine/display/*.c`.

### Game modules

Each game is a `GameModule` (`engine/engine.h`, `engine/games.c`): id, title, EXE, `load`, `main`
(its C main, also where a resumed run starts), the C statics a snapshot keeps (`saved`), the state
digest, `video` (map and camera for the Enhanced picture), its sound lists and the kind of each
sound, which sounds are jingles, the context hooks, the converted routines, and the joystick's
travel.

The platform's loop is `while (eng_frame()) { show, sound, input }`. `eng_start` loads a game,
`eng_frame` runs it to the end of its next display frame, `eng_stop` ends it.

### What is left of the PC

| Part | Where | Note |
|---|---|---|
| Registers | `game/x86.h`, `engine/cpu.h` | only in the rig's build and in `GAME_MACHINE` files (interrupts, DOS calls) |
| 1 MB address space, `LIN(seg, off)` | `engine/image.c` (`V8`/`V16`, `GAME_VIEW`) | the game's data is full of 16-bit offsets; the segments are the original's |
| EGA planes, latches, CRTC, attribute registers | `engine/display/display.c` | it is the original look |
| CGA/Tandy memory at B800 | plain memory, shown by `engine/display` | |
| PIT, PIC, retrace | `engine/clock.c` (`eng_clock_service`) | interrupts drive sound, ticks and keys |
| Keyboard, joystick port 201h | `engine/ports.c` | keys delivered by the clock |
| Speaker | port 61h + PIT 2 → `eng_clock_speaker` → `engine/audio` | |
| BIOS/DOS | `engine/dos.c`, `files.c`, `image.c` | files, memory blocks, video mode, text |
| Time | `costs.txt` + `spend()`, 60 Hz retrace | the original's pacing |

## What the two games share

They are one engine, one revision apart. MM1 keeps its variables in its code segment with far
buffers. MM3 is one DS = CS segment. Few routines are byte-identical ([NOTES.md](NOTES.md)), but
the drawing path's data structures have the same layout and the movement code is the same
algorithm.

| Part | MM1 | MM3 | |
|---|---|---|---|
| Animation frame, 12h bytes | `Mm1Frame` | `Mm3Frame` | same layout |
| Sprite queue entry, 14h bytes | `Mm1Sprite` | `Mm3Sprite` | same layout |
| Sprite queue | back 32, one, front 32 | back 48, top, front 48, plus clip | same design |
| Screen and camera | `Mm1Screen` 48h | `Mm3Screen` 40h | same up to the width |
| Tile tables and scans | `tile_collision.c` | `player_move.c` | same algorithm, other bit meanings |
| Moving through the map | `mm1_obj_move_x/y` | `obj_move_x/y` + platforms | close, not shared |
| Objects | `Mm1Obj` 1Ch | `Mm3Obj` 2Eh | other layout |
| Enemies, stage logic | per-stage overlays | a handler per object | different |
| Player, weapons | `player_update.c`, `weapons.c` | `player_move.c`, `player_weapons.c` | different code |
| Sound | divisor lists stepped at 72.8 Hz, 13 effects | the same | identical |
| Video driver | `Mm1VideoDriver`, 17 operations | `Mm3VideoDriver`, 19 | same operations |
| Files | `.STA .FRM .BLK .SCN .BIN` | `.STA .VFR .ZBL .ZSC`, 12-bit LZW | different |

Where the two do exactly the same thing, one function in `game/shared/` does it for both, with the
differences in a rules struct per game (`sh_` names). Places in memory are an `ShAddr` (a paragraph
and an offset), since MM1 keeps its map in segment 0000 and MM3 in a segment of its own.

| Shared | What | Per game |
|---|---|---|
| `tiles.c` | map index, column and row scans, friction, conveyor, gravity | `ShTileRules`: tables, friction limits, conveyor shift |
| `sprites.c` | the sprite queue and its flush | `ShSpriteQueue`: list sizes, view height, MM3's clip, `view_extra` |
| `screen.c` | frame end, scroll bookkeeping, mirroring, DOS memory, driver table | `ShScreen`, flip table |
| `sound.c` | starting a sound, the timer tick's speaker work, the sound playing | `ShSound` |
| `keyboard.c` | a key to the input bits and the slowdown | `ShKeys` |
| `ega.c`, `cga.c`, `tandy.c` | tiles and masks, views, scroll, energy bars, sprite drawing (EGA), tiles and bars on the screen | `ShEga`, `ShCga`, `ShTandy` |
| `vtap.c`, `view.c`, `resume.c` | the scene tap, Wide's extension, safe points | |
| `game/digest.h` | the state digest from a table of parts | `StatePart` table |

Not shared because the behaviour differs: moves through the map (MM3 has platforms and slides),
animated tiles, the joystick read, the timer install, the slowdown delay, showing a page, clears,
the loaders' formats, CGA and Tandy sprites, menus and setup screens. The shared drivers call the
game's own tile and blit functions through a callback (`ShTileFn`), so `tools/c_calls.py`, which
reads only the games' files, still sees every call.

## One source, two builds

The same `game/` files build twice:

- the **rig** (`GAME_LIFT`, `rig/Makefile`): the `@lift` wrappers, `call_asm`/`call_far`, the
  register leftovers (`*_regs`, `REGS(...)`) and the calls through the game's tables. `rig -v`
  checks every converted routine against the original.
- the **program** (`platform/`, CMake, Android): none of that. A game's header says `GAME_PLAIN`,
  and outside `#if GAME_LIFT` the register names don't exist, so plain C can only call plain C.

Timing stays exact. Every call the rig makes through the machine is, in the program, the plain
function inside `CHARGED(routine, call)` or `CHARGED_BY(record, call)`. That charges the
routine's `costs.txt` entry and services the timer and interrupts after, as `call_asm` did. Video
drivers are structs of plain functions, called with `DRV(slot, op)` and charged as the routine
the game's driver table has at that slot. [CONVERTING.md](CONVERTING.md) has the details.

The program's table of converted routines (`lifted.c`) keeps every record (for the costs) but
has functions only for what the machine enters by address: the interrupt handlers and the start.

## How a frame runs

The game owns its loop, as on DOS, but runs on a stack of its own (`engine/fiber.c`: Windows
fibers, or elsewhere a second thread with a strict hand-off, so only one side ever runs). The
stack is 16 MB. The clock's frame callback yields at the end of each display frame, so
`eng_frame()` returns there wherever the game is: setup, titles, stage select, play, menus,
death, ending. A DOS exit `longjmp`s back (`lift_on_exit`). `eng_stop()` resumes a waiting run
with an abort flag and unwinds it.

Time is virtual:

- `spend(n)` adds instructions. Converted routines charge what the original spent in them
  (`game/<game>/costs.txt`), or `spend()` path by path for `timed` routines.
- The timer tick runs at 72.8 Hz of virtual time, retraces at 60 Hz (the retrace is the last
  1.3 ms), keys come at display-frame boundaries.
- The picture is taken at the end of the retrace (`eng_clock_picture_arm`). MM1 on EGA sets the
  panning during the retrace and the start address after it, so a picture at the retrace's start
  would jump 4 pixels when scrolling starts.

### Measurements: pacing of the originals

Retraces per game frame, measured from the reference runs (`tools/reference.py pacing`; waits
over 8 retraces left out):

| Game | Card | Retraces per game frame | Mean |
|---|---|---|---|
| MM1 | EGA | 1: 99.9%, 2: 0.1% | 1.001 |
| MM1 | CGA | 0: 34.7%, 1: 65.3% | 0.654 |
| MM1 | Tandy (patched in) | 1: 73.3%, 2: 26.5%, 3: 0.2% | 1.269 |
| MM3 | EGA | 1: 94.5%, 2: 1.2%, 3: 0.1%, 4-8: 4.2% | 1.239 |
| MM3 | CGA | 0: 19.4%, 1: 76.8%, 3: 2.6%, 4-8: 1.2% | 0.893 |

- EGA waits for the retrace: one game frame a retrace in play. MM3's boss fights take two in 5-8%
  of frames (the original slows down). MM3's READY is about 40 game frames of 6-7 retraces.
- CGA doesn't wait: it runs as fast as the cost tables say, about 1.5 game frames a retrace in
  MM1 and 1.1 in MM3. A "locked 60 Hz" mode would change CGA's speed.

### Game speed
The Game speed setting (`speed`, `eng_set_speed`) scales real time, not the machine: a display
frame is still 1/60 s of machine time, shown for 100/speed of that in real time. So the game is
the same at any speed (the same state trace), and so are its waits on the retrace and the timer.
The sound is made on its own clock (`eng_audio_clock`), running at 100/speed of the machine's, so
the speaker's notes keep their divisor's pitch and only last longer. At 100% that clock is the
machine's, untouched. After a state load it goes on from where the state's sound had got to.

At a speed other than 100% the platform shows pictures by the display, not by the frame
(`show_timed` in `platform/main.c`): each refresh that falls in a frame's time shows that frame,
interpolated to the refresh's moment, and a frame with no refresh in its time isn't shown.

## The picture

### Original path

The games' own drivers draw into the device models in `engine/display`. Exact by construction.
See [DRIVERS.md](DRIVERS.md) for what each driver does.

### The scene tap

`game/shared/vtap.h` has one read-only hook, `vtap_hook` (NULL in the rig). The drivers' plain
functions and the shared sprite queue report what they draw, by meaning:

| Event | When | What |
|---|---|---|
| `VT_MODE`, `VT_PALETTE` | a driver's init | geometry (tile columns and rows, bytes a row, page size, lines shown: MM1 192, MM3 200), the card, EGA's 16 colours |
| `VT_TILE_PIX`, `VT_TILE_MASK` | a tile and its mask loaded | 256 pixels of 0-15, decoded before the driver packs them; the mask |
| `VT_SPRITE_PIX` | sprite images loaded | each image as indexed pixels, decoded **before** the driver converts it in place |
| `VT_TILE` | a tile drawn into a page | page, offset, with its mask |
| `VT_COPY` | the scroll's page copy | from, to, a tile column or row over |
| `VT_SPRITE`, `VT_BAR` | drawn on a page | image, page x and y, rows, mirrored, masked; map x; a bar's units and colour |
| `VT_CULLED` | the queue leaves a sprite out at the side | image, map x and y, source object |
| `VT_SOURCE` | the queue's flush, before each entry | the object that queued it, and its map position |
| `VT_SHOW`, `VT_PAN`, `VT_ROWS` | a page shown | EGA: start address and camera, then the panning; CGA: each line copied to B800 |
| `VT_HOLD` | a screen drawn over a waiting stage | weapon menu, pause, MM1's Continue sign, MM3's "Exit to DOS?" |
| `VT_FOREIGN` | anything else | pictures, setup screen, text, a cleared page |

Each event is sent right after the memory it describes is written, so a frame that ends between
two writes sees what the screen shows. The decoders read memory directly, never through the video
devices. The hook only reads, so the game, its timing and the verifier are untouched. It is always
set, so the Enhanced renderer can be turned on mid-game.

The Tandy drivers are not tapped. The games as shipped never use them (the setup's Tandy choice
runs the CGA driver).

### The scene and the Enhanced renderer

`engine/scene.c` keeps each page as a grid of tiles with the sprites, bars and late tiles drawn on
it in order. A copy moves the grid a tile; cells it can't describe stay unknown until a tile is
drawn there. A frame is rebuilt only when every cell and sprite image it needs is known and
nothing foreign was drawn on the shown page. Otherwise the Original picture is shown.

What stays Original:

- pictures (titles, stage select, weapon got, game over, Wily's castle, endings), setup screens,
  joystick calibration: loaded a row at a time as pixels;
- the first frames of a stage, and a page after something foreign was drawn on it, until each
  cell has a tile again;
- Tandy.

**Self-check** (`--selfcheck`, `--selfcheck-dump prefix`): every display frame, the frame rebuilt
at 1:1 (320 across, 4-pixel steps, the card's colours) is compared with the Original picture. On
all 99 scripts: 246,323 frames, 98,305 rebuilt, 0 mismatched. `--selfcheck-hd` runs the same
check through the scaled path (`hd_draw`).

**Menus over the stage.** The weapon menus, the pause and the like are drawn straight on the
screen, which the scene can't describe. While one is up (`VT_HOLD`), the platform keeps its last
Enhanced picture and pastes over it only what the game's picture has that the kept frame hasn't
(`enhanced_picture`, `hold_from`): the menu, a message, what moved. Gaps up to 3 pixels are
closed so a menu goes on whole. If the game scrolled once more before its menu came, the move is
found first (`hold_place`: within 16 by 4 pixels). Energy bars under the paste are put back at
their place (`eng_scene_hud_home`), and with HUD Edge drawn last, at the edge.

### View options

`EngSceneView`, settings "Enhanced video", `[video]` in the ini. All off by default and view-only.

- **Renderer Enhanced**: the rebuilt picture where it can be, else Original.
- **Smooth scrolling**: the page drawn from the camera's own x, sprites at their map x. Energy
  bars stay where the game draws them.
- **Widescreen, Dimmed sides**: 16:9, 53 pixels a side at 4:3 (17 with square pixels). The map
  beyond the page comes from `GameModule.video` (`map_tile`, with animated tiles at their frame);
  past the map's edges (`view_limits`) the sides are black. Sprites the queue culled at the sides
  (`VT_CULLED`) are drawn there. The game plays as on its 320-pixel screen.
- **HUD Edge**: the energy bars at the picture's edge.
- **Colors**: EGA colours for a game on the CGA driver (tiles and sprites are decoded in 16
  colours before the CGA driver packs them to 4).
- **Interpolation** (`interpolate`, `refresh`): `eng_scene_latch()` keeps the frame shown before
  the current one. `EngSceneView.behind` (0 now, toward 1 the frame before) draws the camera and
  each sprite between the two. A sprite is matched by its source object (the k-th sprite of an
  object to its k-th in the frame before). It snaps on a camera move over 32 pixels, a redraw,
  anything foreign, CGA's line copies, an object over 24 pixels away, or a sprite with no match.
  The platform draws the pictures between frames by time (`interpolate()`, `interp_behind()` in
  `platform/main.c`). The game's pacing is unchanged; the picture is a frame behind.
  The camera is eased over three frames (`EngSceneView.interp`): the mean of the last two steps,
  each interpolated, so a camera that moves every other frame (MM1 recentring after a stop, 4
  pixels a step) moves evenly instead of in pulses. It runs on from frame to frame, and adds half
  a frame of lag to the camera only; sprites are placed on the map, so they stay with the tiles.
- **Upscale** 2-4 (`upscale_sprites`, `upscale_tiles`: `scalenx` or `nearest`): `engine/upscale.c`
  scales colour numbers per layer: the view's tiles as one image with a 2-pixel margin (no seams),
  each sprite image on its own (cached), masks nearest. Positions are in output pixels, so smooth
  scrolling and interpolation get finer steps. The screen filters get the bigger picture.
- **Replacement packs** (`packs`, `pack_dump`, `packs_folder`): `engine/packs.c`. An image's hash
  is FNV-1a (64 bits) over its size and colour numbers. `<folder>/<game>/<hash>.png` replaces it
  wherever it is drawn (alpha below 128 is clear). Each image is looked up once. The dump writes
  each image drawn once to `dump/<hash>.png` and lists it in `dump/index.txt`. See
  [PACKS.md](PACKS.md).

With none of Smooth, Interpolation, Upscale or packs on, the 1:1 path (`draw()`) runs. Otherwise
`hd_draw()` draws straight to RGB at n output pixels a pixel.

## Sound

### Original path

The speaker model makes a band-limited square from the speaker's changes
(`engine/audio/speaker.c`). The mixer (`mixer.c`) runs it through the effects (`effects.c`: speaker
tone, soft tone, bass, chorus, reverb), adds the music after them (ducked if asked), then a
limiter. The platform pulls samples each display frame (`eng_audio_render`). `--wav` writes the
same samples.

**Volume per kind of sound.** At each speaker change the engine asks which sound plays
(`sound_now`: the list `sound_ptr` points into) and scales it by its kind's volume (shots, hits,
blasts, items, menus, other). At 100% the gain is exactly 1.

### The sound tap

`game/shared/sound.h` has a read-only tap, `sh_sound_tap` (NULL in the rig): each sound started
(`sh_sound_start`: its number and divisors), each timer tick (`sh_sound_tick`), the speaker
turned off for good (`sh_sound_stop`) and where a sound comes from (`sh_sound_at(n, map_x)`). The
game still drives its speaker and keeps `sound_ptr`.

### Enhanced sound

The sequencer (`engine/audio/sequencer.c`) copies a started sound's divisors and steps each voice
at the ticks. The voices (`voices.c`) play on the speaker's timeline, in place of the speaker's
square, then through the same effects and mixer. With Enhanced off the voices are drained and not
mixed, so the output is byte-identical.

- **Channels**: with one, a new sound cuts the old, as on the speaker. With more, a sound takes
  the voice already playing it, else a free one, else the oldest. Jingles (sound 7: the player
  bursting, a boss beaten) stop the other voices. Sound 0 stops all.
- A voice is silent from a sound's start to the next tick. (The speaker sounds the last divisor
  it was given until then; the voices leave that blip out.)
- **Instruments**: square, pulse 25%, pulse 12.5% (polyBLEP), triangle, soft (sine with a little
  third harmonic), with attack, decay, sustain and release. A new note (from silence, or a leap
  over a semitone after a note held two ticks) starts the attack again, so sweeps glide. Defaults:
  shots pulse 25%, hits and blasts square, items triangle, menus pulse 12.5%, other soft.
- **Chorus**: a second oscillator 8 cents sharp, spread left and right.
- **Positional stereo**: panned by the source's screen x, `(x - 160) / 160 * 0.8`. The context
  hook's `screen_x` turns the map x into a screen x.

Where `sh_sound_at` is called:

| Game | Sounds | x of |
|---|---|---|
| MM1 | shot, item, hurt, landing (`weapons.c`, `player_update.c`) | the player |
| | a shot hits, explosions, bursts (`weapons.c`, `death_and_victory.c`) | the shot, its place |
| | enemies, bombs, guns, sparks, bolts, rocks, drips, jets (the overlays) | the object |
| | gates (`overlay_common.c` `flash_step`) | the tile's column |
| MM3 | shot, item, hurt, landing (`player_weapons.c`, `player_move.c`) | the player |
| | hits, clinks, blocks breaking and landing (`player_weapons.c`, `enemies.c`) | the enemy, shot or block |
| | boss shots, a boss beaten (`robot_masters.c`, `stage_flow.c`) | the boss |

Menus, setup screens and MM3's death jingle stay in the middle.

**Self-check** (`--seq-check file`): a model of the single voice, run from the same starts and
ticks, must give the speaker's own changes in the same run. On all 99 scripts: 21,201 events,
0 mismatches.

### Custom music

`engine/audio/music.c` plays the player's own tracks by the screen the game shows. The screen
comes from each game's context hook (`game/<game>/context.c`, `engine/context.h`), which only
reads. Some screens differ only by where the program is, not by a variable, so the hook is told
of each converted routine the game enters (`lift_enter_hook` in `engine/lift.c`, NULL in the rig)
and reads the game's variables each display frame:

| Screen | MM1 | MM3 |
|---|---|---|
| setup | `draw_setup_menu` | `setup_draw` |
| title, ending, weapon got, Wily intro | `load_picture` and the file name | `load_picture` and `load_name` |
| stage select | `load_sprites` of SELECT.FRM | the driver's `DRV_CLEAR_PAGE` |
| stage | `load_stage`, `update_player`, `player_death`; `stage_now` | `player_update`, `player_dying`, `boss_beaten`; `stage_index`, `wily_part` |
| boss | the driver's bar at column 0BF5h in the last 8 game frames | the same |
| stage clear, death | `boss_state` 80h; energy 0 | the boss room's 20h/40h; `player_status` 40h |
| weapon menu | `weapon_menu` | `DRV_DRAW_TILE_SHOWN` |
| pause | no game frame for 20 display frames in play | the PAUSE sprite on the screen |
| game over | the driver's screen tiles while the player is dead | the message picture while dying |

`engine/context.c` makes the `[music]` keys of a context ([EXTRAS.md](EXTRAS.md)). `music.c` takes
the first one mapped, waits for it to hold 6 display frames, then fades between tracks. Tracks
stream from their files (stb_vorbis, dr_mp3, dr_flac, dr_wav in `engine/audio/vendor/`),
resampled to 44.1 kHz. `--log-context file` logs the context and track at each change.

## Save states and rewind

`engine/state.c`. A state is the game between two display frames, exactly: the run after a load is
the run after the save, frame for frame.

**Safe points.** A C call chain can't be copied, so a run is started again only where its chain is
known (`game/resume.h`): the play loop's frame, the weapon menu, the pause and the stage select,
in both games. The game's main is called with `game_resume.point` set, and each function on the
chain jumps to where it was. Locals that live across frames are file statics in the game's
`saved` list. `CHARGED_AT` lets a resume enter a `CHARGED` call without charging it twice.

**Taking a state.** At the first safe point of each display frame the engine copies the machine
(`EngMachine`: the 1 MB, registers, clock, PIT/PIC, video card, DOS blocks), the C state
(`GameVar` lists) and the open files, and logs the input from then on. A state is that snapshot,
the input since, the display frame, and what is only seen and heard: the audio state and the
Enhanced scene.

**Loading.** Drop the run, put the snapshot back, start the main at the safe point, run it to the
saved frame with the logged input and the view taps off, then put the sound and scene back. In
play that replays less than a frame. On a screen with no safe point (setup, titles, death, the
ending) it replays the time since the last one.

- **File**: a header (magic `MMDUOST\x1a`, version, game id, the EXE's size and hash,
  `sizeof(EngMachine)`, the frame, the sizes), then the state run-length packed (170-520 KB).
  Another game, EXE or build is refused with a message. Slots are `saves/<game>-<slot>.state`.
- **Quick restart**: the games call `game_event(GAME_EV_STAGE)` when a stage starts. The state at
  the next safe point is kept; F3 loads it.
- **Rewind** (off by default): a state every 6 display frames into a ring (`rewind_seconds`,
  default 30). The newest is whole, older ones are the packed XOR against the next newer one:
  18-41 MB for 30 seconds, about 1 ms a state. Holding Backspace goes back a state every other
  frame.
- After a load, keys the game holds that the player no longer does are let go.
- Tests: `--save-at F file`, `--load file`, and script lines `<frame> host save|load|restart|back`.

## Widescreen "Wide"

`widescreen = 0, 1, 2`: Off, Dimmed sides (view only) and **Wide** ("Wide (changes play)"). Wide
makes the play area as wide as the picture: 53 pixels more each side at 4:3, 17 with square
pixels. It needs the Enhanced renderer.

**The hook.** `game_view_extra` (`game/shared/view.h`) is how far the view reaches past the
original's on each side; 0 is the original, and the rig never sets it. The engine takes the
platform's value (`eng_set_view_extra`) at the next safe point, so it changes only between frames
and a snapshot holds the value its frame plays with. Each game's tests read it through
`mm1_view_extra()` / `mm3_view_extra()` (`game/<game>/wide.c`), which give 0 where Wide falls
back. With 0 every test gives the original's result, so the verifier and `tools/c_calls.py` see
no change. The renderer asks `EngVideoOps.view_extra`: above 0 the sides are drawn undimmed.

**What decides by the view.** MM3 runs every object every frame; nothing wakes by the view. MM1's
enemies come when the player touches a door tile. In both, what the view decides is "on the
screen", which is the sprite queue's answer, plus a few distances from the player that equal half
the screen.

| Test | Decides | Hooked |
|---|---|---|
| `game/shared/sprites.c` `sh_sprite_queue`, left and right clip | on the screen or not, for every sprite | yes (`ShSpriteQueue.view_extra`). A sprite only in the wider view counts as queued but takes no entry; the Enhanced picture draws it from `VT_CULLED` |
| MM3 `shot_frame`; the enemy shots in `enemy_shots.c`; `falling_block_frame`, `bouncing_block_frame`; `dying_frame` | shots gone, a block's thud heard, the player's burst | yes (the queue) |
| MM3 `robot_masters.c` `outside_view` | a boss winds up an attack | no: boss rooms fall back |
| MM1 `plasma_frame`, `sonic_frame`; `ovl_vents`; `voltman_shots`; `sonic_spawners_frame`; `volt_eels_frame`, `volt_sparks_frame`, `volt_bolts_fly`; `dyna_drips_frame`, `dyna_rocks_frame`; `wily_shots_frame` | shots gone, sounds heard on the screen | yes (the queue) |
| MM1 `far_from_player` | a Sonic shot gone past 140h from the player | yes: 140h + the extension |
| MM1 `assembler_flies` | the assembler gone A0h past the player | yes: A0h + the extension |
| MM1 `volt_bird_moves`, `volt_bird_again` | the bird comes again A0h behind, placed 140h ahead | yes: both + the extension |
| MM1 `flash_step` | a tile that comes and goes is drawn into the page | no: the page is the original's width; the Enhanced picture draws the sides from the map |
| Cameras, enemy AI distances, door events, MM1's `ovl_assembler` respawn | | not tests of the view |

All stages of both games are hooked. **Boss rooms fall back** to Dimmed sides: MM3 from the boss
in its slot or the boss room's state; MM1 while a boss object is active or the boss is beaten.
Their arenas are one screen wide and MM3's bosses time attacks by the view.

What stays as in the original: the sprite lists' sizes (a sprite only in the wider view takes no
entry), the object slots (shots that live longer keep their slots longer), the camera and its
limits, and the drivers' 336-pixel pages (so the Original picture and the self-check are
untouched).

`game_view_extra` is in the snapshot (`STATE_VERSION` 2). A state taken in the other mode loads,
and the game takes the current setting at its next safe point; the platform says so.

## Changes in the program's build

The program keeps the original's play, but a few things are fixed or added in its build only
(`#if !GAME_LIFT`; the rig keeps the original, so scripts that use them differ from the rig):

- **Every screen with a gamepad.** The gamepad and touch controls send fixed keys (`pad_key` in
  `platform/main.c`: D-pad the arrows, A J, B/X Space, Start Enter, Y Esc, right shoulder Tab). So
  both games also take: on the setup screen, A or Space steps the choice and starts on "Start
  Game"; on title waits, J as well as Space; on the stage select, J picks; in play, Enter pauses
  as F9 does, and Tab changes to the next weapon got (`mm1_weapon_next`, `weapon_next`); in the
  weapon menu, Left/Right/Tab change weapon and close it, Space uses an energy tank; at game over,
  J or Enter continue, Esc goes to the stage select.
- **MM1's weapon screen** closes only on a weapon's letter in the original. The program also
  closes it on a second Esc (`mm1_weapon_choose`).
- **MM1's stage select with the joystick** takes the stick's position as the choice in the
  original. The program moves a step a push, picks only after the button was let go once, and
  takes Enter too (`mm1_stage_choose`).
- **MM1's joystick.** MM1 times the one-shots with a loop whose first sample is `al`, the low
  byte of the code segment's paragraph, not a port read. So on DOS its joystick worked only when
  the game was loaded at a paragraph with both low bits set. The program reads it as such a load
  (`| 3`), and gives MM1's emulated stick a longer travel (`joy_mid` 192, `joy_reach` 168) since
  its dead zone is 32 counts each side. MM3 keeps 40 and 30.
- **God mode** (`[game] god`): `GOD_MODE` (`game/shared/shared.h`, 0 in the rig) is read beside
  the N, D cheat's flag where the player takes damage.

## Files, folders and the command line

`engine/osfile.c`, `platform/main.c`:

- Every file the program opens goes through `eng_fopen` (UTF-8 paths, wide-character on Windows).
- Our folders (`gamefiles`, the game's, `music`, `packs`) are found in any letter case
  (`eng_path_find`), as are the games' own files (`eng_file_find`). Paths may use `\` or `/`.
- `data_find` picks the data folder (settings, saves, log): next to the program when
  `portable.txt` or `mmdos-duo.ini` is there, else the current folder if one is there, else
  `SDL_GetPrefPath`. `--ini` overrides it.
- The ini's lines and the command line's settings both go through `cfg_apply`. `cfg_save` writes
  the ini's value back for a setting the command line changed.
- The log takes SDL_Log's lines and a crash signal. `fatal` shows what stops the program in a
  message box. Sound and gamepads start on their own, so a system without them still plays.

## How it is checked

| Check | What | How |
|---|---|---|
| Call by call | each converted routine against the original | `tools/verify.sh mm1\|mm3`, `rig -v` |
| State trace | a digest at each game frame end, program vs `rig -c` | `--state`, `rig -S`, `tools/statediff.py` |
| Screen | the picture at each display frame | `--shot`, `rig -H` |
| Speaker | the WAV, byte for byte, at defaults | `--wav`, `rig -A` |
| Enhanced = Original at 1:1 | every frame, same run | `--selfcheck`, `--selfcheck-hd` |
| Sequencer = speaker | one square voice against the speaker | `--seq-check` |
| View-only | everything on: the state trace equals the default run's | `--state` |
| Save states | a state saved and loaded gives the same trace, picture and sound as the run not interrupted | `--save-at`, `--load` |
| Wide | its own reference traces | `tools/wide.py record\|check\|gate\|crash` |

Reference results come from your own game files and stay local in `ref/` (gitignored).
`tools/reference.py record` runs all 99 scripts with `rig -c -H -S -A`; `check` runs them again
and names the first difference. `--pokes` makes a script's pokes in the program as the rig does,
and `--fast` doesn't wait for each frame's time.

### State digest

`mm1_state_digest` / `mm3_state_digest` (`game/<game>/digest.c`, `game/digest.h`) hash (FNV-1a,
64 bits) the game's state at the end of every game frame. `rig -S file` writes
`display-frame game-frame digest` per game frame; `-Sraw` adds the bytes. `tools/statediff.py a b
[--raw ra rb]` gives the first differing game frame and names the differing fields; `--dump raw N`
lists the state at frame N.

The regions come from `RIG_WRITERS` over every script (`tools/writers.py` merges the runs): every
byte the game's logic or loaders write is in; what only the drivers write is out, except what the
game reads back (the camera and page fields, the driver table, block segments).

| Game | In the digest | Left out |
|---|---|---|
| MM1 | data 0000-018F row table; 87F0 vflags; 87FE-8837 pages, camera, edges, tick, phases, map size; 89F4-D8F3 tile tables and map | CGA tiles and masks, EGA tile masks, the sprite being drawn |
| | code 0000-1228 variables, `sound_ptr`, sprite queue, player, shots, frames; 12E9-13C7 loader variables, driver table, overlay entries; 1668-545F | file buffer; row and mirror tables |
| | overlay 2FB0:0000-3FFF | sprite files (converted in place by the drivers), stack, DOS blocks |
| MM3 | ds 0000-53C3 code and variables, sprite lists, player, objects; 55C4-593C loader variables, block segments, vflags; 594A-5988 views, edges, animation, map size, `rand_seed`; 5B49-5D08 row table; 5E09-78D6 driver table, variables, code | decoded line (LZW); the sprite being drawn; driver tables; CGA sprite variables; the LZW state |
| | map 0D8A:0000-7BFF tile tables and cells | stack, file buffer, LZW table, sprite and tile blocks |

`rig -c` and `rig -v` traces differ from the first frame (in `tick_div`): `-v` runs the original's
timing, `-c` the cost tables.
