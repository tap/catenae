#!/bin/sh
# Copyright 2026 Timothy Place
#
# What the counts were made with, each tool's own first line, and what was counted: ./versions.sh
# prints it and writes out/versions.txt. The sketch is named by one checksum over the files apply.sh
# copies, since it is not committed while its parts are written.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
part=$(dirname "$here")
root=$(cd "$part/../../.." && pwd)
catedyn=${CATEDYN_ROOT:-$root/../catedyn}
mkdir -p "$here/out"
{
    for tool in g++ arm-none-eabi-g++ qemu-system-arm valgrind cmake python3; do
        "$tool" --version | head -1
    done
    echo "catenae $(git -C "$root" rev-parse HEAD)"
    [ ! -e "$catedyn/.git" ] || echo "catedyn $(git -C "$catedyn" rev-parse HEAD)"
    echo "the sketch's sources $(cd "$part" && find include src/nodes.cpp crossover/crossover_design.cpp \
        bank/filter_bank_design.cpp bench -type f \( -name '*.h' -o -name '*.cpp' -o -name CMakeLists.txt -o -name '*.patch' \) |
        LC_ALL=C sort | xargs sha256sum | sha256sum | cut -c1-16)"
} | tee "$here/out/versions.txt"
