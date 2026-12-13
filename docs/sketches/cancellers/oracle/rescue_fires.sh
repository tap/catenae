#!/bin/sh
#
# Copyright 2026 Timothy Place

# Throwaway evidence for docs/design/cancellers.md, section 12.7: builds rescue_fires.cpp against
# MuTap's headers and its test support, with its FFT re-presented over catenae's (mutap/fft.h), as
# itu_rows.sh builds MuTap's suites, and runs it: when MuTap's chain fires its rescue in the scenes of
# G.168's tests 3B and 3C and P.340's transfer row, and when it first fires after G.168's path change
# and in each phase of its acoustic scene, at 48 and 16 kHz, in float and double. catenae's rows print
# the same counts and times for its own canceller.
#
#   docs/sketches/cancellers/oracle/rescue_fires.sh MUTAP_DIR DSPTAP_DIR [OUT_DIR]
#
# MUTAP_DIR is a MuTap checkout at c6ce7a7; DSPTAP_DIR a DspTap checkout at 2137d86. x86-64 Linux with
# GCC; about two minutes.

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
    -I"$mutap/tests" -I"$dsptap/include" -I"$root/include" -I"$config" "$here/rescue_fires.cpp" "$handler" \
    "$library" -o "$out/rescue_fires"
"$out/rescue_fires"
