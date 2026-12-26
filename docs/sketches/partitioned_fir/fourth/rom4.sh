#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/fourth): the longest table, in partitions at Hop 128,
# that rom4.cpp makes a constant design of under each compiler's own limits, by bisection.
#
#   rom4.sh CATENAE_BUILD      from anywhere; some six minutes
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
flags="-std=c++17 -fsyntax-only -fno-exceptions -fno-rtti -I$here"
flags="$flags -isystem $root/include -isystem $1/generated/include"

passes() { # COMPILER PARTITIONS
    $1 $flags -DROM4_PARTITIONS="$2" "$here/rom4.cpp" > /dev/null 2>&1
}

for compiler in g++-13 clang++-18; do
    low=1
    high=4096
    passes $compiler $high && low=$high
    while [ $((high - low)) -gt 1 ]; do
        middle=$(((low + high) / 2))
        if passes $compiler $middle; then low=$middle; else high=$middle; fi
    done
    echo "$compiler: to $low partitions of 257 bins, $((low * 257)) bins, $((low * 384)) taps"
done
