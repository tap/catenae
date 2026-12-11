#!/bin/sh
# Throwaway (docs/sketches/key): compiles each case of refusals.cpp against the patched library
# (its first argument; BUILD, the configured sketch build, for config.h) and prints every
# static assertion's message, or the first error where none fails.
#   docs/sketches/key/refusals.sh /path/to/patched build-key
set -u
root=$1
build=$2
here=$(dirname "$0")
for n in $(seq 1 24); do
    out=$(g++ -std=c++17 -fsyntax-only -fno-exceptions -fno-rtti -DCASE=$n -I "$root/include" \
        -I "$build/catenae/catenae/generated/include" -I "$build/catenae/generated/include" \
        -I "$root/tests/fixtures" -I "$here" "$here/refusals.cpp" 2>&1)
    if [ $? -eq 0 ]; then
        echo "case $n: compiles"
        continue
    fi
    msgs=$(printf '%s\n' "$out" | grep -o 'static assertion failed: .*' | sort -u)
    if [ -z "$msgs" ]; then
        msgs=$(printf '%s\n' "$out" | grep -m1 'error:' | sed 's|^[^ ]*error: |error: |')
    fi
    count=$(printf '%s\n' "$msgs" | grep -c .)
    echo "case $n: $(grep -m1 "^#.*CASE == $n " "$here/refusals.cpp" | sed 's|.*// ||') ($count)"
    printf '%s\n' "$msgs" | sed 's/^/        /'
done
