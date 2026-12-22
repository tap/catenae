#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
cxx=${CXX:-g++}
"$cxx" --version | head -1
"$cxx" -dumpmachine
size --version | head -1
# text here means all read-only sections under GNU size's Berkeley convention.
echo 'profile flags variant text data bss undefined'
for p in constant changing; do
    profile=
    if [ "$p" = constant ]; then profile=-DCONSTANT; fi
    for mode in default -ffreestanding; do
        kind=$mode
        if [ "$mode" = default ]; then kind=; fi
        for impl in manual temporary schema surface; do
            case "$impl" in
                manual) defs= ;;
                temporary) defs=-DWITH_SCHEMA ;;
                schema) defs="-DWITH_SCHEMA -DNAMED" ;;
                surface) defs='-DWITH_SCHEMA -DNAMED -DWITH_ENDPOINT' ;;
            esac
            "$cxx" -std=c++17 -Os -Wall -Wextra -Werror -fno-exceptions -fno-rtti \
                -fno-asynchronous-unwind-tables $kind $profile $defs -c encode.cpp -o "$d/p.o"
            "$cxx" -std=c++17 -Os $profile check.cpp "$d/p.o" -o "$d/test"
            "$d/test"
            counts=$(size "$d/p.o" | awk 'NR==2 { print $1,$2,$3 }')
            symbols=$(nm -u "$d/p.o" | awk '{print $2}' | paste -sd, -)
            echo "$p $mode $impl $counts ${symbols:--}"
            if [ "$impl" = surface ]; then
                cmp "$d/parent.o" "$d/p.o"
            elif [ "$impl" = schema ]; then
                cp "$d/p.o" "$d/parent.o"
            fi
        done
    done
done
