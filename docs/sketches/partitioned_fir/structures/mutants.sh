#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/structures): that structures_check fails when a structure
# or the stage is wrong. Each mutant is a copy of the sources under OUT with one place changed,
# compiled with GCC 13 at -O1 over the library's build tree, and run a section at a time; the line
# printed is the sections that ended FAIL, or died. A mutant whose line names none was not seen.
#
#   mutants.sh CATENAE_BUILD OUT      from anywhere; about a minute a mutant
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=$1
out=$2
mkdir -p "$out"
includes="-I$here/../third -I$here/../second -I$root/tests/support -isystem $root/include"
includes="$includes -isystem $build/generated/include"
includes="$includes -isystem $build/_deps/googletest-src/googletest/include"
flags="-std=c++17 -O1 -fno-exceptions -fno-rtti -ffp-contract=off -w"
g++-13 $flags -I"$build/_deps/googletest-src/googletest" $includes -c \
    "$build/_deps/googletest-src/googletest/src/gtest-all.cc" -o "$out/gtest.o"
g++-13 $flags $includes -c "$root/src/handler/trap.cpp" -o "$out/trap.o"
g++-13 $flags $includes -I"$here" -c "$here/../second/partitioned_fir_kernel2.cpp" \
    -o "$out/kernel2.o"

# mutant NUMBER FILE OLD NEW WHAT: the one place OLD is found in FILE becomes NEW.
mutant() {
    dir="$out/mutant_$1"
    rm -rf "$dir"
    mkdir -p "$dir"
    cp "$here"/*.h "$here"/structures_check.cpp "$here"/structures_kernel.cpp "$dir/"
    python3 - "$dir/$2" "$3" "$4" <<'PY' ||
import sys
path, old, new = sys.argv[1:4]
text = open(path).read()
if text.count(old) != 1:
    sys.exit(1)
open(path, "w").write(text.replace(old, new))
PY
        { echo "mutant $1: the place was not found once"; return; }
    g++-13 $flags -I"$dir" $includes "$dir/structures_check.cpp" "$dir/structures_kernel.cpp" \
        "$out/kernel2.o" "$out/trap.o" "$out/gtest.o" "$build/libcatenae.a" -lpthread \
        -o "$dir/check" 2> "$dir/build.log" || { echo "mutant $1: did not build"; return; }
    failed=""
    for section in 1 2 3 5 8; do
        timeout 120 "$dir/check" $section > "$dir/$section.txt" 2>&1 || failed="$failed $section"
    done
    echo "mutant $1, $5: sections failed:${failed:- none}"
}

h=structures.h
mutant 1 $h "falling(f, held + i, In, Hop);" "rising(f, held + i, In, Hop);" "A: the fade's ramp"
mutant 2 $h "return (d.most_partitions() == 0u ? std::size_t{1} : d.most_partitions()) + 1u;" \
    "return d.longest_partitions() + 1u;" "A: the tail stated from the design's own length"
mutant 3 $h "for (std::size_t o = 0; changed && o < Out;" \
    "for (std::size_t o = 0; fading && o < Out;" \
    "B, samples: a step without the tail made again"
mutant 4 $h "for (std::size_t o = 0; changed && !fading && o < Out; ++o) {" \
    "for (std::size_t o = 0; false && o < Out; ++o) {" "B, bins: the same"
mutant 5 $h "k_bins && Change == change::fade ? 1u : 0u;" "0u;" \
    "B, bins: a fade with no spectrum more in the ring"
mutant 6 $h "((most == 0 ? 0u : most - 1u) * M + 1u) * bins;" \
    "((most == 0 ? 0u : most - 1u) * M + (most > 1 ? 0u : 1u)) * bins;" \
    "C: a ring one spectrum short"
mutant 7 $h "parts::behind(own.newest, p * M, bound)" "parts::behind(own.newest, p, bound)" \
    "C: the ring read at every hop"
mutant 8 $h "if (g != turn) {" "if (g + 1u != turn && g != turn) {" \
    "S1: one group's pending output not made again"
mutant 9 $h "g <= own.turn ? own.round : parts::behind(own.round, 1u, bound);" "own.round;" \
    "S1: a group later in the turn read a round too new"
mutant 10 $h "same_view(st.to) && st.changed == 0u : same_view(st.to) || st.count == 0u;" \
    "true : true;" \
    "the stage: always settled"
mutant 11 $h "            if (count == 0) {
                begin(st);" "            {
                begin(st);" "the stage: a design taken up at every call"
mutant 12 $h "if constexpr (Structure::ring_rests) {" "if constexpr (false) {" \
    "the stage: a reset that leaves the ring"
