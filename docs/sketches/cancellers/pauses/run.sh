#!/bin/sh
# The design's 12.9: a talker who pauses in the closed loop, under each core's feedback preset and
# with its protection against a jump in the near end on. Builds pauses.cpp against the library of
# a configured and built tree and prints its table: the feed against the talker at the gain, in dB
# (near 0 holds; far above it, the loop howls; nan, its feed overflowed).
#
#   docs/sketches/cancellers/pauses/run.sh [build-dir]
#
# Copyright 2026 Timothy Place

set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=$(cd "${1:-$root/build}" && pwd)
work=$(mktemp -d)
c++ -O2 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off -I "$build/generated/include" \
    -I "$root/include" "$here/pauses.cpp" "$root/src/handler/trap.cpp" "$build/libcatenae.a" -o "$work/pauses"
"$work/pauses"
