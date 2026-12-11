#!/bin/sh
# Throwaway (docs/sketches/key): compiles each case of refusals.cpp against the patched library
# (KEY_CATENAE_ROOT, BUILD its configured sketch build for config.h) and prints the first message.
#   docs/sketches/key/refusals.sh /path/to/patched build-key
set -u
root=$1
build=$2
here=$(dirname "$0")
for n in 1 2 3 4 5 6 7 8 9 10 11 12 13; do
    out=$(g++ -std=c++17 -fsyntax-only -fno-exceptions -fno-rtti -DCASE=$n -I "$root/include" \
        -I "$build/catenae/catenae/generated/include" -I "$build/catenae/generated/include" \
        -I "$root/tests/fixtures" -I "$here" "$here/refusals.cpp" 2>&1)
    if [ $? -eq 0 ]; then
        echo "case $n: compiles"
        continue
    fi
    msg=$(printf '%s\n' "$out" | grep -m1 -o 'static assertion failed: .*' || printf '%s\n' "$out" | grep -m1 'error:')
    echo "case $n: $(grep -m1 "^#.*CASE == $n " "$here/refusals.cpp" | sed 's|.*// ||')"
    echo "        $msg"
done
