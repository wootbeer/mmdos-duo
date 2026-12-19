# Extras

All of these are off by default and are in the settings. They can also be set in `mmdos-duo.ini`
(see [platform/mmdos-duo.ini.example](../platform/mmdos-duo.ini.example)) or on the command line.
Only Widescreen "Wide" changes how the games play; everything else only changes what you see or
hear.

## Enhanced video
Settings > Enhanced video, or `[video]` in the ini.

- **Renderer** (`renderer = enhanced`): rebuilds the picture from the game's tiles, map and
  sprites, so it can draw more than the original. Screens it can't rebuild (title pictures, the
  setup screen, text) are shown as the original draws them. The rest of this list needs it.
- **Smooth scrolling** (`smooth = 1`, in the ini only): the picture placed by the game's camera
  instead of the card's panning. The two differ only for a frame as a scroll starts or stops (the
  camera off the card's 4-pixel step), so it isn't in the settings. For smooth motion use
  Interpolation.
- **Widescreen** (`widescreen = 1`, "Dimmed sides"): 16:9, with more of the map shown dimmed at
  both sides (`side_dim`, 0 to 100). The game still plays on its 320-pixel screen.
- **Widescreen "Wide"** (`widescreen = 2`): **changes play.** The whole widescreen picture is the
  play area: enemies and shots count as on the screen out to its edges. Boss rooms fall back to
  Dimmed sides, as their arenas are one screen wide.
- **HUD** (`hud = edge`): with widescreen, the energy bars at the picture's edges.
- **Colors** (`card_colors = ega`): a game on CGA shown in EGA colours.
- **Interpolation** (`interpolate = 1`): on a display faster than 60 Hz, or at a Game speed under
  100%, pictures are drawn between the game's frames so motion is smooth. Set `refresh = 144` if your display's rate isn't found.
  Best with Upscale 2 or more, and with a Game slowdown (each game frame then lasts 2 or 3
  retraces, and the pictures between are interpolated).
- **Upscale** (`upscale = 2`, 3 or 4): the picture made bigger before the screen filter, sprites
  and tiles each with Scale2x/Scale3x (`scalenx`) or plain blocks (`nearest`).

## Game speed
`speed` in `[game]`, 50 to 120 percent, 100 by default: the whole game runs at that share of the
original's 60 frames a second. Play, animation, music and sound all slow down or speed up
together, and the game plays exactly the same, frame for frame; notes keep their pitch and only
last longer or shorter. The settings go in steps of 5; the ini takes any value, such as 117, the
pace of a VGA card (70 frames a second, how the games ran on a 486 with VGA). Custom music isn't
affected.

At a speed under 100% the game makes fewer than 60 frames a second, so use the Enhanced renderer
with Interpolation to keep motion smooth (at any refresh rate, 60 Hz too). Without it, frames are
shown for one or two refreshes, unevenly.

The games' own slowdown (F1/F2, `slowdown`) is a delay in each frame instead: it only slows a
frame once the delay makes it miss a retrace, so it jumps from full speed to half speed, and the
music keeps its tempo.

## Replacement packs
Every tile and sprite has a hash of its pixels. A pack is a folder of PNGs named by those hashes:
`packs/mm1/<hash>.png` and `packs/mm3/<hash>.png`, next to the program, in the current folder or in
`gamefiles/` (or `packs_folder` in `[video]`).

- **Replacement packs** (`packs = 1`): draws each image found in the pack instead of the game's,
  scaled to fit. Draw it at 2x, 3x or 4x and set Upscale to match for a pixel-exact fit.
- **Dump images** (`pack_dump = 1`): writes each tile and sprite seen to `packs/<game>/dump/`, to
  paint over. `tools/packs.py` helps, see [PACKS.md](PACKS.md).

The dumped images come from your game files, so keep them to yourself.

## Enhanced sound
Settings > Enhanced sound, or `[sound]` in the ini. The games' sound is the PC speaker, one sound
at a time. Enhanced plays the same notes on the program's own voices.

- **Sound path** (`enhanced = 1`)
- **Channels** (`channels = 1` to `8`): more than one sound at a time
- **Instruments** (`instruments = 1`): a softer sound for each kind (shots, hits, blasts, items,
  menus, other), picked from Square, Pulse 25%, Pulse 12.5%, Triangle and Soft
- **Chorus** (`chorus = 1`)
- **Positional stereo** (`positional = 1`): sounds panned by where they are on the screen

## Custom music
Your own tracks over the games' screens: title, setup, stage select, each stage and boss, each part
of Wily's stage, weapon menu, pause, game over and the ending. The games' sound effects still play
over it.

1. Put the tracks (OGG, MP3, FLAC or WAV) in a `music` folder next to the program, in the current
   folder, or in `gamefiles/`. On Android, put it in the folder you pick in the launcher.
2. List them in `[music]` in `mmdos-duo.ini`, or in `music.ini` in the music folder.
3. Turn on Custom music in the settings.

```
[sound]
music = 1
music_volume = 70
music_duck = 60          ; music goes down to 60% while a sound effect plays (100: never)

[music]
title = title.ogg
stage_select = select.mp3
stage = stage.ogg@4.0            ; any stage not listed below; loops back to 4.0 s
boss = boss.ogg                  ; any boss not listed below
mm3.stage.sewer = sewer.flac
mm3.stage.sewer.boss = sewer-boss.ogg
mm3.stage.wily = castle.ogg@12.5-95   ; plays to 95 s, then back to 12.5 s
mm3.stage.wily.8 = final.ogg     ; the last part of Wily's stage
mm1.stage.wily.boss = final.ogg
death = none                     ; silence
game_over = gameover.ogg
ending = ending.ogg
```

A key is `<game>.<screen>`, or `<screen>` for both games. The most specific one wins.

- Screens: `setup`, `title`, `stage_select`, `wily_intro`, `stage`, `boss`, `stage_clear`,
  `death`, `weapon_get`, `weapon_menu`, `pause`, `game_over`, `ending`
- Stages, by name, Robot Master or number: Mega Man `sonic` / `sonicman` (1), `volt` /
  `voltman` (2), `dyna` / `dynaman` (3), `intro`, `wily`; Mega Man 3 `oilrig` / `bitman` (1),
  `ocean` / `sharkman` (2), `tanker` / `waveman` (3), `refinery` / `oilman` (4), `sewer` /
  `blademan` (5), `city` / `torchman` (6), `wily` (parts 1 to 8: the six Robot Masters again,
  then the Doc Bot, then Dr. Wily)
- A value is a file name, with an optional loop `@start` or `@start-end` in seconds, `none` for
  silence, or `keep` to keep what is playing

Unlisted, the weapon menu and pause keep the track that is playing; other screens are silent.
