#!/bin/sh
# Copyright 2026 Timothy Place
#
# Copies the library's HEAD into a directory of the caller's, applies steady.patch there, builds
# every hosted image of the battery, or those IMAGES names, and runs each, then the compile-fail
# cases and the link tests.
# usage: battery.sh DIR [GOOGLETEST_SOURCE]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
mkdir -p "$1"
dir=$(cd "$1" && pwd)
if [ ! -d "$dir/after" ]; then
    mkdir "$dir/after"
    git -C "$root" archive "${CATENAE_BASE:-HEAD}" | tar -x -C "$dir/after"
    patch -p1 -d "$dir/after" < "$here/steady.patch"
fi
made=$(sed -n 's/^catenae_add_test_image(\(catenae_tests[a-z_]*\)$/\1/p' \
    "$dir/after/tests/CMakeLists.txt")
images=${IMAGES:-$made}
cmake -S "$dir/after" -B "$dir/b_after" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCATENAE_BUILD_BENCH=ON ${2:+-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST="$2"} \
    > "$dir/battery_configure.log"
# shellcheck disable=SC2086 # the images are words
cmake --build "$dir/b_after" -j2 --target $images catenae_q31_traits > "$dir/battery_build.log"
for image in $images; do
    printf '%s: ' "$image"
    "$dir/b_after/tests/$image" 2>&1 | grep -E '\[  (PASSED|FAILED)  \] [0-9]'
done
ctest --test-dir "$dir/b_after" -j2 -L 'compile_fail|^link$' > "$dir/battery_cases.log" || true
sed -n '/tests passed/,$p' "$dir/battery_cases.log"
