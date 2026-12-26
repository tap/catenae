#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/second): the revised header, every variant instantiated
# (warn2.cpp), and its kernel under the library's warning sets as errors: tools/warnings/gcc.txt
# with g++-13 and tools/warnings/clang.txt with clang++-18, at C++17, 20 and 23. Prints, a
# compiler and a standard, the count of diagnostics in each file, and whether it compiled; the
# compilers' own text goes to OUT/warn.<compiler>.<standard>.log. Beside each, the diagnostics of
# a control, warn_control.cpp, which the set must refuse.
#
#   warn.sh CATENAE_ROOT CATENAE_BUILD OUT
set -u
root=$1
build=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
flags_of() {
    grep -v '^#' "$1" | grep -v '^[[:space:]]*$' | tr '\n' ' '
}
gcc_flags=$(flags_of "$root/tools/warnings/gcc.txt")
clang_flags=$(flags_of "$root/tools/warnings/clang.txt")
total=0
for compiler in g++-13 clang++-18; do
    case $compiler in
    g++*) flags=$gcc_flags ;;
    *) flags=$clang_flags ;;
    esac
    for std in 17 20 23; do
        log="$out/warn.$compiler.$std.log"
        : > "$log"
        status=compiled
        for source in warn2.cpp partitioned_fir_kernel2.cpp; do
            # shellcheck disable=SC2086
            $compiler -std=c++$std -fno-exceptions -fno-rtti -O2 -ffp-contract=off -Werror $flags \
                -I"$here" -I"$root/include" -I"$build/generated/include" -c "$here/$source" \
                -o "$out/warn.$compiler.$std.$source.o" >> "$log" 2>&1 || status="DID NOT COMPILE"
        done
        # The control: a file the set must refuse (warn_control.cpp).
        # shellcheck disable=SC2086
        control=$($compiler -std=c++$std -fno-exceptions -fno-rtti -O2 -Werror $flags -c "$here/warn_control.cpp" \
            -o "$out/warn.$compiler.$std.control.o" 2>&1 | grep -c -E '(warning|error):')
        count=$(grep -c -E '(warning|error):' "$log")
        ours=$(grep -E '(warning|error):' "$log" | grep -c "$here")
        total=$((total + count))
        echo "$compiler -std=c++$std: $count diagnostics ($ours in the sketch's files), $status; the control, $control"
    done
done
echo "diagnostics in all: $total"
