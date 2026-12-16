#!/bin/sh
# The audit's lead checks (docs/audits/2026-12-16-joint-update-design.md): builds each program here
# against the library (the diagonal form) and against a copy patched as the sketch was audited
# (joint_as_audited.patch, joint.patch at 3987675: the joint form), as ../run.sh builds its drivers,
# runs each, and prints its "[ lead ]" lines.
#
#   docs/sketches/cancellers/joint/audit/run.sh [build-dir] [work-dir] [programs] [arms]
#
# build-dir is a configured and built tree of this checkout with its tests (default build);
# work-dir defaults to a new temporary directory; programs defaults to every lead_*.cpp here. A
# program's arms are its "// Arms:" line, by default the diagonal form and the joint: joint_checks is
# the joint form counting the covariances past the product of their variances, and joint_clamp the
# same holding each to that product (that patch's CATENAE_EXPLORE_JOINT_CHECKS and _CLAMP);
# joint_floor counts and holds the innovation's power to its floor (lead_floor.patch, applied after
# it), and joint_floor_clamp does both. A fourth argument names the arms to run instead.
#
# Copyright 2026 Timothy Place

set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../../.." && pwd)
build=$(cd "${1:-$root/build}" && pwd)
work=${2:-$(mktemp -d)}
programs=${3:-$(cd "$here" && ls lead_*.cpp | sed 's/\.cpp$//')}
mkdir -p "$work/patched"
rm -rf "$work/patched/include"
cp -R "$root/include" "$work/patched/"
(cd "$work/patched" && patch -s -p1 < "$here/joint_as_audited.patch" && patch -s -p1 < "$here/lead_floor.patch")

common="-O3 -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off"
gen="$build/generated/include"
gtest=$(sed -n 's/^googletest-distribution_SOURCE_DIR:STATIC=//p' "$build/CMakeCache.txt")/googletest/include
support="$build/tests/CMakeFiles/catenae_tests_feedback.dir/support/catenae_test"

for program in $programs; do
    arms=${4:-$(sed -n 's|^// Arms: ||p' "$here/$program.cpp")}
    for arm in ${arms:-diagonal joint}; do
        case $arm in
            diagonal) include="$root/include"; define= ;;
            joint) include="$work/patched/include"; define="-DCATENAE_EXPLORE_JOINT" ;;
            joint_checks) include="$work/patched/include"
                define="-DCATENAE_EXPLORE_JOINT -DCATENAE_EXPLORE_JOINT_CHECKS" ;;
            joint_clamp) include="$work/patched/include"
                define="-DCATENAE_EXPLORE_JOINT -DCATENAE_EXPLORE_JOINT_CHECKS -DCATENAE_EXPLORE_JOINT_CLAMP" ;;
            joint_floor) include="$work/patched/include"
                define="-DCATENAE_EXPLORE_JOINT -DCATENAE_EXPLORE_JOINT_CHECKS -DCATENAE_EXPLORE_JOINT_FLOOR" ;;
            joint_floor_clamp) include="$work/patched/include"
                define="-DCATENAE_EXPLORE_JOINT -DCATENAE_EXPLORE_JOINT_CHECKS -DCATENAE_EXPLORE_JOINT_CLAMP"
                define="$define -DCATENAE_EXPLORE_JOINT_FLOOR" ;;
        esac
        c++ $common $define -DCATENAE_TEST_CLAIMS=1 -I "$root/tests/support" -I "$root/tests/fixtures" -I "$gen" \
            -I "$include" -isystem "$gtest" -c "$here/$program.cpp" -o "$work/${program}_$arm.o"
        c++ "$work/${program}_$arm.o" "$support/check_trap.cpp.o" "$support/floating_point.cpp.o" \
            "$build/libcatenae.a" "$build/lib/libgtest_main.a" "$build/lib/libgtest.a" -lpthread \
            -o "$work/${program}_$arm"
        "$work/${program}_$arm" | grep '^\[ lead \]' || true
    done
done
