#!/bin/sh
#
# Copyright 2026 Timothy Place

# Throwaway evidence for docs/design/cancellers.md, section 9.3: prints the lines of the scenes
# catenae adds to MuTap's corpus (scenes.cpp), through MuTap's own classes over catenae's
# transform, with the numbers of each design.
#
#   docs/sketches/cancellers/oracle/scenes.sh MUTAP_DIR [BUILD_DIR]
#
# MUTAP_DIR is a MuTap checkout at c6ce7a7; BUILD_DIR a catenae build tree, made if absent. x86-64
# Linux with GCC, as run.sh.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
mutap=$1
work=$(mktemp -d)
build=${2:-"$work/build"}

if [ ! -f "$build/CMakeCache.txt" ]; then
    cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
        -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF > "$work/configure.log"
fi
cmake --build "$build" --target catenae catenae_trap_handler -j 4 > "$work/build.log"
library=$(find "$build" -name 'libcatenae.a' | head -n 1)
handler=$(find "$build" -name 'trap.cpp.o' | head -n 1)
config=$(dirname "$(dirname "$(find "$build" -path '*/include/catenae/config.h' | head -n 1)")")

g++ -std=c++20 -O2 -I"$here" -I"$mutap/include" -I"$root/include" -I"$root/tests/support" -I"$config" \
    "$here/scenes.cpp" "$handler" "$library" -o "$work/scenes"
"$work/scenes"
