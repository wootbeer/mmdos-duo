Test rig
========

The original executables on the engine's machine (`engine/`: the virtual clock with the timer,
interrupt controller and retrace, memory and the EXE loader, EGA, CGA, Tandy and text video,
keyboard, joystick and PC speaker ports, the BIOS and DOS services the games call, all in C) plus
an 8086 interpreter (`cpu.c`, handed to the engine as `eng_interpreter`). Time comes from the
instruction count only (5 million instructions a second, 60 Hz frames), so every run with the
same input is identical.

It is for development: to see what the original does, and to check the C version (`game/`) against it,
routine by routine (`verify.c`, on the engine's dispatch `engine/lift.c`). The SDL2 program
(`platform/`, on `engine/`) runs on the same machine, the same source files, but links nothing
from here: it has no interpreter, and stops if original code is reached.

```
make -C rig
rig/rig gamefiles/mm3 gamefiles/mm3/MM3.EXE -f 3100 -i tests/mm3_bitman.txt -s shots -e 100
rig/rig gamefiles/mm1 gamefiles/mm1/MM.EXE -f 2100 -i tests/mm1_start.txt -s shots -e 150
```

| Option | |
|---|---|
| `-f N` | frames to run (60 a second) |
| `-i FILE` | input script: `<frame> down\|up\|tap <key>` per line, `#` comments. A tap holds the key 8 frames |
| `-s DIR` | write screenshots (PPM) into DIR |
| `-e N` | a screenshot every N frames (and one at the end) |
| `-t` / `-ta` | print the text screen (and its attributes) with each screenshot |

| `-g mm1\|mm3` | which game, for the options below |
| `-c` | run the C versions of converted routines (`game/`) in place of the original code |
| `-v` | verify them: each call runs the original, then the C from the same state, and compares registers, CF/ZF, memory, EGA, timer, keyboard and DOS state. The run carries on from the original's result |
| `-vf` | as `-v`, comparing all arithmetic flags |
| `-n N` | checks per routine (default 100) |
| `-H` | print a hash of the screen at every display frame end (`H frame hash`) |
| `-S FILE` | the state trace (with `-g` and `-c` or `-v`): `display-frame game-frame digest` at the end of every game frame (`game/digest.h`; compare two with `tools/statediff.py`) |
| `-Sraw FILE` | with `-S`: the state itself at every game frame, as changes (statediff names the differing fields from it) |
| `-A FILE` | the speaker's events: `time-us on divisor` at each change of the gate or PIT 2's divisor |

Environment: `RIG_TRACE=1` logs every DOS and video BIOS call, `RIG_PROF=1` prints where the time went.

Keys: `esc enter space tab backspace ctrl alt lshift rshift up down left right f1`-`f10`, letters, digits.
The games read Space (fire), J (jump) and the arrows. Mega Man 3's stage select moves on key release,
Left/Right and Enter.

Environment variables:

- `RIG_COV=file` writes which code-segment offsets ran (one byte each), adding to what is there.
- `RIG_ASM=1` with `-c` lists where original instructions still run (none now: with `-c` the EXE
  is unpacked in C, and the BIOS "ROM" stubs are run in C by `eng_rom_step`).
- `RIG_STUB=1` with `-c` unpacks the EXE with LINK's stub on the interpreter, as without `-c`.
- `RIG_UNPACK_CHECK=1` unpacks in C, then with the stub, and compares the machines and times at the entry.
- `RIG_PROF=1` samples where the time goes.
- `RIG_WRITERS=file` (with `-g`, the original running: no `-c` or `-v`) writes which converted routine
  last wrote each byte of memory, in runs; `tools/writers.py` merges several runs into a map of
  who writes what (game, driver, loader, DOS, interrupts). The C writes memory directly, not
  through the bus, so this watches the original, whose routines have the same names.
- `tools/reference.py record|check|pacing` keeps the `-c` results (state trace, screen hashes,
  speaker events) of every script in `ref/` (local) and checks a build against them.
