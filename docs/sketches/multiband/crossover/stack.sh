#!/bin/sh
# Copyright 2026 Timothy Place
#
# The stack a crossover's designer takes on an M4F, by shape. GCC keeps `from_spec()` out of line at -Os,
# and a source here calls it for each shape. Its own frame (-fstack-usage) holds the longest band's path
# of sections and the design it makes; beside it is the whole call's, that frame and the deepest chain of
# frames under it, followed through GCC's call graph (-fcallgraph-info=su). What neither holds is the C
# library's maths, which is compiled elsewhere: the functions called there are named at the end. The
# script fails where a shape has no frame of from_spec()'s own.
#
#   crossover/stack.sh              run from docs/sketches/multiband; writes crossover/out/stack.txt
#
#   SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as build.sh reads them
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$sketch/../../.." && pwd)}
CXX=g++ TESTS=0 "$sketch/build.sh" crossover >/dev/null
tree=$(CXX=g++ "$sketch/build.sh" -t)
work=$tree/stack
rm -rf "$work"
mkdir -p "$work" "$here/out"
flags="-std=c++17 -Os -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16 -fno-exceptions -fno-rtti
       -ffp-contract=off -ffunction-sections -fstack-usage -fcallgraph-info=su -I$tree/catenae/generated/include -I$root/include
       -I$sketch/include"
shapes="2,4 4,4 8,4 10,4 10,8 13,8 16,8 14,16"
{
    echo '#include "sketch/crossover.h"'
    for shape in $shapes; do
        b=$(echo "$shape" | cut -d, -f1)
        o=$(echo "$shape" | cut -d, -f2)
        echo "extern char path_${b}_${o}[];"
        echo "char        path_${b}_${o}[sketch::crossover_path_sections($b, $o)];"
        for s in float double; do
            # A shape whose design is past 512 bytes in double does not compile there.
            [ $s = float ] || [ $((b * o)) -le 80 ] || continue
            echo "bool made_${s}_${b}_${o}(const sketch::crossover_spec<$s, $b>& spec, sketch::crossover_design<$s, $b, $o>& to) {"
            echo "    const auto design = sketch::crossover_design<$s, $b, $o>::from_spec(spec);"
            echo "    if (design) { to = *design; }"
            echo "    return design.has_value();"
            echo "}"
        done
    done
} >"$work/shapes.cpp"
# shellcheck disable=SC2086
(cd "$work" && arm-none-eabi-g++ $flags -c shapes.cpp -o shapes.o && arm-none-eabi-g++ $flags -c "$here/crossover_design.cpp" -o design.o &&
    arm-none-eabi-g++ $flags -c "$sketch/src/nodes.cpp" -o nodes.o)
arm-none-eabi-nm -S --defined-only "$work/shapes.o" >"$work/sections.txt"
python3 -B "$here/stack.py" "$(arm-none-eabi-g++ --version | head -1)" "$work/sections.txt" \
    "$work/shapes.ci" "$work/design.ci" "$work/nodes.ci" >"$work/stack.txt"
cat "$work/stack.txt"
mv "$work/stack.txt" "$here/out/stack.txt"
