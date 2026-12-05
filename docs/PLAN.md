Plan
====

1. **Byte-matching decomp** - done. Both EXEs build from source to the shipped bytes (`tools/build.py`).
2. **Understand and name** - name routines and variables, comment them, turn data addresses into labels
   so the source can move. Keep `tools/build.py` matching after every change.
3. **Test rig** - run the original code in an 8086 emulator with recorded input (keyboard, joystick, timer),
   so anything rewritten can be checked against it frame by frame, like the Mazeworld Duo rig.
4. **C version** - rewrite each game in readable C, function by function, checked against the rig.
   The assembly decomps stay as they are, for history.
5. **One client** - shared platform code on SDL2 (window, EGA/CGA/Tandy/VGA picture, PC speaker sound,
   input, timing, file loading), each game's logic on top, pick the game at start.
6. **Enhancements** - gamepad and remapping, scaling and filters, full screen, Steam Deck,
   Android (touch controls, folder picker), quality of life options, all off by default.
