Notes
=====

The executables
---------------

| | MM.EXE (Mega Man) | MM3.EXE (Mega Man 3) |
|---|---|---|
| File | 20,349 bytes | 36,114 bytes |
| Packer | LINK /EXEPACK, 18 byte header (newer LINK) | LINK /EXEPACK, 16 byte header (older LINK) |
| Unpacked image | 0x33B00 bytes (mostly zero buffers) | 0xD8A0 bytes (0xD89D before padding) |
| Entry | 0FFA:5254 | 0000:D5B3 |
| Stack | 33B0:0800 | 15CA:0800 |
| Relocations | 176 | 24 |
| Code | about 15 KB in segment 0FFA, variables at its start (`cs:` addressing) | about 30 KB, one segment with DS = CS, text and tables before the code |

Both are hand-written 8086 assembly: no C runtime, register calling conventions, MASM encodings
(`or ax,ax` is `0B C0`, `jmp short` + `nop` for forward jumps MASM sized on pass 1,
16-bit displacements of 0 for forward-referenced struct fields).

Segments, from the relocations:

- MM.EXE: `0000` data (only 0x8820-0x8A00 is non-zero), `0FFA` code, `1540`, `1FC0`, `2FB0` buffers, `33B0` stack.
- MM3.EXE: `0000` everything, `0D8A` the memory after the image (buffers and stack).

Hardware: CGA, EGA and Tandy in both, VGA too in Mega Man (the setup screen's Graphics Card line).
PC speaker sound (ports 42h/43h/61h), joystick on port 201h, keyboard and timer interrupts replaced
(port 60h, PIT on 40h/43h). EGA drawing goes through the sequencer and graphics controller (3C4h, 3CEh).

EXEPACK
-------

`tools/mz.py` unpacks and repacks both files byte for byte. What LINK does, worked out from the two files:

- A run of 8 or more equal bytes becomes a fill command, everything between them a copy command.
  Commands are at most 0xFFF0 bytes.
- The decompressor reads commands from the end backwards, so the lowest command carries the end bit.
- The low part of the image is stored raw while packing it would leave less than 16 bytes between the
  packed and unpacked data (MM3's first 627 bytes).
- The paragraph padding at the top of the image is a fill of its own.
- The packed header's minimum allocation is the program's own minimum allocation plus the unpacked size
  minus the packed size, in paragraphs.

The stub (in `decomp/*/EXEPACK.ASM`) copies itself above the unpacked image, unpacks in place, applies
the relocation table (16 frames of 64K, offsets only) and jumps to the program.
The newer stub's arithmetic relies on 1 MB address wrap-around when the program is loaded low in memory.

The source
----------

The sources were made by `tools/gen_asm.py`, which traces code from the entry point, word tables used by
indirect calls, handler addresses loaded as immediates, and runs of code after a `ret` or `jmp`
(object handlers only referenced from data). It writes NASM with explicit sizes and checks itself by
assembling until the image is identical. There are no raw-byte fallbacks left.

- `*_r` macros (`masm.inc`) write reg,reg instructions in MASM's direction.
- `RELOC n` marks a segment fixup n bytes back. `RELOC_TABLE` at the end lists them for the EXE header.
- `SEG_*` constants are the segments. Labels are `sub_` (called), `loc_` (jumped to) and `data_`.
- Data addresses are still numbers. Naming them (and making every address a label, so code can move) is the next step.

Shared code
-----------

The games share their engine's design (the setup screen, file loading, drawing) but the code was reworked
between them: Mega Man keeps its variables in the code segment and uses far buffers, Mega Man 3 is a single
DS = CS segment. Few routines are byte-identical. The sharing will happen in the C version.

MM3's Tandy option
------------------
The setup screen offers CGA, EGA and TANDY. The video init table (`loc_5054` in MM3.ASM) is
indexed by that choice and its TANDY slot points at the CGA routine, so choosing TANDY gives
the same 4-colour CGA mode 4 picture. A Tandy 16-colour (mode 9) routine is in the program
(`sub_749A`) but nothing reaches it, and part of it is not even traced as code. It looks like
Tandy support was started and then dropped for this release. MM1 has a working Tandy mode.

MM1's keyboard handler
----------------------
MM1 keeps its keyboard interrupt handler (`sub_code_1668`) among the variables at the start
of its code segment. `tools/gen_asm.py` finds it from the `mov dx, handler` that goes with
`int 21h` function 25h (set interrupt vector).

MM3's keys
----------
Besides the arrows, Space (fire) and J (jump), MM3 acts on key *releases* it finds in the
last scancode byte (`538F`):

| Where | Key | What |
|---|---|---|
| anywhere | F1 / F2 | slower / faster (`5390`, 0-64) |
| stage select | Left / Right, Enter | move, choose (with Joystick ON: stick and fire) |
| stage select | F10 | quit |
| weapon menu (loc_D061) | P | Mega buster |
| | B, S, W, O, L, T | Bit, Shark, Wave, Oil, Blade, Torch weapons, once won (bits of `1957`) |
| | E | use an energy tank (count in `53AC`) |
| | F4 | calibrate the joystick again (Joystick ON only) |
| | F10 | leave the stage |
| | Esc | back to the game |
| after a game over (loc_CCC5) | C / S | continue / stop |

MM1's stage overlays
--------------------
Each MM1 stage has a `.BIN` file of 8086 code that the game loads at 2FB0 and calls through
five entry points (start position, whether a weapon breaks a block, doors and items, screen
changes, enemies and the boss); the game writes far pointers to its own routines into the
overlay in return. They are code that ships with the data files, not in MM.EXE. Their sources
are `decomp/mm1/overlays/<NAME>.ASM`, made by `tools/gen_overlay.py` and built and checked by
`tools/build.py`. Besides the entry table and calls, the generator follows the routine pointers
the overlays keep in variables (`call word [cs:var]`, set with `mov word [cs:var], routine`:
each stage's events are small state machines) and the door tables (`mov bx, [cs:si+table]`
then `jmp bx`).

MM1's setup screen cheat
------------------------
Pressing N then D on the setup screen makes Mega Man invincible: `sound_on` |= 2 then ^= 3
leaves 1, which the game turns into the video flag 8 it tests for damage.
