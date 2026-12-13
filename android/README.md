Android
=======

The same program as on the PC (`platform/` on `engine/`), built with SDL2 for Android, with descore's launcher and
touch controls, and gamepads (made for handhelds such as the Retroid Pocket as well as phones).

Build (needs the Android SDK (platform 34) and NDK, Java 17 or newer and Gradle 8):

```
./fetch-sdl.sh
python3 ../tools/gen_lifted.py mm1 && python3 ../tools/gen_lifted.py mm3
gradle assembleDebug
```

The APK is `app/build/outputs/apk/debug/mmdos-duo-0.1-debug.apk`. CI builds it on every push (the
`android` job; download it from the run's artifacts).

The game files are not included. The app starts in its launcher (descore's, as in the other
wootbeer ports): with no game data yet it asks for the folder that holds it, with Android's folder
picker. Pick the folder with `MM.EXE` (Mega Man) or `MM3.EXE` (Mega Man 3) in it, or any folder
with both games somewhere inside (each game is the first folder found holding its EXE, up to six
levels down; names in any letter case). No storage permission is asked for. The app copies what
each game reads into its own storage (`files/mm1`: MM.EXE, *.FRM, *.BLK, *.BIN, *.SCN, *.STA;
`files/mm3`: MM3.EXE, *.VFR, *.ZBL, *.ZSC, *.STA), each file checked against its size, and
remembers the folder (the picker opens there next time). A folder named `music` in it is copied
too, to `files/music` (its OGG, MP3, FLAC and WAV files and `music.ini`), for custom music (main
README, "Custom music").

The launcher then shows each game with a Play button, "Add More Game Data" (pick again) and
"Start my last game straight away" (skips the launcher next time). Play starts the game at once.
Quitting a game goes to the game list, where "Game data..." opens the launcher again. Opening the
app from the home screen while the game runs brings the game back.

"Save Log" in the launcher puts a copy of the game's log (`mmdos-duo.log`, of its last run: the
first keys and gamepad buttons it got, with their frames, and what went wrong) where you choose,
to send with a report. The log is kept until the game starts again.

Copying the game folders to `Android/data/io.github.mmdosduo/files/mm1` and `.../files/mm3` by
hand (over USB, or with a file manager that can reach that folder) still works too.

Gamepads (a handheld's built-in controls, as on the Retroid Pocket, or a Bluetooth or USB pad)
work through SDL: A jump, B/X fire, Start = Enter (pause), Y = Esc, right shoulder next weapon;
Select (Back) opens the settings; the d-pad picks in the menus.
Controls... in the settings rebinds them.

The touch controls: a d-pad on the left; JUMP, FIRE and WEAPON on the right; MENU (the settings),
ENTER and ESC down the top right, beside the picture on a 16:9 screen. They are descore's touch
module (`app/jni/descore`), laid out in `platform/android_touch.c` and drawn by
`TouchControlsView.java` over SDL's surface. Shown in a game only, not on the game list or under
the settings. The settings' Controls page has:

- Touch controls: Auto (the default: hidden while a gamepad is in use, so on a handheld they stay
  out of the way; touching the screen brings them back, and they go again when the gamepad is
  used), Always, or Off.
- Touch size: descore's 9 steps, 90% to 180%.
- Touch opacity: 30% to 100%.

The phone's Back button opens the settings in a game; in the settings it goes back a page, then
closes them; on the game list it quits. Settings are saved to `mmdos-duo.ini` in the app's own
files. The picture is drawn with OpenGL ES 2. To see the PC's own touch controls (not these):
`mmdos-duo mm3 --touch`.

Licence: the Android app includes code from descore (wootbeer/gsrandroid, by the same author):
`app/jni/descore` (the touch module) and `LauncherActivity.java` (from its launcher). descore is
GPLv3, so the APK as built is under the GPLv3; the rest of this repository, and the desktop
program, stay under the MIT licence.
