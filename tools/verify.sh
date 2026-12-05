#!/bin/sh
# Check every converted routine of a game against the original, over all of its test scripts.
#   tools/verify.sh mm1|mm3 [gamefiles dir]
# Each script runs to 300 frames past its last line. Prints the mismatches and a summary per script;
# exits 1 if any routine differs or a run fails.
set -e
game=$1
root=$(cd "$(dirname "$0")/.." && pwd)
gf=${2:-$root/gamefiles/$game}
case $game in mm1) exe=MM.EXE ;; mm3) exe=MM3.EXE ;; *) echo "usage: $0 mm1|mm3 [gamefiles dir]"; exit 2 ;; esac
make -s -C "$root/rig" >/dev/null
bad=0
for t in "$root"/tests/${game}_*.txt; do
    last=$(grep -v '^#' "$t" | awk 'NF{if ($1 > m) m = $1} END{print m + 300}')
    out=$("$root/rig/rig" "$gf" "$gf/$exe" -f "$last" -i "$t" -g "$game" -v 2>&1) || { echo "$(basename "$t"): run failed"; echo "$out" | tail -5; bad=1; continue; }
    echo "$out" | grep -A14 '^MISMATCH' || true
    sum=$(echo "$out" | grep '^verify:' || echo "verify: no summary")
    echo "$(basename "$t"): $sum"
    echo "$sum" | grep -q ', 0 differ' || bad=1
done
exit $bad
