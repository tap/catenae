#!/bin/sh
# Copyright 2026 Timothy Place
#
# The patches of patches/, held to the tests of the parts they change:
#
#   ./patched.sh SCRATCH
#
# SCRATCH is a directory outside the repository. The sketch is copied there once for each directory of
# patches/, that directory's patches applied, and the crossover's own tests, and the seam's where nodes.h is
# patched, are built and run over the copy with ../build.sh, under g++ and clang++-18 at the boundary
# level; the lines their tests print are compared with the ones the parts recorded unpatched.
# out/patched.txt is what it says. GTEST_SOURCE as build.sh reads it.
set -eu
[ $# -eq 1 ] || {
    echo "usage: ./patched.sh SCRATCH" >&2
    exit 2
}
here=$(cd "$(dirname "$0")" && pwd)
part=$(dirname "$here")
root=$(cd "$part/../../.." && pwd)
mkdir -p "$1" "$here/out"
to=$(cd "$1" && pwd)
for set in patched channel; do
    rm -rf "$to/$set"
    cp -r -p "$part" "$to/$set"
    for change in "$here/patches/$set"/*.patch; do
        patch -s -p1 -d "$to/$set" <"$change"
    done
done
{
    for run in "patched seam" "patched crossover" "channel crossover"; do
        set=${run% *}
        of=${run#* }
        for cxx in g++ clang++-18; do
            log=$to/$set-$of-$cxx.log
            (cd "$to/$set" && env CXX=$cxx RECORD=1 CATENAE_ROOT="$root" SKETCH_BUILD="$to/build-$set" ./build.sh "$of") \
                >"$log" 2>&1 || {
                tail -30 "$log" >&2
                echo "patched.sh: $of under $cxx failed ($log)" >&2
                exit 1
            }
            echo "patches/$set, the tests of $of, $cxx: $(grep 'tests passed' "$log")"
            record=$of/out/tests-host-$cxx-boundary.txt
            if cmp -s "$part/$record" "$to/$set/$record"; then
                echo "   the numbers they print are the unpatched record's, line for line"
            else
                echo "   $(diff "$part/$record" "$to/$set/$record" | grep -c '^>') of the lines they print are not in the unpatched record"
            fi
        done
    done
} >"$to/patched.txt"
cp "$to/patched.txt" "$here/out/patched.txt"
cat "$here/out/patched.txt"
