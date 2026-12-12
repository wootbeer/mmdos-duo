# Replacement packs: a how-to

A pack swaps the games' tiles and sprites for your own pictures, drawn by the Enhanced renderer.
Nothing in the game changes: only what is drawn. This is the step-by-step; the README's
"Replacement packs" is the short version.

The pictures you start from come from your own game files, so keep dumps and packs to
yourself. The repository carries none.

## How an image is known

Every tile (16x16) and sprite the game draws is known by a hash of its pixels, the game's own
colour numbers, written as 16 hex digits: `856d53c62e359b99`. So:

- An image is matched wherever it appears, in any stage, at any place.
- Each frame of an animation is its own image (the water's frames, Mega Man's run).
- A mirrored sprite is the same image: draw it facing the way the dump shows; the game mirrors
  it.
- The cards draw differently: EGA (and VGA) images are not CGA images. A pack is for the card
  you play with (EGA looks best); `status` lists replacements the dump has not seen, which is
  what images for another card look like.

## 1. Dump

In the settings (F12, or the gamepad's Back/View button), Enhanced video...: Renderer
Enhanced, Dump images On (`pack_dump = 1`). Play through what you want to redo. Every image that appears is
written once to `packs/<game>/dump/<hash>.png` at 1:1 in the colours shown, and listed in
`dump/index.txt` (hash, tile or sprite, size). Dumping again later only adds what is new.

`packs/` is next to the program (in the current folder, or in `gamefiles/`, are found too), or
wherever `packs_folder` in `[video]` says. On Android it is `packs/` in the app's own storage.

## 2. Find the ones to redo

```
python3 tools/packs.py sheet packs/mm3
```

writes `packs/mm3/sheet.png`: every dumped image with its hash under it, tiles and sprites
apart. (`tools/packs.py` needs Python 3 and nothing else.)

## 3. Paint

```
python3 tools/packs.py start packs/mm3 4
```

puts a copy of each dumped image not yet replaced, 4 times bigger (blocky), in
`packs/mm3/start/`: a canvas of the right size to paint over. Any size works (the image is
scaled to its place), but a whole multiple of the original, 2x, 3x or 4x, with Upscale at the
same factor in the settings, is pixel-exact. Up to 4096 pixels a side.

- Transparency: alpha below 128 is clear, 128 and up is drawn. The dump's clear pixels are
  the image's own clear ones.
- Sprites still go behind the foreground tiles where the game puts them there.
- Keep a sprite's feet and outline where the original has them: the game's collisions are the
  original's, whatever the picture.

## 4. Try it

Move finished images up from `start/` into `packs/mm3/` (named `<hash>.png`), turn Replacement
packs On (`packs = 1`) and play. Images are read the first time they are needed; to see a
changed one, turn Replacement packs off and on again in the settings.

```
python3 tools/packs.py status packs/mm3
```

counts what is dumped, replaced and left, and warns about a replacement that is not a whole
multiple of its original (stretched) or too big (not used).

## What a pack does not change

The stage outside the picture (collisions, timing, sounds) and the games' own screens drawn
straight to the display (the setup screen, the weapon menu's box) are the original's. Under a
menu the stage keeps your images. The screen filters and the colour looks apply on top.
