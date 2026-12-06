#!/bin/sh
# Checks every shader of the client as phones see them (GLSL ES 1.00, strict like the Mali and
# Samsung drivers), with glslangValidator. Needs a display with OpenGL (or xvfb-run).
# usage: tools/check_shaders.sh path/to/mmdos-duo      (from Operation Carnage's tools/check_shaders.sh)
set -e
out=$(mktemp -d)
MMDOS_DUMP_SHADERS="$out" SDL_AUDIODRIVER=dummy "$1" --frames 2 --ini "$out/none.ini" >/dev/null 2>&1 || true
bad=0
n=0
for f in "$out"/*.vert "$out"/*.frag; do
	[ -f "$f" ] || continue
	n=$((n + 1))
	if ! glslangValidator "$f" >/dev/null 2>&1; then
		echo "== $(basename "$f")"; glslangValidator "$f" | grep ERROR; bad=1
	fi
done
echo "$n shaders checked"
[ "$n" -gt 0 ] || { echo "no shaders written: no OpenGL?"; bad=1; }
rm -rf "$out"
exit $bad
