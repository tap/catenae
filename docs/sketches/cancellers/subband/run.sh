#!/bin/sh
# The cancellers' design, 10.2: builds subband.cpp against the library, prints its table, and
# counts each processor's instructions per hop under callgrind.
#
#   docs/sketches/cancellers/subband/run.sh [build-dir] [work-dir]
#
# build-dir is a configured and built tree of this checkout (default build), for its generated
# config and its library; work-dir defaults to a new temporary directory. valgrind's callgrind
# counts the hops.
#
# Copyright 2026 Timothy Place

set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=$(cd "${1:-$root/build}" && pwd)
work=${2:-$(mktemp -d)}
mkdir -p "$work"

flags="-O2 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off"
c++ $flags -I "$build/generated/include" -I "$root/include" -c "$root/src/handler/trap.cpp" -o "$work/trap.o"
c++ $flags -I "$root/tests/support" -I "$root/tests/fixtures" -I "$build/generated/include" -I "$root/include" \
    "$here/subband.cpp" "$work/trap.o" "$build/libcatenae.a" -o "$work/subband"
"$work/subband"
for p in library sub512 sub1024 sub2048; do
    valgrind --tool=callgrind --collect-atstart=no --toggle-collect='*measured_hops*' \
        --callgrind-out-file="$work/cost_$p.out" "$work/subband" cost "$p" > /dev/null 2>&1
    ir=$(sed -n 's/^totals: *\([0-9]*\).*/\1/p' "$work/cost_$p.out")
    echo "[ subband ] cost, $p: $((ir / 100)) instructions a hop (x86-64, callgrind)"
done
