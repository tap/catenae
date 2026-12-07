#!/bin/sh
# Builds the integer model against the library and prints what docs/designs/agc.md section 9
# quotes, and what its audit of 2026-12-07 measured. One argument runs one section: split, widths,
# limits, silence, settle, stall, rise, static, steps, kweight, programme; rest, floor, edges, bounds,
# exp2, highpass, workspace. The library is built first (README.md); BUILD names its tree, build by
# default.
#
# Copyright 2026 Timothy Place
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
build=${BUILD:-$root/build}
out=${TMPDIR:-/tmp}/catenae-agc-fixed-model
"${CXX:-g++}" -std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -Wall -Wextra -I"$root/include" \
    -I"$build/generated/include" "$here/fixed_model.cpp" "$build/libcatenae.a" -o "$out"
"$out" "$@"
