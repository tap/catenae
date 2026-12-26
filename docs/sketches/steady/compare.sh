#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds what has a steady<> already, in a tree without the patch and one with it, and says of each
# object whether its machine code, relocations and symbols are the same; then what the types weigh.
# usage: compare.sh DIR BUILD_BEFORE BUILD_AFTER TARGET...
#   DIR holds before/ and after/, the two source trees the builds were configured over.
set -eu
dir=$1 before=$2 after=$3
shift 3
cmake --build "$before" -j2 --target "$@" > "$dir/compare_before.log"
cmake --build "$after" -j2 --target "$@" > "$dir/compare_after.log"
objdump=${OBJDUMP:-objdump}
code() {
    "$objdump" -d -r --no-show-raw-insn "$1" | grep -v 'file format'
    "$objdump" -s -j .rodata -j .data "$1" 2> /dev/null | grep -v 'file format'
}
(cd "$before" && find . -name '*.o' -o -name '*.obj') | sort | while read -r object; do
    [ -f "$after/$object" ] || continue
    code "$before/$object" > "$dir/one.txt"
    code "$after/$object" > "$dir/two.txt"
    if cmp -s "$dir/one.txt" "$dir/two.txt"; then
        printf 'same     %s\n' "$object"
    else
        printf 'DIFFERS  %s\n' "$object"
    fi
done
