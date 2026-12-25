#!/bin/sh
# Copyright 2026 Timothy Place
#
# The crossover's tests on boards under QEMU, both of a board's images in one record.
#
#   crossover/boards.sh [KEY...]     run from docs/sketches/multiband; m4f and m55 by default
#
# The battery is past a board's code memory, so CMakeLists.txt makes two images of it there. build.sh
# builds and runs both and records the first; this adds the second's lines and its size to
# crossover/out/tests-<tree>.txt. A board is built at -Os (MinSizeRel), as catenae's legs are.
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS, TYPE, LEVEL    as build.sh reads them
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
image=sketch_crossover_orders_tests
for key in ${*:-m4f m55}; do
    KEY=$key RECORD=1 "$sketch/build.sh" crossover
    tree=$(KEY=$key "$sketch/build.sh" -t)
    record=$here/out/tests-$(basename "$tree").txt
    ctest --test-dir "$tree" -R "^${image}_emulated\$" -V >"$tree/orders.log" 2>&1
    tr -d '\r' <"$tree/orders.log" | sed -E 's/^[0-9]+: //' | grep -E '^\[ *(crossover|=+|PASSED|FAILED) *\]' \
        | sed -E 's/ \([0-9]+ ms total\)$//' >>"$record"
    arm-none-eabi-size "$tree/crossover/$image" | awk 'NR == 2 { print "[ image ] " $1 " bytes of text, " $2 \
        " of data, " $3 " of bss" }' >>"$record"
    grep "PASSED\|FAILED\|image" "$record"
done
