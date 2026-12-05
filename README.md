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
| Enter / Esc | Enter / Esc | Start / Back |
| Game speed | F1 / F2 | |
| Full screen | F11, Alt+Enter | |
| Back to the game list | F12 | |

On a touch screen (always on Android) a d-pad, jump and fire buttons, and Esc and Enter appear
over the game. Android: see [android/README.md](android/README.md); CI builds the APK.

The keyboard and the gamepad also work the PC joystick, so the games' own "Joystick ON" setting
plays the same (then fire, not Enter, picks a stage). Extra keys, gamepad buttons, square
pixels, whole-number scaling and the volume can be set in `mmdos-duo.ini`, see
[client/mmdos-duo.ini.example](client/mmdos-duo.ini.example).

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
| `client/` | The SDL2 program that plays both games |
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
