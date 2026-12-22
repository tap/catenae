#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
for f in wire.cpp response.cpp; do
    for v in 17 20 23; do
        "${CXX:-g++}" -std=c++"$v" -Wall -Wextra -Wpedantic -Werror -Wconversion \
            -Wsign-conversion -fno-exceptions -fno-rtti -O2 "$f" -o "$d/review"
        "$d/review"
    done
    "${CXX:-g++}" -std=c++17 -O1 -g -no-pie -fsanitize=address,undefined \
        -fno-sanitize-recover=all "$f" -o "$d/check"
    "$d/check"
done
