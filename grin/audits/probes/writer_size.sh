#!/bin/sh
# Copyright 2026 Timothy Place
# GNU ELF on Linux. Inspect the linked image without running its probe entry point.
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
"$cxx" -dumpmachine
"$cxx" -dumpfullversion
echo "slots writer text_bytes rodata_bytes"
for slots in 1 16 128; do
    for writer in explicit derived; do
        flag=
        if [ "$writer" = "derived" ]; then flag=-DGRIN_DERIVED; fi
        "$cxx" -Iinclude -std=c++17 -Os -ffreestanding -fno-exceptions -fno-rtti \
            -ffunction-sections -fdata-sections -fno-pie -fno-stack-protector -fno-lto \
            -DGRIN_SLOTS=$slots $flag audits/probes/writer_size.cpp src/*.cpp \
            -nostartfiles -no-pie -Wl,--gc-sections,--build-id=none,-e,probe -o "$d/writer"
        printf '%s %s ' "$slots" "$writer"
        size -A "$d/writer" | awk '$1==".text" {t=$2} $1==".rodata" {r=$2} END {if(!t || !r) exit 1; print t,r}'
    done
done
