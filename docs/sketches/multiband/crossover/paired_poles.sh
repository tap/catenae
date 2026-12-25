#!/bin/sh
# Copyright 2026 Timothy Place
#
# A side's two real poles as one section, or as two: both ways.
#
#   crossover/paired_poles.sh       run from docs/sketches/multiband; writes crossover/out/paired-poles.txt
#
# At an order whose split cascades a Butterworth of odd order twice (2, 6, 10 and 14) each side has
# two first-order sections at the crossover's corner. crossover.h runs them as one second-order
# section of Q 1/2 (k = 2), as the model's tree has them (SKETCH_CROSSOVER_PAIRED_POLES=1, the
# default), or as the two first-order sections nodes.h's split_sections() lists (0). This compiles,
# each way and with g++:
#
#   the response tests (test_crossover_response.cpp), and runs the ones that read an order of that
#   kind: each band against the closed form, the sum's flatness, the phase where two bands cross
#   sizes.cpp, for the sections and the bytes at LR2
#   three counted rows of workload.cpp at LR2 (stereo, 4 bands, float), counted under callgrind as
#   scripts/icount.py counts a host row, over the 64000 frames of their 1000 buffers
#
# and the rows again with clang++-18. It builds on a tree of the sketch (build.sh) for the libraries,
# the test support and catenae's generated headers; the tests are compiled as that tree compiles
# them, contraction off, and the rows at the compiler's defaults, as count.sh's are.
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as build.sh reads them
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$sketch/../../.." && pwd)}
out=$here/out/paired-poles.txt
mkdir -p "$here/out"
frames=64000

count_row() {
    valgrind --tool=callgrind --toggle-collect=catenae_host_counted --callgrind-out-file=/dev/null "$1" 2>&1 >/dev/null \
        | sed -n 's/^==[0-9]*== Collected : \([0-9]*\).*/\1/p'
}

CXX=g++ TESTS=0 "$sketch/build.sh" crossover >/dev/null
tree=$(CXX=g++ "$sketch/build.sh" -t)
gtest=$(sed -n 's/^FETCHCONTENT_SOURCE_DIR_GOOGLETEST:[A-Z]*=//p' "$tree/CMakeCache.txt")
[ -n "$gtest" ] || gtest=$tree/_deps/googletest-src
work=$tree/paired-poles
mkdir -p "$work"
includes="-I$here -I$tree/catenae/generated/include -I$root/include -I$sketch/include"
handler=$tree/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o
support="$tree/catenae/CMakeFiles/catenae_test_support.dir/tests/support/catenae_test/floating_point.cpp.o
         $tree/catenae/CMakeFiles/catenae_check_trap.dir/tests/support/catenae_test/check_trap.cpp.o"

{
    echo "A side's two real poles as one section of Q 1/2 (paired) and as two first-order sections (unpaired)."
    for paired in 1 0; do
        how=$([ $paired = 1 ] && echo paired || echo unpaired)
        echo
        echo "== $how (SKETCH_CROSSOVER_PAIRED_POLES=$paired)"
        common="-O3 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -DSKETCH_CROSSOVER_PAIRED_POLES=$paired"
        # shellcheck disable=SC2086
        g++ $common -ffp-contract=off $includes -I"$root/tests/support" -isystem "$gtest/googletest/include" \
            -c "$here/test_crossover_response.cpp" -o "$work/response.o"
        # shellcheck disable=SC2086
        g++ -O3 $support "$work/response.o" -o "$work/response" "$tree/catenae/libcatenae.a" "$tree/lib/libgtest_main.a" \
            "$tree/libsketch.a" "$tree/lib/libgtest.a" "$tree/catenae/libcatenae.a"
        "$work/response" --gtest_color=no --gtest_print_time=0 \
            --gtest_filter='*EachBandIsTheClosedForm*:*TheSumIsFlat*:*TheBandsArePhased*' \
            | grep -E '^\[ crossover \] (bands|flat|phase).*(LR2|orders 5, 6|orders 9 to 12|orders 13 to 16)|^\[  (PASSED|FAILED)' \
            | cut -c1-230
        # shellcheck disable=SC2086
        g++ $common -ffp-contract=off $includes "$here/sizes.cpp" $handler "$tree/libsketch.a" "$tree/catenae/libcatenae.a" \
            -o "$work/sizes"
        "$work/sizes" | sed -n '/sections  words/,/^$/p' | sed -n '1,2p'
        "$work/sizes" | grep ' LR2 '
        for cxx in g++ clang++-18; do
            for form in 0 1 2; do
                # shellcheck disable=SC2086
                $cxx $common $includes -I"$root/tools/probe" -DSKETCH_X_ORDER=2 -DSKETCH_X_FORM=$form "$here/workload.cpp" \
                    $handler "$tree/libsketch.a" "$tree/catenae/libcatenae.a" -o "$work/row$form"
                name=$([ $form = 0 ] && echo "the static form" || { [ $form = 1 ] && echo "the moving form at rest" || echo "the moving form ramping"; })
                counted=$(count_row "$work/row$form")
                echo "  $($cxx --version | head -1 | cut -d' ' -f1-2), LR2, stereo, 4 bands, float, $name:" \
                    "$(awk "BEGIN { printf \"%.1f\", $counted / $frames }") instructions a frame ($counted)"
            done
        done
    done
} | tee "$out"
