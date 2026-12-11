#!/bin/sh
# Throwaway (docs/sketches/key/audit): the lead's check of the audit's finding that a refusal does
# not print alone. Compiles each case of refusals.cpp as refusals.sh does and prints every static
# assertion's message, not only the first.
#   docs/sketches/key/audit/refusal_counts.sh /path/to/patched build-key
set -u
root=$1
build=$2
here=$(dirname "$0")/..
for n in 1 2 3 4 5 6 7 8 9 10 11 12 13; do
    out=$(g++ -std=c++17 -fsyntax-only -fno-exceptions -fno-rtti -DCASE=$n -I "$root/include" \
        -I "$build/catenae/catenae/generated/include" -I "$build/catenae/generated/include" \
        -I "$root/tests/fixtures" -I "$here" "$here/refusals.cpp" 2>&1)
    msgs=$(printf '%s\n' "$out" | grep -o 'static assertion failed: .*' | sort -u)
    count=$(printf '%s\n' "$msgs" | grep -c 'static assertion')
    echo "case $n: $count message(s)"
    printf '%s\n' "$msgs" | sed 's/^/        /'
done
