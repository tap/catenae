#!/bin/sh
# The design's 12.6: builds rules.cpp against the library as it is and against a copy with
# rules.patch applied under each of its two rules, runs each, and prints its lines.
#
#   docs/sketches/cancellers/feeds/run.sh [build-dir] [work-dir]
#
# build-dir is a configured and built tree of this checkout (default build), for its generated
# config, its GoogleTest and the battery's handler; work-dir defaults to a new temporary directory.
#
# Copyright 2026 Timothy Place

set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=$(cd "${1:-$root/build}" && pwd)
work=${2:-$(mktemp -d)}
mkdir -p "$work/patched"
cp -R "$root/include" "$work/patched/"
(cd "$work/patched" && patch -s -p1 < "$here/rules.patch")

common="-O3 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off"
gen="$build/generated/include"
gtest=$(sed -n 's/^googletest-distribution_SOURCE_DIR:STATIC=//p' "$build/CMakeCache.txt")/googletest/include
support="$build/tests/CMakeFiles/catenae_tests_feedback.dir/support/catenae_test"
lib="$common -ffunction-sections -fdata-sections -fconstexpr-ops-limit=4294967295 -fconstexpr-loop-limit=1000000"
c++ $lib -I "$gen" -I "$root/include" -c "$root/src/canceller.cpp" -o "$work/canceller.o"
c++ $lib -I "$gen" -I "$root/include" -c "$root/src/canceller_design.cpp" -o "$work/canceller_design.o"

for rule in library ref0 perref; do
    case $rule in
        library) include="$root/include"; define= ;;
        ref0) include="$work/patched/include"; define=-DCATENAE_EXPLORE_REF0 ;;
        perref) include="$work/patched/include"; define=-DCATENAE_EXPLORE_PERREF ;;
    esac
    c++ $common $define -I "$root/tests/support" -I "$root/tests/fixtures" -I "$gen" -I "$include" \
        -isystem "$gtest" -c "$here/rules.cpp" -o "$work/rules_$rule.o"
    c++ "$work/rules_$rule.o" "$work/canceller.o" "$work/canceller_design.o" "$support/check_trap.cpp.o" \
        "$support/floating_point.cpp.o" "$build/libcatenae.a" "$build/lib/libgtest_main.a" "$build/lib/libgtest.a" \
        -lpthread -o "$work/rules_$rule"
    "$work/rules_$rule" | grep '^\[ rules \]'
done
