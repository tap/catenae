#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds the sketch's host programs into BIN: ./build.sh BIN [PROGRAM...]
# No CMake but for the library, built at the audit level, so the fixed kernel's own check of its first node
# (svf_kernel.h) is on in each program.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
mkdir -p "${1:?the directory to build in}"
bin=$(cd "$1" && pwd)
shift
[ $# -gt 0 ] || set -- kernel peaks floor
[ -f "$bin/cmake/libcatenae.a" ] || {
    cmake -S "$root" -B "$bin/cmake" -DCMAKE_BUILD_TYPE=Release -DCATENAE_CHECKS=audit -DCATENAE_BUILD_TESTS=OFF \
        -DCATENAE_BUILD_EXAMPLES=OFF -DCATENAE_BUILD_CAPI=OFF >"$bin/cmake.log" 2>&1
    cmake --build "$bin/cmake" -j2 --target catenae >>"$bin/cmake.log" 2>&1
}
for program in "$@"; do
    case $program in peaks) tune="-O3 -march=native" ;; *) tune=-O2 ;; esac
    # shellcheck disable=SC2086
    ${CXX:-g++} -std=c++17 $tune -ffp-contract=off -fno-exceptions -fno-rtti -Wall -Wextra \
        -I"$bin/cmake/generated/include" -I"$root/include" "$here/$program.cpp" "$here/trap.cpp" \
        "$(find "$bin/cmake" -name libcatenae.a)" -o "$bin/$program"
done
