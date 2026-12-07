#!/bin/sh
# Builds the sketch and prints what docs/design/fft_lengths.md quotes. One argument runs one
# section: trig, lengths, accuracy, speed, compile. With POCKETFFT=DIR naming a checkout of PocketFFT's
# C++ branch (pocketfft_hdronly.h), speed times it too.
#
# Copyright 2026 Timothy Place
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
out=${TMPDIR:-/tmp}/catenae-fft-lengths
mkdir -p "$out/catenae"
# The library's configuration as a default build writes it: boundary, flush-to-zero on, the
# own engines for every format.
sed -e 's/@CATENAE_CONFIG_WRITER@/the sketch/' -e 's/@CATENAE_CHECKS_VALUE@/CATENAE_CHECKS_BOUNDARY/' \
    -e 's/@CATENAE_FLUSH_TO_ZERO_VALUE@/1/' -e 's/@CATENAE_FFT_F[0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    -e 's/@CATENAE_FFT_Q[0-9]*_VALUE@/CATENAE_FFT_OWN/' \
    "$root/tools/config/config.h.in" > "$out/catenae/config.h"
cxx=${CXX:-g++}
flags="-std=gnu++17 -O3 -ffp-contract=off -fno-exceptions -fno-rtti -Wall -Wextra -I$out -I$root/include -I$root/src -I$here"
section=${1:-}
if [ -z "$section" ] || [ "$section" = trig ]; then
    "$cxx" $flags "$here/trig.cpp" -lquadmath -o "$out/trig"
    "$out/trig" trig
fi
if [ -z "$section" ] || [ "$section" = compile ]; then
    # The core's constant tables at their own limits (cmake/catenae_flags.cmake), against the new
    # lengths' in tables.cpp; seconds of wall time, so a loaded host prints more.
    limits="-fconstexpr-ops-limit=4294967295 -fconstexpr-loop-limit=1000000"
    case "$("$cxx" --version | head -1)" in *clang*) limits="-fconstexpr-steps=2000000000" ;; esac
    for file in "$root/src/fft.cpp" "$here/tables.cpp"; do
        start=$(date +%s.%N)
        "$cxx" $flags $limits -c "$file" -o "$out/table.o"
        stop=$(date +%s.%N)
        echo "compile: $(basename "$file") $(echo "$stop - $start" | bc) s, $(size "$out/table.o" | tail -1 | awk '{print $1 + $2}') bytes of text and data"
    done
    start=$(date +%s.%N)
    "$cxx" $flags $limits -DSKETCH_TO_16384 -c "$here/tables.cpp" -o "$out/table.o"
    stop=$(date +%s.%N)
    echo "compile: tables.cpp to 16384 only $(echo "$stop - $start" | bc) s, $(size "$out/table.o" | tail -1 | awk '{print $1 + $2}') bytes of text and data"
fi
if [ -z "$section" ] || [ "$section" = lengths ] || [ "$section" = accuracy ] || [ "$section" = speed ]; then
    pf=""
    if [ -n "${POCKETFFT:-}" ]; then
        pf="-DSKETCH_POCKETFFT -DPOCKETFFT_NO_EXCEPTIONS -DPOCKETFFT_NO_MULTITHREADING -isystem $POCKETFFT"
    fi
    "$cxx" $flags $pf "$here/mixed.cpp" -lquadmath -o "$out/mixed"
    "$out/mixed" $section
fi
