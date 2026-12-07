#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# Throwaway evidence for P1 (docs/design/svf.md section 15): a q15 state-variable filter kernel
# with 32-bit states, beside the library's 64-bit q15 stage. The sketch is q15_32/ (its
# README.md says what each file is).
#
#   measure_q15_32.sh cores PLUGIN [OUT]   builds q15_32/CMakeLists.txt's workloads for the
#       soft-float Cortex-M4, the M4F, the M33 and the M55 with the repository's toolchain files,
#       Release, counts each under QEMU with the instruction-count plugin as scripts/icount.py
#       counts the ratchet's (PLUGIN: libinsncount.so, built as bench.yml builds it), and prints
#       the instructions a frame, a channel and a section (q15_32/tables.py): the 32-bit kernel
#       at each headroom H, the 64-bit q15 stage and butterworth<q15, 2, 4>, steady and ramping
#   measure_q15_32.sh host [OUT]           builds the battery on this host and prints its tables
#       (steps, the lowest corners, zero input, saturation), the cross-check of the C++ kernel
#       against the model, and the model's (the accepted set, the residue bound, the error)
#
# OUT is /tmp/catenae-sketch-q15-32 unless given.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
sketch="$here/q15_32"
repo="$(cd "$here/../../.." && pwd)"
what="${1:?cores PLUGIN [OUT], or host [OUT]}"

if [ "$what" = cores ]; then
    plugin="${2:?the instruction-count plugin (bench/README.md)}"
    out="${3:-/tmp/catenae-sketch-q15-32}"
    mkdir -p "$out"
    declare -A toolchain=(
        [m4-softfp]="-DCMAKE_TOOLCHAIN_FILE=$repo/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=OFF"
        [m4f]="-DCMAKE_TOOLCHAIN_FILE=$repo/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON"
        [m33]="-DCMAKE_TOOLCHAIN_FILE=$repo/cmake/arm-cortex-m33-mps2.cmake"
        [m55]="-DCMAKE_TOOLCHAIN_FILE=$repo/cmake/arm-cortex-m55-mps3.cmake"
    )
    for key in m4-softfp m4f m33 m55; do
        # shellcheck disable=SC2086
        cmake -S "$sketch" -B "$out/$key" -DCMAKE_BUILD_TYPE=Release ${toolchain[$key]} > "$out/$key.configure.log"
        cmake --build "$out/$key" -j "$(nproc)" > "$out/$key.build.log"
        python3 "$repo/scripts/icount.py" --key "$key" --build-dir "$out/$key" --plugin "$plugin" \
            --prefix sketch_icount_ --report-only --record "$out/counted-$key.json" > "$out/$key.icount.txt"
    done
    python3 "$sketch/tables.py" "$out"/counted-m4-softfp.json "$out"/counted-m4f.json "$out"/counted-m33.json \
        "$out"/counted-m55.json
elif [ "$what" = host ]; then
    out="${2:-/tmp/catenae-sketch-q15-32}"
    mkdir -p "$out"
    cmake -S "$sketch" -B "$out/host" -DCMAKE_BUILD_TYPE=Release > "$out/host.configure.log"
    cmake --build "$out/host" -j "$(nproc)" --target sketch_battery > "$out/host.build.log"
    "$out/host/sketch_battery" vectors "$out/vectors.json"
    (cd "$sketch" && python3 q15_32.py check "$out/vectors.json")
    "$out/host/sketch_battery" steps
    "$out/host/sketch_battery" lowest
    "$out/host/sketch_battery" zero
    "$out/host/sketch_battery" saturation
    (cd "$sketch" && python3 q15_32.py all)
else
    echo "measure_q15_32.sh: cores PLUGIN [OUT], or host [OUT]" >&2
    exit 2
fi
