#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/together): compiles refused.cpp once a case with g++-13
# and with clang++-18, syntax alone, and prints for each whether it compiled and, if not, the first
# error's own words.
#
#   sh refused.sh CHECKOUT BUILD     BUILD a build tree of the checkout that holds generated/include
set -u
root=$1
generated=$2/generated/include
here=$root/docs/sketches/partitioned_fir
for compiler in g++-13 clang++-18; do
    for n in 0 1 2 3 4 5 6 7 8; do
        out=$($compiler -std=c++17 -fno-exceptions -fno-rtti -fsyntax-only -DTOGETHER_REFUSED=$n \
              -I"$root/include" -I"$generated" -I"$here/second" -I"$here/exchange" -I"$here/together" \
              "$here/together/refused.cpp" 2>&1)
        if [ $? -eq 0 ]; then
            echo "$compiler case $n: compiles"
        else
            first=$(printf '%s\n' "$out" | grep -m1 'error:' | sed -e 's/^.*error: //' \
                    -e "s/steady<sketch2::[^']*>/steady<Stage>/g" | cut -c1-230)
            echo "$compiler case $n: refused: $first"
        fi
    done
done
