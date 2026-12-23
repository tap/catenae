#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
cd "$(dirname "$0")/.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
"${CXX:-g++}" -Iinclude -std=c++17 -Os -fno-exceptions -fno-rtti \
    ${TARGET_FLAGS:-} bench/sweep.cpp src/*.cpp -o "$d/sweep"
"$d/sweep"
