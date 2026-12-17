#!/bin/sh
# Prints each case's first catenae message, or "compiles", against the checkout named.
# usage: refusals.sh CHECKOUT BUILD   (BUILD holds the generated catenae/config.h)
here=$(dirname "$0")
for case in $(ls "$here"/refusals/[0-9]*.cpp | sort -t/ -k2 -V); do
    out=$(g++ -std=c++17 -fsyntax-only -I "$1/include" -I "$2/catenae/generated/include" -I "$1/tests/fixtures" "$case" 2>&1)
    msg=$(printf '%s\n' "$out" | grep -o 'catenae: [^"]*' | head -1)
    printf '%s: %s\n' "$(basename "$case" .cpp)" "${msg:-$([ -z "$(printf '%s' "$out" | grep error)" ] && echo compiles || echo 'another error')}"
done
