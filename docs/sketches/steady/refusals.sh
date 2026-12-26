#!/bin/sh
# Copyright 2026 Timothy Place
#
# Compiles each case of refusals/ against a checkout and prints how many messages of catenae's it
# gives and the first, or "compiles", or "the compiler's own error" where none is catenae's.
# usage: refusals.sh CHECKOUT CONFIG_INCLUDE [COMPILER]
#   CONFIG_INCLUDE is the directory that holds the generated catenae/config.h.
here=$(cd "$(dirname "$0")" && pwd)
cxx=${3:-g++-13}
case $cxx in
*clang*) every=-ferror-limit=0 ;;
*) every=-fmax-errors=0 ;;
esac
for case in "$here"/refusals/[0-9]*.cpp; do
    out=$("$cxx" -std=c++17 -fno-exceptions -fno-rtti "$every" -fsyntax-only -I "$1/include" \
        -I "$2" -I "$1/tests/fixtures" "$case" 2>&1)
    messages=$(printf '%s\n' "$out" | grep 'error:' | grep -o 'catenae: .*' | sed 's/"$//')
    name=$(basename "$case" .cpp)
    if ! printf '%s\n' "$out" | grep -q 'error:'; then
        printf '%s: compiles\n' "$name"
    elif [ -z "$messages" ]; then
        printf "%s: the compiler's own error\n" "$name"
    else
        count=$(printf '%s\n' "$messages" | wc -l)
        printf '%s: %s: %s\n' "$name" "$count" "$(printf '%s\n' "$messages" | head -1)"
    fi
done
