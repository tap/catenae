#!/bin/sh
# Copyright 2026 Timothy Place
# Run from a Catenae checkout using the same warnings as the compiled library.
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
warnings=$(sed 's/#.*//' ../tools/warnings/gcc.txt)
library=$(sed 's/#.*//' ../tools/warnings/gcc-library.txt)
flags="-Iinclude -fno-exceptions -fno-rtti -O2 -Werror $warnings"
for std in 17 20 23; do
    for level in 0 1; do
        options="-std=c++$std -DGRIN_AUDIT=$level $flags"
        "$cxx" $options $library -c src/foundation.cpp -o "$d/core$level.o"
        "$cxx" $options -DNDEBUG -c tests/foundation.cpp -o "$d/test$level.o"
        "$cxx" "$d/core$level.o" "$d/test$level.o" -o "$d/run"
        "$d/run"
        echo "C++$std GRIN_AUDIT=$level passed"
    done
    for pair in "0 1" "1 0"; do
        set -- $pair
        if "$cxx" "$d/core$1.o" "$d/test$2.o" -o "$d/mixed" 2>"$d/link"; then exit 1; fi
        grep -q 'grin' "$d/link"
    done
    "$cxx" -std=c++$std $flags -c tests/extent.cpp -o "$d/control.o"
    if "$cxx" -std=c++$std $flags -DGRIN_NEGATIVE -c tests/extent.cpp -o "$d/bad.o" 2>"$d/log"; then exit 1; fi
    grep -q 'GRIN field exceeds aligned OSC packet limit' "$d/log"
done
for define in -DGRIN_MANUAL -DGRIN_AUDIT=0 -DGRIN_BATCH; do
    "$cxx" -std=c++17 $flags "$define" bench/word.cpp bench/check.cpp "$d/core0.o" -o "$d/probe"
    "$d/probe"
    for mode in -DGRIN_READ -DGRIN_WRITE; do
        "$cxx" -std=c++17 $flags "$define" "$mode" bench/transfer.cpp bench/transfer_test.cpp "$d/core0.o" -o "$d/transfer"
        "$d/transfer"
    done
done
"$cxx" -std=c++17 $flags -DGRIN_AUDIT=1 -O1 -g -no-pie -fsanitize=address,undefined \
    -fno-sanitize-recover=all src/foundation.cpp tests/foundation.cpp -o "$d/san"
"$d/san"
echo "negative compile, mixed ABI, baseline equivalence, ASan and UBSan passed"
sh bench/measure.sh
