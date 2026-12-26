#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/exchange4): whether an instruction of catenae::mailbox<T>
# moves when its triple buffer is factored out (mailbox.patch). mailbox_code.cpp is compiled over
# include/ as it stands and over a patched copy, by each compiler and level, and the two
# disassemblies are compared with addresses and names taken off.
#
#   mailbox_moves.sh GENERATED OUT      GENERATED holds catenae/config.h; OUT is a scratch directory
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
generated=$1
out=$2
rm -rf "$out/patched"
mkdir -p "$out/patched"
cp -r "$root/include" "$out/patched/"
patch -s -d "$out/patched" -p1 < "$here/mailbox.patch" || exit 1

# compare LABEL OBJDUMP COMPILER...: the instruction lines of the two, and how many differ
compare() {
    label=$1
    objdump=$2
    shift 2
    for tree in "$root" "$out/patched"; do
        "$@" -std=c++17 -fno-exceptions -fno-rtti -I"$tree/include" -I"$generated" \
            -c "$here/mailbox_code.cpp" -o "$out/m.o" || { echo "$label: did not build"; return; }
        "$objdump" -d --no-show-raw-insn "$out/m.o" \
            | sed -n 's/^ *[0-9a-f]*:\t//p; s/^[0-9a-f]* //p' \
            | grep -v 'file format' | sed 's/<[^>]*>/<>/' > "$out/$(basename "$tree").txt"
    done
    if cmp -s "$out/$(basename "$root").txt" "$out/patched.txt"; then
        echo "$label: the same, $(grep -vc '^<' "$out/patched.txt") instructions"
    else
        echo "$label: MOVED, $(grep -vc '^<' "$out/$(basename "$root").txt")" \
            "instructions before and $(grep -vc '^<' "$out/patched.txt") after"
    fi
}

for level in -O0 -O1 -Os -O2 -O3; do
    compare "g++-13 $level" objdump g++-13 $level
    compare "clang++-18 $level" objdump clang++-18 $level
    compare "M4F $level" arm-none-eabi-objdump arm-none-eabi-g++ $level -mcpu=cortex-m4 -mthumb \
        -mfloat-abi=hard -mfpu=fpv4-sp-d16
    compare "M33 $level" arm-none-eabi-objdump arm-none-eabi-g++ $level -mcpu=cortex-m33 -mthumb \
        -mfloat-abi=hard -mfpu=fpv5-sp-d16
    compare "M55 $level" arm-none-eabi-objdump arm-none-eabi-g++ $level -mcpu=cortex-m55 -mthumb \
        -mfloat-abi=hard
done
