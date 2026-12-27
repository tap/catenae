#!/bin/bash
# Copyright 2026 Timothy Place
#
# Prints every number docs/design/yin.md quotes, into out/:
#   bash docs/sketches/yin/run.sh BUILD [PLUGIN.so] [PART ...]
# BUILD is a directory to build in. PLUGIN.so is tools/qemu_insn_plugin built (bench/README.md), or -
# for no counts. A PART is `check`, `count` or a section of measure.py; all of them when none is named.
# It needs cmake, g++, clang++, python3 with numpy and, for the counts, arm-none-eabi-g++ and
# qemu-system-arm. CATENAE_ROOT is the checkout, this one unless it is set.
set -e -o pipefail
here="$(cd "$(dirname "$0")" && pwd)"
export CATENAE_ROOT="${CATENAE_ROOT:-$(cd "$here/../../.." && pwd)}"
mkdir -p "$1" "$here/out"
build="$(cd "$1" && pwd)"
plugin="${2:--}"
shift $(($# > 1 ? 2 : 1))
parts="${*:-check agree read depth above rates cutoff moving change rooms limits bad quiet sinc taptools unbounded agreeing thresholds count}"
export OPENBLAS_NUM_THREADS=1 PYTHONDONTWRITEBYTECODE=1

for level in boundary audit; do
    cmake -S "$CATENAE_ROOT" -B "$build/$level" -DCMAKE_BUILD_TYPE=Release -DCATENAE_CHECKS=$level \
          -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF \
          -DCATENAE_BUILD_CAPI=OFF > "$build/$level.log"
    cmake --build "$build/$level" -j2 --target catenae >> "$build/$level.log"
done
flags="-std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -Wall -Wextra -Wconversion -Wsign-conversion
       -Wdouble-promotion -Wshadow -Werror -I$CATENAE_ROOT/include"

build_with() { # compiler level output source flags...
    "$1" $flags "${@:5}" -I"$build/$2/generated/include" "$here/$4" "$build/$2/libcatenae.a" \
        "$CATENAE_ROOT/src/handler/trap.cpp" -o "$build/$3"
}

build_with g++ boundary libyin_sketch.so chains.cpp -fPIC -shared
build_with g++ boundary libyin_bare.so chains.cpp -fPIC -shared -DYIN_FLOOR=0
build_with g++ boundary libyin_low.so chains.cpp -fPIC -shared -DYIN_FLOOR=0.0625
build_with g++ boundary libyin_sinc.so chains.cpp -fPIC -shared -DYIN_SINC_DEPTH=1
export YIN_LIBRARY="$build/libyin_sketch.so" YIN_LIBRARY_BARE="$build/libyin_bare.so" YIN_LIBRARY_LOW="$build/libyin_low.so"
export YIN_LIBRARY_SINC="$build/libyin_sinc.so"
for part in $parts; do
    case $part in
        check)
            build_with g++ boundary check check.cpp
            build_with clang++ boundary check_clang check.cpp
            build_with g++ boundary check_san check.cpp -g -fsanitize=address,undefined -fno-sanitize-recover=all
            build_with g++ audit check_audit check.cpp
            "$build/check" | tee "$here/out/check.txt"
            for other in check_clang check_san check_audit; do
                "$build/$other" | cmp - <("$build/check")
                echo "$other: the same lines" | tee -a "$here/out/check.txt"
            done ;;
        count)
            [ "$plugin" = - ] || bash "$here/count.sh" "$build/boundary" "$plugin" | tee "$here/out/count.txt" ;;
        *) python3 "$here/measure.py" "$part" | tee "$here/out/$part.txt" ;;
    esac
done
