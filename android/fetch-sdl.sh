#!/bin/sh
# Put SDL2's source in app/jni/SDL and its Java glue in app/src/main/java/org/libsdl/app.
set -e
V=${SDL_VERSION:-2.30.9}
cd "$(dirname "$0")"
[ -d app/jni/SDL ] && exit 0
curl -sSL -o /tmp/sdl.tar.gz "https://github.com/libsdl-org/SDL/releases/download/release-$V/SDL2-$V.tar.gz"
tar -xzf /tmp/sdl.tar.gz -C /tmp
mv "/tmp/SDL2-$V" app/jni/SDL
mkdir -p app/src/main/java/org/libsdl
cp -r app/jni/SDL/android-project/app/src/main/java/org/libsdl/app app/src/main/java/org/libsdl/
