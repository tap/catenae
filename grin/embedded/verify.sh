#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
opts="-fno-exceptions -fno-rtti -pthread -Wall -Wextra -Wpedantic -Werror -Iinclude"
if [ -f ../tools/warnings/gcc.txt ]; then
    opts="$opts $(sed 's/#.*//' ../tools/warnings/gcc.txt)"
fi
sources="src/foundation.cpp src/framing.cpp src/osc.cpp embedded/check.cpp"
python3 embedded/cobs.py
for standard in 17 20 23; do
    for level in 0 1; do
        "$cxx" -std=c++$standard -DGRIN_AUDIT=$level $opts -O2 $sources -o "$d/run"
        "$d/run"
        echo "Embedded links passed C++$standard audit=$level"
    done
done
for mode in address,undefined thread; do
    "$cxx" -std=c++17 $opts -O1 -g -no-pie -fsanitize=$mode -fno-sanitize-recover=all $sources -o "$d/san"
    "$d/san"
    echo "Embedded links passed $mode"
done
