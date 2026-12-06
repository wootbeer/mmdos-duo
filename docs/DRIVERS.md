Video drivers: what the scene tap must see
==========================================

Phase 0, P0.e ([ENGINE.md](ENGINE.md)). Both games draw only through their driver's table of
routines (MM1: 17 entries at code 137C, `vdrv.h`; MM3: 19 at 5E09, `video.h`), filled by the init
of the driver the setup chose. The Phase 2 scene tap hooks these entries. This is what each one
draws, where, and the quirks a renderer that rebuilds the picture from the game's state has to
copy.

Which drivers run
-----------------

- **The setup's TANDY choice gives the CGA driver in both games.** MM1's setup maps it to the same
  video flags as CGA; MM3's table at 5054 points TANDY at the CGA init (7EFA). The Tandy drivers
  only run where a test patches them in (`mm1_p1_tandy`, `mm1_p1_menu_tandy` patch the start-up
  call; `mm3_p1_tandy`, `mm3_p1_cga_options` point a running CGA game's table at them). MM3's Tandy
  driver could not work as shipped (it allocates none of the blocks the game loads into and leaves
  three table entries unset, `video_tandy.c`). So the cards that matter are EGA (and VGA, which is
  the EGA driver with a flag) and CGA; Tandy is a curiosity, and the CGA+Tandy scripts the only
  references for it.
- **The palette is set once, at the driver's init**: EGA with int 10h AX=1002h (MM1 the table at
  code 115D, MM3 at 5078), Tandy through the video array (MM1 114D, MM3 5068), CGA mode 4's BIOS
  default (palette 1). Neither game changes a colour during play: flashes (boss defeat, MM1's
  Sonic and Volt flashing tiles) are tile or sprite changes. A "Look" can be a fixed palette per card.
- Text mode only for the setup screen (MM1 mode 2, MM3's own) and the exit messages.

The pages
---------

| | MM1 EGA | MM3 EGA | CGA (both) | Tandy (both) |
|---|---|---|---|---|
| Mode | 0Dh, 42-byte (336-pixel) rows, 192 lines shown | 0Dh, 336x224 virtual screen | 4; pages are 336-wide buffers in DOS memory (84 bytes a row) | 9; buffers of 168 bytes a row |
| Pages | three in video memory, rotating (`ega_next_page`) | two in video memory, the next one 24C0h on | MM1: two buffers, the shown one copied to B800 each frame; MM3: pages with their background copy at +4980h | two buffers with background copies, copied to the four banks |
| Tiles | in video memory (A000:67F0 / A000:6E40), copied with the latches; masks in the data segment / block 592A | | in the data segment (MM1 190h) or a block (MM3) | buffer 0 / a block |
| Fine scroll | display start + attribute panning (4-pixel steps) | the same | none: the buffer copy starts at the camera's byte (4-pixel steps) | 2-pixel steps |

The frame (both games, `mm1_frame_end`, MM3 `frame_finish`): the screen struct holds two views
(MM1 `shown`/`back` at data 87FE/8810, MM3 `cur`/`next` at 594A/595C). During a frame:

1. the animated tiles in view are drawn onto the frame's page (MM1 `drv_anim_tiles` 1394, from the
   main loop; MM3 `DRV_ANIMATE_TILES` 5E1F), paced by `tick` and `phase[4]` (MM3: off with
   Animation off);
2. the scroll (MM1 1384/138A, MM3 `DRV_SCROLL` 5E15) copies the frame's page (still without
   sprites) into the next page, shifted a tile when the camera crossed one, with its mask copy, and
   draws the new edge's tiles: the next page's background is built from this one's. It is called
   every frame, even with no move;
3. map changes (a block broken, MM1's flashing tiles and closing ladders, MM3's boss doors) are
   drawn with the map-tile entry (MM1 1384 far, MM3 `DRV_DRAW_MAP_TILE` 5E11) into the **next**
   page, after the copy: on the screen they appear a frame later than in the map;
4. the energy bars (MM1 138C far, from the player and the overlays' bosses; MM3 `DRV_DRAW_BAR` 5E17)
   are drawn onto the frame's page after the scroll's copy, so they are never copied: redrawn
   every frame;
5. at the frame end the sprite lists are drawn (back list, the single slot, front list), each
   entry through the sprite entry (MM1 1390, MM3 5E19), behind the foreground tiles through the
   page's mask copy unless masking is off, then `show` (MM1 1392, MM3 `DRV_SHOW_PAGE` 5E1D) sets the
   display start and panning in the retrace (EGA; it waits for the retrace) or copies the buffer
   to B800 (CGA, Tandy), and returns the page for the next frame; the next view becomes
   the current one.

Quirks the tap must see
-----------------------

- **Sprites are converted and mirrored in place.** The loaders hand each sprite to the driver
  (MM1 `drv_prep_sprite` 137E, MM3 `DRV_CONVERT_SPRITES` 5E0B), which turns it into the card's format
  in place (EGA: adds a copy shifted 4 pixels). Drawing a sprite that faces the other way than
  its data mirrors the data in place and flips the header's `mirrored` byte. Decode sprites when
  they are loaded, before the conversion, and keep the facing out of the image.
- **Straight onto the screen**: MM1's `drv_screen_tile` 1396, `drv_screen_bar` 1398 (weapon screen,
  game over sign, lives and tanks) draw onto the page the screen routines see (`ega_other_page`),
  after `drv_clear` 139C and with `drv_present` 139E; MM3's `DRV_DRAW_TILE_SHOWN` 5E23,
  `DRV_DRAW_BAR_SHOWN` 5E25 and `DRV_DRAW_SPRITE_SHOWN` 5E27 (weapon screen, `main_loop.h`) draw on
  the screen with no page flip. These screens are not rebuilt from the map: draw them from the
  tapped calls, or keep them on the Original path.
- **MM1's energy bar is drawn on the page as shown**, at the camera's fine position (its byte moves
  with `fine_x & 8`, its bit masks with `fine_x & 4`): it sits still on the screen while the page
  scrolls under it.
- **Pictures** (title, stage select, ending; MM1 `.STA` rows through 137C, MM3 through 5E09) are
  written row by row onto a page (MM1 the shown one, MM3 the draw page); the frame end after shows them as they are.
- **Pages keep what was drawn**: nothing clears a page between frames; a page's background is the
  copy from the frame before plus the new edges and the map tiles drawn into it. A renderer
  that redraws from the map must apply map changes a frame late (point 3), and the screens drawn
  straight onto the screen stay until something overwrites them.
- **The game patches the driver table** (MM3: `player_dying` and the CGA scroll write 5E13-5E2E,
  RIG_WRITERS); hook the calls where the game makes them, not only at init.
- **MM3 names to fix**: `level_objects.h`'s `drv_draw_map` (5E15) is `DRV_SCROLL`, `drv_present`
  (5E1B) `DRV_WAIT_RETRACES`, `drv_scroll` (5E1D) `DRV_SHOW_PAGE`, `drv_message` (5E27)
  `DRV_DRAW_SPRITE_SHOWN`, `drv_palette` (5E29) `DRV_DRAW_SCREEN`. And MM1's `stage_play.h` names the
  table differently from `vdrv.h` (`VID_PRESENT` 1392 is `drv_show`, `VID_WAIT` 1394
  `drv_anim_tiles`, `VID_SHOW_STAGE` 139A `drv_redraw`, `VID_FLIP` 139E `drv_present`).
- **Waits**: MM3 waits n retraces through `DRV_WAIT_RETRACES` 5E1B (READY blinking: 6-7 a game
  frame); EGA `show` waits for the retrace; CGA does not by default (MM3's F option, `VF_WAIT_RETRACE`, adds a wait), so CGA's speed is the CPU's (in the
  rig: the cost tables). See Measurements in ENGINE.md.
