#!/bin/sh
#
# Copyright 2026 Timothy Place

# Throwaway evidence for docs/design/cancellers.md, section 9.3. Builds MuTap's fingerprint
# harness against MuTap's headers with its real FFT re-presented over catenae's (mutap/fft.h
# here), runs it, and compares the ten lines of MuTap's components that are not learned with the
# x86-64 row MuTap committed (tests/fingerprints/linux-gcc.txt). The learned suppressor's two
# lines are printed and not compared: it is outside milestone CX.
#
#   docs/sketches/cancellers/oracle/run.sh MUTAP_DIR DSPTAP_DIR [BUILD_DIR]
#
# MUTAP_DIR is a MuTap checkout at c6ce7a7; DSPTAP_DIR a DspTap checkout, read only for the
# learned suppressor's headers (MuTap pins 2137d86); BUILD_DIR a catenae build tree, made if
# absent (by default a temporary one, outside the checkout). x86-64 Linux with GCC: the row compared is
# that host's.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
mutap=$1
dsptap=$2
work=$(mktemp -d)
build=${3:-"$work/build"}

cmake -S "$root" -B "$build" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF \
    -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF > "$work/configure.log"
cmake --build "$build" --target catenae catenae_trap_handler -j 4 > "$work/build.log"
library=$(find "$build" -name 'libcatenae.a' | head -n 1)
handler=$(find "$build" -name 'trap.cpp.o' | head -n 1)
config=$(dirname "$(dirname "$(find "$build" -path '*/include/catenae/config.h' | head -n 1)")")

g++ -std=c++20 -O2 -DMUTAP_SUPPRESSOR_BRANCHLESS=0 -I"$here" -I"$mutap/include" \
    -I"$dsptap/include" -I"$root/include" -I"$config" \
    "$mutap/tests/fingerprint_harness.cpp" "$handler" "$library" -o "$work/harness"
"$work/harness" > "$work/printed.txt"

grep '^FINGERPRINT ' "$work/printed.txt" | grep -v '^FINGERPRINT \(nn_suppressor\|aec_chain_nn\) ' \
    | sort > "$work/got.txt"
grep '^FINGERPRINT ' "$mutap/tests/fingerprints/linux-gcc.txt" \
    | grep -v '^FINGERPRINT \(nn_suppressor\|aec_chain_nn\) ' | sort > "$work/want.txt"
cat "$work/got.txt"
if diff "$work/want.txt" "$work/got.txt"; then
    echo "oracle: the $(wc -l < "$work/got.txt") lines are MuTap's linux-gcc row"
else
    echo "oracle: the lines differ from MuTap's linux-gcc row"
    exit 1
fi
