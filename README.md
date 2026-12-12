Mega Man DOS Duo
================

A decomp of the two DOS Mega Man games by Hi-Tech Expressions, their conversion to C, and one program that plays both (SDL2, and Android).

- **Mega Man** (1990), `MM.EXE`
- **Mega Man 3: The Robots are Revolting** (1992), `MM3.EXE`

This is an unofficial fan project, not affiliated with Capcom or Hi-Tech Expressions. No game files are included. You need your own copy to play.

Status
------

| Game | Source | Builds to the original | Instructions | Relocations |
|---|---|---|---|---|
| Mega Man | `decomp/mm1/MM.ASM` | MM.EXE, SHA-1 `6681f504f208a59bfd29af5eb97c43abfb9d71bd` | 5,811 | 176 |
| Mega Man 3 | `decomp/mm3/MM3.ASM` | MM3.EXE, SHA-1 `b3e8eab6c477a9e3466039e4742ed5103e0d8b44` | 10,347 | 24 |

Both games were written in 8086 assembly (MASM), not C, so the decomp is assembly source that builds back to the exact bytes of the shipped executables, EXEPACK and all.
The two decomps stay separate and untouched, as the historical record. The C version and the port are built on top of them.
See [docs/PLAN.md](docs/PLAN.md) for the road map and [docs/NOTES.md](docs/NOTES.md) for how the originals are put together.

Building the decomp
-------------------

Needs Python 3 and [NASM](https://www.nasm.us/) 2.15 or newer. Works the same on Windows, Linux and WSL.

```
python tools/build.py
```

Writes `build/mm1/MM.EXE` (and MM1's five stage overlays, `build/mm1/*.BIN`) and `build/mm3/MM3.EXE` and checks them against the originals. No game files are needed for this.

Playing: mmdos-duo
------------------

`mmdos-duo` is one SDL2 program for both games: pick one from the list, and it runs as it did on
DOS, setup screen and all, with PC speaker sound, keyboard and gamepad. It is all C: every routine
of both games, on the engine's machine (the virtual clock, memory, video cards, ports, BIOS and
DOS services, all C, `engine/`), which the test rig runs the originals on too with its 8086
interpreter. The program has no interpreter and links nothing from `rig/`: the EXE is unpacked in
C at load (`engine/exepack.c`); if original code were ever reached, the program stops and prints
its address (`eng_step`, `engine/dos.c`). It is in two parts: the engine (`engine/`, plain C11
without SDL: the machine, the two game modules, the sound and its mixer, custom music) and the platform layer (`platform/`, SDL2: window, picture, sound device,
input, settings, ini; Android too). See [docs/ENGINE.md](docs/ENGINE.md).

```
cmake -B build-cmake && cmake --build build-cmake       # or: make -C platform
```

On Windows, give CMake SDL2 from vcpkg or the SDL2 development zip (`-DSDL2_DIR=...\SDL2-2.x\cmake`),
or build in MSYS2. A Visual Studio build carries its C runtime inside the program, so the folder
needs only `SDL2.dll` beside it (copied there by the build), no Visual C++ redistributable. Put the game files in `gamefiles/mm1` and `gamefiles/mm3` next to the program
(or in the current folder), or give their folders on the command line. `mmdos-duo mm3` starts a
game straight away. Folder names may be in any letter case (`GameFiles/MM1` works on Linux too).

### Portable, settings on the command line, the log

The program is **portable**: while `portable.txt` (the build puts it next to the program) or a
`mmdos-duo.ini` is next to it, the settings (`mmdos-duo.ini`), save states (`saves/`) and the log
(`mmdos-duo.log`) go there too, so the folder can be copied anywhere. Delete `portable.txt` (and
have no ini there) to keep them in your user folder instead: `%APPDATA%\mmdos-duo` on Windows,
`~/.local/share/mmdos-duo` on Linux and the Steam Deck (for a program kept where it cannot write,
such as an AppImage). `--ini FILE` uses that ini, with its folder for the rest. Folders may have
any letters in their names (UTF-8 on Windows too) and `\` or `/` in their paths.

Every setting of the ini can be given on the command line for one run (the settings menu does
not write it into the ini): `--key value`, `--key=value`, `--section.key value` (`--keys.jump=Z`,
`--pad.fire=b`); an on/off setting can go without a value or with `no-` (`--fullscreen`,
`--no-interpolate`), and `-` is the same as `_` (`--music-volume 60`). `mmdos-duo --help` lists
them with their values. For example: `mmdos-duo mm3 --fullscreen --widescreen wide --god`.

`mmdos-duo.log` (next to the settings; `--log FILE` elsewhere, `--log none` for none) tells the
system, the folders used, the games found, OpenGL, the sound and the gamepad, and what went
wrong if something did (a crash too). An error that stops the program shows in a message box.
Without a sound device or gamepad support the games still play (silent, or with the keyboard).
On Android the log is in `Android/data/<package>/files`.

### Steam Deck (and Linux PCs)

CI builds the program in Steam's own runtime (the `steam-runtime` job's artifact), with that
runtime's `libSDL2-2.0.so.0` beside it: the program looks next to itself first, so the folder
also runs on a Linux PC without SDL2 installed (glibc 2.31 or newer). On the Deck:
in Desktop Mode, put the folder (the program, `portable.txt`, `gamefiles/mm1`, `gamefiles/mm3`)
somewhere such as `~/Games/mmdos-duo`, add `mmdos-duo` to Steam as a non-Steam game, and under
its Properties > Compatibility pick "Steam Linux Runtime 3.0 (sniper)"; launch options such as
`--fullscreen` work there. The Deck's controls are a gamepad to the program (Steam Input's
gamepad layout), and Back (the View button) opens the settings.

| | Keyboard | Gamepad |
|---|---|---|
| Move | arrows | d-pad, left stick |
| Jump | J | A |
| Fire | Space | B, X |
| Enter / Esc | Enter / Esc | Start / Y |
| Pause | F9, Enter | Start |
| Next weapon | Tab | right shoulder |
| Game speed | F1 / F2 | |
| Full screen | F11, Alt+Enter | |
| Settings, and back to the game list | F12 (Android: Back) | Back (Select) |
| Save state / load state | F5 / F7 | right stick click / left stick click |
| State slot (1 to 9) | F6 / F8 | |
| Restart the stage | F3 | |
| Rewind (held) | Backspace | left shoulder |

On a touch screen a d-pad, jump and fire buttons, Esc, Enter and MENU appear over the game. On
Android the touch controls hide while a gamepad is in use (Controls page: Auto, Always or Off, size,
opacity); see [android/README.md](android/README.md). CI builds the APK.

Every screen works with the gamepad (and the touch controls), as well as with the games' own keys:

- Setup screen: the D-pad picks a line and changes it; A or B also steps the line's choice, and on
  "Start Game" starts, as Start (Enter) does. Y is Esc, which leaves the game, as on DOS.
- Title and picture screens: B (Space), or A.
- Stage select: the D-pad moves, Start (Enter) or A picks. The keyboard and the gamepad also work
  the PC joystick, so the games' own "Joystick ON" setting plays the same (then fire picks too);
  there the original moves the cursor with the stick only while it is pushed (Mega Man) or again
  and again while it is held (Mega Man 3); here each push moves it a step.
- In play: Start (Enter) pauses as F9 does, and again goes on; the right shoulder (Tab) changes
  to the next weapon got.
- Weapon screen (Esc): Left/Right change to the weapon got before or after and close it, B (Space)
  uses an energy tank as E does, Y (Esc) closes it, the weapon kept; the letters work as on DOS
  (P the buster, then the weapons'). Mega Man (1990) closed it only by a letter.
- Game over: A or Start continues (C), Y (Esc) goes to the stage select (S).

F1 and F2 are the games' own slowdown (F2 slower, F1 back); the setting is kept (Game slowdown in the settings). Extra keys and gamepad buttons can be set
in the settings, on the Controls page: pick a control, press Enter (or A), then the key or button
for it (Esc cancels); Left takes the extra key away again, and the game's own key always works.
Each control shows "held" while it is pressed, and the page names the gamepad in use, so the
controls can be tried there. They are saved in `mmdos-duo.ini` ([keys] and [pad], see
[platform/mmdos-duo.ini.example](platform/mmdos-duo.ini.example)).

### Settings

F12, Back (Select) on a gamepad, or MENU on the touch controls opens the settings, in a game or
on the game list. The game waits while they are open. Up and Down pick, Left and Right (or Enter,
or a tap) change; Esc, B or F12 closes. They are saved to `mmdos-duo.ini` (`[video]`, `[game]` and
`[sound]`). Everything is as on DOS by default.

- Display: Default (4:3, as on a monitor of the time), Stretch (fill the window) or Integer
  (whole multiples of 320x240, sharp, with borders); Aspect: 4:3 or Square pixels
- Full screen (PC)
- Screen filter: Off, LCD, CRT, CRT curved, Scanlines or Smooth (xBR). Off is a sharp scale:
  square pixels, smoothed only where a pixel edge falls between two screen pixels
- Color: Default, Vivid, Warm, Cool, Cinematic or Muted; Brightness
- Show frame rate: pictures and game frames a second, the display's refresh rate and whether the
  picture waits for it (vsync), in the top right corner. EGA plays at 60 game frames a second
- Game slowdown: the games' own F1/F2 slowdown, 0 (none, the original speed) to 64. The game resets it
  at startup; here it is set again, and F1/F2 in a game change and save it. Mega Man on EGA is fast at 0
  (60 game frames a second); about 5 is comfortable
- God mode: the player takes no damage, at once and until it is turned off (the setup screens'
  hidden N then D does the same for a whole game, as on DOS; in Mega Man 3 God mode also keeps off
  spikes). Falling into a pit still loses a life
- Volume
- Speaker tone: a small speaker's gentle low pass
- Soft tone: the square rounded toward a warmer, rounder wave
- Stereo: width from a light chorus
- Reverb: Off, Low, Medium or High
- Bass boost
- Sound volumes: the volume of each kind of sound (shots, hits, blasts, items, menus, other),
  100% (the game's own) by default
- Custom music: on or off (off by default), its volume, how far it goes down under the sound
  effects, whether the game's jingles play under a track, the fade between tracks (see below)
- Enhanced sound: the sound path (Original, the speaker, or Enhanced, the game's sounds on
  voices), Channels, Instruments and the instrument of each kind of sound, Chorus, Positional
  stereo (see below)
- Save states: Save state, Load state, Slot, Restart stage (in a game), Rewind on or off and how
  far back (10 to 60 seconds)
- Reset to defaults, Back to the game list, Quit (PC)

### Save states

F5 saves the game as it is to the slot (1 to 9, F6 and F8 pick it), F7 loads it back: the game
goes on from there exactly as it went on after the save. Slots are files in a `saves` folder next
to `mmdos-duo.ini`, `<game>-<slot>.state`; a state of the other game, or one made with another
EXE or another build of the program, is refused. F3 starts the stage being played again, as it
was at its first frame. Holding Backspace (or the gamepad's left shoulder) goes back in time, up
to the last 30 seconds, once rewind is on (off by default, as it holds about 1 MB a second: Save
states in the settings, or `[states]` in the ini: `rewind = 1`, `rewind_seconds` sets how far); the game goes on from where it is let go. The touch controls have them in the settings
(Save states).

The picture is drawn with OpenGL 2.1 (OpenGL ES 2 on Android). Without it (no driver, or
`opengl = 0`) the program falls back to SDL's own renderer: the same picture, colour looks and
brightness, but no screen filters. The PC speaker is made as a band-limited square (each edge
placed between samples exactly, no aliasing), the same square as on DOS without the whistles
that used to fold back from above 22 kHz; `bandlimit = 0` brings back the plain square.

### Enhanced video

The Enhanced renderer rebuilds the picture from what the game draws: its tiles, the map, the
camera, the sprites and the energy bars (the video drivers report each by its meaning; the
engine keeps the scene). At 1:1 it gives exactly the original picture; from the same scene it
can draw more. It is off by default and changes nothing in the games: the view options only
change what is shown, never what the game does. Screens it cannot rebuild (the title pictures,
the setup screen, menus and text drawn straight on the screen) are shown as the original draws
them, a screen at a time. In the settings (Enhanced video...) or in `[video]`:

- Renderer (`renderer = enhanced`): the rebuilt picture, where it can be.
- Smooth scrolling (`smooth = 1`): the camera and the sprites move a pixel at a time; the cards
  show them in steps of 4 pixels.
- Widescreen (`widescreen = 1`, "Dimmed sides"): 16:9, the map drawn beyond the original view
  at both sides, dimmed (Sides, `side_dim = 50`, percent: 100 as bright as the middle); past
  the map's edges the sides stay black. Sprites the game leaves out because they are off the
  original view are drawn there too. Only the view is wider: the game plays as on its
  320-pixel screen.
- Widescreen "Wide" (`widescreen = 2`, "Wide (changes play)"): **this one changes play**, so it
  is labelled so and off by default. The play area is the whole widescreen picture (53 pixels
  more each side at 4:3, 17 with square pixels): enemies and things count as on the screen out
  to its edges, the shots of the player and of the enemies fly on to them before they vanish,
  enemies that come again once they are behind the player (MM1's Volt flier, the carrier) wait
  until they are past the wider edge, and the sides are drawn undimmed. It needs the Enhanced
  renderer (with the Original picture the play stays the original's: "Wide (needs
  Enhanced)"). Where it falls back to Dimmed sides: boss rooms (from the boss's coming until the
  stage ends: their arenas are a screen wide, and MM3's bosses time their attacks by the view),
  and any stage whose tests are not all converted (none at present; the menu then says "Wide
  (dimmed here)"). The sprite lists keep their original sizes. Save states hold the mode: a
  state taken in the other mode loads, and plays on in the mode set now (a message says so).
- HUD (`hud = default` or `edge`): with widescreen, the energy bars at their 4:3 place or out at
  the picture's edge. Only the picture changes.
- Colors (`card_colors = ega`): a game run with the CGA driver shown in EGA's colours (the
  tiles and sprites are loaded in 16 colours whatever the card).
- Interpolation (`interpolate = 1`): pictures are drawn between the game's frames, at the
  display's refresh on a display faster than 60 Hz (with vsync), each where its time falls; a game
  frame that takes several retraces (F2's slowdown: from 8 every second retrace) is spread over
  all of them, so the motion stays even: the camera and each sprite between
  where they were in the last two frames (a sprite is followed by the object that queued it).
  A camera jump, a room change or a redraw, and a sprite that appears, disappears, turns into
  something else or jumps, are shown where they are (no sliding). The game runs at its own pace
  as before; the picture lags one game frame behind it. `refresh = 144` gives the display's rate
  when SDL does not know it. Best with Smooth scrolling and Upscale 2 or more (at 1 the camera
  moves in whole pixels).
- Upscale (`upscale = 2`, 3 or 4): the picture made that many times bigger before the screen
  filter, each layer scaled on its own so nothing blends across a sprite's or the background's
  edge: Sprites (`upscale_sprites`) and Tiles (`upscale_tiles`) each `scalenx` (Scale2x /
  Scale3x, smooth diagonals in the game's own colours; 4x is Scale2x twice) or `nearest`
  (plain blocks, finer steps for smooth scrolling and interpolation only). Done on the CPU, so
  it works with OpenGL, OpenGL ES and the plain renderer alike; the screen filters see the
  bigger picture (their scanlines and LCD cells get finer).
- Replacement packs (`packs = 1`) and Dump images (`pack_dump = 1`): see below.

#### Replacement packs

Every tile and sprite image is known by a hash of its pixels (the game's colour numbers, 16
hex digits). A pack is a folder of PNGs named by those hashes, `packs/mm1/<hash>.png` and
`packs/mm3/<hash>.png` (`packs/` next to the program, in the current folder or in `gamefiles/`,
or `packs_folder = path` in `[video]`): with Replacement packs on, each image found there is drawn
instead of the game's own, scaled to its place (any size; draw it at 2x, 3x or 4x with Upscale
at the same factor for a pixel-exact fit), with alpha below 128 clear. Mirrored sprites are
mirrored, sprites still go behind the foreground tiles. Dump images writes every tile and
sprite that appears on the screen, once, as `packs/<game>/dump/<hash>.png` (1:1, in the colours
shown) and lists it in `dump/index.txt` (hash, tile or sprite, size): play through a stage,
copy the ones to redo out of `dump/`, paint over them (step by step, with `tools/packs.py` for a
sheet of the dumps, starting canvases and a check: `docs/PACKS.md`). The images come from your game files:
keep dumps and packs to yourself. On Android the folder is `packs/` in the app's own storage,
which the folder picker does not fill yet.

Works with both games on EGA (and VGA) and CGA (the setup screens' Tandy choice runs the CGA
driver in both games; their Tandy drivers are never used by the games as shipped). `--selfcheck` compares the rebuilt picture with
the original's every frame and prints how many frames were rebuilt, shown original or
different (`--selfcheck-dump prefix` writes the first different frame as two PPM files).

### Enhanced sound

The games have one voice, the PC speaker: a sound is a list of notes played one per tick of the
timer (72.8 a second), and a new sound cuts off the one playing. The Enhanced sound path plays
the same lists on the engine's own voices instead. It is off by default and changes nothing in
the games (they still drive their speaker; the engine only listens). In the settings (Enhanced
sound...) or in `[sound]`:

- Sound path (`enhanced = 1`): Enhanced. On its own it plays one square voice, like the speaker
  but without the blip of the last note that the speaker gives as a sound starts.
- Channels (`channels = 1` to `8`): with more than one, a new sound takes a free voice and the
  one playing goes on; a sound started again restarts on its voice. The player's burst and a
  boss beaten still stop the others, as the game means them to be heard alone.
- Instruments (`instruments = 1`): each kind of sound gets an instrument, with a short attack,
  a decay on held notes and a release at the end, so sounds no longer click on and off:
  Square, Pulse 25%, Pulse 12.5%, Triangle or Soft (`inst_shots = pulse25`, `inst_hits`,
  `inst_blasts`, `inst_items`, `inst_menus`, `inst_other`; by default shots pulse 25%, hits and
  blasts square, items triangle, menus pulse 12.5%, the rest soft).
- Chorus (`chorus = 1`): a second oscillator a little sharper on each voice, spread left and
  right.
- Positional stereo (`positional = 1`): a sound from the player, an enemy, a shot or an
  explosion is panned by where it is on the screen.

Volume, Speaker tone, Stereo, Reverb, Bass boost, the volume of each kind of sound and the
music's ducking work on both paths; Soft tone is the Original path's (the Soft instrument
takes its place). `--seq-check file` checks the sequencer against the speaker as the game runs
(docs/ENGINE.md, "Sound").

### Custom music

Your own tracks can play over the games' screens: the title, the setup screen, the stage select,
each stage and its boss, each part of Wily's stage, the weapon menu, pause, game over, the ending.
It is off by default and changes nothing in the games: the engine only looks at what the game
does (which screen it runs, which stage, whether a boss's energy bar is up) and never touches
its state. The game's own sound effects play as ever, over the music.

1. Put the tracks in a `music` folder: next to the program, in the folder you start it from, or
   in `gamefiles/` (or give `folder = ...` in `[music]`). OGG Vorbis, MP3, FLAC and WAV play.
2. Map them in `mmdos-duo.ini`, section `[music]` (or in `music.ini` in the music folder, the same
   lines; the ini wins), and turn Custom music on in the settings (or `music = 1` in `[sound]`).

```
[sound]
music = 1
music_volume = 70
music_duck = 60          ; the music goes down to 60% while an effect sounds (100: never)
music_mute_jingles = 1   ; the player's burst and a boss beaten silent while a track plays
music_fade = 1000        ; ms

[music]
title = title.ogg
stage_select = select.mp3
stage = stage.ogg@4.0            ; any stage not mapped below; loops back to 4.0 s at the end
boss = boss.ogg                  ; any boss not mapped below
mm3.stage.sewer = sewer.flac
mm3.stage.sewer.boss = sewer-boss.ogg
mm3.stage.wily = castle.ogg@12.5-95   ; plays to 95 s, then back to 12.5 s
mm3.stage.wily.8 = final.ogg     ; the last part of Wily's stage
mm1.stage.intro = intro.wav
mm1.stage.wily.boss = final.ogg
death = none                     ; silence while the player bursts
game_over = gameover.ogg
ending = ending.ogg
```

A key is `<game>.<screen>`, or `<screen>` alone for both games; the most particular one that is
mapped wins (`mm3.stage.sewer.boss`, `stage.sewer.boss`, `mm3.boss`, `boss`, `mm3.stage.sewer`,
`stage.sewer`, `mm3.stage.5`, ..., `stage`). The screens: `setup`, `title`, `stage_select`,
`wily_intro` (MM1's skull, MM3's castle picture), `stage`, `stage.<name>`, `stage.<number>`,
`stage.<name>.boss`, `boss`, `stage.wily.<part>`, `stage_clear` (a boss beaten), `death`,
`weapon_get`, `weapon_menu`, `pause`, `game_over`, `ending`. Stage names: Mega Man `sonic`,
`volt`, `dyna` (1-3), `intro`, `wily`; Mega Man 3 `oilrig`, `ocean`, `tanker`, `refinery`,
`sewer`, `city` (1-6), `wily` (parts 1-8). A value is a file name (in the music folder, or a full
path), with an optional loop point `@start` or `@start-end` in seconds (or a key `<key>.loop =
12.5`), `none` for silence, or `keep` for "what plays, plays on". Unmapped, the weapon menu and
pause keep the track that plays; every other screen unmapped is silent. A new screen has to hold
for a tenth of a second before the music changes; then the old track fades out as the new one
fades in, and the same track carries on across screens that map to it. On Android, put the
`music` folder (with a `music.ini`) in the folder you pick: the folder picker copies it too.
`--log-context file` writes what the engine sees, frame by frame, and the track playing.

For tests: `--frames N` quits after N frames, `--shot file.bmp` saves the last frame as shown
(screen filter, colour, touch controls and settings included), `--script file` plays key presses
(`<frame> down|up|tap <key>`, a key by name or as a scancode such as `0x43`; the key `menu` opens
the settings; `<frame> host save|load|restart|back` does F5, F7, F3 or a step of rewind),
`--wav file.wav` writes the sound, `--ini file` uses (and saves to) that ini, `--touch` shows the
touch controls, `--state file` writes the game's state trace (as `rig -S`), `--save-at F file`
saves a state at display frame F, `--load file` starts from a saved state (a script goes on at
its frame), `--rewind 0|1` overrides the ini (any setting can, as above), `--seq-check file` runs the sound sequencer's
self-check, `--selfcheck` the Enhanced renderer's (`--selfcheck-dump prefix`;
`--selfcheck-hd` checks the upscaling renderer's 1:1 path the same way). `--subframes n` draws
n - 1 interpolated pictures each frame without waiting for the display (Interpolation on), and
`--shot-sub k` makes the shot the k-th of them. `--pokes` makes the scripts' `poke`/`pokew` lines
too (as the rig does them; logged with the input, so states replay them), `--fast` does not wait
for each frame's time. `tools/wide.py record|check|gate|crash` runs the Widescreen "Wide" scripts
of `tests/wide/` (copies of stage scripts) and keeps the client's own traces for them in
`ref/wide/` (Wide changes play, so the rig has none), checks save states with Wide on, and runs
every test script with Wide on to see that none fails.
`MMDOS_DUMP_SHADERS=dir` writes every shader as OpenGL ES sees it, and `tools/check_shaders.sh`
checks them with glslangValidator.

Converting to C
---------------

Each routine is rewritten in C at its original address and checked against the original in the
test rig, call by call (`tools/verify.sh mm3`). See [docs/CONVERTING.md](docs/CONVERTING.md).
The same `game/` source builds twice: the rig's build keeps the `@lift` wrappers and the 8086
registers its verifier checks; the program's build is plain C calling plain C (functions, results,
the video drivers as structs of functions), charged with the original's cost per routine, so it
runs at the same pace. Only the machine's interface (interrupts, DOS and BIOS calls) and MM1's
stage overlays are still register code in the program.

| Game | Routines in C | Test scripts | Still assembly |
|---|---|---|---|
| Mega Man | 104 of 104, plus 212 in the five stage overlays | 33, all matching | none |
| Mega Man 3 | 214 of 214 | 66, all matching | none |

No original game code runs in either game: `RIG_ASM=1 rig/rig ... -c` shows 0 instructions (the
EXE is unpacked in C, `engine/exepack.c`, checked against LINK's stub with `RIG_UNPACK_CHECK=1`), and
the program is built without the 8086 interpreter. The main loops and menus wait with `idle()`
and are checked by comparing the screens of `rig -c` runs with the original's. MM1's stage overlays
are converted per overlay (`// @lift 2FB0:xxxx far overlay=SONIC`), swapped in when a stage loads. (`tools/inventory.py mm3` counts 212:
it cannot place `start`, and 9B11 is the inside of the walker routine 99F0, not a routine.)

Game Files
----------

Put your game folders in `gamefiles/mm1` and `gamefiles/mm3` (ignored by git). The program, the test rig and the tools that regenerate sources from the originals use them.

| Game | Files |
|---|---|
| Mega Man | MM.EXE, *.FRM, *.BLK, *.BIN, *.SCN, *.STA |
| Mega Man 3 | MM3.EXE, *.VFR, *.ZBL, *.ZSC, *.STA |

Layout
------

| Path | What |
|---|---|
| `decomp/mm1`, `decomp/mm3` | The games' assembly source, and the EXEPACK stub each EXE carries; `decomp/mm1/overlays` MM1's stage overlays |
| `decomp/masm.inc` | Macros so NASM writes the same encodings MASM did |
| `platform/` | The SDL2 platform layer of the program that plays both games: `main.c` (games, input, frame loop, ini), `render.c` (OpenGL picture and screen filters, or SDL_Renderer), `sound.c` (the sound device), `menu.c` (settings) |
| `engine/` | The engine (no SDL): `engine.c` and `games.c` (EngineHost, the two GameModules), `clock`, `image`, `files` (over the rig's PC for now), `context.c` (the screen shown, for custom music; the games' read-only hooks are `game/*/context.c`), `audio/` (the PC speaker as a band-limited square, the sound options, custom music, decoders, the mixer) |
| `android/` | The same program as an Android app (Gradle, SDL2) |
| `game/` | The games converted to C (`game/mm1`, `game/mm3`) |
| `rig/` | Test rig: an 8086 PC in C that runs the original games and checks the C against them; the program uses its PC without the interpreter (`cpu.c`) |
| `tests/` | Input scripts for the rig |
| `tools/verify.sh`, `tools/inventory.py` | Check the converted routines, list conversion progress |
| `tools/build.py` | Builds both EXEs (and MM1's overlays) and checks them |
| `tools/mz.py` | MZ files and LINK /EXEPACK, unpack and pack |
| `tools/gen_asm.py`, `tools/gen_stub.py`, `tools/gen_overlay.py` | Made the first sources from the originals (run once, needs `pip install capstone`) |
| `tools/games.py` | What the tools know about each game |
| `docs/` | Notes and plan |

License
-------

The project's own code and tools are MIT, see [LICENSE](LICENSE). The games remain the property of their rights holders.
The program's text font is drawn from DejaVu Sans Mono, see [platform/FONT-LICENSE](platform/FONT-LICENSE).

Credits
-------

mmdos-duo is by [wootbeer](https://github.com/wootbeer). The settings menu's About page (About...)
has the credits below in short, and opens that page. Mega Man is a trademark of Capcom; this
project is not affiliated with Capcom or Hi Tech Expressions.

The renderer, the screen filters as used here, the colour looks and the settings menu follow
the port of [Operation Carnage](https://github.com/wootbeer/opcarnagedecomp) by the same author. Screen filters
(`platform/screen_filters.h`, with their notices):

- LCD3x, by Gigaherz (public domain)
- CRT, by Timothy Lottes (public domain)
- xBR-lv2, by Hyllian (MIT, see [licenses/xBR-lv2-MIT.txt](licenses/xBR-lv2-MIT.txt))

The reverb follows Freeverb, by Jezar at Dreampoint (public domain).

Custom music is decoded with single-file decoders (`engine/audio/vendor/`): stb_vorbis by Sean
Barrett (public domain or MIT, see [licenses/stb_vorbis-LICENSE.txt](licenses/stb_vorbis-LICENSE.txt))
and dr_mp3, dr_flac and dr_wav by David Reid (public domain or MIT-0, see
[licenses/dr_libs-LICENSE.txt](licenses/dr_libs-LICENSE.txt); dr_mp3 is based on minimp3 by
lieff, CC0).

Replacement packs are read and dumped with stb_image and stb_image_write by Sean Barrett
(`engine/vendor/`; public domain or MIT, see [licenses/stb_image-LICENSE.txt](licenses/stb_image-LICENSE.txt)).
Scale2x and Scale3x follow Andrea Mazzoleni's AdvMAME rules (`engine/upscale.c`).
