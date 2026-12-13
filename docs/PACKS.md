# Replacement packs

A pack swaps the games' tiles and sprites for your own pictures, drawn by the Enhanced renderer.
Only what is drawn changes, not the game. This is the step-by-step; [EXTRAS.md](EXTRAS.md) has the
short version.

The pictures you start from come from your own game files, so keep dumps and packs to yourself.
The repository has none.

## How an image is known

Every tile (16x16) and sprite the game draws is known by a hash of its pixels (the game's own
colour numbers), written as 16 hex digits: `856d53c62e359b99`. So:

- An image is matched wherever it appears, in any stage, at any place.
- Each frame of an animation is its own image (the water's frames, Mega Man's run).
- A mirrored sprite is the same image. Draw it facing the way the dump shows; the game mirrors it.
- The cards draw differently: EGA (and VGA) images are not CGA images. A pack is for the card you
  play with (EGA looks best). `status` lists replacements the dump hasn't seen, which is what
  images for another card look like.

## 1. Dump

In the settings (F12, or the gamepad's Back/View button), Enhanced video: Renderer Enhanced, Dump
images On (`pack_dump = 1`). Play through what you want to redo. Every image that appears is
written once to `packs/<game>/dump/<hash>.png` at 1:1 in the colours shown, and listed in
`dump/index.txt` (hash, tile or sprite, size). Dumping again later only adds what is new.

`packs/` is next to the program, in the current folder or in `gamefiles/`, or wherever
`packs_folder` in `[video]` says. On Android it is `packs/` in the app's own storage.

## 2. Find the ones to redo

```
python3 tools/packs.py sheet packs/mm3
```

writes `packs/mm3/sheet.png`: every dumped image with its hash under it, tiles and sprites apart.
`tools/packs.py` needs only Python 3.

## 3. Paint

```
python3 tools/packs.py start packs/mm3 4
```

puts a copy of each dumped image not yet replaced, 4 times bigger (blocky), in
`packs/mm3/start/`: a canvas of the right size to paint over. Any size works (the image is scaled
to its place), but 2x, 3x or 4x the original, with Upscale at the same factor, is pixel-exact. Up
to 4096 pixels a side.

- Alpha below 128 is clear, 128 and up is drawn. The dump's clear pixels are the image's own.
- Sprites still go behind the foreground tiles where the game puts them there.
- Keep a sprite's feet and outline where the original has them: collisions are the original's,
  whatever the picture.

## 4. Try it

Move finished images from `start/` up into `packs/mm3/` (named `<hash>.png`), turn Replacement
packs On (`packs = 1`) and play. Images are read the first time they are needed. To see a changed
one, turn Replacement packs off and on again.

```
python3 tools/packs.py status packs/mm3
```

counts what is dumped, replaced and left, and warns about a replacement that isn't a whole
multiple of its original (stretched) or is too big (not used).

## What a pack doesn't change

Collisions, timing and sound, and the screens the games draw straight to the display (the setup
screen, the weapon menu's box), stay the original's. Under a menu the stage keeps your images. The
screen filters and colour looks apply on top.
