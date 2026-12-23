#!/bin/sh
# Copyright 2026 Timothy Place
# Linux GCC. Supply the generated include directory and the external GRIN checkout.
set -eu
generated=${1:?pass the absolute generated include directory}
grin=${2:?pass the absolute GRIN source directory}
cd "$(dirname "$0")/../.."
root=${3:-$PWD}
test -f "$grin/include/grin/osc.h"
test -f "$generated/catenae/config.h"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
flags="-fno-rtti -fno-exceptions -ffp-contract=off -Werror $(sed 's/#.*//' tools/warnings/gcc.txt)"
build() {
    "${CXX:-g++}" $flags "$@" -I"$grin/include" -I"$generated" -I"$root/include" -I"$root/tests/support" \
        grin/integration/system.cpp "$grin"/src/*.cpp "$root/src/biquad_design.cpp" "$root/src/frame_clock.cpp" \
        "$root/src/handler/trap.cpp" "$root/tests/support/catenae_test/floating_point.cpp" -o "$d/reference"
    "$d/reference"
}
for standard in 17 20 23; do
    build -std=c++$standard -O2 -DGRIN_AUDIT=0
    build -std=c++$standard -O2 -DGRIN_AUDIT=1
done
build -std=c++17 -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all
