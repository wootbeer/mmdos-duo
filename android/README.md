Android
=======

The same client as on the PC (`client/main.c`), built with SDL2 for Android, with touch controls
(d-pad, jump, fire, Esc, Enter) and gamepads.

Build (needs the Android SDK and NDK, Java 17 and Gradle 8):

```
./fetch-sdl.sh
python3 ../tools/gen_lifted.py mm1 && python3 ../tools/gen_lifted.py mm3
gradle assembleDebug
```

The APK is `app/build/outputs/apk/debug/app-debug.apk`. CI builds it on every push (the
`android` job; download it from the run's artifacts).

The game files are not included. After installing, start the app once, then copy your game
folders to `Android/data/io.github.mmdosduo/files/mm1` and `.../files/mm3` on the phone
(over USB, or with a file manager that can reach that folder).
