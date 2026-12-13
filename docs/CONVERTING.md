# Converting routines to C

Every routine of both games is in C (`game/`), at the routine's original address, and checked
against the original in the test rig. This is how that code is written and checked. The assembly
in `decomp/` is never changed by this work.

The C started as register-style code that kept the original's interface (registers as arguments
and results, the flags callers test, variables at their addresses), so C and assembly could call
each other. It is now plain C (parameters, results, structs), with a thin register wrapper per
routine that only the rig builds, so the rig still checks it call by call. See [Plain C](#plain-c).

## Where things are

- `game/x86.h`: the machine as C sees it.
  - Registers `ax`..`di`, `al`..`bh`, `ds`, `es`, `ss`; flags `set_cf`, `set_zf`, `get_cf`.
  - Memory: `V8`/`V16` in the game's data segment (lvalues), `M8`/`M16`/`SET8`/`SET16` for any
    `seg:off`.
  - Ports `inb`/`outb`; `dos_int`, `call_asm`, `call_far`, `jmp_far`, `spend`.
- `game/mm1/`, `game/mm3/`: the games. `mm1.h`/`mm3.h` hold the shared names.
- `game/shared/`: code both games use.
- `game/<game>/lifted.c` is generated from the `@lift` markers (`tools/gen_lifted.py`). Never
  edit it.
- The data segment: MM3's one segment (DS = CS); for MM1 the code segment `0FFA`, whose start
  holds the variables the code reaches with `cs:`.

## The @lift marker

```c
// @lift 5F0A near
/* next random number in ax (dx kept) */
void rand_next(void)
{
    ...
}
```

- The marker gives the offset in the code segment and how the routine returns: `near`, `far` or
  `iret`. The function is `void name(void)` and follows within a few lines.
- Another segment, relative to the load segment: `// @lift 0000:8838 far`.
- An MM1 overlay routine (stage `.BIN` files, loaded at 2FB0) names its overlay:
  `// @lift 2FB0:0123 far overlay=SONIC`. It is used only while the loader has said that overlay
  is loaded (`lift_overlay("SONIC")`).
- `nocheck`: the routine waits for a key. The verifier runs the original with no interrupts, so
  it would hang. It runs as C under `-v` without being compared. If the original doesn't return
  within 100 million instructions, that call is reported as not checked anyway.
- `timed`: the routine charges its own time with `spend(n)` (see [Time](#time)).
- `plain=name`: the plain function that does the work (see [Plain C](#plain-c)).
- `entry`, `machine`: see [One source, two builds](#one-source-two-builds).
- Both games link into one program, so a name must not be used by the other game too. Give MM1's
  routines an `mm1_` prefix when in doubt.

### Rules

- A routine must leave everything as the original does: every register, memory, ports, video
  memory, DOS state.
- Only CF and ZF are compared by default (`-vf` compares all flags). Set them wherever a caller
  could test them after the return, as the last flag-setting instruction would.
- Code that jumps into another routine or shares a tail with it: convert the tangle as one
  function and register each entry point called from outside.
- A jump table (`jmp [bx+table]`) becomes a `switch` or an array of function pointers.
- Keep the original's order of visible side effects: port writes, video memory, memory other
  routines read.

### Readable

- Name things by what they do: `draw_sprite`, not `sub_9D45`. The address goes in the marker.
- A one-line comment above each routine: what it does, what goes in and what comes out.
- Variables as `#define name V8(0x1234)` with a short comment. No raw addresses in the code.
- Use `for`/`while`/`switch`, locals and real expressions. Don't transcribe instruction by
  instruction.

## Time

The C costs no emulated time itself. Under `rig -c` and in the program, each converted routine
charges the instructions the original spent in it, so the game runs at the original's speed and
the screens come at the same frames.

- The charges are in `game/<game>/costs.txt`, made by `python3 tools/gen_costs.py mm1|mm3` from
  runs of the original over the test scripts (`RIG_MEASURE`). A routine is charged its own
  instructions plus those of the converted routines its C calls directly. Rerun it after
  changing which routines call which.
- Where the time depends on the data (a loop over a length, a decompressor) or on where a frame
  ends inside the routine, mark it `timed` and call `spend(n)` with the original's counts, path by
  path. The table charges nothing for it.
- `spend(n)` lets time pass and takes any interrupt that comes due. Busy-waits on a timer tick or
  a key become `while (...) idle();`.
- `RIG_TIMECHECK=1 rig/rig ... -v` prints, per routine, the original's instructions per call
  against what the C charges. A timed routine should be exact.
- `python3 tools/timing.py mm1|mm3 [script...]` compares the screens of `-c` runs with the
  original's at every frame.
- `python3 tools/c_calls.py mm1|mm3 [--client]` lists the direct calls the cost table is built
  from. It must print the same before and after a change (and the same with `--client`).

The verifier compares state, not time.

## Checking

```bash
make -C rig
tools/verify.sh mm3          # every tests/mm3_*.txt with -v; must end "0 differ" for each
```

- `-v` runs the original routine, then the C from the same state, and compares. A mismatch lists
  the registers, flags and memory that differ. The first 100 calls of each routine are checked
  (`-n N` to change; `-n 10000000` checks every call).
- `rig/rig ... -c` runs the C for real. Screenshots with `-s dir -e N`, screen hashes with `-H`.
  `RIG_ASM=1` counts original instructions run (there are none).
- `RIG_VCOUNT=1` lists how many calls of each routine were checked.
- `RIG_COV=cov.bin` records which code ran; `python3 tools/inventory.py mm3 cov.bin` lists the
  routines and whether the tests reach them.
- The program has no interpreter: a `call_asm`, `call_far`, `jmp_far` or interrupt vector that
  reaches code with no C version stops it with the address.

A routine the tests never reach can't be checked. Make the tests reach it:

- Add a script `tests/<game>_<something>.txt` with key presses.
- Or use `<frame> poke <offset> <value>` / `pokew` lines, which write the game's data segment at a
  frame: set lives, the stage or a position to get to bosses, deaths, menus and endings.
- If it can't be reached at all, say so in its comment: `/* not reached by the tests */`.

A routine that waits for a key (`nocheck`) is checked by its screens (`rig -c -H`). Keep as much of
its work as possible in routines the verifier can check.

### What the verifier compares

At the routine's return (`eng_image_snap_diff` in `engine/image.c`), the original's machine
against the C's:

- the eight registers `ax cx dx bx sp bp si di`, the segment registers and `ip`;
- CF and ZF (with `-vf` also SF, OF and PF);
- all of memory except the 4 KB below the stack pointer;
- the EGA planes, latches and registers, the timer's divisors and port 61h, the PIC, the keyboard,
  the video mode, DOS memory blocks, open files' positions, and whether the program has exited.

Not time, nor the stack below `sp`. So a wrapper must leave even accidental registers (a loop
counter, the last box compared), and memory must be exactly the original's, even variables
nobody reads again.

### Checking a change

1. `make -C rig` with no warnings; `python3 tools/c_calls.py <game>` (and `--client`) the same as
   before.
2. `tools/verify.sh <game>`: 0 differ on every script.
3. `rig -c -H` on every script: the same screen hashes as before (`tools/timing.py`, or
   `tools/reference.py check`). `RIG_ASM=1`: 0 original instructions.
4. `make -C platform` and the CMake build with no warnings; the program's `--shot`, `--wav` and
   `--state` the same as the previous build's.

## Plain C

Each routine is in two parts:

```c
/* move the object sideways by step: friction, conveyors and moving platforms first, ... */
Mm3Move obj_move_x(Mm3Obj *o, int16_t step)
{
    ...                                     /* plain C: no registers, no flags */
}

#if GAME_LIFT
// @lift BBDD near plain=obj_move_x
/* si = the object, cx = the move: cx = the move made, dh = damage, dl = the wall bit ... */
void move_x(void)
{
    Mm3Obj *o = obj_at(si);
    Mm3Move r = obj_move_x(o, cx);
    cx = r.move; bx = r.speed; ...         /* the registers and flags the original leaves */
}
#endif
```

- The **plain function** does the work. It takes what the routine reads as parameters (the object
  as a pointer, not si), returns what callers use, and calls other plain functions directly.
- The **wrapper** is the `@lift` function, the rig's only. It reads the inputs from the registers,
  calls the plain function and leaves every register and flag as the original does. Register code
  (`call_asm`, driver tables, handler tables, interrupts) reaches the routine through it, and the
  verifier checks it.
- A plain function can be `static` when only its file calls it. Otherwise its name must be unique
  across both games, and it goes in the header.
- The register names are macros. Never use them as names: `int16_t dx` does not compile.

### Which wrappers are checked

The verifier sees a routine only when the machine reaches its address (through `call_asm`,
`call_far`, a jump table or an interrupt) while no other check runs. A routine only plain C calls
is never run as a wrapper, so its wrapper is never checked: write it to the routine's documented
outputs. Wrappers that register code reaches must be exact.

### Writing an exact wrapper

- Registers the original sets *before* its last call into register code, which that code keeps:
  set them before calling the plain function.
- Registers the original sets after: set them after, from the plain result, or worked out again
  from memory with pure reads.
- Flags: the helpers (`flags_cmp16(a, b)` and so on) on the same values.
- A callee's leftovers: a helper that sets what the callee leaves (`sound_regs(n)`).
- Leftovers of a loop's last turn: the wrapper runs the loop, one plain call per turn, and sets
  the registers after each (`shots_update`, `enemy_touch`).
- Results only the wrapper needs go in the result struct (`Mm3Move`), named for what they are.

### Calls

- Where the original called a routine, call its plain function, by the same name everywhere.
  Where the original worked the same thing out in place, do so too.
- `tools/c_calls.py` follows `plain=`: a call of the plain function from anywhere but its own
  wrapper counts as a direct call of the routine. So each wrapper needs its own plain function,
  and a plain function shared by several routines (MM3's four item placers) has no `plain=` on
  any of them.
- Where the original's callee charged its own time (a call through the machine), call the plain
  function inside `CHARGED(wrapper, call)`:
  `CHARGED(obj_set_box, obj_box_from_frame(s, s->anim));`. `c_calls.py` does not count what is
  inside it.
- Code moved into `game/shared/` calls the games' routines through a function the game passes
  (`ShTileFn`, a blit callback), named in the game's file, so `c_calls.py` (which reads only
  `game/mm1` and `game/mm3`) still sees the call. Don't put such functions in a rules struct: its
  initialiser would add calls. An untimed game must not call `spend(0)`, which still polls.

### One source, two builds

The same `game/` source builds twice. The rig (`GAME_LIFT`, `rig/Makefile`) has the wrappers,
the calls through the machine and the register leftovers. The program has none of that. A game's
header says `#define GAME_PLAIN`; there the register names don't exist outside `#if GAME_LIFT`, so
using one is a compile error. Files of the machine's interface (interrupt handlers, the program's
entry and exits, DOS and BIOS calls, `game/shared/machine.c`) say `#define GAME_MACHINE` before
their first include and keep the registers in both builds.

- A wrapper goes in `#if GAME_LIFT ... #endif`. Its record stays in both tables (the program
  charges by it). `tools/gen_lifted.py` refuses a wrapper outside `#if GAME_LIFT` in a
  `GAME_PLAIN` game unless it is an `entry` (the machine enters it by address: interrupt
  handlers, the start, a far jump's target) or `machine` (register code by nature).
- A leftover only the verifier reads: `REGS(dx = 0)`. Helpers that only set registers (`*_regs`)
  go in `#if GAME_LIFT`.
- A call the rig makes through the machine and the program as plain C, charged the same:
  `VIA(call_asm(A_UPDATE_SHOTS), update_shots, mm1_shots_frame());`. The rig calls the wrapper,
  the program the plain function: `m = VIA_REGS(obj_move_x_regs, obj_move_x)(o, step);`. Found by
  address: `CHARGED_BY(lift_at(seg, off), call)`.
- The video driver: `DRV(slot, op)` calls the driver's operation (`Mm3VideoDriver`,
  `Mm1VideoDriver`), charged as the routine the game's table has at that slot. `DRV_ARG` also
  gives the engine what the original has in di; `DRV_GET` keeps the result.
- A register another routine left that plain code reads is a result: return it
  (`mm1_wait_for_space()` returns the buttons). Where a leftover carries through several routines
  before it reaches memory, it is a value the plain code carries (MM1's `OvlLeft`, below).
- Dispatch by address becomes a table of functions: MM3's object handlers (`mm3_*_handlers`, run
  by `mm3_handler_run`), MM1's overlay routines (`ovl_*_routines`).

### Data

- Structs over the emulated memory, laid out byte for byte: declare them with `GAME_VIEW` (packed,
  may_alias), assert their size, get a pointer from the offset: `Mm3Obj *o = obj_at(si)`, back
  with `obj_off(o)`. Signed fields are `int16_t`/`int8_t` (speeds); positions stay `uint16_t`.
- Single variables as named macros, `VS16`/`VS8` for signed ones; tables as function-like macros.
- Other segments through a view from the segment (`mm3_map()`), not from `es`.
- Constants as `#define` or `enum`: bits (`STATE_LADDER`), frames (`ANIM_JUMP`), sounds
  (`SOUND_HURT`).
- Put each `GAME_VIEW` struct between `GAME_VIEW_BEGIN` and `GAME_VIEW_END`, or MSVC won't pack
  it. `tools/check_views.py` checks that.

### Safe points (save states)

A save state starts the game's C again, and the C keeps its loops, so a run can only start again
where its call chain is known: a **safe point** (`game/resume.h`). Each game has a few, in the
loops a player spends time in: the play loop's frame, the weapon menu, the pause and the stage
select (`MM3_AT_*` in `game/mm3/main_loop.h`, `MM1_AT_*` in `game/mm1/menus.h`).

- In the loop, `game_safe_point(MM3_AT_PLAY);` where nothing lives in C locals. It changes
  nothing in the rig.
- Each function on the chain from the main to that loop starts with
  `if (game_resume.point == X) goto label;`. The function holding the loop clears the point with
  `game_resume_at(X)` at the label.
- A local that lives across the safe point becomes a file static in the game's `saved` list
  (`GameVar`, e.g. MM1's `played`).
- A `CHARGED` call a run can start again in is `CHARGED_AT(label, wrapper, call)`, so a resume
  doesn't charge it twice.
- `game_event(GAME_EV_STAGE)` where a stage starts (for quick restart).

Check a new safe point: defaults unchanged (`--shot`, `--wav`, `--state`), the verifier unchanged,
and a save inside it loaded (`--save-at F file`, `--load file`) gives the same trace, picture and
sound from F on.

### Tests of the view's edges (Wide)

Widescreen "Wide" ([ENGINE.md](ENGINE.md), "Widescreen \"Wide\"") widens the play area, so every
test that decides by the view's left or right edge takes the view's extension each side, 0 for the
original. The engine sets `game_view_extra` (`game/shared/view.h`); each game reads it through
`mm1_view_extra()` / `mm3_view_extra()` (`game/<game>/wide.c`), which give 0 where Wide falls back.

- Add the extension where the edge's constant is used: `0x140` → `0x140 + mm1_view_extra()`. With
  0 the expression must be the original's to the bit: keep its arithmetic (unsigned, its wrap),
  or branch on 0 when the wider test needs other arithmetic.
- Only the plain function changes. The hook is not a converted routine, so `c_calls.py` and the
  timing don't see it, and the verifier runs with 0.
- Add the test to the table in ENGINE.md. A test that is not about the view (an AI distance) is
  listed too, as not hooked, with why.

## MM3 notes

- **Enemies** (`enemy.h`) are object handlers, so every wrapper is checked, and what a handler
  leaves in the registers comes from whatever it called last. Their plain functions make each
  call through a step that also leaves the callee's registers (`obj_move_x_regs`,
  `touch_player_regs`, ...), and set registers their own code leaves, marked
  `(as the original leaves it)`. They return how they ended (`ENDED(cf, zf)`, `ENDED_BY_STEP`);
  the wrapper (`ENEMY_RUN`) sets the flags.
- The walkers' plain functions share the name `walker_frame` in `enemies.c` and
  `enemy_walkers.c`, so `c_calls.py` and `costs.txt` stay as they were. Fixing that is a timing
  change, for its own commit.
- **Video drivers** are reached through the table at 5E09, so every wrapper is checked. Where a
  driver's loop calls a shared routine through registers (`ega_anim_tile`), the plain loop sets
  them before each call and the wrapper rebuilds what the last call left (`video_anim_regs`).
- **Level files** (`level_files.c`, `level_begin.c`, `disk_errors.c`, `level_files.h`): the LZW
  decoder is `lzw_byte()`, `lzw_word()`, `lzw_unpack_to()`. The fatal path calls
  `level_file_fatal(why)`, which runs the fatal screen and unwinds with `lift_on_exit`. Before each
  driver call in a loader the registers are set as the original has them (`unpacked_regs`). DOS
  and BIOS calls are small register helpers (`dos_open`, `dos_read`).
- **Main loop and menus** (`mm3_main`, `menus.c`) are `nocheck`. Their plain functions
  (`setup_choose`, `stage_choose`, `weapon_menu_run`, `quit_asked`) return results. The game's
  routines they run stay `call_asm` in the rig, since that is where the verifier checks them. The
  stage flow (`player_dying`, `boss_beaten`, `stage_start`) is checked and returns how the frame
  ended (`DYING_*`, `BEATEN_*`). The keyboard and timer handlers keep every register; their work is
  in `sys_key` and `sys_tick`.

## MM1 notes

MM1 keeps its data in several segments, so its views take a segment:

- **0FFA, the code segment** (`SEG_CODE0`, `game_dseg`): the variables, the player, shots and
  explosion pieces (`Mm1Obj`, 1Ch bytes: `mm1_player()`, `mm1_shot(i)`), the player's frames
  (`Mm1Frame`) and the sprite queue (`mm1_sprq()`). `V8`/`V16` read this segment.
- **0000, the data segment** (`SEG_DATA0`): the row table, the screen and camera (`Mm1Screen` at
  87F0), the tile tables (`Mm1Tiles` at 89F4) and the map (8DF4, `map_cell(i)`).
- **2FB0, the overlay**: an overlay's enemies are `Mm1Obj`s in its own segment, with their frames
  there too. So functions that move, draw or collide an object take the segment and the object:
  `mm1_obj_move_x(seg, o, step)`, `mm1_sprite_queue(seg, o, frame, mode)`.

- The player's routines return small structs (`Mm1Move`, `Mm1Queued`, `Mm1Fire`, `Mm1Touch`), with a
  `*_regs` helper each for the wrapper. The CGA and Tandy drivers keep more registers than EGA's,
  so `update_player` sets them before calling the driver; `-n 10000000` shows the ones the
  100-call default misses.
- **Video drivers** (`vdrv.h`): an `Mm1VideoDriver` each, a plain function per operation, reached
  through the table at 137C, so all wrappers are exact. Where the original leaves data-dependent
  registers, the wrapper works them out again from memory. The timed routines keep their
  `spend()` calls where the original's instructions were.
- **Loaders, screens and the main loop** (`files.h`, `menus.h`): loaders take the file name,
  segments and room and return the error letter (`mm1_load_picture`, ...). The screens that wait
  for keys are `nocheck` and return results (`mm1_setup_run`, `mm1_stage_choose`). Routines the
  verifier only sees from there are still called by address in the rig (`mm1_call_load_sprites`,
  `mm1_call_cf`), so `-v` keeps checking them.

### MM1's overlays

The five stage overlays (`overlay_<name>.c`, `// @lift 2FB0:xxxx far overlay=NAME`) and what they
share (`overlay_common.c`, `overlay_enemies.c`, `overlay.h`). `overlay_secur.c` is the smallest
example.

**Why they are different.** The game calls an overlay's five entries far (start position, can
break, touch, the screen transition, enemies), and the verifier checks those. Nothing else in an
overlay is reached except from its own C. But an entry's registers at its return are whatever the
original's last enemy left there. So in the rig the registers are set as the original leaves them
*as it goes* (`REGS` lines), and where such a leftover reaches memory or a decision, the plain
code carries it as a value, in both builds.

**The routines.** Each is a `static` plain function. The rig's wrappers are at the end of the file
in `#if GAME_LIFT`, calling through rig-only helpers (`ovl_event_regs`, `ovl_end_regs`,
`ovl_touch_regs`, ...). Each file ends with the routines the game and the overlay reach by offset,
typed:

```c
{ .off = 0x0721, .enemies = secur_frame }, ..., { .off = 0 }
```

with `.start`, `.can_break`, `.touch`, `.enemies`, `.event`, `.end` and `.restart`.
`ovl_run_event(off, t, cam)`, `ovl_run_end(off, t)` and `ovl_run_restart(off)` run one by its
offset, as the original's `call [var]` does. The game's entries (`mm1_stage_start`,
`mm1_stage_touch`, `mm1_stage_enemies`, ...) call the typed function in the program,
`CHARGED_BY` its record.

**What carries between routines:**

- **An event's answer** (`void fn(Mm1Transition *t, const OvlCamera *cam)`): the state (0 over,
  1 stage over, 80h wait, C0h walk the player too), with 80h a tile and its place. Set with
  `ovl_answer(t, state)`, `ovl_answer_wait`, `ovl_answer_tile`, `ovl_answer_walk`,
  `ovl_gate_step(g, t)`. An event's end (`void fn(Mm1Transition *t)`) runs inside the next event's
  first step.
- **The entries' answers**: `OvlStart`, an `int` (can break), `Mm1Touched`, and `OvlFrame` from
  the enemies (over, and the boss's place).
- **What the original has in ah and bx** during the enemies' frame (`OvlLeft ovl_left`). It
  reaches the game at SECUR's and Wily's end (the boss's place) and in DYNA's rocks and jets (they
  collide as kind `ah ^ C0h`: the original's `xor` where a `mov` was meant). It is kept from the
  game routines' plain results (`leftovers.c`: `mm1_queue_ax`, `mm1_collide_bx`, ...) and the
  overlay's own code (`ovl_leaves_ax`, `ovl_leaves_ah`, `ovl_leaves_bx`).
- **Flags kept in a register**: a `pushf` after queue_sprite is `ovl_queue_pushf(q)`.
- Everything else the original leaves only reaches the rig's checked entries: `REGS(...)` lines.

**The game's routines** are called through helpers in `overlay.h` that call the plain function,
leave the wrapper's registers (rig) and keep `ovl_left`: `ovl_queue`, `ovl_move_x`, `ovl_move_y`,
`ovl_sound`, `ovl_collide_obj`, `ovl_draw_bar`, `ovl_draw_tile`. An object routine starts with
`OvlSaved s = ovl_enter();` and ends with `ovl_loop_end(first, last)` and `ovl_leave(s)`. Loops
run `for (Mm1Obj *o = ovl_obj(FIRST); o <= ovl_obj(LAST); o++)`.

**Finding leftovers**: in `decomp/mm1/overlays/<NAME>.ASM`, after an object's turn, what can reach
the end if every later object is inactive. collide_with_player sets every register but bp, so
what came before it is dead.

**Save states**: the overlays keep no C state from frame to frame.

Check with `-v -n 10000000` on the MM1 scripts (`mm1_ovl_<name>`, `mm1_p2_<name>`,
`mm1_loop_select_*`; SECUR runs in the setup and `p1` scripts).
