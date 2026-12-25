#!/bin/sh
# Copyright 2026 Timothy Place
#
# The holder's compile-fail cases: each source of holder/compile_fail/ must fail to compile with
# its "// Expect: " text (a regular expression) among the compiler's messages, and must compile with
# SKETCH_CF_CONTROL defined, which takes its defect away. A case that says "// Alone" must print that
# one error and no other.
#
#   holder/compile_fail.sh       run from docs/sketches/multiband; writes holder/out/compile-fail.txt
#
# It runs each case under g++ and clang++-18, on a tree of the sketch for the headers catenae
# generates (build.sh). It returns 0 when every case fails as expected and every control compiles.
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as build.sh reads them
#   COMPILERS                                         "g++ clang++-18" by default
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$sketch/../../.." && pwd)}
out=$here/out/compile-fail.txt
mkdir -p "$here/out"
CXX=g++ TESTS=0 "$sketch/build.sh" holder >/dev/null
tree=$(CXX=g++ "$sketch/build.sh" -t)
log=$tree/compile-fail.log

bad=0
{
    for cxx in ${COMPILERS:-g++ clang++-18}; do
        echo "== $($cxx --version | head -1)"
        for case in "$here"/compile_fail/*.cpp; do
            name=$(basename "$case" .cpp)
            expect=$(sed -n 's|^// Expect: ||p' "$case")
            flags="-std=c++17 -fno-exceptions -fno-rtti -fsyntax-only -Wall -Wextra -Wpedantic
                   -I$tree/catenae/generated/include -I$root/include -I$root/tests/fixtures -I$sketch/include"
            # shellcheck disable=SC2086
            if $cxx $flags "$case" >"$log" 2>&1; then
                echo "  FAILED  $name: it compiles"
                bad=1
            elif ! grep -Eq "$expect" "$log"; then
                echo "  FAILED  $name: it does not say \"$expect\""
                bad=1
            elif grep -q "^// Alone" "$case" && [ "$(grep -c "error:" "$log")" != 1 ]; then
                echo "  FAILED  $name: it prints $(grep -c "error:" "$log") errors and not one"
                bad=1
            elif ! $cxx $flags -Werror -DSKETCH_CF_CONTROL "$case" >"$log" 2>&1; then
                echo "  FAILED  $name: its control does not compile"
                bad=1
            else
                echo "  ok      $name: refused with \"$expect\"$(grep -q "^// Alone" "$case" && echo ", alone"); its control compiles"
            fi
        done
    done
    [ $bad = 0 ] && echo "every case is refused as expected, and every control compiles" || echo "a case FAILED"
} | tee "$out"
# The last line, and not the want of a FAILED: a run that stops short says neither.
grep -q "^every case is refused" "$out"
