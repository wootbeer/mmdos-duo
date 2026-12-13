# Android

The same program as on the PC, built with SDL2, with descore's launcher and touch controls. Made
for handhelds like the Retroid Pocket, and works on phones too. To build it, see
[BUILDING.md](../BUILDING.md).

## Game files
On first start the launcher asks for the folder with your games. Pick a folder with `MM.EXE`
(Mega Man) or `MM3.EXE` (Mega Man 3) in it, or one with both games in subfolders (names in any
letter case). The app copies the files it needs into its own storage, so no storage permission is
needed. A `music` folder in it is copied too, for custom music ([docs/EXTRAS.md](../docs/EXTRAS.md)).

The launcher then shows each game with a Play button, and:
- **Add More Game Data**: pick a folder again
- **Start my last game straight away**: skip the launcher next time
- **Save Log**: save the log of the last run (`mmdos-duo.log`), to send with a bug report

"Game data..." on the program's game list opens the launcher again.

## Controls
Gamepads (a handheld's built-in controls, or a Bluetooth or USB pad) work as on the PC: A jump, B
or X fire, Start = Enter, Y = Esc, right shoulder next weapon, Select opens the settings.

The touch controls: a d-pad on the left; Jump, Fire and Weapon on the right; Menu, Enter and Esc
at the top right. In the settings, under Controls:
- **Touch controls**: Auto (hidden while a gamepad is in use, back when you touch the screen),
  Always, or Off
- **Touch size**: 90% to 180%
- **Touch opacity**: 30% to 100%

The Back button opens the settings in a game, goes back a page in the settings, and quits on the
game list.

## License
The app includes code from descore ([wootbeer/gsrandroid](https://github.com/wootbeer/gsrandroid)):
the touch module (`app/jni/descore`) and the launcher (`LauncherActivity.java`). descore is GPLv3,
so the APK is GPLv3. The rest of this repository, and the desktop program, are MIT.
