#!/bin/sh
# The design's 12.9: the guide's echo example (examples/echo.cpp), its canceller alone traced hop by
# hop, then again with the shadow rescue held off. Prints at every 16th hop and around the latch and
# the lift the last hop's explained ratio, the latch, the two rescues' counts, the lifts and the
# main filter's smoothed residual power over the shadow's, then each run's own lines: the residual
# below the echo over 2 to 4 s is the canceller alone's. The page's reading, after 3.84 s, is the
# path's, whose canceller lifts in both runs.
#
#   docs/sketches/cancellers/rescue/run.sh [build-dir]
#
# Copyright 2026 Timothy Place

set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=$(cd "${1:-$root/build}" && pwd)
work=$(mktemp -d)
python3 "$here/patch.py" "$root/examples/echo.cpp" "$work"
for v in traced held; do
    c++ -O2 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off -I "$root/examples" \
        -I "$build/generated/include" -I "$root/include" "$work/echo_$v.cpp" "$root/src/handler/trap.cpp" \
        "$build/libcatenae.a" -o "$work/$v"
done
echo "== the example's canceller alone"
"$work/traced"
echo "== the same, its shadow rescue held off"
"$work/held"
