#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/exchange4): the exchange's header, the factored mailbox
# and the fixture (refused.cpp's case 0) under the library's own warning sets as errors, by GCC 13
# and Clang 18, at C++17, 20 and 23 and at both check levels. A line a build.
#
#   headers.sh PATCHED GENERATED OUT   as refused.sh's two, and a directory for the audit's config.h
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
mkdir -p "$3/catenae"
sed '/^#define CATENAE_CHECKS /s/BOUNDARY/AUDIT/' \
    "$2/catenae/config.h" > "$3/catenae/config.h"
for compiler in g++-13 clang++-18; do
    set=gcc.txt
    [ $compiler = clang++-18 ] && set=clang.txt
    flags=$(grep -v '^#' "$root/tools/warnings/$set" | tr '\n' ' ')
    for std in 17 20 23; do
        for config in "$2" "$3"; do
            level=boundary
            [ "$config" = "$3" ] && level=audit
            # shellcheck disable=SC2086
            "$compiler" -std=c++$std -O2 -fno-exceptions -fno-rtti $flags -Werror -DCASE=0 \
                -I"$1" -I"$config" -I"$here" -c -o /dev/null "$here/refused.cpp" \
                && echo "$compiler, C++$std, $level: compiles" \
                || echo "$compiler, C++$std, $level: FAIL"
        done
    done
done
