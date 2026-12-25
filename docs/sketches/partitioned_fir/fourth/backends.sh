#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/fourth): backends4.cpp read by GCC 13 and Clang 18 over
# copies of a build's catenae/config.h that name CMSIS-DSP and vDSP, and by the Cortex-M4F's
# compiler over the build's own. A line a build: `compiles`, or the count of errors and the first.
#
#   backends.sh GENERATED OUT      the directory that holds catenae/config.h; one for the copies
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
flags="-std=c++17 -fsyntax-only -Wall -Wextra -fno-exceptions -fno-rtti -I$here -I$root/include"

line() { # WHAT COMPILER... : reads backends4.cpp and says what came of it
    what=$1
    shift
    found=$("$@" $flags "$here/backends4.cpp" 2>&1 | grep -E 'error:|warning:' |
        sed 's/.*error: //')
    if [ -z "$found" ]; then
        echo "$what: compiles"
    else
        echo "$what: $(printf '%s\n' "$found" | grep -c .) error(s): $(printf '%s\n' "$found" |
            head -1)"
    fi
}

mkdir -p "$2/cmsis/catenae" "$2/vdsp/catenae"
sed '/^#define CATENAE_FFT_F32 /s/OWN/CMSIS/' "$1/catenae/config.h" > "$2/cmsis/catenae/config.h"
sed -E '/^#define CATENAE_FFT_F(32|64) /s/OWN/VDSP/' "$1/catenae/config.h" \
    > "$2/vdsp/catenae/config.h"
for compiler in g++-13 clang++-18; do
    line "$compiler, CMSIS-DSP, float" "$compiler" -DBACKENDS4_CASE=0 -I"$2/cmsis"
    line "$compiler, vDSP, float and double" "$compiler" -DBACKENDS4_CASE=1 -I"$2/vdsp"
    line "$compiler, CMSIS-DSP, no scratch given" "$compiler" -DBACKENDS4_CASE=2 -I"$2/cmsis"
done
line "arm-none-eabi-g++, sizes of 32 bits" arm-none-eabi-g++ -mcpu=cortex-m4 -mthumb \
    -mfpu=fpv4-sp-d16 -mfloat-abi=hard -DBACKENDS4_CASE=3 -I"$1"
