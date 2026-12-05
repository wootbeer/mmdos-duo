Test rig
========

A small PC in C that runs the original executables: an 8086 interpreter (`cpu.c`), and a PC with
EGA, CGA and Tandy video, the timer, PIC, keyboard, joystick and PC speaker ports, plus the BIOS and
DOS services the games call, written in C (`pc.c`). Time comes from the instruction count only
(5 million instructions a second, 60 Hz frames), so every run with the same input is identical.

It is for development: to see what the original does, and later to check the C version against it.
The port does not use it.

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

Environment: `RIG_TRACE=1` logs every DOS and video BIOS call, `RIG_PROF=1` prints where the time went.

Keys: `esc enter space tab backspace ctrl alt lshift rshift up down left right f1`-`f10`, letters, digits.
The games read Space (fire), J (jump) and the arrows. Mega Man 3's stage select moves on key release,
Left/Right and Enter.
