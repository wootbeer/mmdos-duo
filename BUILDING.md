# Building

## The decomp
Needs Python 3, [NASM](https://www.nasm.us/) 2.15 or newer, the capstone module
(`pip install capstone`) and your copy of the games in `gamefiles/mm1` and `gamefiles/mm3`.
```
python tools/build.py
```
The assembly is the games' own code, so it isn't in the repo: the first run makes it in `decomp/`
from your game files. Then it builds `build/mm1/MM.EXE` (and Mega Man's five stage overlays) and
`build/mm3/MM3.EXE` and checks that they match the originals byte for byte.

## The program
Needs CMake 3.16+, a C compiler, SDL2 and Python 3.
```
cmake -B build-cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake --config Release
```
On Linux `make -C platform` works too. The build puts `portable.txt` next to the program, so
settings and saves stay in that folder.

### Windows
Visual Studio 2019 or newer, with SDL2 from the [SDL2 development zip](https://github.com/libsdl-org/SDL/releases)
(`-DSDL2_DIR=C:\path\to\SDL2-2.30.9\cmake`) or vcpkg, or MSYS2 MinGW. The C runtime is linked in,
so the program needs only `SDL2.dll` next to it (the build copies it there).

### Linux
```
sudo apt install build-essential cmake python3 libsdl2-dev
```
Then the commands above.

### Steam Deck
Build in the Steam Runtime so it runs on SteamOS and any Linux from 2020 on, and put the runtime's
SDL2 next to the program:
```
docker run --rm -v "$PWD":/src -w /src registry.gitlab.steamos.cloud/steamrt/sniper/sdk \
  sh -c 'cmake -B build-deck -DCMAKE_BUILD_TYPE=Release && cmake --build build-deck && cp -L "$(ldd build-deck/mmdos-duo | awk "/libSDL2/ {print \$3}")" build-deck/'
```

## Android
Needs the Android SDK (platform 34) with the NDK and CMake 3.22.1, Java 17 and Gradle 8.
```
cd android
./fetch-sdl.sh
python3 ../tools/gen_lifted.py mm1
python3 ../tools/gen_lifted.py mm3
gradle assembleRelease
```
The APK is `android/app/build/outputs/apk/release/mmdos-duo-<version>-release.apk`. It's signed
with the debug key unless you give it the release key (see [docs/RELEASING.md](docs/RELEASING.md)).

## Tests
These need the game files in `gamefiles/mm1` and `gamefiles/mm3`.

- `make -C rig` builds the test rig, which runs the original games and checks the C against them.
- `python3 tools/reference.py record -j 8` records what every script in `tests/` does (the state,
  picture and sound) into `ref/`; record once on a commit you trust. After a change,
  `python3 tools/reference.py check -j 8` runs them again and names the first difference.
- `tools/verify.sh mm3` checks the converted routines call by call.
- `python3 tools/build.py` checks that the decomp builds the original EXEs.

The program has options for testing too:

| Option | What |
|---|---|
| `--frames N` | quit after N frames |
| `--fast` | don't wait for each frame's time |
| `--script FILE` | play key presses: `<frame> down\|up\|tap <key>`, or `<frame> host save\|load\|restart\|back` |
| `--shot FILE.bmp` | save the last picture as shown |
| `--wav FILE.wav` | write the sound |
| `--ini FILE` | use that ini |
| `--log FILE`, `--log none` | the log somewhere else, or no log |
| `--touch` | show the touch controls on the PC |
| `--state FILE` | write the game's state trace (as `rig -S`) |
| `--save-at F FILE`, `--load FILE` | save a state at frame F, start from a state |
| `--selfcheck` | compare the Enhanced renderer's picture with the original's every frame |
| `--seq-check FILE` | check the Enhanced sound sequencer against the speaker |
| `--log-context FILE` | write the screen the custom music sees, and the track playing |

`tools/wide.py` runs the Widescreen "Wide" tests in `tests/wide/`. `MMDOS_DUMP_SHADERS=dir` writes
every shader, and `tools/check_shaders.sh` checks them with glslangValidator.

## GitHub Actions
Every push builds Linux (in the Steam Runtime), Windows and Android; the programs are
under the run's Artifacts. A version tag makes a release, see [docs/RELEASING.md](docs/RELEASING.md).
