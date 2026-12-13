#!/bin/sh
#
# Copyright 2026 Timothy Place

# Throwaway evidence for docs/design/cancellers.md, section 12.7. Hexagon's clang 22.1.8 at -O2
# and above writes x > 1 ? 1 : x as sfmin(x, 1), which gives 1 for a NaN where C++ gives the NaN;
# at -O0 it compares and keeps the NaN, and GCC 13 and Clang 18 on x86 keep it at -O3.
# HEXAGON_TOOLCHAIN_ROOT is scripts/fetch_hexagon_toolchain.sh's, and qemu-hexagon is on PATH.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=${TMPDIR:-/tmp}/catenae_hexagon_clamp
mkdir -p "$out"
cxx="$HEXAGON_TOOLCHAIN_ROOT/bin/hexagon-unknown-linux-musl-clang++"
for level in O0 O3; do
    "$cxx" -$level -std=c++17 -mv68 -mhvx -mhvx-length=128b -static "$here/clamp.cpp" -o "$out/clamp_$level"
    echo "Hexagon, -$level:"
    qemu-hexagon "$out/clamp_$level"
done
g++ -O3 -std=c++17 "$here/clamp.cpp" -o "$out/clamp_host"
echo "the host's g++, -O3:"
"$out/clamp_host"
