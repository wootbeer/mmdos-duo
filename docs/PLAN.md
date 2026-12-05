Plan
====

1. **Byte-matching decomp** - done. Both EXEs build from source to the shipped bytes (`tools/build.py`).
2. **Understand and name** - name routines and variables, comment them, turn data addresses into labels
   so the source can move. Keep `tools/build.py` matching after every change.
3. **Test rig** - working (`rig/`). Both games run in it from the setup screen into the stages in EGA,
   deterministic, with scripted input and screenshots. Next: check C code against it, function by function.
4. **C version** - nearly done (`game/`): all but the key-waiting screens and the main loops. Each routine is rewritten in C at its original address and
   checked against the original in the rig (`-v`). While the conversion runs, the C keeps the original
   interface (registers, variables at their addresses, `game/x86.h`); once a whole call tree is C, it
   moves to plain parameters and named structures. The assembly decomps stay as they are, for history.
5. **One client** - working (`client/`) on the 8086 core plus the C; next, the main loops in C so the core can go. Shared platform code on SDL2 (window, EGA/CGA/Tandy/VGA picture, PC speaker sound,
   input, timing, file loading), each game's logic on top, pick the game at start.
6. **Enhancements** - gamepad and remapping, scaling and filters, full screen, Steam Deck,
   Android (touch controls, folder picker), quality of life options, all off by default.
