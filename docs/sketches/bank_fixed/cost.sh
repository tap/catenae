#!/bin/sh
# Copyright 2026 Timothy Place
#
# Counts the bank and the meter in integers beside the library's in float with catenae's own instrument,
# scripts/icount.py: instructions, exact and the same on every run, in Release as the ratchet builds.
#
#   ./cost.sh BUILD KEY...     KEY is host, m4-softfp, m4f, m33 or m55; BUILD a scratch directory
#
#   PLUGIN   the counting plugin, for a board: tools/qemu_insn_plugin/insn_count.c built as
#            .github/workflows/bench.yml builds it
#   LOCK     a command to run the build under
#   ROWS     the targets to build, every row where empty
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
build=${1:?a scratch directory}
shift
mkdir -p "$build"
for key in "$@"; do
    plugin="--plugin ${PLUGIN:-}"
    case $key in
    host) chain= plugin= ;;
    m4-softfp) chain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=OFF" ;;
    m4f) chain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON" ;;
    m33) chain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m33-mps2.cmake" ;;
    m55) chain="-DCMAKE_TOOLCHAIN_FILE=$root/cmake/arm-cortex-m55-mps3.cmake" ;;
    *) exit 2 ;;
    esac
    # shellcheck disable=SC2086
    cmake -S "$here" -B "$build/$key" -G Ninja -DCMAKE_BUILD_TYPE=Release $chain >"$build/$key.log" 2>&1
    # shellcheck disable=SC2086
    ${LOCK:-} ninja -j2 -C "$build/$key" ${ROWS:-all} >>"$build/$key.log" 2>&1
    {
        echo "== $key"
        # shellcheck disable=SC2086
        python3 "$root/scripts/icount.py" --key "$key" --build-dir "$build/$key/icount" --prefix sketch_icount_ \
            --report-only $plugin
    } >"$build/$key.counts"
    cat "$build/$key.counts"
    awk -f "$here/per_frame.awk" "$build/$key.counts"
done
