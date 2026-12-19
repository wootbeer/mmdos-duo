# Changelog

## Unreleased

### Added
- Game speed (Settings, or `speed` in `[game]`): 50% to 120% of the original's pace, the whole
  game together, with the sound at the same pitch. The game plays the same at any speed. With
  Interpolation, motion stays smooth below 100% on any display.
- Custom music: stages can also be named by their Robot Master (`mm3.stage.blademan`,
  `mm1.stage.sonicman`, ...)

### Fixed
- The frame rate counter and messages flickered with Interpolation on
- With Interpolation the background pulsed when Mega Man stopped: the games move the camera back
  a step every other frame, and now it eases evenly
- With Interpolation the background wobbled while scrolling: the pictures now follow the display's
  refreshes, a frame that's a refresh shorter than the rest (with a slowdown) no longer makes the
  next pictures jump, and the camera is the game's own rather than the 4-pixel steps

### Changed
- Game slowdown is 18 by default: a third of full speed (20 frames a second), about the pace the
  games were made for; the music keeps its tempo. An mmdos-duo.ini from 0.1.x with slowdown 3
  (the old default) moves to 18; any other value is kept
- The settings: Game, Display and Sound have their own pages, and a page taller than the window
  scrolls. Smooth scrolling is no longer in the settings: it changed only a frame as a scroll
  starts or stops (the ini still takes `smooth`)
- Saving the same moment twice gives the same file (memory addresses are left out of states)
- The code and docs use the names from the games' manuals: the Robot Masters, the weapons
  (Plasma Cannon, Bit Cannon, ...) and Mega Man's enemies (Batvire, Frogbot, Spyder, ...)

## 0.1.1

### Changed
- Game slowdown is 3 by default (3 presses of F2). F1 lowers it; Game slowdown in the settings
  sets it from 0 to 64. A setting already saved in mmdos-duo.ini is kept.

### Fixed
- EGA and VGA colours: the palette was read as on a 350-line screen, so brown showed as dark
  yellow and the bright colours were off (everything looked too yellow)
- A game's EXE is found under another name if its size is right, for copies of Mega Man 3
  that have MM.EXE instead of MM3.EXE (Android too)

## 0.1.0

First release.

### Added
- Runs natively on Windows 10/11, Linux, Steam Deck and Android, no DOS or DOSBox needed
- Both games in one program, picked from a game list
- Gamepad support on every screen, including handhelds' built-in controls and the Steam Deck
- Touch controls on Android, hidden while a gamepad is in use (or always on, or off)
- Android launcher that copies the games from a folder you pick
- Remappable keys and gamepad buttons
- Settings menu (F12, or Back on a gamepad)
- Save states with 9 slots, restart stage, and rewind (up to 60 seconds)
- Full screen, 4:3, stretched or integer scaling, and screen filters (LCD, CRT, CRT curved,
  Scanlines, Smooth xBR)
- Colour looks and brightness
- Enhanced video: smooth scrolling, widescreen, interpolation for 120 Hz and faster displays,
  Scale2x/Scale3x upscaling, and replacement packs for tiles and sprites
- Enhanced sound: more than one sound at a time, instruments, chorus and positional stereo
- Sound options: speaker tone, soft tone, stereo, reverb, bass boost, and a volume for each kind
  of sound
- Custom music: your own OGG, MP3, FLAC or WAV tracks for each screen, stage and boss
- God mode
- The games' own F1/F2 slowdown as a setting that is kept
- A next weapon button, and Start pauses
- Weapon screen: Left and Right change weapon, B uses an energy tank, Esc closes it (Mega Man
  closed it only by a weapon's letter)
- Game over screen works with a gamepad
- Show frame rate
- Portable folder by default, every setting on the command line, and a log file
- Android: Save Log in the launcher, to send with a bug report

### Fixed
- Mega Man: the Joystick ON setting held left forever, so the stick could never go right
- Mega Man: with Joystick ON, the stage select cursor jumped back to the middle as soon as the
  stick was let go
- Mega Man 3: with Joystick ON, the stage select cursor spun round while the stick was held
- Both games: the setup screen's arrows only did something when the key was let go
