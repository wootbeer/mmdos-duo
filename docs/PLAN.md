# Status

## Done
- **Decomp.** Both EXEs, and MM1's five stage overlays, build from `decomp/` to the original
  bytes (`tools/build.py`).
- **C version.** Every routine of both games is plain C in `game/`, checked call by call against
  the original in the test rig (`rig/`, [CONVERTING.md](CONVERTING.md)). Code the two games do
  the same way is shared in `game/shared/`.
- **One program.** `platform/` on `engine/` plays both games with no original code running and no
  8086 interpreter. By default it gives the same state, picture and sound as the original, frame
  for frame ([ENGINE.md](ENGINE.md)).
- **Extras**, all off by default: the Enhanced renderer (smooth scrolling, widescreen, Wide,
  interpolation, upscaling, replacement packs), Enhanced sound and custom music, save states,
  quick restart and rewind, screen filters and colour looks, gamepad and touch controls, God
  mode ([EXTRAS.md](EXTRAS.md)).
- **Platforms.** Windows, Linux, Steam Deck and Android.
- **Release 0.1.0.** See [RELEASING.md](RELEASING.md).

## Next
- More quality of life options.
- A locked 60 Hz mode (the same speed on EGA, a different one on CGA; see ENGINE.md,
  "Measurements").
- The Enhanced renderer for the Tandy drivers, and for more of the screens that stay Original
  (titles, menus).
- Name more of the data in `decomp/`, so the assembly can move.
