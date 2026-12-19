# Mega Man DOS Duo

A decomp of the two DOS Mega Man games by Hi-Tech Expressions, converted to C, and a port that
plays both on Windows, Linux, the Steam Deck and Android.

- **Mega Man** (1990)
- **Mega Man 3: The Robots are Revolting** (1992)

Unofficial fan project, not affiliated with Capcom or Hi-Tech Expressions. **No game files are
included.** You need your own copy of the games to play.

Made for retro handhelds, but works with keyboard, gamepad and touch.

## Features
- **Runs natively** on Windows, Linux, Steam Deck and Android, no DOS or DOSBox needed
- **Both games in one program**
- **Gamepad support** on every screen, with remappable keys and buttons, and touch controls on Android
- **Save states**, restart stage and rewind
- **Screen filters** (LCD, CRT, Scanlines, xBR), colour looks, full screen
- **Enhanced video**: widescreen, high refresh rate interpolation, upscaling, replacement packs
- **Enhanced sound** and **custom music** for each stage
- **Game speed**, from 50% to 120%, smooth with interpolation; God mode; the games' own slowdown
  kept as a setting
- Some bugs of the originals fixed, see the [changelog](CHANGELOG.md)

Everything plays as it did on DOS by default, except Game slowdown 18: on a fast PC the games run
at 60 frames a second, much faster than they were made for, and 18 brings them to 20. F1 and F2
change it in a game. The extras are all in the settings.

## Download
Get the latest version from [Releases](https://github.com/wootbeer/mmdos-duo/releases).
On Android, [Obtainium](https://github.com/ImranR98/Obtainium) can keep it updated: add
`https://github.com/wootbeer/mmdos-duo`.

## Windows
Use the `windows-x64` download. Extract it, copy the game files into `gamefiles/mm1` and
`gamefiles/mm3` (see below) and start `mmdos-duo.exe`.

## Steam Deck and Linux
Use the `linux-x64` download. It needs nothing installed on SteamOS or any Linux from 2020 on.
1. In Desktop Mode, extract it somewhere like `~/Games/mmdos-duo` and copy the game files into
   its `gamefiles` folders.
2. Add `mmdos-duo` to Steam with "Add a Non-Steam Game". No Proton is needed.
3. In Game Mode it fills the screen, and the Deck's controls work as a gamepad. The View button
   opens the settings.

If it doesn't start, pick "Steam Linux Runtime 3.0 (sniper)" under the game's Properties >
Compatibility in Steam.

## Android
Install the APK and start it. The launcher asks for the folder with your games: pick a folder with
`MM.EXE` or `MM3.EXE` in it, or one with both games in subfolders. The files are copied into the
app. "Add More Game Data" in the launcher picks again. See [android/README.md](android/README.md).

## Game Files
Put each game in its own folder next to the program:

| Game | Folder | Files | EXE SHA-1 |
|---|---|---|---|
| Mega Man | `gamefiles/mm1` | MM.EXE, *.FRM, *.BLK, *.BIN, *.SCN, *.STA | `6681f504f208a59bfd29af5eb97c43abfb9d71bd` |
| Mega Man 3 | `gamefiles/mm3` | MM3.EXE, *.VFR, *.ZBL, *.ZSC, *.STA | `b3e8eab6c477a9e3466039e4742ed5103e0d8b44` |

You can have just one of the two. Folder and file names can be in any letter case. Some copies of
Mega Man 3 call the EXE `MM.EXE`: that works too.

## Controls
| | Keyboard | Gamepad |
|---|---|---|
| Move | Arrow keys | D-pad, left stick |
| Jump | J | A |
| Fire | Space | B, X |
| Enter / Esc | Enter / Esc | Start / Y |
| Pause | F9, Enter | Start |
| Next weapon | Tab | Right shoulder |
| Weapon screen | Esc | Y |
| Settings | F12 | Back / Select |
| Save state, load state | F5, F7 | Right stick click, left stick click |
| State slot | F6, F8 | |
| Restart the stage | F3 | |
| Rewind (hold) | Backspace | Left shoulder |
| Game slowdown | F1, F2 | |
| Full screen | F11, Alt+Enter | |

On the weapon screen, a weapon's letter picks it. In Mega Man 3 those are P, B, S, W, O, L and T:
the manual says C for the Bit Cannon and B for the Blade Launcher, but the game takes B and L.

Keys and buttons can be changed in the settings (Controls). On a touch screen there's a d-pad at
the bottom left, jump, fire and weapon at the bottom right, and Menu, Enter and Esc at the top
right. Android's Back button opens the settings.

## Settings
F12, or Back on a gamepad. They work in a game and on the game list, and the game waits while
they are open.
- **Game** (Game speed, Game slowdown, God mode):
  - **Game slowdown**: if a game runs too fast, press F2 in the game (F1 undoes it), or set it
    here. Each step adds a delay to every frame, and the music keeps its tempo. The games wait for
    the screen, so there are three speeds: up to about 6 full speed (60 frames a second), 8 to 16
    half (30), 18 and up a third (20).
  - **Game speed**: the whole game slower or faster, 50% to 120%, the music too (at the same
    pitch). For a speed between the slowdown's steps, such as slowdown 16 with Game speed 80%.
  - Either way, turn on Enhanced video with Interpolation so motion stays smooth.
- **Display**: 4:3, stretch or integer scaling, full screen, screen filter, colour, brightness,
  frame rate counter
- **Enhanced video**: widescreen, interpolation, upscaling, replacement packs
- **Sound**: volume, speaker tone, stereo, reverb, bass boost; and a volume for each kind of sound
- **Enhanced sound** and **custom music**
- **Game**: God mode
- **Controls**: keys and buttons, and the touch controls on Android
- **Save states**: save, load, slot, restart stage, rewind

See [docs/EXTRAS.md](docs/EXTRAS.md) for widescreen, enhanced sound, custom music and replacement
packs.

## Saves
- Save states go in `saves/`, one file per game and slot.
- A save state only loads in the same version of the program.
- Rewind is off by default, as it uses about 1 MB of memory a second.

Settings (`mmdos-duo.ini`), save states and the log (`mmdos-duo.log`) go next to the program while
`portable.txt` is there. Delete it to keep them in `%APPDATA%\mmdos-duo` on Windows or
`~/.local/share/mmdos-duo` on Linux instead.

## Command Line
```
mmdos-duo [mm1 | mm3] [--fullscreen] [--ini FILE] [--log FILE] [game folders]
```
`mm1` or `mm3` starts that game straight away. Every setting in the ini can be given for one run,
like `--widescreen 1` or `--keys.jump=Z`. `mmdos-duo --help` lists them all.

## Building
See [BUILDING.md](BUILDING.md).

## Decomp
Both games were written in 8086 assembly. `python tools/build.py` makes their source in `decomp/`
from your game files and builds it back to the exact bytes of the original EXEs (the source isn't
in the repo, as it is the games' own code). Every routine was then rewritten in C
(`game/`) and checked against the original, call by call, in a test rig that runs the original
games. The C keeps the original's behaviour, bugs included; fixes and extras are only in the port.

- [docs/NOTES.md](docs/NOTES.md): how the originals work
- [docs/CONVERTING.md](docs/CONVERTING.md): the conversion to C and the test rig
- [docs/ENGINE.md](docs/ENGINE.md): the engine the port runs on

## Issues and Limitations
Known:
- Beta. Tested on Windows, Linux and Android (Retroid Pocket 6).

Else:
- Please see the "Issues" section in GitHub.

## Credits
- Hi-Tech Expressions, for the original games
- [SDL2](https://libsdl.org/): window, input and sound
- [descore](https://github.com/wootbeer/gsrandroid): the Android launcher and touch controls
- [stb_image, stb_image_write and stb_vorbis](https://github.com/nothings/stb) by Sean Barrett
- [dr_mp3, dr_flac and dr_wav](https://github.com/mackron/dr_libs) by David Reid
- Screen filters: LCD3x by Gigaherz, CRT by Timothy Lottes, xBR-lv2 by Hyllian
- Reverb based on Freeverb by Jezar at Dreampoint
- Scale2x and Scale3x by Andrea Mazzoleni
- [DejaVu Sans Mono](https://dejavu-fonts.github.io/): the menu font

Their licenses are in [licenses/](licenses).

## License
The project's own code is MIT; see [LICENSE](LICENSE). The Android app includes descore, which is
GPL-3.0, so the APK as a whole is GPL-3.0 ([licenses/GPL-3.0.txt](licenses/GPL-3.0.txt)).
Mega Man is a trademark of Capcom. The games remain the property of their rights holders.
