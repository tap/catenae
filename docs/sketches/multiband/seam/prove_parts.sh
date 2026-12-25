#!/bin/sh
# Copyright 2026 Timothy Place
#
# The seam's proof that a part is added by files in its own directory and by nothing else. In a
# copy of the sketch under DIR/parts it writes three parts no file of the sketch names:
#
#   second   a source compiled into the library `sketch` and a test image over the seam's headers
#   third    a test image that builds on second's source, by sketch_requires(second)
#   broken   a CMakeLists.txt that does not parse
#
# and runs "./build.sh third", which must configure third and second, pass third's tests and
# never read broken, and "./build.sh all", which must stop at broken. What happened
# is written to seam/out/proof-parts.txt.
#
#   seam/prove_parts.sh [-B DIR]        DIR is build.sh's (SKETCH_BUILD)
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}
if [ "${1:-}" = -B ]; then
    build=$2
    shift 2
fi
copy=$build/parts
out=$here/seam/out/proof-parts.txt
root=${CATENAE_ROOT:-$(cd "$here/../../.." && pwd)}
rm -rf "$copy"
mkdir -p "$copy/sketch" "$here/seam/out"
cp -r "$here/CMakeLists.txt" "$here/build.sh" "$here/include" "$here/src" "$here/seam" "$copy/sketch/"
rm -rf "$copy/sketch/seam/out"
cd "$copy/sketch"

mkdir second third broken
cat >second/CMakeLists.txt <<'PART'
sketch_add_sources(second.cpp)
sketch_add_tests(second SOURCES test_second.cpp)
PART
cat >second/second.cpp <<'PART'
// Copyright 2026 Timothy Place

#include "sketch/nodes.h"

namespace sketch {
    float second_g(float frequency) noexcept {
        return g_of(frequency) + 1.0f;
    }
} // namespace sketch
PART
cat >second/test_second.cpp <<'PART'
// Copyright 2026 Timothy Place

#include <cstdio>

#include <gtest/gtest.h>

#include "sketch/bands.h"
#include "sketch/nodes.h"
#include "sketch/redesign.h"

namespace sketch {
    float second_g(float frequency) noexcept;
}

TEST(second, a_part_is_its_own_files) {
    EXPECT_GT(sketch::second_g(0.1f), 1.3f);
    EXPECT_TRUE(sketch::standard_bands<10>(31.5f, 16000.0f).has_value());
    EXPECT_EQ(static_cast<int>(sketch::redesign::steps), 0);
    std::printf("[ second ] built and run\n");
}
PART
cat >third/CMakeLists.txt <<'PART'
sketch_requires(second)
sketch_add_tests(third SOURCES test_third.cpp)
PART
sed 's/TEST(second, a_part_is_its_own_files)/TEST(third, a_part_builds_on_another)/; s/\[ second \]/[ third ]/' \
    second/test_second.cpp >third/test_third.cpp
echo 'this is not cmake(' >broken/CMakeLists.txt

status=0
: >"$out"
log=$copy/build.log
if CATENAE_ROOT=$root RECORD=1 ./build.sh -B "$copy/trees" third >"$log" 2>&1; then
    echo "./build.sh third: built and passed" >>"$out"
else
    echo "./build.sh third: FAILED" >>"$out"
    status=1
fi
{
    grep -E "sketch: parts:" "$log" | sed 's/^-- /    /' || true
    grep -E "tests (passed|failed)" "$log" | sed 's/^/    /' || true
    sed 's/^/    /' third/out/*.txt 2>/dev/null || true
} >>"$out"
if CATENAE_ROOT=$root ./build.sh -B "$copy/trees" all >"$log" 2>&1; then
    echo "./build.sh all: built, and should have stopped at broken" >>"$out"
    status=1
else
    echo "./build.sh all: stopped, as it must" >>"$out"
    grep -E "CMake Error at broken" "$log" | sed 's/^/    /' >>"$out" || status=1
fi
cat "$out"
exit $status
