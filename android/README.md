Android
=======

The same program as on the PC (`platform/` on `engine/`), built with SDL2 for Android, with touch controls
(d-pad, jump, fire, Esc, Enter) and gamepads.

Build (needs the Android SDK (platform 34) and NDK, Java 17 or newer and Gradle 8):

```
./fetch-sdl.sh
python3 ../tools/gen_lifted.py mm1 && python3 ../tools/gen_lifted.py mm3
gradle assembleDebug
```

The APK is `app/build/outputs/apk/debug/app-debug.apk`. CI builds it on every push (the
`android` job; download it from the run's artifacts).

The game files are not included. On the first start (and whenever no game is found) the app
opens Android's folder picker: pick the folder that holds your game files, or a folder with
both games in it (each game's folder is found up to two levels down, by its `MM.EXE` or
`MM3.EXE`; names in any letter case). No storage permission is asked for. The app copies what
each game reads into its own storage (`files/mm1`: MM.EXE, *.FRM, *.BLK, *.BIN, *.SCN, *.STA;
`files/mm3`: MM3.EXE, *.VFR, *.ZBL, *.ZSC, *.STA) and remembers the folder. To change it later,
use "Pick the game folder..." in the game list. A folder named `music` in the picked folder (up
to two levels down) is copied too, to `files/music` (its OGG, MP3, FLAC and WAV files and
`music.ini`), for custom music (main README, "Custom music").

The folder picker and the copy are Java (`MainActivity.java`), called from the game list in
`platform/main.c` through JNI; when the copy is done, the C side looks for the games again.

Copying the game folders to `Android/data/io.github.mmdosduo/files/mm1` and `.../files/mm3` by
hand (over USB, or with a file manager that can reach that folder) still works too.

On screen, the touch controls are labelled: arrows on the d-pad, JUMP, FIRE, ESC, ENTER and MENU.
MENU (or Back on a gamepad) opens the settings (display, screen filters, colour, sound; see the
main README), saved to `mmdos-duo.ini` in the app's own files. The phone's Back button does the
same in a game; in the settings it goes back a page, then closes them; on the game list it quits. The picture is drawn with
OpenGL ES 2. To see the touch controls on the PC: `mmdos-duo mm3 --touch`.
