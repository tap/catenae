#!/bin/sh
# Copyright 2026 Timothy Place
#
# How loud a band is on the way between two designs, and through designs between.
#
#   bank/between.sh      run from docs/sketches/multiband
#
# It builds the part as ./build.sh does (TESTS=0) and runs the nine parts of bank/between.cpp, JOBS
# of them at a time (2 where it is not set), into bank/out/between.txt: three quarters of an hour. A
# part that fails its own check fails the script.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
TESTS=0 "$here/build.sh" bank >"$work/build.log" 2>&1 || {
    cat "$work/build.log" >&2
    exit 1
}
program="$("$here/build.sh" -t)/bank/sketch_bank_between"
export program work
# shellcheck disable=SC2016
printf '%s\n' 0 1 2 3 4 5 6 7 8 | xargs -P "${JOBS:-2}" -I PART sh -c '"$program" PART >"$work/PART.txt" || {
    cat "$work/PART.txt" >&2
    echo "between: part PART failed its own check" >&2
    exit 1
}'
out=$here/bank/out/between.txt
: >"$out"
for part in 0 1 2 3 4 5 6 7 8; do
    test "$part" = 0 || echo >>"$out"
    cat "$work/$part.txt" >>"$out"
done
tail -2 "$out"
