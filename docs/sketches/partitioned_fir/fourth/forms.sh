#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/fourth): forms4.cpp and the kernel under the library's
# warning sets as errors, by GCC 13 and Clang 18, at C++17, 20 and 23 and both check levels, a line
# a build; clang-tidy's findings in the sketch by the repository's .clang-tidy; and the largest
# stack frames of the stage's own functions on a Cortex-M4F at -Os.
#
#   forms.sh GENERATED OUT      the directory that holds catenae/config.h; one for what is made
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
plain="-fno-exceptions -fno-rtti -I$here"
library="-isystem $root/include"
mkdir -p "$2/audit/catenae"
sed '/^#define CATENAE_CHECKS /s/BOUNDARY/AUDIT/' "$1/catenae/config.h" \
    > "$2/audit/catenae/config.h"
for compiler in g++-13 clang++-18; do
    set=gcc.txt
    [ $compiler = clang++-18 ] && set=clang.txt
    warnings=$(grep -v '^#' "$root/tools/warnings/$set" | tr '\n' ' ')
    for std in 17 20 23; do
        for config in "$1" "$2/audit"; do
            level=boundary
            [ "$config" = "$1" ] || level=audit
            said=compiles
            for file in forms4 partitioned_fir_kernel4; do
                # shellcheck disable=SC2086
                "$compiler" -std=c++$std -O2 $plain $warnings -Werror $library -isystem "$config" \
                    -c -o "$2/forms.o" "$here/$file.cpp" || said=FAIL
            done
            echo "$compiler, C++$std, $level: $said"
        done
    done
done
for file in forms4 partitioned_fir_kernel4; do
    # shellcheck disable=SC2086
    clang-tidy --quiet --config-file="$root/.clang-tidy" \
        --header-filter='partitioned_fir/fourth/.*' "$here/$file.cpp" -- \
        -std=c++17 $plain $library -isystem "$1" 2> /dev/null > "$2/$file.tidy"
    echo "clang-tidy, $file.cpp: $(grep -c -E 'warning:|error:' "$2/$file.tidy") finding(s)"
    grep -E 'warning:|error:' "$2/$file.tidy"
done
# shellcheck disable=SC2086
arm-none-eabi-g++ -std=c++17 -Os -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard \
    -Wno-psabi -fstack-usage $plain $library -isystem "$1" -c -o "$2/forms.o" "$here/forms4.cpp"
echo "stack frames, M4F, -Os: bytes, function"
grep 'partitioned_fir_sketch4.h' "$2/forms.su" | sort -t'	' -k2 -n -r | head -4 |
    sed -E 's/^[^:]*://; s/sketch4::[a-z]+::fft_own_own_own_own:://g' |
    awk -F'\t' '{print "  " $2 "  " $1}'
