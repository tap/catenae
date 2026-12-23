#!/bin/sh
# Copyright 2026 Timothy Place
# Linux x86-64 GNU linker probe. First argument contains catenae/config.h.
set -eu
generated=${1:?pass the absolute generated include directory}
grin=${2:?pass the absolute GRIN source directory}
cd "$(dirname "$0")/../../.."
root=${3:-$PWD}
test -f "$grin/include/grin/osc.h"
test -f "$generated/catenae/config.h"
cxx=${CXX:-g++}
test "$("$cxx" -dumpmachine)" = x86_64-linux-gnu
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
flags="-std=c++17 -O2 -fno-rtti -fno-exceptions -ffp-contract=off -fno-lto -pthread -Werror $(sed 's/#.*//' tools/warnings/gcc.txt)"
"$cxx" $flags -fno-builtin -c grin/integration/rt/probe.cpp -o "$d/probe.o"
nm --defined-only "$d/probe.o" | awk '$2=="T" && $3 ~ /^__wrap_/ {print "-Wl,--wrap=" substr($3,8)}' >"$d/wrap"
test "$(wc -l < "$d/wrap")" -eq 18
unset GRIN_RT_FAULT
expect_failure() {
    status=0
    GRIN_RT_FAULT=$1 "$d/system" >"$d/out" || status=$?
    test "$status" -eq 1
    grep -Fx "render calls=1758 frames=16896 $2" "$d/out"
}
for level in 0 1; do
    "$cxx" $flags -DGRIN_RENDER_PROBE -DGRIN_AUDIT=$level -I"$grin/include" -I"$generated" -I"$root/include" \
        -I"$root/tests/support" grin/integration/system.cpp "$grin"/src/*.cpp "$root/src/biquad_design.cpp" \
        "$root/src/frame_clock.cpp" "$root/src/handler/trap.cpp" "$root/tests/support/catenae_test/floating_point.cpp" \
        "$d/probe.o" @"$d/wrap" -o "$d/system"
    echo "GRIN_AUDIT=$level"
    "$d/system"
    expect_failure heap "allocations=1 releases=1 locks=0"
    expect_failure object "allocations=1 releases=1 locks=0"
    expect_failure mutex "allocations=0 releases=0 locks=1"
done
