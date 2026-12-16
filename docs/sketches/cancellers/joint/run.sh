#!/bin/sh
# The coupled update's sketch: builds the drivers (loop.cpp, stereo.cpp, alike.cpp) against the
# library as it is (the diagonal form) and against a copy with joint.patch applied, under each of the
# patch's arms, runs each, and prints its lines.
#
#   docs/sketches/cancellers/joint/run.sh [build-dir] [work-dir] [arms] [drivers]
#
# build-dir is a configured and built tree of this checkout (default build), for its generated
# config, its GoogleTest, the battery's handler and the library; work-dir defaults to a new
# temporary directory; drivers default to "loop stereo", and audit/lead_reading runs the audit's check of
# the readings over this patch. The arms, by the names arm.h prints:
#
#   diagonal                     the library as it is
#   coupled                      the design's update: the clamp and D held to its floor, the least discount
#   coupled-mean                 the same with the discounts' mean weighted by their powers
#   bare, clamp, floor           the update as drafted, and with the clamp alone or the floor alone
#   full                         the update as drafted with the process noise coupled too
#   uncoupled, uncoupled-least,  no covariance, the diagonal form in the patch's order of arithmetic,
#   uncoupled-mean               with each reference's own discount, the least, or the mean
#   nlms, nlms-own, nlms-coupled, nlms-own-s, nlms-coupled-s, nlms-coupled-f   the NLMS core's (section 7)
#
# Every arm over the patch counts (CATENAE_EXPLORE_JOINT_CHECKS). The default is "diagonal coupled".
#
# Copyright 2026 Timothy Place

set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
build=$(cd "${1:-$root/build}" && pwd)
work=${2:-$(mktemp -d)}
arms=${3:-diagonal coupled}
drivers=${4:-loop stereo}
mkdir -p "$work/patched"
rm -rf "$work/patched/include"
cp -R "$root/include" "$work/patched/"
(cd "$work/patched" && patch -s -p1 < "$here/joint.patch")

common="-O3 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off"
gen="$build/generated/include"
gtest=$(sed -n 's/^googletest-distribution_SOURCE_DIR:STATIC=//p' "$build/CMakeCache.txt")/googletest/include
support="$build/tests/CMakeFiles/catenae_tests_feedback.dir/support/catenae_test"
j="-DCATENAE_EXPLORE_JOINT -DCATENAE_EXPLORE_JOINT_CHECKS"

for driver in $drivers; do
    for arm in $arms; do
        case $arm in
            diagonal) include="$root/include"; define= ;;
            coupled) include="$work/patched/include"; define="$j -DCATENAE_EXPLORE_JOINT_CLAMP -DCATENAE_EXPLORE_JOINT_FLOOR" ;;
            coupled-mean) include="$work/patched/include"
                define="$j -DCATENAE_EXPLORE_JOINT_CLAMP -DCATENAE_EXPLORE_JOINT_FLOOR -DCATENAE_EXPLORE_JOINT_DISCOUNT_MEAN" ;;
            bare) include="$work/patched/include"; define="$j" ;;
            clamp) include="$work/patched/include"; define="$j -DCATENAE_EXPLORE_JOINT_CLAMP" ;;
            floor) include="$work/patched/include"; define="$j -DCATENAE_EXPLORE_JOINT_FLOOR" ;;
            full) include="$work/patched/include"; define="$j -DCATENAE_EXPLORE_JOINT_FULL_PROCESS" ;;
            uncoupled) include="$work/patched/include"
                define="$j -DCATENAE_EXPLORE_JOINT_UNCOUPLED -DCATENAE_EXPLORE_JOINT_DISCOUNT_OWN" ;;
            uncoupled-least) include="$work/patched/include"; define="$j -DCATENAE_EXPLORE_JOINT_UNCOUPLED" ;;
            uncoupled-mean) include="$work/patched/include"
                define="$j -DCATENAE_EXPLORE_JOINT_UNCOUPLED -DCATENAE_EXPLORE_JOINT_DISCOUNT_MEAN" ;;
            nlms) include="$root/include"; define="-DCATENAE_EXPLORE_CORE_NLMS" ;;
            nlms-own) include="$work/patched/include"; define="-DCATENAE_EXPLORE_CORE_NLMS -DCATENAE_EXPLORE_NLMS_OWN" ;;
            nlms-coupled) include="$work/patched/include"; define="-DCATENAE_EXPLORE_CORE_NLMS -DCATENAE_EXPLORE_NLMS_COUPLED" ;;
            nlms-own-s) include="$work/patched/include"; define="-DCATENAE_EXPLORE_CORE_NLMS -DCATENAE_EXPLORE_NLMS_OWN -DCATENAE_EXPLORE_NLMS_SMOOTHED" ;;
            nlms-coupled-s) include="$work/patched/include"; define="-DCATENAE_EXPLORE_CORE_NLMS -DCATENAE_EXPLORE_NLMS_COUPLED -DCATENAE_EXPLORE_NLMS_SMOOTHED" ;;
            nlms-coupled-f) include="$work/patched/include"; define="-DCATENAE_EXPLORE_CORE_NLMS -DCATENAE_EXPLORE_NLMS_COUPLED -DCATENAE_EXPLORE_NLMS_SMOOTHED -DCATENAE_EXPLORE_NLMS_FLOORED" ;;
            *) echo "run.sh: no arm $arm" >&2; exit 2 ;;
        esac
        mkdir -p "$work/$(dirname "$driver")"
        c++ $common $define -DCATENAE_TEST_CLAIMS=1 -I "$root/tests/support" -I "$root/tests/fixtures" -I "$gen" \
            -I "$include" -isystem "$gtest" -c "$here/$driver.cpp" -o "$work/${driver}_$arm.o"
        c++ "$work/${driver}_$arm.o" "$support/check_trap.cpp.o" "$support/floating_point.cpp.o" \
            "$build/libcatenae.a" "$build/lib/libgtest_main.a" "$build/lib/libgtest.a" -lpthread \
            -o "$work/${driver}_$arm"
        "$work/${driver}_$arm" | grep '^\[ \(joint\|lead\) \]' || true
    done
done
