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
        "$cxx" $options $library -c src/interface.cpp -o "$d/interface.o"
        "$cxx" $options tests/interface.cpp "$d/interface.o" -o "$d/test"
        "$d/test"
        echo "interface C++$std audit=$level passed"
    done
    if "$cxx" -std=c++$std $flags -DGRIN_NEGATIVE -c tests/interface.cpp -o "$d/negative.o" 2>"$d/log"; then exit 1; fi
    grep -q 'GRIN invalid or ambiguous declarations' "$d/log"
done
"$cxx" $flags -std=c++17 -O1 -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all src/interface.cpp tests/interface.cpp -o "$d/san"
"$d/san"
