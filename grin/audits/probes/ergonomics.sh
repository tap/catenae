#!/bin/sh
# Copyright 2026 Timothy Place
# Compare all spellings to the same in-process sender on Linux with GNU binutils.
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
"$cxx" -dumpmachine
"$cxx" -dumpfullversion
echo 'variant wire_bytes text_bytes data_bytes bss_bytes'
for variant in baseline access path intent combined; do
    case "$variant" in
        baseline) flags="" ;;
        access) flags="-DTRIAL_ACCESS" ;;
        path) flags="-DTRIAL_PATH" ;;
        intent) flags="-DTRIAL_INTENT" ;;
        combined) flags="-DTRIAL_ACCESS -DTRIAL_PATH -DTRIAL_INTENT" ;;
    esac
    "$cxx" -Iinclude -std=c++17 -Os -DGRIN_AUDIT=0 -fno-exceptions -fno-rtti -fno-lto \
        -Wall -Wextra -Wpedantic -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections \
        $flags audits/probes/ergonomics.cpp src/*.cpp -o "$d/test"
    "$d/test" > "$d/$variant"
    cmp "$d/baseline" "$d/$variant"
    printf '%s %s ' "$variant" "$(wc -c < "$d/$variant")"
    size "$d/test" | awk 'NR==2 {print $1,$2,$3}'
done
