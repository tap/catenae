#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/second): that measure2's sections fail when the stage
# is wrong. Each mutant is a copy of this directory under OUT with one line of the header or the
# kernel changed, built over the library's build tree as CMakeLists.txt builds measure2, and run
# on the one section named for it; the line printed is that section's verdict, which is FAIL for
# every mutant if the section sees it.
#
#   mutants.sh CATENAE_ROOT CATENAE_BUILD OUT
set -u
root=$1
build=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"

# mutant NUMBER SECTION FILE OLD NEW WHAT
mutant() {
    number=$1
    section=$2
    file=$3
    old=$4
    new=$5
    what=$6
    dir="$out/mutant_$number"
    rm -rf "$dir"
    mkdir -p "$dir/src"
    cp "$here"/*.h "$here"/*.cpp "$here/CMakeLists.txt" "$dir/src/"
    python3 - "$dir/src/$file" "$old" "$new" <<'PY' || { echo "mutant $number: the line to change was not found"; return; }
import sys
path, old, new = sys.argv[1:4]
text = open(path).read()
if text.count(old) != 1:
    sys.exit(1)
open(path, "w").write(text.replace(old, new))
PY
    cmake -S "$dir/src" -B "$dir/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-13 \
        -DCMAKE_C_COMPILER=gcc-13 -DPFIR2_CATENAE_ROOT="$root" -DPFIR2_CATENAE_BUILD="$build" \
        -DPFIR2_FIRST="$here/.." -DPFIR2_SANITIZED=OFF > "$dir/configure.log" 2>&1
    if cmake --build "$dir/build" -j2 --target measure2 > "$dir/build.log" 2>&1; then
        "$dir/build/measure2" "$section" > "$dir/run.txt" 2>&1
        echo "mutant $number ($what), section $section: $(grep -E '^(PASS|FAIL)' "$dir/run.txt" | cut -c1-4 | tr '\n' ' ')"
    else
        echo "mutant $number ($what): did not build"
    fi
}

mutant 1 E partitioned_fir_kernel2.cpp \
    'const T w   = static_cast<T>(n + 1) / length;' \
    'const T w   = static_cast<T>(n) / length;' \
    "the fade's weight n / Hop"
mutant 2 B partitioned_fir_sketch2.h \
    'if (!same_design(st.latched.made)) {' \
    'if (!same_view(st.latched.made)) {' \
    "step and spread: the view alone, no serial"
mutant 3 C partitioned_fir_sketch2.h \
    's.whole * count + (s.part * count + (Spread - 1u)) / Spread;' \
    's.whole * count + (s.part * count) / Spread;' \
    "the share rounded down"
mutant 4 A partitioned_fir_sketch2.h \
    'base_was += partitions_of(was, o);' \
    'base_was += 0u;' \
    "an output's place in the packed table not accumulated"
mutant 5 E partitioned_fir_sketch2.h \
    'st.latched.made = latch_of_design(); // the design that made the last completed hop' \
    'static_cast<void>(0);' \
    "the faded-to design not taken as the one that made the hop"
mutant 6 B partitioned_fir_sketch2.h \
    'if (st.latched.made.serial != m_serial) { // the same table, set again: other values, perhaps' \
    'if (false) {' \
    "fade and spread: the same view set again keeps its sums"
mutant 7 E partitioned_fir_sketch2.h \
    'if (st.fade.active == 0u || !same_design(st.fade.to)) {' \
    'if (st.fade.active == 0u) {' \
    "fade and spread: a second design before the faded hop keeps the first's sums"
mutant 8 A partitioned_fir_sketch2.h \
    'term(partial + c.at_o * k_bins, h, spectrum(st, c.at_i, c.at_p - 1u), c.fresh != 0u);' \
    'term(partial + c.at_o * k_bins, h, spectrum(st, c.at_i, c.at_p), c.fresh != 0u);' \
    "spread: a term's spectrum one hop older"
