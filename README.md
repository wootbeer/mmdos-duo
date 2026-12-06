Mega Man DOS Duo
================

A decomp of the two DOS Mega Man games by Hi-Tech Expressions, their conversion to C, and one program that plays both (SDL2; Android to come).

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

Playing: the mmdos-duo client
-----------------------------

`client/` is one SDL2 program for both games: pick one from the list, and it runs as it did on
DOS, setup screen and all, with PC speaker sound, keyboard and gamepad. It is all C: every routine
of both games, on the test rig's PC (memory, video, timer, keyboard, DOS files) without its 8086
interpreter. The EXE is unpacked in C at load (`rig/exepack.c`); if original code were ever reached,
the client stops and prints its address (`rig/nocpu.c`).

```
cmake -B build-cmake && cmake --build build-cmake       # or: make -C client
```

On Windows, give CMake SDL2 from vcpkg or the SDL2 development zip (`-DSDL2_DIR=...\SDL2-2.x\cmake`),
or build in MSYS2. Put the game files in `gamefiles/mm1` and `gamefiles/mm3` next to the program
(or in the current folder), or give their folders on the command line. `mmdos-duo mm3` starts a
game straight away.

| | Keyboard | Gamepad |
|---|---|---|
| Move | arrows | d-pad, left stick |
| Jump | J | A |
| Fire | Space | B, X |
| Enter / Esc | Enter / Esc | Start / Y |
| Game speed | F1 / F2 | |
| Full screen | F11, Alt+Enter | |
| Settings, and back to the game list | F12 | Back (Select) |

On a touch screen (always on Android) a d-pad, jump and fire buttons, Esc, Enter and MENU appear
over the game. Android: see [android/README.md](android/README.md); CI builds the APK.

The keyboard and the gamepad also work the PC joystick, so the games' own "Joystick ON" setting
plays the same (then fire, not Enter, picks a stage). Extra keys and gamepad buttons can be set
in `mmdos-duo.ini`, see [client/mmdos-duo.ini.example](client/mmdos-duo.ini.example).

### Settings

F12, Back (Select) on a gamepad, or MENU on the touch controls opens the settings, in a game or
on the game list. The game waits while they are open. Up and Down pick, Left and Right (or Enter,
or a tap) change; Esc, B or F12 closes. They are saved to `mmdos-duo.ini` (`[video]` and
`[sound]`). Everything is as on DOS by default.

- Display: Default (4:3, as on a monitor of the time), Stretch (fill the window) or Integer
  (whole multiples of 320x240, sharp, with borders); Aspect: 4:3 or Square pixels
- Full screen (PC)
- Screen filter: Off, LCD, CRT, CRT curved, Scanlines or Smooth (xBR). Off is a sharp scale:
  square pixels, smoothed only where a pixel edge falls between two screen pixels
- Color: Default, Vivid, Warm, Cool, Cinematic or Muted; Brightness
- Volume
- Speaker tone: a small speaker's gentle low pass
- Soft tone: the square rounded toward a warmer, rounder wave
- Stereo: width from a light chorus
- Reverb: Off, Low, Medium or High
- Bass boost
- Reset to defaults, Back to the game list, Quit (PC)

The picture is drawn with OpenGL 2.1 (OpenGL ES 2 on Android). Without it (no driver, or
`opengl = 0`) the client falls back to SDL's own renderer: the same picture, colour looks and
brightness, but no screen filters. The PC speaker is made as a band-limited square (each edge
placed between samples exactly, no aliasing), the same square as on DOS without the whistles
that used to fold back from above 22 kHz; `bandlimit = 0` brings back the plain square.

For tests: `--frames N` quits after N frames, `--shot file.bmp` saves the last frame as shown
(screen filter, colour, touch controls and settings included), `--script file` plays key presses
(`<frame> down|up|tap <key>`; the key `menu` opens the settings), `--wav file.wav` writes the
sound, `--ini file` uses (and saves to) that ini, `--touch` shows the touch controls.
`MMDOS_DUMP_SHADERS=dir` writes every shader as OpenGL ES sees it, and `tools/check_shaders.sh`
checks them with glslangValidator.

Converting to C
---------------

Each routine is rewritten in C at its original address and checked against the original in the
test rig, call by call (`tools/verify.sh mm3`). See [docs/CONVERTING.md](docs/CONVERTING.md).

| Game | Routines in C | Test scripts | Still assembly |
|---|---|---|---|
| Mega Man | 104 of 104, plus 212 in the five stage overlays | 33, all matching | none |
| Mega Man 3 | 214 of 214 | 66, all matching | none |

No original game code runs in either game: `RIG_ASM=1 rig/rig ... -c` shows 0 instructions (the
EXE is unpacked in C, `rig/exepack.c`, checked against LINK's stub with `RIG_UNPACK_CHECK=1`), and
the client is built without the 8086 interpreter. The main loops and menus wait with `idle()`
and are checked by comparing the screens of `rig -c` runs with the original's. MM1's stage overlays
are converted per overlay (`// @lift 2FB0:xxxx far overlay=SONIC`), swapped in when a stage loads. (`tools/inventory.py mm3` counts 212:
it cannot place `start`, and 9B11 is the inside of the walker routine 99F0, not a routine.)

Game Files
----------

Put your game folders in `gamefiles/mm1` and `gamefiles/mm3` (ignored by git). The client, the test rig and the tools that regenerate sources from the originals use them.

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
| `client/` | The SDL2 program that plays both games: `main.c` (games, input, frame loop, ini), `render.c` (OpenGL picture and screen filters, or SDL_Renderer), `sound.c` (PC speaker sound), `menu.c` (settings) |
| `android/` | The same program as an Android app (Gradle, SDL2) |
| `game/` | The games converted to C (`game/mm1`, `game/mm3`) |
| `rig/` | Test rig: an 8086 PC in C that runs the original games and checks the C against them; the client uses its PC without the interpreter (`cpu.c`) |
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
The client's text font is drawn from DejaVu Sans Mono, see [client/FONT-LICENSE](client/FONT-LICENSE).

Credits
-------

The renderer, the screen filters as used here, the colour looks and the settings menu follow
the port of [Operation Carnage](https://github.com/wootbeer/opcarnagedecomp) by the same author. Screen filters
(`client/screen_filters.h`, with their notices):

- LCD3x, by Gigaherz (public domain)
- CRT, by Timothy Lottes (public domain)
- xBR-lv2, by Hyllian (MIT, see [licenses/xBR-lv2-MIT.txt](licenses/xBR-lv2-MIT.txt))

The reverb follows Freeverb, by Jezar at Dreampoint (public domain).
