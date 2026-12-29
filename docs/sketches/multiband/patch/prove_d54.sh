#!/bin/sh
# Copyright 2026 Timothy Place
#
# d54.patch over a copy of the library: what it changes, and that catenae's battery passes with it.
#
#   patch/prove_d54.sh          run from docs/sketches/multiband; writes patch/out/prove-d54.txt
#
# It exports the checkout's HEAD under the build directory, applies the patch, and then
#   1. compiles beside_dry.cpp, one_stage.cpp and held_large.cpp over the library as it is and over the
#      copy, under g++ and clang++-18: what is refused, and in which words. Over the copy each_band says
#      `is_size_exempt` where it says `is_chain` over the library as it is, and a copy of catedyn's
#      headers is read too, as they are and with catedyn.patch;
#   2. runs the source checks over the copy (layout, budgets, the requirements' trace);
#   3. builds the copy's whole battery and runs it, the compile-fail cases included, at each level of
#      LEVELS (boundary and audit by default) with g++;
#   4. builds the holder's part of the sketch over the copy, each_band as in 1 and catedyn as it is, and
#      runs its tests at both levels.
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as build.sh reads them
#   CATEDYN_ROOT                                      catedyn's checkout, beside the repository by default
#   LEVELS                                            the levels, "boundary audit" by default
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$sketch/../../.." && pwd)}
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}/d54
catedyn=${CATEDYN_ROOT:-$(cd "$root/.." && pwd)/catedyn}
jobs=${JOBS:-$(nproc 2>/dev/null || echo 4)}
copy=$build/catenae
mkdir -p "$here/out"
out=$here/out/prove-d54.txt

# The copy is made once for a commit and a patch, so a second run builds nothing of the battery again.
made="$(git -C "$root" rev-parse HEAD) $(cksum <"$here/d54.patch")"
if [ "$(cat "$build/made" 2>/dev/null)" != "$made" ]; then
    rm -rf "$copy" "$build/made"
    mkdir -p "$copy"
    git -C "$root" archive HEAD | tar x -C "$copy"
    patch -d "$copy" -p1 -s <"$here/d54.patch"
    echo "$made" >"$build/made"
fi
gtest=
[ -n "${GTEST_SOURCE:-}" ] && gtest="-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$GTEST_SOURCE"

# The sketch over the copy, each_band's exemption by the new trait; and catedyn's headers, its detectors'
# filters read by it.
rm -rf "$copy/docs/sketches/multiband" "$build/catedyn"
moved=$copy/docs/sketches/multiband
mkdir -p "$moved" "$build/catedyn"
(cd "$sketch" && tar c --exclude=out CMakeLists.txt build.sh include src seam crossover holder) | tar x -C "$moved"
header=$moved/include/sketch/each_band.h
sed 's/struct is_chain<sketch::each_band/struct is_size_exempt<sketch::each_band/' "$header" >"$header.new" && mv "$header.new" "$header"
[ "$(grep -c 'struct is_size_exempt<sketch::each_band' "$header")" = 2 ] || {
    echo "prove_d54.sh: each_band was not moved to is_size_exempt" >&2
    exit 1
}
if [ -d "$catedyn/include/catedyn" ]; then
    cp -r "$catedyn/include" "$build/catedyn/include"
    patch -d "$build/catedyn" -p1 -s <"$here/catedyn.patch"
fi

{
    echo "d54.patch over $(git -C "$root" rev-parse --short HEAD): $(grep -c '^diff ' "$here/d54.patch") files"
    for level in ${LEVELS:-boundary audit}; do
        # shellcheck disable=SC2086
        cmake -G Ninja -S "$copy" -B "$build/battery-$level" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=g++ \
            -DCATENAE_CHECKS="$level" $gtest >"$build/configure-$level.log" 2>&1
    done

    # The generated config.h is the level's and not the tree's, so one serves both libraries.
    generated=$(dirname "$(dirname "$(find "$build"/battery-*/generated -name config.h | head -1)")")
    words="catenae: a stage's configuration is at most 512 bytes; a larger table is held by view (D54)"
    attempt() { # what is expected, compiler, library, the sketch's headers, catedyn's, source, flags, what
        # shellcheck disable=SC2086
        if $2 -std=c++17 -fno-exceptions -fno-rtti -fsyntax-only -Wall -Wextra -Wpedantic $7 -I"$generated" -I"$3/include" \
            -I"$4" -isystem "$5" "$here/$6" >"$build/attempt.log" 2>&1; then
            got=compiles
        elif grep -Fq "$words" "$build/attempt.log"; then
            got=refused
        else
            got=OTHER
        fi
        [ "$got" = "$1" ] && printf '    %-8s  %s\n' "$got" "$8" || echo "    ERROR     $8: $got where $1 is expected"
    }
    sides() { # compiler, before and after, then as attempt's last three
        attempt "$2" "$1" "$root" "$sketch/include" "$catedyn/include" "$4" "$5" "as it is: $6"
        attempt "$3" "$1" "$copy" "$moved/include" "$build/catedyn/include" "$4" "$5" "patched:  $6"
    }
    for cxx in g++ clang++-18; do
        echo "  $cxx, the library as it is and with the patch; refused is by \"$words\""
        sides $cxx refused compiles beside_dry.cpp "" "a multiband past 512 bytes in one arm of a parallel beside a dry arm"
        sides $cxx compiles compiles held_large.cpp -DSKETCH_HELD=1 "a feedback delay around an each_band past 512 bytes"
        sides $cxx refused compiles held_large.cpp -DSKETCH_HELD=2 "a feedback delay around a parallel past 512 bytes"
        sides $cxx refused compiles held_large.cpp -DSKETCH_HELD=3 "a feedback delay around a steady of a chain in a parallel"
        sides $cxx refused refused held_large.cpp -DSKETCH_HELD=4 "a feedback delay around an each_band of a stage of 516 bytes"
        sides $cxx compiles compiles one_stage.cpp -DSKETCH_CF_CONTROL "a single stage of 512 bytes"
        sides $cxx refused refused one_stage.cpp "" "a single stage of 516 bytes"
        sides $cxx refused refused one_stage.cpp -DSKETCH_IN_A_BAND "a stage of 516 bytes in a band"
        [ -d "$catedyn/include/catedyn" ] || continue
        echo "  $cxx, catedyn's compressor, its detector's filter past 512 bytes, as it is and with catedyn.patch"
        filter="-DSKETCH_FILTER -DSKETCH_HELD"
        sides $cxx compiles compiles held_large.cpp "$filter=1" "the filter an each_band"
        attempt refused $cxx "$copy" "$moved/include" "$catedyn/include" held_large.cpp "$filter=1" "d54.patch and not catedyn.patch: the same"
        sides $cxx refused compiles held_large.cpp "$filter=2" "the filter a parallel"
        sides $cxx refused refused held_large.cpp "$filter=4" "the filter an each_band of a stage of 516 bytes"
    done

    echo "  the copy's source checks"
    for check in check_layout check_budgets check_requirements check_umbrella check_guards; do
        (cd "$copy" && PYTHONDONTWRITEBYTECODE=1 python3 scripts/$check.py >"$build/$check.log" 2>&1) \
            && echo "    $check: $(tail -1 "$build/$check.log")" || echo "    ERROR $check: $(tail -1 "$build/$check.log")"
    done

    for level in ${LEVELS:-boundary audit}; do
        cmake --build "$build/battery-$level" -j "$jobs" >"$build/build-$level.log" 2>&1 \
            || { echo "    ERROR the battery does not build at $level"; continue; }
        ctest --test-dir "$build/battery-$level" -j "$jobs" ${CTEST_ARGS:-} >"$build/ctest-$level.log" 2>&1 || true
        echo "  catenae's battery with the patch, g++, $level: $(grep 'tests passed' "$build/ctest-$level.log")"
        sed -n '/The following tests FAILED/,$p' "$build/ctest-$level.log" | sed 's/^/    /'
        ctest --test-dir "$build/battery-$level" -N -R 'too_large|IsNotHeldToAStagesSize|FollowsWhatItWrapsInSize|FollowsItsLoopInSize|ConfigurationIsSmall' \
            | sed -n 's/^ *Test *#[0-9]*: /    among them /p'
    done

    for level in ${LEVELS:-boundary audit}; do
        CATEDYN_ROOT=$catedyn CATENAE_ROOT=$copy LEVEL=$level CXX=g++ \
            SKETCH_BUILD=$build/sketch "$copy/docs/sketches/multiband/build.sh" holder >"$build/sketch-$level.log" 2>&1 || true
        echo "  the holder's tests over the copy, g++, $level: $(grep 'tests passed' "$build/sketch-$level.log" || echo ERROR)"
        "$build/sketch/host-g++-$level/holder/sketch_holder_tests" --gtest_filter='large.*' | grep '^\[ holder' | sed 's/^/    /'
    done
    echo "the end"
} | tee "$out"
# A run that stops short prints no error and not its last line either.
[ "$(tail -1 "$out")" = "the end" ] && ! grep -q "ERROR\|FAILED" "$out"
