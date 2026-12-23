#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
flags="-Iinclude -fno-exceptions -fno-rtti -Werror $(sed 's/#.*//' ../tools/warnings/gcc.txt)"
library=$(sed 's/#.*//' ../tools/warnings/gcc-library.txt)
for std in 17 20 23; do
    for level in 0 1; do
        options="-O2 -std=c++$std -DGRIN_AUDIT=$level $flags"
        "$cxx" $options $library -c src/osc.cpp -o "$d/osc.o"
        "$cxx" $options tests/osc.cpp "$d/osc.o" -o "$d/test"
        "$d/test"
        echo "OSC C++$std audit=$level passed"
    done
done
"$cxx" $flags -std=c++17 -O1 -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all src/osc.cpp tests/osc.cpp -o "$d/san"
"$d/san"
if [ "$#" -gt 0 ]; then
    "$cxx" -std=c++17 -O2 -Iinclude -I"$1" src/osc.cpp tests/interop.cpp -o "$d/ref"
    "$d/ref"
else
    echo "SKIP OscTap (supply absolute checkout for interoperability)"
fi
