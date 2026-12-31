#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds the sketch's host programs into BIN: ./build.sh BIN [PROGRAM...]
# A scratch directory, no CMake: the programs take catenae's headers and `config.h` made here at the
# audit level, so the fixed kernel's own check of its first node (svf_kernel.h) is on in each.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=${1:?the directory to build in}
shift
[ $# -gt 0 ] || set -- kernel rest floor climb held room
mkdir -p "$bin/generated/catenae"
[ -f "$bin/generated/catenae/config.h" ] || {
    mkdir -p "$bin/cmake"
    cmake -S "$root" -B "$bin/cmake" -DCATENAE_CHECKS=audit -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF >"$bin/cmake.log" 2>&1
    cp "$bin/cmake/generated/include/catenae/config.h" "$bin/generated/catenae/config.h"
}
for program in "$@"; do
    # A figure of climb's is a sum a lane, so the machine's own vectors change none; clang++ makes it twice as fast.
    case $program in climb | held | room) tune="-O3 -march=native" ;; *) tune=-O2 ;; esac
    # shellcheck disable=SC2086
    ${CXX:-g++} -std=c++17 $tune -ffp-contract=off -fno-exceptions -fno-rtti -Wall -Wextra -I"$bin/generated" \
        -I"$root/include" "$here/$program.cpp" "$here/trap.cpp" -o "$bin/$program" &
done
wait
