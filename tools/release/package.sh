#!/bin/sh
# package.sh VERSION ARTIFACTS DIST: the release downloads, from the build workflow's artifacts:
#   mmdos-duo-VERSION-windows-x64.zip, mmdos-duo-VERSION-linux-x64.tar.gz (Steam Deck too),
#   mmdos-duo-VERSION-android.apk
set -eu
V=$1
A=$2
D=$3
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
mkdir -p "$D"
D=$(cd "$D" && pwd)

# one desktop download: the program and its SDL2, portable.txt, the example ini, the docs and
# licenses, START-HERE.txt and empty gamefiles/mm1 and gamefiles/mm3 folders
stage() {   # stage NAME ARTIFACT PROGRAM
    s=$(mktemp -d)/$1
    mkdir -p "$s/gamefiles/mm1" "$s/gamefiles/mm3"
    cp "$A/$2"/* "$s/"
    cp "$ROOT/platform/portable.txt" "$ROOT/platform/mmdos-duo.ini.example" "$s/"
    cp "$ROOT/README.md" "$ROOT/CHANGELOG.md" "$ROOT/LICENSE" "$s/"
    cp -R "$ROOT/licenses" "$s/"
    rm -f "$s/licenses/GPL-3.0.txt"          # only the APK is GPLv3 (descore)
    sed -e "s|@VERSION@|$V|" -e "s|@PROGRAM@|$3|" "$HERE/START-HERE.txt" > "$s/START-HERE.txt"
    cp "$HERE/gamefiles-mm1.txt" "$s/gamefiles/mm1/README.txt"
    cp "$HERE/gamefiles-mm3.txt" "$s/gamefiles/mm3/README.txt"
    echo "$s"
}

w=$(stage "mmdos-duo-$V-windows-x64" mmdos-duo-windows-x64 mmdos-duo.exe)
(cd "$(dirname "$w")" && zip -qr "$D/mmdos-duo-$V-windows-x64.zip" "$(basename "$w")")

l=$(stage "mmdos-duo-$V-linux-x64" mmdos-duo-linux-x64 "./mmdos-duo (Steam Deck: add it to Steam as a non-Steam game)")
chmod +x "$l/mmdos-duo"     # artifacts lose the executable bit
tar -C "$(dirname "$l")" -czf "$D/mmdos-duo-$V-linux-x64.tar.gz" "$(basename "$l")"

cp "$A"/mmdos-duo-android/mmdos-duo-*-release.apk "$D/mmdos-duo-$V-android.apk"
ls -l "$D"
