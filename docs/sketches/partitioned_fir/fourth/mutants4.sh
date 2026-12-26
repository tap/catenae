#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/fourth): that the checks fail when the stage is wrong.
# Each mutant is a copy of the sources under OUT with one place changed, compiled with GCC 13 at -O1
# over the library's build tree, and run a section at a time; the line printed is the sections that
# ended FAIL, or died. A mutant whose line names none was not seen.
#
#   mutants4.sh CATENAE_BUILD OUT [FIRST LAST]      from anywhere; about two minutes a mutant
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=$1
out=$2
first=${3:-0}
last=${4:-99}
mkdir -p "$out"
gtest="$build/_deps/googletest-src/googletest"
includes="-I$here/../structures -I$here/../third -I$here/../second -I$root/tests/support"
includes="$includes -isystem $root/include -isystem $build/generated/include"
includes="$includes -isystem $gtest/include"
flags="-std=c++17 -O1 -fno-exceptions -fno-rtti -ffp-contract=off -w"
g++-13 $flags -I"$gtest" $includes -c "$gtest/src/gtest-all.cc" -o "$out/gtest.o"
g++-13 $flags $includes -c "$root/src/handler/trap.cpp" -o "$out/trap.o"
g++-13 $flags $includes -c "$here/../second/partitioned_fir_kernel2.cpp" -o "$out/old2.o"
g++-13 $flags $includes -c "$here/../structures/structures_kernel.cpp" -o "$out/old1.o"

# mutant NUMBER FILE OLD NEW WHAT: the one place OLD is found in FILE becomes NEW.
mutant() {
    [ "$1" -ge "$first" ] && [ "$1" -le "$last" ] || return
    dir="$out/mutant_$1"
    rm -rf "$dir"
    mkdir -p "$dir"
    cp "$here"/*.h "$here"/takeup4.cpp "$here"/stage4.cpp "$here"/accuracy4.cpp \
        "$here"/partitioned_fir_kernel4.cpp "$dir/"
    python3 - "$dir/$2" "$3" "$4" <<'PY' ||
import sys
path, old, new = sys.argv[1:4]
text = open(path).read()
if text.count(old) != 1:
    sys.exit(1)
open(path, "w").write(text.replace(old, new))
PY
        { echo "mutant $1: the place was not found once"; return; }
    failed=""
    for program in stage4 accuracy4 takeup4; do
        g++-13 $flags -I"$dir" $includes "$dir/$program.cpp" "$dir/partitioned_fir_kernel4.cpp" \
            "$out/old1.o" "$out/old2.o" "$out/trap.o" "$out/gtest.o" "$build/libcatenae.a" \
            -lpthread -o "$dir/$program" 2> "$dir/$program.log" \
            || { failed="$failed $program:does-not-build"; continue; }
        case $program in
            stage4) sections="1 2 3 4 5 7" ;;
            accuracy4) sections="4 5" ;;
            takeup4) sections="64" ;;
        esac
        for section in $sections; do
            timeout 120 "$dir/$program" $section > "$dir/$program.$section.txt" 2>&1 \
                || failed="$failed $program:$section"
        done
        rm -f "$dir/$program"
    done
    echo "mutant $1, $5: failed:${failed:- none}"
}

h=partitioned_fir_sketch4.h
k=partitioned_fir_kernel4.cpp
mutant 1 $k "to[(hop - 1) * stride] = fresh[(hop - 1) / 2].im;" \
    "to[(hop - 1) * stride] += (fresh[(hop - 1) / 2].im - to[(hop - 1) * stride]);" \
    "the fade's last frame not the new design's itself"
mutant 2 $h "const std::size_t ago = 3 * p;" "const std::size_t ago = p;" \
    "the ring read at every hop"
mutant 3 $h "            result = same_view(st.held.last);" "            result = true;" \
    "next hop: a fade settled from the set"
mutant 4 $h "same_view(st.held.now) && st.held.fading == 0u;" "same_view(st.held.now);" \
    "first frame: a fade settled when it is taken up"
mutant 5 $h "result = same_view(st.held.now) || st.count == 0u;" "result = true;" \
    "first frame: a step settled from the set"
mutant 6 $h "            hold_design(st.held.last);
        }
        if constexpr (!k_next) {" "        }
        if constexpr (!k_next) {" "a reset that leaves the last design's view"
mutant 7 $h "            if (fading) { // the design faded from is read no more" \
    "            if (fading && k_paths == 0u) {" "a fade that never ends"
mutant 8 $h "            const std::size_t take = std::min" \
    "            if constexpr (k_next && k_fades) {
                if (left == frames && st.count == 0u) {
                    hold_design(st.held.last);
                }
            }
            const std::size_t take = std::min" "next hop: the fade lost where a set meets a hop"
mutant 9 $h "parts::saturating_sum(parts::saturating_product(most - 1u, 3u), 1u);" \
    "parts::saturating_sum(parts::saturating_product(most - 1u, 3u), most == 1u ? 1u : 0u);" \
    "a ring one spectrum short"
mutant 10 $h "            same = same && held.counts[path] == m_design.counts()[path];" \
    "            same = same && path < k_paths;" "the counts left out of the view compared"
mutant 11 $h "parts::saturating_sum(parts::saturating_product(p, 3u), 1u), Hop)" \
    "parts::saturating_sum(parts::saturating_product(p, 3u), 0u), Hop) + (p == 0u ? Hop : 0u)" \
    "the tail a hop short"
mutant 12 $h "const std::size_t most  = (st.bound - 1u) / 3u + 1u;" \
    "const std::size_t most  = (st.bound - 1u) / 3u + 2u;" "a partition past the ring's read"
mutant 13 $h "const std::size_t p = Order == sum_order::input_newest ? k : n - 1u - k;
                    term(y, h + p * k_bins, spectrum(st, i, p), fresh);
                    fresh = false;
                }
                h += counts[i * Out + o] * k_bins;" \
    "const std::size_t p = Order == sum_order::input_newest ? k : n - 1u - k;
                    term(y, h + p * k_bins, spectrum(st, i, p), fresh);
                    fresh = false;
                }
                h += n * k_bins;" "a path cut short, the next read where the cut ends"
mutant 14 $h "                to[n * Out] = value_type{};" \
    "                to[n * Out] += value_type{};" "an output of no path not written"
mutant 15 $h "ok = ok && h[0].im <= value_type{} && h[0].im >= value_type{}
                 && h[bins - 1].im" "ok = ok && h[bins - 1].im" "from_table() takes a DC not real"
mutant 16 $h "else if (table_bins < table_size(counts)) {" \
    "else if (table_bins + 1 < table_size(counts)) {" "a table one bin short taken"
mutant 17 $h "        for (backing_value& v : ring) {
            v = backing_value{};" "        for (backing_value& v : ring.first(k_bins)) {
            v = backing_value{};" "a reset that leaves the ring"
mutant 18 $h "h_now += bins_of(now.counts, o);" "h_now += bins_of(first.counts, o);" \
    "a fade that walks the new table by the old counts"
mutant 19 $h "                if (st.count == 0u) {
                    begin(st);" "                if (st.count == 0u || left == frames) {
                    begin(st);" "first frame: taken up inside a hop"
mutant 20 $h "(k_next ? Hop : 2 * Hop - 1)" "(k_next ? Hop - 1 : 2 * Hop - 2)" \
    "the tail of a fade to silence a frame short"
mutant 21 $h "return frames_after(m_design.most_partitions());" \
    "return frames_after(m_design.longest_partitions());" "the exact tail the design's own"
mutant 22 $h "spec.longest_taps < longest;" \
    "partitions_for(spec.longest_taps) < partitions_for(longest);" \
    "a bound under the longest response's taps and of its partitions taken"
mutant 23 $h "return asked == 0u ? 1u : asked;" "return asked;" "a ring of no partition"
