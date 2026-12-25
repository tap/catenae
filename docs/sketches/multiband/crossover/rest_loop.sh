#!/bin/sh
# Copyright 2026 Timothy Place
#
# The resting loop three ways, under two compilers and two sets of flags.
#
#   crossover/rest_loop.sh          run from docs/sketches/multiband; writes crossover/out/rest-loop.txt
#
# At rest the moving form is the static form bit for bit with contraction off, which the tests hold.
# Where a compiler may fuse a multiply and an add (-ffp-contract=fast on a target with the
# instruction: -march=haswell here), it may fuse them in one copy of a loop and not in another, so
# two forms that each hold a copy can differ, and nothing is promised. This says what was seen: it
# compiles crossover/rest_probe.cpp and four counted rows of crossover/workload.cpp (stereo, 4
# bands, LR4, float: the static form, the same as a constant expression, the moving form at rest, and
# the moving form ramping every frame), each with the resting loop
#
#   a function of each form   SKETCH_CROSSOVER_SHARED_REST=1, the sketch's own: not inlined, which
#                             GCC may still clone for a call site's constants
#   one function of both      SKETCH_CROSSOVER_SHARED_REST=2: not inlined, and on GCC not cloned
#   inlined into each form    SKETCH_CROSSOVER_SHARED_REST=0
#
# by g++ and by clang++-18, with the compiler's defaults at -O3 and with -ffp-contract=fast
# -march=haswell. The probe names each shape whose forms, their calls cut alike, differ outside a ramp
# and counts them, over 198 shapes, and each whose static form changes a bit when its own calls are
# cut another way; and nm says how many functions one shape's resting loop is in its image, a clone
# counted as one. The rows are counted under callgrind as scripts/icount.py counts a host row, the
# instructions inside catenae_host_counted() over the 64000 frames of its 1000 buffers. Each row is a
# program of its own,
# so a row's copy of the loop is its own whichever way it is compiled: the rows say what a form costs,
# the probe whether two forms in one program are the same bits.
#
# It builds on a tree of the sketch for each compiler (build.sh), for catenae's generated headers and
# the two libraries, which are compiled as they always are, contraction off.
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as build.sh reads them
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$sketch/../../.." && pwd)}
out=$here/out/rest-loop.txt
mkdir -p "$here/out"

frames=64000
count_row() {
    # The instructions callgrind collects inside the counted function.
    valgrind --tool=callgrind --toggle-collect=catenae_host_counted --callgrind-out-file=/dev/null "$1" 2>&1 >/dev/null \
        | sed -n 's/^==[0-9]*== Collected : \([0-9]*\).*/\1/p'
}

{
    echo "The resting loop a function of each form, one function of both, and inlined into each form: values that"
    echo "differ between the two forms, the functions the loop is in the probe's image, and instructions a frame"
    echo "(stereo, 4 bands, LR4, float; callgrind, $frames frames)."
    echo
    for cxx in g++ clang++-18; do
        CXX=$cxx TESTS=0 "$sketch/build.sh" crossover >/dev/null
        tree=$(CXX=$cxx "$sketch/build.sh" -t)
        work=$tree/rest-loop
        mkdir -p "$work"
        for flags in "" "-ffp-contract=fast -march=haswell"; do
            # The probe is a minute of compiler: the three ways are compiled at once.
            libs="$tree/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o $tree/libsketch.a
                  $tree/catenae/libcatenae.a"
            common="-O3 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic $flags
                    -I$here -I$tree/catenae/generated/include -I$root/include -I$sketch/include -I$root/tools/probe"
            rm -f "$work"/probe* "$work"/row*
            for shared in 1 2 0; do
                # shellcheck disable=SC2086
                $cxx $common -DSKETCH_CROSSOVER_SHARED_REST=$shared "$here/rest_probe.cpp" $libs -o "$work/probe$shared" &
            done
            wait
            for shared in 1 2 0; do
                for form in 0 3 1 2; do
                    # shellcheck disable=SC2086
                    $cxx $common -DSKETCH_CROSSOVER_SHARED_REST=$shared -DSKETCH_X_FORM=$form "$here/workload.cpp" $libs \
                        -o "$work/row$form"
                done
                case $shared in
                1) how="a function of each form" ;;
                2) how="one function of both" ;;
                0) how="inlined into each form" ;;
                esac
                echo "== $($cxx --version | head -1), -O3 ${flags:-(the compiler's defaults)}, the resting loop $how"
                returned=0
                "$work/probe$shared" >"$work/said" || returned=$?
                sed 1d "$work/said"
                nm -C "$work/probe$shared" | grep 'crossover_kernel<float, 4ul, 4ul>::rest<2ul, ' >"$work/names" || true
                echo "  the probe returned $returned; the float, stereo, 4 bands, LR4 resting loop in its image:" \
                    "$(cut -d' ' -f1 "$work/names" | sort -u | wc -l) functions under $(wc -l <"$work/names") names"
                for form in 0 3 1 2; do
                    case $form in
                    0) name="the static form" ;;
                    3) name="the static form, a constant" ;;
                    1) name="the moving form at rest" ;;
                    2) name="the moving form ramping" ;;
                    esac
                    counted=$(count_row "$work/row$form")
                    sum=$("$work/row$form" | sed 's/.*checksum=//')
                    echo "  $name: $(awk "BEGIN { printf \"%.1f\", $counted / $frames }") instructions a frame ($counted), checksum $sum"
                done
                echo
            done
        done
    done
} | tee "$out"
