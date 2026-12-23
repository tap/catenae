#!/bin/sh
# Copyright 2026 Timothy Place
# Use Linux GCC and GNU binutils. The comparison directory is read-only.
set -eu
old=$(cd "${1:?Path to grin at 605acf87}" && pwd)
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
"$cxx" -dumpmachine
"$cxx" -dumpfullversion
opts="-std=c++17 -Os -DGRIN_AUDIT=0 -fno-exceptions -fno-rtti -fno-lto -ffunction-sections -fdata-sections"
bare="-ffreestanding -fno-pie -fno-stack-protector -fstack-usage"
src=audits/probes/cost.cpp
for tree in "$old" "$PWD"; do
    echo "$tree"
    flag=
    if [ "$tree" = "$old" ]; then flag=-DBEFORE_REVIEW; fi
    "$cxx" $opts $flag -I"$tree/include" "$src" "$tree"/src/*.cpp -Wl,--gc-sections -o "$d/bridge"
    "$d/bridge"
    size "$d/bridge"
    for n in 4 1024; do
        "$cxx" $opts $bare -I"$tree/include" -DPAYLOAD_BYTES=$n -c "$src" -o "$d/commit.o"
        "$cxx" $opts $bare -nostdlib -static -Wl,--gc-sections,--build-id=none,-e,probe "$d/commit.o" -o "$d/commit"
        test -z "$(nm -u "$d/commit")"
        printf 'commit %s bytes, linked .text and largest static frame\n' "$n"
        size -A "$d/commit" | grep '^\.text'
        cut -f2 "$d/commit.su" | sort -nr | head -1
    done
    "$cxx" $opts -I"$tree/include" -DPROBE_PERIODIC -c "$src" -o "$d/periodic.o"
    size -A "$d/periodic.o" | awk '/^\.text/ {n += $2} END {print "periodic object code",n}'
    nm -u "$d/periodic.o"
done
