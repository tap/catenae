#!/bin/sh
# Copyright 2026 Timothy Place
#
# The audit's runs that take longer than checks.sh: the crossover's mutants (a build of the part's
# battery each, some fifteen minutes), the rows the sketch did not count, one channel and a lower
# threshold (a few minutes a key), and the sketch's rows at MinSizeRel with the crossover's section
# always inlined (a minute or two a key). The sketch is ../as_audited, as it was audited.
#
#   ./longer.sh [mutants|rows|inlined]      all by default; writes out/mutants.txt, rows.txt and inlined.txt
#
#   AUDIT_BUILD     where the trees go, ${TMPDIR:-/tmp}/catenae-audit-multiband by default
#   GTEST_SOURCE    a GoogleTest checkout, as ../as_audited/project/build.sh reads it
#   CATENAE_ROOT    the catenae checkout whose library is built over, at its HEAD; this one by default
#   CATEDYN_ROOT    a catedyn checkout, ../catedyn beside that one by default
#   KEYS            host by default; "host m4f m55" with arm-none-eabi-g++ and qemu-system-arm on PATH
#   PLUGIN          the counting plugin for a board, tools/qemu_insn_plugin/insn_count.c built as
#                   .github/workflows/bench.yml builds it
#   JOBS            2 by default
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/../as_audited" && pwd)
root=${CATENAE_ROOT:-$(cd "$here/../../../.." && pwd)}
work=${AUDIT_BUILD:-${TMPDIR:-/tmp}/catenae-audit-multiband}
CATENAE_ROOT=$root
CATEDYN_ROOT=${CATEDYN_ROOT:-$root/../catedyn}
JOBS=${JOBS:-2}
export CATENAE_ROOT CATEDYN_ROOT JOBS
mkdir -p "$work" "$here/out"
[ $# -gt 0 ] || set -- mutants rows inlined

# lay COPY: a copy of the library's tree with the audited sketch in its bench. The tree is copied here and not
# by as_audited/bench/apply.sh, which is kept as it was and takes the repository's root to be three directories
# above the sketch, where it is four above as_audited/.
lay() {
    if [ ! -e "$1/bench/CMakeLists.txt" ]; then
        mkdir -p "$1"
        git -C "$root" archive HEAD | tar -x -C "$1"
    fi
    "$sketch/bench/apply.sh" "$1"
}

# choose KEY: the key's toolchain and its counting plugin, for a copy of the tree in $copy.
choose() {
    case $1 in
    host) toolchain= plugin= ;;
    m4f) toolchain="-DCMAKE_TOOLCHAIN_FILE=$copy/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON" ;;
    m55) toolchain="-DCMAKE_TOOLCHAIN_FILE=$copy/cmake/arm-cortex-m55-mps3.cmake" ;;
    *)
        echo "longer.sh: no key $1" >&2
        exit 2
        ;;
    esac
    [ "$1" = host ] || plugin="--plugin $PLUGIN"
}

for what in "$@"; do
    case $what in
    mutants)
        SKETCH_BUILD="$work/sketch" python3 -B "$here/mutants.py" >"$work/mutants.txt"
        cp "$work/mutants.txt" "$here/out/mutants.txt"
        ;;
    rows)
        copy=$(lay "$work/copy")
        to=$copy/bench/sketch
        cp "$here/rows.cmake" "$to/"
        printf '\ninclude(rows.cmake)\n' >>"$to/CMakeLists.txt"
        cmake -S "$root" -B "$work/config" -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF >/dev/null
        g++ -std=c++17 -I"$root/include" -I"$work/config/generated/include" -I"$CATEDYN_ROOT/include" "$here/level.cpp" \
            "$CATEDYN_ROOT/src/dynamics_design.cpp" "$root"/src/handler/*.cpp -o "$work/level"
        "$work/level" >"$to/audit_level.h"
        # The compressor of a row is SK_BUS where the row names one.
        sed -i -e 's/{example::bus_design}/{SK_BUS}/' \
            -e 's/^#include "shapes.h"$/#include "shapes.h"\n#include "audit_level.h"\n#ifndef SK_BUS\n#define SK_BUS example::bus_design\n#endif/' \
            "$to/sketch_main.cpp"
        grep -q 'SK_BUS example' "$to/sketch_main.cpp"
        records=
        for key in ${KEYS:-host}; do
            choose "$key"
            tree=$work/rows-$key
            # shellcheck disable=SC2086
            cmake -S "$copy" -B "$tree" -DCMAKE_BUILD_TYPE=Release $toolchain -DCATENAE_BUILD_TESTS=OFF \
                -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON >"$tree.configure.log" 2>&1
            cmake --build "$tree" -j "$JOBS" --target audit_rows >"$tree.build.log" 2>&1
            rm -f "$work/rows-$key.json"
            # shellcheck disable=SC2086
            python3 -B "$copy/scripts/icount.py" --key "$key" --build-dir "$tree" --prefix catenae_sketch_ \
                --report-only --record "$work/rows-$key.json" $plugin >"$tree.count.log" 2>&1
            records="$records $key=$work/rows-$key.json"
        done
        # shellcheck disable=SC2086
        python3 -B "$here/counts.py" $records >"$work/rows.txt"
        cp "$work/rows.txt" "$here/out/rows.txt"
        ;;
    inlined)
        copy=$(lay "$work/copy-inlined")
        nodes=$copy/bench/sketch/include/sketch/nodes.h
        sed -i -e 's/constexpr two_pole_nodes<T> two_pole_tick(/constexpr CATENAE_ALWAYS_INLINE two_pole_nodes<T> two_pole_tick(/' \
            -e 's/constexpr T two_pole_allpass(/constexpr CATENAE_ALWAYS_INLINE T two_pole_allpass(/' "$nodes"
        [ "$(grep -c 'CATENAE_ALWAYS_INLINE .*two_pole_\(tick\|allpass\)(' "$nodes")" = 2 ]
        for key in ${KEYS:-host}; do
            choose "$key"
            tree=$work/inlined-$key
            # shellcheck disable=SC2086
            cmake -S "$copy" -B "$tree" -DCMAKE_BUILD_TYPE=MinSizeRel $toolchain -DCATENAE_BUILD_TESTS=OFF \
                -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON >"$tree.configure.log" 2>&1
            cmake --build "$tree" -j "$JOBS" --target sketch_small >"$tree.build.log" 2>&1
            rm -f "$work/inlined-$key.json"
            # shellcheck disable=SC2086
            python3 -B "$copy/scripts/icount.py" --key "$key" --build-dir "$tree" --prefix catenae_sketch_ \
                --report-only --record "$work/inlined-$key.json" $plugin >"$tree.count.log" 2>&1
        done
        # shellcheck disable=SC2086
        python3 -B "$here/inlined.py" "$work" ${KEYS:-host} >"$work/inlined.txt"
        cp "$work/inlined.txt" "$here/out/inlined.txt"
        ;;
    *)
        echo "longer.sh: $what is mutants, rows or inlined" >&2
        exit 2
        ;;
    esac
done
