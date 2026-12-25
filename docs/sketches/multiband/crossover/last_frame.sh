#!/bin/sh
# Copyright 2026 Timothy Place
#
# A ramp's last frame: does it have to be the static form's own frame, run by the static form's
# function?
#
#   crossover/last_frame.sh       run from docs/sketches/multiband; writes crossover/out/last-frame.txt
#
# crossover.h leaves a ramp one frame before its end and gives that frame, whose words are the
# design's own, to the function both forms rest in. Two other ways to write it are made here in
# copies of the header: the ramp's loop runs its last frame with the design's words copied, or with
# the words derived from the goal's g as its other frames' are (mutants.py's `last_frame_derived`).
# The tests cannot tell the three apart, being built with contraction off. This compiles
# rest_probe.cpp over each, by g++ and by clang++-18, at the compilers' defaults and with
# -ffp-contract=fast -march=haswell, and prints the shapes whose two forms differ outside a ramp and
# the counts of shapes that differ in each part.
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as build.sh reads them
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$sketch/../../.." && pwd)}
out=$here/out/last-frame.txt
mkdir -p "$here/out"

{
    echo "A ramp's last frame at rest (crossover.h as it is), and in the ramp's own loop with the design's words"
    echo "copied or derived from the goal's g: the shapes whose two forms differ outside a ramp, and the counts"
    echo "(rest_probe.cpp)."
    for cxx in g++ clang++-18; do
        CXX=$cxx TESTS=0 "$sketch/build.sh" crossover >/dev/null
        tree=$(CXX=$cxx "$sketch/build.sh" -t)
        work=$tree/last-frame
        mkdir -p "$work/copied/sketch" "$work/derived/sketch"
        python3 - "$sketch/include/sketch/crossover.h" "$work" <<'PY'
import sys
text = open(sys.argv[1]).read()
loop = "for (; frame < frames && st.remaining > 1; ++frame) {"
derive = "                    w[s] = kernel::derive(word_at(st, s));\n                }\n"
for old in (loop, derive):
    if text.count(old) != 1:
        sys.exit("last_frame.sh: the text it changes is not in crossover.h once")
derived = text.replace(loop, loop.replace("> 1", "> 0"))
copied = derived.replace(derive, derive + "                if (st.remaining == 0) {\n"
                                          "                    w = m_design.filter.words();\n                }\n")
open(sys.argv[2] + "/derived/sketch/crossover.h", "w").write(derived)
open(sys.argv[2] + "/copied/sketch/crossover.h", "w").write(copied)
PY
        libs="$tree/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o $tree/libsketch.a $tree/catenae/libcatenae.a"
        for flags in "" "-ffp-contract=fast -march=haswell"; do
            rm -f "$work"/probe-*
            for which in rest copied derived; do
                first=$([ $which = rest ] && echo "-I$sketch/include" || echo "-I$work/$which")
                # shellcheck disable=SC2086
                $cxx -O3 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic $flags $first -I"$here" \
                    -I"$tree/catenae/generated/include" -I"$root/include" -I"$sketch/include" "$here/rest_probe.cpp" $libs \
                    -o "$work/probe-$which" &
            done
            wait
            for which in rest copied derived; do
                echo
                echo "== $($cxx --version | head -1), -O3 ${flags:-(the compiler's defaults)}, the last frame $which"
                "$work/probe-$which" >"$work/said" || true
                sed 1d "$work/said"
            done
        done
    done
} | tee "$out"
