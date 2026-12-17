#!/bin/sh
# Throwaway (docs/sketches/caller_storage): compiles each case of refusals.cpp against the
# patched library (its first argument; BUILD, the configured sketch build, for config.h) and
# prints every static assertion's message and the count of every error the compiler printed, or the
# first error where no assertion fails. CXX names the compiler (g++ by default).
#   docs/sketches/caller_storage/refusals.sh /path/to/patched build-csp
set -u
root=$1
build=$2
here=$(dirname "$0")
cxx=${CXX:-g++}
for n in $(seq 1 24); do
    out=$($cxx -std=c++17 -fsyntax-only -fno-exceptions -fno-rtti -DCASE=$n -I "$root/include" \
        -I "$build/catenae/catenae/generated/include" -I "$build/catenae/generated/include" \
        -I "$here" "$here/refusals.cpp" 2>&1)
    if [ $? -eq 0 ]; then
        echo "case $n: compiles"
        continue
    fi
    msgs=$(printf '%s\n' "$out" | grep 'static assertion failed' | grep -o 'catenae: .*' | sort -u)
    if [ -z "$msgs" ]; then
        msgs=$(printf '%s\n' "$out" | grep -m1 'error:' | sed 's|^[^ ]*error: |error: |')
    fi
    count=$(printf '%s\n' "$out" | grep -c 'error:')
    echo "case $n: $(grep -m1 "^#.*CASE == $n " "$here/refusals.cpp" | sed 's|.*// ||') ($count errors)"
    printf '%s\n' "$msgs" | sed 's/^/        /'
done
