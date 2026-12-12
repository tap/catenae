#!/bin/sh
#
# Copyright 2026 Timothy Place

# Throwaway evidence for docs/design/cancellers.md, section 12.7. Builds MuTap's ITU suites
# (test_itu_echo, test_itu_doubletalk, test_itu_dynamics and test_g168) with MUTAP_ITU_MEASURE,
# under which each reading prints as a "MEAS" line, over a copy of its tests whose chain wrapper
# itu_fires.patch has count its rescue's fires (a "[ fires ]" line for each run that fired, with the
# chain's cooldown, 375 hops at 48 kHz and 125 at 16), and the chain's rows of its postfilter's tests
# (test_postfilter, ItuChain) with the prints of postfilter_prints.patch, against MuTap's headers with
# its FFT re-presented over catenae's (mutap/fft.h here), as run.sh builds MuTap's harness, and runs
# them: what MuTap's code prints on this host. Then, with WHOLE set to 1, it builds catenae's
# suppressor and echo-claims images with CATENAE_TEST_ITU_WHOLE_CSS, which converts the CSS whole as
# MuTap does rather than a period at a time, and runs their rows: each prints MuTap's figure but
# where the rescue reads the canceller's own explained ratio and MuTap's chain read its suppressor's,
# and in float at 16 kHz, where four of the designs' numbers are not MuTap's (preset_numbers.sh).
# NUMBERS set to counts or all, beside WHOLE, sets MuTap's two counts there, or the counts and the
# two factors (CATENAE_TEST_ITU_MUTAP_COUNTS or _NUMBERS, tests/support/cancellers/itu_chain.h).
#
#   docs/sketches/cancellers/oracle/itu_rows.sh MUTAP_DIR DSPTAP_DIR GTEST_DIR [OUT_DIR]
#   WHOLE=1 [NUMBERS=counts|all] docs/sketches/cancellers/oracle/itu_rows.sh MUTAP_DIR DSPTAP_DIR GTEST_DIR [OUT_DIR]
#
# MUTAP_DIR is a MuTap checkout at c6ce7a7; DSPTAP_DIR a DspTap checkout at the commit MuTap pins,
# 2137d86, read for tap/dsp/math.h; GTEST_DIR a GoogleTest checkout (v1.14.0, as the battery fetches
# it). OUT_DIR, by default a temporary one outside the checkout, receives the builds and each run's
# output (mutap_*.txt, and catenae_*.txt with WHOLE). x86-64 Linux with GCC. MuTap's suites take
# about twenty minutes serially; the postfilter's rows about three.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
mutap=$1
dsptap=$2
gtest=$3
out=${4:-$(mktemp -d)}
mkdir -p "$out"

cmake -S "$root" -B "$out/core" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
    -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF > "$out/configure.log"
cmake --build "$out/core" --target catenae catenae_trap_handler -j 4 > "$out/build.log"
library=$(find "$out/core" -name 'libcatenae.a' | head -n 1)
handler=$(find "$out/core" -name 'trap.cpp.o' | head -n 1)
config=$(dirname "$(dirname "$(find "$out/core" -path '*/include/catenae/config.h' | head -n 1)")")

flags="-std=c++20 -O2 -ffp-contract=off -DMUTAP_SUPPRESSOR_BRANCHLESS=0"
includes="-I$here -I$mutap/include -I$mutap/tests -I$dsptap/include -I$root/include -I$config \
    -I$gtest/googletest/include"

if [ ! -f "$out/gtest-all.o" ]; then
    g++ $flags -I"$gtest/googletest/include" -I"$gtest/googletest" -c \
        "$gtest/googletest/src/gtest-all.cc" -o "$out/gtest-all.o"
    g++ $flags -I"$gtest/googletest/include" -c "$gtest/googletest/src/gtest_main.cc" \
        -o "$out/gtest_main.o"
fi

build_and_run() {
    name=$1
    source=$2
    shift 2
    # shellcheck disable=SC2086
    g++ $flags "$@" $includes "$source" "$handler" "$library" "$out/gtest-all.o" "$out/gtest_main.o" \
        -lpthread -o "$out/$name"
    "$out/$name" > "$out/$name.txt" 2>&1 || true
    grep -c '^\[       OK \]' "$out/$name.txt" | sed "s/^/$name: passed /"
    grep '^\[  FAILED  \].*TypeParam\|^\[  FAILED  \] [A-Za-z]*\.[A-Za-z]*$' "$out/$name.txt" | sort -u || true
}

rm -rf "$out/mutap_tests"
mkdir -p "$out/mutap_tests"
cp -R "$mutap/tests" "$out/mutap_tests/tests"
(cd "$out/mutap_tests" && patch -s -p1 < "$here/itu_fires.patch")
for suite in test_itu_echo test_itu_doubletalk test_itu_dynamics test_g168; do
    build_and_run "mutap_$suite" "$out/mutap_tests/tests/$suite.cpp" -DMUTAP_ITU_MEASURE
done

cp "$mutap/tests/test_postfilter.cpp" "$out/test_postfilter.cpp"
patch -s "$out/test_postfilter.cpp" < "$here/postfilter_prints.patch"
build_and_run mutap_test_postfilter "$out/test_postfilter.cpp" -I"$mutap/tests"
grep -h '^MEAS\|^\[ oracle \]\|^\[ fires \]' "$out"/mutap_*.txt

if [ "${WHOLE:-0}" = 1 ]; then
    case "${NUMBERS:-}" in
        '') tree=whole; defines=-DCATENAE_TEST_ITU_WHOLE_CSS ;;
        counts) tree=whole_counts; defines="-DCATENAE_TEST_ITU_WHOLE_CSS -DCATENAE_TEST_ITU_MUTAP_COUNTS" ;;
        all) tree=whole_numbers; defines="-DCATENAE_TEST_ITU_WHOLE_CSS -DCATENAE_TEST_ITU_MUTAP_NUMBERS" ;;
        *) echo "NUMBERS is counts or all" >&2; exit 2 ;;
    esac
    cmake -S "$root" -B "$out/$tree" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_CLAIMS=ON \
        "-DCMAKE_CXX_FLAGS=$defines" > "$out/$tree-configure.log"
    cmake --build "$out/$tree" --target catenae_tests_suppressor catenae_tests_echo_claims -j 4 \
        > "$out/$tree-build.log"
    "$out/$tree/tests/catenae_tests_suppressor" --gtest_filter='suppressor_chain*' \
        > "$out/catenae_${tree}_suppressor_chain.txt" 2>&1 || true
    "$out/$tree/tests/catenae_tests_echo_claims" --gtest_filter='itu_*:g168_*' \
        > "$out/catenae_${tree}_itu.txt" 2>&1 || true
    grep -h '^\[ itu \]\|^\[ suppressor chain \]\|FAILED  \]' "$out"/catenae_"$tree"_*.txt
fi
