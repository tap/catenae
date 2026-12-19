#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# The lead's counted checks of the audit of 2026-12-18, on the M4F and Hexagon:
#
#   counts.sh PLAIN PATCHED PLUGIN.so OUT
#
# PLAIN is a checkout at 130985f, PATCHED the same with ../as_audited/line.patch applied; PLUGIN the QEMU
# instruction plugin; OUT a directory for the build trees and records. For Hexagon,
# HEXAGON_TOOLCHAIN_ROOT is set and a qemu-hexagon built with plugins is on PATH; without the
# variable the Hexagon part is skipped.
#
#   1. the delay_line probe set's stack figures on the M4F, before the patch and after it, against
#      bench/ceilings.json (probe.py);
#   2. the sketch's workloads at the compiler's default fp contraction, and a linear and a
#      truncated read tap by tap (CMakeLists.txt), counted by the sketch's count.py.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
plain="$1"; patched="$2"; plugin="$3"; out="$4"
mkdir -p "$out"
m4f=(-DCMAKE_TOOLCHAIN_FILE="$patched/cmake/arm-cortex-m4-mps2.cmake" -DCATENAE_M4_FPU=ON)

for state in plain patched; do
    src="${!state}"
    cmake -S "$src" -B "$out/size-m4f-$state" -DCMAKE_BUILD_TYPE=MinSizeRel "${m4f[@]}" \
          -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_BENCH=ON > "$out/size-m4f-$state.log"
    cmake --build "$out/size-m4f-$state" -j5 --target catenae_probe_delay_line catenae_stack_delay_line \
          >> "$out/size-m4f-$state.log"
    python3 "$here/probe.py" m4f "$src" "$out/size-m4f-$state" "$state" | grep '^\[probe\]'
done

cmake -S "$here" -B "$out/count-m4f" -DCMAKE_BUILD_TYPE=Release -DTAPS_CATENAE_ROOT="$patched" "${m4f[@]}" \
      > "$out/count-m4f.log"
cmake --build "$out/count-m4f" -j5 >> "$out/count-m4f.log"
echo "[counts] m4f"
python3 "$here/../count.py" m4f "$out/count-m4f" "$plugin" "$out/counts_m4f.json"

if [ -n "${HEXAGON_TOOLCHAIN_ROOT:-}" ]; then
    cmake -S "$here" -B "$out/count-hexagon" -DCMAKE_BUILD_TYPE=Release -DTAPS_CATENAE_ROOT="$patched" \
          -DCMAKE_TOOLCHAIN_FILE="$patched/cmake/hexagon-linux-musl.cmake" > "$out/count-hexagon.log"
    cmake --build "$out/count-hexagon" -j5 >> "$out/count-hexagon.log"
    echo "[counts] hexagon"
    python3 "$here/../count.py" hexagon "$out/count-hexagon" "$plugin" "$out/counts_hexagon.json"
fi
