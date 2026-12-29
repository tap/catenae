#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds the multiband sketch and runs a part's tests (README.md).
#
#   ./build.sh [-B DIR] PART...        PART is seam, crossover, bank, holder, any other directory
#                                      here that holds a CMakeLists.txt, or all
#   ./build.sh [-B DIR] -t             prints the tree these settings name, and builds nothing
#
# It configures one tree for each compiler, check level and key, under DIR: catenae itself (its
# library, its test support, GoogleTest at catenae's pin) and the parts named, with the parts
# each says it builds on. It then builds the named parts' targets and runs their tests with CTest.
# The first run of a tree builds catenae, about a minute; later runs build what changed.
#
#   -B DIR, SKETCH_BUILD   where the trees go; ${TMPDIR:-/tmp}/catenae-sketch-multiband by default,
#                          outside the repository
#   LEVEL                  boundary (default) or audit: the check level, a tree each
#   CXX                    g++ (default) or clang++-18, on the host
#   KEY                    host (default); m4-softfp, m4f, m33 or m55 build with arm-none-eabi-g++
#                          and run each image once under qemu-system-arm, as catenae's legs do
#   TYPE                   CMAKE_BUILD_TYPE; Release on the host and MinSizeRel on a board, as
#                          catenae's legs are
#   CATENAE_ROOT           the catenae checkout to build on; this one by default, or a copy with a
#                          part's patch applied
#   STRICT=1               catenae's own warning sets as errors (-Wall -Wextra -Wpedantic are
#                          errors always)
#   TESTS=0                build only
#   RECORD=1               also write to PART/out/tests-<tree>.txt the lines the part's tests print
#                          that open "[ PART ]", the numbers its README quotes, GoogleTest's
#                          count of tests run, passed and failed, and on a board the image's size
#   GTEST_SOURCE           a GoogleTest checkout at f8d7d77 (v1.14.0), where none can be fetched
#   JOBS                   parallel jobs, the machine's processors by default
set -eu

here=$(cd "$(dirname "$0")" && pwd)
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}
print_tree=0
while [ $# -gt 0 ]; do
    case "$1" in
    -B)
        build=$2
        shift 2
        ;;
    -t)
        print_tree=1
        shift
        ;;
    -h | --help)
        sed -n '2,/^set -eu$/{/^set -eu$/!p;}' "$0"
        exit 0
        ;;
    *) break ;;
    esac
done
[ $# -gt 0 ] || [ "$print_tree" = 1 ] || {
    echo "usage: ./build.sh [-B DIR] PART...   (seam, crossover, bank, holder, all)" >&2
    exit 2
}

level=${LEVEL:-boundary}
key=${KEY:-host}
type=${TYPE:-}
root=${CATENAE_ROOT:-$(cd "$here/../../.." && pwd)}
jobs=${JOBS:-$(nproc 2>/dev/null || echo 4)}
case "$level" in boundary | audit) ;; *)
    echo "LEVEL is boundary or audit (got '$level')" >&2
    exit 2
    ;;
esac

toolchain=
case "$key" in
host)
    cxx=${CXX:-g++}
    compiler=$(basename "$cxx")
    ;;
m4-softfp) toolchain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=OFF" ;;
m4f) toolchain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON" ;;
m33) toolchain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m33-mps2.cmake" ;;
m55) toolchain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m55-mps3.cmake" ;;
*)
    echo "KEY is host, m4-softfp, m4f, m33 or m55 (got '$key'); there is no Hexagon toolchain here" >&2
    exit 2
    ;;
esac
if [ "$key" = host ]; then
    tree=$build/host-$compiler-$level
    compiler_flag="-DCMAKE_CXX_COMPILER=$cxx"
else
    tree=$build/$key-$level
    compiler_flag=
fi
default_type=Release
[ "$key" = host ] || default_type=MinSizeRel
[ -n "$type" ] || type=$default_type
[ "$type" = "$default_type" ] || tree=$tree-$type
[ "${STRICT:-0}" = 0 ] || tree=$tree-strict

if [ "$print_tree" = 1 ]; then
    echo "$tree"
    exit 0
fi

generator=
command -v ninja >/dev/null 2>&1 && generator="-G Ninja"
gtest=
[ -z "${GTEST_SOURCE:-}" ] || gtest="-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=$GTEST_SOURCE"
strict=OFF
[ "${STRICT:-0}" = 0 ] || strict=ON

# The parts asked for, and no other, are configured: a part that is half written does
# not stop this build. A part's own CMakeLists.txt names the parts it builds on.
parts=$*
if [ "$parts" = all ]; then
    parts=
    for file in "$here"/*/CMakeLists.txt; do
        [ "$(basename "$(dirname "$file")")" != bench ] || continue # built inside a copy of catenae (bench/run.sh)
        [ -f "$file" ] && parts="$parts $(basename "$(dirname "$file")")"
    done
fi
list=
for part in $parts; do
    [ -f "$here/$part/CMakeLists.txt" ] || {
        echo "sketch: no part '$part' (no $part/CMakeLists.txt)" >&2
        exit 2
    }
    list="$list;$part"
done
list=${list#;}

echo "== sketch: $tree (catenae at $root)"
mkdir -p "$build"
# shellcheck disable=SC2086
cmake -S "$here" -B "$tree" $generator -DCMAKE_BUILD_TYPE="$type" -DCATENAE_CHECKS="$level" \
    -DSKETCH_CATENAE_ROOT="$root" -DSKETCH_STRICT=$strict "-DSKETCH_PARTS=$list" $compiler_flag $toolchain $gtest \
    >"$tree.configure.log" 2>&1 || {
    cat "$tree.configure.log" >&2
    exit 1
}
grep "sketch: parts:" "$tree.configure.log" || true

status=0
for part in $parts; do
    echo "== $part: build"
    cmake --build "$tree" -j "$jobs" --target "sketch_part_$part"
    [ "${TESTS:-1}" != 0 ] || continue
    echo "== $part: test"
    ctest --test-dir "$tree" -L "^$part\$" -j "$jobs" --output-on-failure --no-tests=error || status=1
    [ "${RECORD:-0}" != 0 ] && [ -x "$tree/$part/sketch_${part}_tests" ] || continue
    # The record: the image run once more by itself, on the host directly and on a board as CTest
    # runs it, under the emulator, whose every line CTest prefixes with the test's number.
    mkdir -p "$here/$part/out"
    record=$part/out/tests-$(basename "$tree").txt
    if [ "$key" = host ]; then
        "$tree/$part/sketch_${part}_tests" --gtest_print_time=0 --gtest_color=no 2>&1
    else
        ctest --test-dir "$tree" -R "^sketch_${part}_tests_emulated\$" -V 2>&1 | sed -E 's/^[0-9]+: //'
    fi | tr -d '\r' | grep -E "^\[ *($part|=+|PASSED|FAILED) *\]" | sed -E 's/ \([0-9]+ ms total\)$//' \
        >"$here/$record" || status=1
    if [ "$key" != host ]; then
        # The image's sections, code and constants first: a board has 4 MB for them, the M55's 2.
        arm-none-eabi-size "$tree/$part/sketch_${part}_tests" | awk 'NR == 2 { print "[ image ] " $1 " bytes of text, " $2 \
            " of data, " $3 " of bss" }' >>"$here/$record"
    fi
    echo "== $part: recorded $record"
done
exit $status
