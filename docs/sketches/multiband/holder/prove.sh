#!/bin/sh
# Copyright 2026 Timothy Place
#
# The holder's records: its tests at both levels under both compilers, its two programs, and the
# sources at each standard.
#
#   holder/prove.sh              run from docs/sketches/multiband
#
# It checks that README.md's example is the one a test runs, builds four trees under catenae's strict
# warnings, runs the tests of each, and writes
#   holder/out/tests-host-<compiler>-<level>-strict.txt    what the tests print, by build.sh's RECORD
#   holder/out/sizes.txt and shapes.txt                    what the two programs print, from the first tree
#   holder/out/sanitized.txt                               the tests under g++'s address and undefined sanitizers
#   holder/out/standards.txt                               each test source and program at C++17, 20 and 23
# A program's record is replaced only when the program returns 0. It returns 0 when every step did.
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, CATEDYN_ROOT, JOBS    as build.sh and CMakeLists.txt read them
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$sketch/../../.." && pwd)}
catedyn=${CATEDYN_ROOT:-$(cd "$root/.." && pwd)/catedyn}
export STRICT=1
mkdir -p "$here/out"
tree=$(CXX=g++ LEVEL=boundary "$sketch/build.sh" -t)

for cxx in g++ clang++-18; do
    for level in boundary audit; do
        RECORD=1 CXX=$cxx LEVEL=$level "$sketch/build.sh" holder
    done
done

# README.md's example, between "struct split;" and the end of its block, against the test's, both without
# their indentation.
sed -n '/^struct split;$/,/^```$/p' "$here/README.md" | sed '/^```$/d; s/^ *//' >"$tree/example-readme.txt"
sed -n '/\/\/ \[the example$/,/\/\/ the example\]$/p' "$here/test_multiband.cpp" | sed '1d; $d; s/^ *//' >"$tree/example-test.txt"
[ -s "$tree/example-readme.txt" ] && diff "$tree/example-readme.txt" "$tree/example-test.txt" || {
    echo "holder/prove.sh: README.md's example is not test_multiband.cpp's" >&2
    exit 1
}
echo "README.md's example is the one multiband.TheReadmesExampleRuns runs"

for program in sizes shapes; do
    "$tree/holder/sketch_holder_$program" >"$tree/$program.txt" || {
        echo "holder/prove.sh: sketch_holder_$program returned $?" >&2
        exit 1
    }
    mv "$tree/$program.txt" "$here/out/$program.txt"
    cat "$here/out/$program.txt"
done

# A build directory of its own, since build.sh names a tree by none of the flags, and without STRICT, whose limit on
# a frame of stack the instrumented library passes. A report ends the program.
sanitized=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}/sanitized
flags="-g1 -fsanitize=address,undefined -fno-sanitize-recover=all"
san=$(STRICT= SKETCH_BUILD=$sanitized CXX=g++ LEVEL=audit "$sketch/build.sh" -t)
STRICT= SKETCH_BUILD=$sanitized CXXFLAGS=$flags LDFLAGS=$flags CXX=g++ LEVEL=audit "$sketch/build.sh" holder
[ "$(nm "$san/holder/sketch_holder_tests" | grep -c "__asan_init\|__ubsan_handle_type_mismatch")" != 0 ] || {
    echo "holder/prove.sh: the sanitizers are not in the image" >&2
    exit 1
}
"$san/holder/sketch_holder_tests" >"$tree/sanitized.txt"
{
    echo "g++, the audit level, $flags"
    grep "^\[==\|^\[  PASSED\|^\[  FAILED" "$tree/sanitized.txt" | sed 's/ ([0-9]* ms total)//'
} >"$here/out/sanitized.txt"
cat "$here/out/sanitized.txt"

gtest=$(sed -n 's/^FETCHCONTENT_SOURCE_DIR_GOOGLETEST:[^=]*=//p' "$tree/CMakeCache.txt")
[ -n "$gtest" ] || gtest=$tree/_deps/googletest-src
bad=0
: >"$tree/standards.txt"
for cxx in g++ clang++-18; do
    for std in 17 20 23; do
        read=0
        for source in "$here"/*.cpp; do
            case "$source" in *compressor*) [ -d "$catedyn/include" ] || continue ;; esac
            if $cxx -std=c++$std -fno-exceptions -fno-rtti -fsyntax-only -Wall -Wextra -Wpedantic -Werror \
                -I"$tree/catenae/generated/include" -I"$root/include" -I"$root/tests/fixtures" -I"$root/tests/support" \
                -I"$sketch/include" -isystem "$catedyn/include" -isystem "$catedyn/examples" -isystem "$gtest/googletest/include" \
                "$source"; then
                read=$((read + 1))
            else
                echo "  FAILED  $(basename "$source"), $cxx, C++$std" >>"$tree/standards.txt"
                bad=1
            fi
        done
        echo "$cxx, C++$std: $read sources of holder/ compile (syntax alone, -Wall -Wextra -Wpedantic as errors)" >>"$tree/standards.txt"
    done
done
mv "$tree/standards.txt" "$here/out/standards.txt"
cat "$here/out/standards.txt"
exit $bad
