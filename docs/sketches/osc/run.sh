#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
"$cxx" --version | head -1
uname -m
flags="-Wall -Wextra -Wpedantic -Werror -Wconversion -Wsign-conversion -fno-exceptions -fno-rtti"
for std in 17 20 23; do
    "$cxx" -std=c++$std $flags -O2 checks.cpp -o "$d/test"
    "$cxx" -std=c++$std $flags -O2 flow.cpp -o "$d/flow"
    "$d/flow"
    "$d/test"
done
if "$cxx" -std=c++17 $flags -DREJECT -c checks.cpp -o "$d/no.o" 2>"$d/log"; then exit 1; fi
grep -q 'wrong OSC signature' "$d/log"
for src in checks flow audit; do
    "$cxx" -std=c++17 $flags -O1 -g -no-pie -fsanitize=address,undefined -fno-sanitize-recover=all "$src.cpp" -o "$d/test"
    "$d/test"
done
"$cxx" -std=c++17 $flags -O2 -ffreestanding -fstack-usage -c probe.cpp -o "$d/probe.o"
size -A "$d/probe.o"
cat "$d/probe.su"
nm -u "$d/probe.o"
"$cxx" -std=c++17 $flags -O2 bench.cpp "$d/probe.o" -o "$d/bench"
"$d/bench"
if [ "$#" -gt 0 ]; then
    "$cxx" -std=c++17 -O2 -I"$1" reference.cpp -o "$d/ref"
    "$d/ref"
else
    echo "SKIP external OscTap comparison (supply checkout path)"
fi
