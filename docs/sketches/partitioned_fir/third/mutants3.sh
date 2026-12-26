#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/third): that this directory's programs fail when the
# stage or the exchange's one call is wrong. Each mutant is a copy of this directory's sources
# under OUT with one place of a header changed, built over the library's build tree as
# CMakeLists.txt builds the program named for it (THIRD_SOURCES the copy), and run; the line
# printed is the program's PASS and FAIL words in order and its last line, which counts the FAILs.
# A mutant whose line has no FAIL was not seen.
#
#   mutants3.sh CATENAE_ROOT CATENAE_BUILD OUT
set -u
root=$1
build=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"

# mutant NUMBER FILE OLD NEW WHAT TARGET [ARGS...]: further TARGET ARGS runs follow with `also`.
mutant() {
    number=$1
    file=$2
    old=$3
    new=$4
    what=$5
    shift 5
    dir="$out/mutant_$number"
    rm -rf "$dir"
    mkdir -p "$dir/src"
    cp "$here"/*.h "$here"/*.cpp "$dir/src/"
    python3 - "$dir/src/$file" "$old" "$new" <<'PY' || { echo "mutant $number: the place to change was not found once"; return; }
import sys
path, old, new = sys.argv[1:4]
text = open(path).read()
if text.count(old) != 1:
    sys.exit(1)
open(path, "w").write(text.replace(old, new))
PY
    cmake -S "$here" -B "$dir/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++-13 \
        -DCMAKE_C_COMPILER=gcc-13 -DTHIRD_CATENAE_ROOT="$root" -DTHIRD_CATENAE_BUILD="$build" \
        -DTHIRD_SOURCES="$dir/src" > "$dir/configure.log" 2>&1
    echo "mutant $number: $what"
    run "$@"
}

# run TARGET [ARGS...]: builds and runs one program of the last mutant.
run() {
    target=$1
    shift
    if cmake --build "$dir/build" -j2 --target "$target" > "$dir/build_$target.log" 2>&1; then
        TSAN_OPTIONS=halt_on_error=0 "$dir/build/$target" "$@" > "$dir/run_$target.txt" 2>&1
        echo "    $target $*: exit $?, $(grep -c 'WARNING: ThreadSanitizer' "$dir/run_$target.txt") sanitizer reports;" \
             "$(grep -oE '^(PASS|FAIL)' "$dir/run_$target.txt" | sort | uniq -c | tr -s ' \n' ' ');" \
             "$(grep -E '^[0-9]+ FAIL' "$dir/run_$target.txt" | tail -1)"
    else
        echo "    $target: did not build"
    fi
}

# (A) The stage.
mutant 1 partitioned_fir_sketch3.h \
    '            if (count == 0) {
                begin(st); // a hop'"'"'s first frame: here alone a design is taken up' \
    '            if (count == 0 && left == frames) {
                begin(st); // a hop'"'"'s first frame: here alone a design is taken up' \
    "a design taken up only where a hop's first frame is a call's first" \
    measure3 1
run measure3 2

mutant 2 partitioned_fir_sketch3.h \
    '            result = result || st.count == 0u;' \
    '            result = true;' \
    "a stage that steps says it has settled always, as the second sketch's does" \
    measure3 2
run two_threads3 2000 300
run two_threads3_tsan 2000 0

mutant 3 partitioned_fir_sketch3.h \
    '            result = result && st.fade.fading == 0u;' \
    '            static_cast<void>(0);' \
    "a stage that fades says it has settled once the faded hop has begun" \
    measure3 2
run two_threads3 2000 300
run two_threads3_tsan 2000 0

mutant 4 partitioned_fir_sketch3.h \
    '        const source          was    = first_source(st);' \
    '        const source          was    = k_fades ? first_source(st) : source{m_design.data(), m_design.counts().data()};' \
    "a stage that steps completes a hop with the configuration's design, not the hop's" \
    measure3 2
run measure3 3
run measure3 4
run pfir3_verify_stereo_step_spread_set4

mutant 5 partitioned_fir_sketch3.h \
    '        const source          now    = source_of(st.to);' \
    '        const source          now    = source{m_design.data(), m_design.counts().data()};' \
    "a faded hop is faded to the configuration's design, not the one the hop took up" \
    measure3 2
run measure3 4
run pfir3_verify_stereo_fade_spread_set4

mutant 6 partitioned_fir_sketch3.h \
    '                            advance(st, source_of(st.to), st.second.at, st.second.partial.data(),
                                    due(st.second.at, count));' \
    '                            advance(st, source_of(st.to), st.second.at, st.second.partial.data(), 0u);' \
    "a faded hop's new design is not spread: its older terms wait for the completing call" \
    terms3
run measure3 2

# (B) The exchange's one call.
mutant 7 exchange_sketch3.h \
    '                if (stage.settled(state)) {
                    release();
                }
                return take([&stage]' \
    '                static_cast<void>(state);
                release();
                return take([&stage]' \
    "take_into() releases without asking the stage" \
    two_threads3 2000 300
run two_threads3_tsan 2000 0

mutant 8 exchange_sketch3.h \
    '                if (stage.settled(state)) {
                    release();
                }
                return take([&stage](const T& arrived) noexcept { stage.set_design(arrived); });' \
    '                const bool took = take([&stage](const T& arrived) noexcept { stage.set_design(arrived); });
                if (stage.settled(state)) {
                    release();
                }
                return took;' \
    "take_into() takes first and asks the stage after (the other order)" \
    two_threads3 2000 300
run two_threads3_tsan 2000 0

mutant 9 exchange_sketch3.h \
    '                if (stage.settled(state)) {
                    release();
                }
                return take([&stage](const T& arrived) noexcept { stage.set_design(arrived); });' \
    '                const bool settled = stage.settled(state);
                const bool took    = take([&stage](const T& arrived) noexcept { stage.set_design(arrived); });
                if (settled) {
                    release();
                }
                return took;' \
    "take_into() asks the stage, takes, and then releases on the earlier answer" \
    two_threads3 2000 300
run two_threads3_tsan 2000 0
