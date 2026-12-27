#!/bin/sh
# Copyright 2026 Timothy Place
#
# How loud a crossover whose design moves is.
#
#   crossover/loud.sh      run from docs/sketches/multiband
#
# It builds the part as ./build.sh does (TESTS=0) and runs crossover/loud.cpp, its sections A to H in one
# part and I to M in one each, JOBS of them at a time (2 where it is not set), into crossover/out/loud.txt.
# The climbs, I to M, are most of the time.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
TESTS=0 "$here/build.sh" crossover >"$work/build.log" 2>&1 || {
    cat "$work/build.log" >&2
    exit 1
}
program="$("$here/build.sh" -t)/crossover/sketch_crossover_loud"
export program work
# The longest first, so that the last to end is a short one.
# shellcheck disable=SC2016
printf '%s\n' L K M ABCDEFGH I J | xargs -P "${JOBS:-2}" -I PART sh -c '"$program" PART >"$work/PART.txt"'
out=$here/crossover/out/loud.txt
: >"$out"
for part in ABCDEFGH I J K L M; do
    cat "$work/$part.txt" >>"$out"
done
tail -3 "$out"
