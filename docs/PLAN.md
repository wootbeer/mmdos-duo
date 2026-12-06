Plan
====

1. **Byte-matching decomp** - done. Both EXEs build from source to the shipped bytes (`tools/build.py`).
2. **Understand and name** - name routines and variables, comment them, turn data addresses into labels
   so the source can move. Keep `tools/build.py` matching after every change.
3. **Test rig** - working (`rig/`). Both games run in it from the setup screen into the stages in EGA,
   deterministic, with scripted input and screenshots. Next: check C code against it, function by function.
4. **C version** - done (`game/`): every routine of both games, MM1's stage overlays included, is plain C
   (parameters, results, typed views over the game's data, named constants; docs/CONVERTING.md, "Plain C").
   Each keeps a thin wrapper at its original address, so the rig still checks it call by call against
   the original (`-v`), and the emulated time is unchanged. No original instruction runs. The assembly
   decomps stay as they are, for history.
5. **One program** - working (`platform/` on `engine/`): all C, built without the 8086 interpreter (the emulated PC's memory,
   registers, video, timer and DOS files remain, and the cost tables pace it); next, pace CGA by frames. Shared platform code on SDL2 (window, EGA/CGA/Tandy/VGA picture, PC speaker sound,
   input, timing, file loading), each game's logic on top, pick the game at start.
6. **Enhancements** - all off by default. Done: gamepad and remapping, full screen, Android (touch
   controls, folder picker), a settings menu (F12, Back, MENU; the game waits; saved to the ini),
   an OpenGL renderer (GL 2.1 / GLES 2, SDL_Renderer fallback) with Display (4:3, stretch,
   integer), screen filters (LCD, CRT, CRT curved, scanlines, xBR), colour looks and brightness,
   and the PC speaker as a band-limited square with optional speaker tone, soft tone, stereo
   width, reverb and bass boost. Next: Steam Deck, more quality of life options.
7. **One engine** - next; the design and phases are in [ENGINE.md](ENGINE.md): pull what both games do alike into shared
   code (objects, tile collision, the sprite queue, sound, level and file loading), then retire the
   emulated PC: each game draws into a modern framebuffer instead of emulated EGA/CGA/Tandy memory,
   and sound goes through a mixer instead of a speaker callback. That opens widescreen, smooth
   scrolling, sharper sprites, richer instruments for the music and positional sound, all off by
   default like the rest. The decomps and the call-by-call checks against them stay, for history
   and as the reference. Code the two games share exactly is merged into one shared version as we go,
   checked against both originals.
