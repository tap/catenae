#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/together4): refused.cpp's cases, each read by GCC 13 and
# Clang 18, the errors' count and the first of them printed.
#
#   refused.sh PATCHED GENERATED      the patched include/, and the one that holds catenae/config.h
here=$(cd "$(dirname "$0")" && pwd)
for compiler in g++-13 clang++-18; do
    for case in 0 1 2 3 4 5 6; do
        found=$("$compiler" -std=c++17 -fno-exceptions -fno-rtti -DCASE=$case -I"$1" -I"$2" \
            -I"$here/../exchange4" -I"$here/../fourth" -fsyntax-only "$here/refused.cpp" 2>&1 |
            grep 'error:' | sed 's/.*error: //')
        echo "$compiler, case $case: $(printf '%s' "$found" | grep -c .) error(s)" \
            "${found:+: $(printf '%s\n' "$found" | head -1)}"
    done
done
