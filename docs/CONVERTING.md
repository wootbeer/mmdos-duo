Converting routines to C
========================

The C version is written one routine at a time, at the routine's original address, and every
routine is checked against the original in the test rig. Until a whole call tree is in C, the C
keeps the original interface. Registers are arguments and results, the flags callers test are
set, and variables stay at their addresses. That lets C and assembly call each other freely.
Making it plain C (parameters, return values, structs) is a later pass. The assembly in
`decomp/` is never changed by this work.

Where things are
----------------

- `game/x86.h`: the machine as C sees it:
  - registers `ax`..`di`, `al`..`bh`, `ds`, `es`, `ss`;
  - flags `set_cf`, `set_zf`, `get_cf`;
  - memory: `V8`/`V16` in the game's data segment (as lvalues), `M8`/`M16`/`SET8`/`SET16` for any `seg:off`;
  - ports `inb`/`outb`;
  - `dos_int`, `call_asm`, `call_far`, `jmp_far`, `spend`.
- `game/mm3/`, `game/mm1/`: the converted code. `mm3.h`/`mm1.h` hold the shared names.
- `game/<game>/lifted.c` is generated from the `@lift` markers. Never edit it.
- The data segment:
  - **mm3:** the game's one segment (DS = CS);
  - **mm1:** the code segment `0FFA`, whose start holds the variables the code reaches with `cs:`.

A converted routine
-------------------

```c
// @lift 5F0A near
/* next random number in ax (dx kept) */
void rand_next(void)
{
    ...
}
```

- The marker line gives the offset in the code segment and how the routine returns: `near`, `far` or `iret`.
  - A routine in another segment gives that segment too, relative to the load segment: `// @lift 0000:8838 far`.
  - If the original routine doesn't return within 100 million instructions under `-v`, it is
    taken to be waiting for a key: that call is reported as not checked and the C runs instead.
  - A routine that always waits for a key adds `nocheck` (`// @lift 4A67 near nocheck`). The verifier
    runs the original with no interrupts, so a key never comes and it would hang. Such a routine
    runs as C under `-v` without being compared. Better: do the work in C and hand over to the
    original's wait loop with `jmp_far`, which verifies normally.
  - Code from an overlay (MM1's stage `.BIN` files, all loaded at 2FB0) names the overlay:
    `// @lift 2FB0:0123 far overlay=SONIC`. It is used only while the game's loader has said that
    overlay is loaded, with `lift_overlay("SONIC")`.
  - The function is `void name(void)` and follows within a few lines.
  - Both games link into one program, so a function name must not be used by the other game too.
    When in doubt, give MM1's routines an `mm1_` prefix.
- The routine must leave everything the way the original does: every register (8- and 16-bit), memory, ports, video memory, DOS state.
  - Only CF and ZF are compared by default (`-vf` compares all flags). So set CF/ZF wherever a caller could test them after the return.
  - When in doubt, set them the way the last flag-setting instruction would.
- Inside your own routines, call other converted routines as plain C.
  - For a routine that is not converted (or belongs to someone else), use `call_asm(0xOFFS)`. It runs the C version if one exists, else the original.
  - For a far routine, use `call_far(seg, off, 0)`.
- Interrupt handlers: chain with `call_far(seg, off, 1)` (pushf + call far) or leave with `jmp_far`.
- `spend(n)` only matters where the CPU's speed is measured: the joystick loops, and busy-waits on the timer or the vertical retrace.
  - Elsewhere, the C running faster than the original is fine.
  - The rig's verifier compares state, not time, except that `icount` drives the emulated timer and joystick.
- Code that jumps into the middle of another routine, or shares a tail with it: convert the whole tangle as one function and register each entry point that is called from outside.
  - Use a small helper per entry if that is clearer.
  - A jump table (`jmp [bx+table]`) becomes a `switch` or an array of function pointers.
- Self-modifying code or code used as data: leave it as `call_asm` and write down why in a comment.

Readable from the start
-----------------------

- Name things by what they do: `draw_sprite`, not `sub_9D45`.
  - Put the original address in the marker, not in the name.
- Put a one-line comment above each routine saying what it does, and what goes in and comes out (`si = object`, `returns cf set if ...`).
- Variables go in your header as `#define name V8(0x1234)` with a short comment.
  - Use names, not raw addresses, in the code.
- Use `for`/`while`/`switch`, local variables and real expressions. Don't transcribe instruction by instruction.
  - Registers only have to be right at the return. Inside the routine use whatever C reads best.
- Keep the original's order of side effects that can be seen: port writes, video memory, memory other routines read.

Checking
--------

```bash
make -C rig
tools/verify.sh mm3          # every tests/mm3_*.txt with -v; must end with "0 differ" for each
```

- `-v` makes the rig run the original routine, then your C from the same state, and compare.
  - A mismatch lists the registers, flags and memory that differ.
  - The first 100 calls of each routine are checked per run (`-n N` to change).
- `rig/rig ... -c` runs the C for real. Use it to see the game still plays, with screenshots from `-s dir -e N`.
- `python3 tools/inventory.py mm3 cov.bin` lists the routines and whether the tests reach them.
  - `cov.bin` comes from running the rig with `RIG_COV=cov.bin`. Runs add to it.

A routine the tests never reach can't be checked, so make the tests reach it:
- Add a script `tests/<game>_<something>.txt` with key presses.
- Or use `<frame> poke <offset> <value>` / `pokew` lines, which write the game's data segment at a frame. Use them to set lives, the stage or a position, and get to bosses, deaths, menus and endings.
- If it can't be reached at all, say so in its comment: `/* not reached by the tests */`.

Waiting, and routines that never return
---------------------------------------

The rig and the client do their per-frame work in a callback the machine calls at every frame
end (`pc_on_frame`), wherever the program is. So a converted routine may run for as long as the
original did: the setup screen, the stage select, even the whole main loop.

- A busy-wait on something an interrupt changes (a key, a timer tick) becomes `while (...) idle();`.
  `idle()` lets time pass until an interrupt has been taken and its handler has run.
- `spend(n)` lets time pass and takes any interrupt that comes due, as the original would between
  two instructions.
- Exiting to DOS from C unwinds to the host with `longjmp` (`lift_on_exit`).

The verifier can't check a routine that waits for a key: it runs the original with interrupts
off, so the key never comes. Mark those `nocheck`, keep as much of their work as possible in
separate routines that it can check, and check the rest by running with `-c` and looking at the
screens.
