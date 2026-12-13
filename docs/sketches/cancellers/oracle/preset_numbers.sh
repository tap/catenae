#!/bin/sh
#
# Copyright 2026 Timothy Place

# Throwaway evidence for docs/design/cancellers.md, section 12.7: builds preset_numbers.cpp against
# MuTap's headers, with its FFT re-presented over catenae's (mutap/fft.h), and catenae's library, as
# rescue_fires.sh does, and runs it: the numbers catenae's two echo presets make at a hop of 256 beside
# MuTap's aec_chain_preset, at 48 and 16 kHz in float and double, a line marked where they differ.
#
#   docs/sketches/cancellers/oracle/preset_numbers.sh MUTAP_DIR DSPTAP_DIR [OUT_DIR]
#
# MUTAP_DIR is a MuTap checkout at c6ce7a7; DSPTAP_DIR a DspTap checkout at 2137d86. x86-64 Linux with
# GCC; a minute, most of it building the library.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
mutap=$1
dsptap=$2
out=${3:-$(mktemp -d)}
mkdir -p "$out"

cmake -S "$root" -B "$out/core" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
    -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF > "$out/configure.log"
cmake --build "$out/core" --target catenae catenae_trap_handler -j 4 > "$out/build.log"
library=$(find "$out/core" -name 'libcatenae.a' | head -n 1)
handler=$(find "$out/core" -name 'trap.cpp.o' | head -n 1)
config=$(dirname "$(dirname "$(find "$out/core" -path '*/include/catenae/config.h' | head -n 1)")")

g++ -std=c++20 -O2 -ffp-contract=off -DMUTAP_SUPPRESSOR_BRANCHLESS=0 -I"$here" -I"$mutap/include" \
    -I"$dsptap/include" -I"$root/include" -I"$config" "$here/preset_numbers.cpp" "$handler" "$library" \
    -o "$out/preset_numbers"
"$out/preset_numbers"
