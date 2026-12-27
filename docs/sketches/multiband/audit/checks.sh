#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds the audit's programs over the sketch as it was audited, ../as_audited, and runs them, about a minute
# and a half (README.md).
#
#   ./checks.sh        writes out/moves.txt, rest.txt, bank.txt, floor.txt, holder.txt, refused.txt,
#                      counts.txt and, where arm-none-eabi-g++ is on PATH, stack.txt
#
#   AUDIT_BUILD    where the tree goes, ${TMPDIR:-/tmp}/catenae-audit-multiband by default
#   CATENAE_ROOT   the catenae checkout whose library they are built over, this one by default
#   JOBS           2 by default
#
# Every program is compiled by g++, which runs, and by clang++-18, -Wall -Wextra -Wpedantic as errors.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
sketch=$(cd "$here/../as_audited" && pwd)
root=${CATENAE_ROOT:-$(cd "$here/../../../.." && pwd)}
work=${AUDIT_BUILD:-${TMPDIR:-/tmp}/catenae-audit-multiband}
out=$here/out
mkdir -p "$work/objects" "$out"

# The library's generated config.h, and the sources the programs link.
cmake -S "$root" -B "$work/config" -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF >"$work/config.log" 2>&1
generated=$work/config/generated/include
flags="-std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti"
paths="-isystem $sketch/include -isystem $sketch -isystem $root/include -isystem $root/tests/fixtures -isystem $generated"
sources="$sketch/crossover/crossover_design.cpp $sketch/bank/filter_bank_design.cpp $sketch/src/nodes.cpp
    $root/src/svf_design.cpp $(ls "$root"/src/handler/*.cpp)"
strict="-Wall -Wextra -Wpedantic -Werror"

for source in $sources; do
    echo "g++ $flags $paths -c $source -o $work/objects/$(basename "$source" .cpp).o"
done | xargs -P "${JOBS:-2}" -I{} sh -c '{}'

# The sketch's meter with its floor moved from the end of every piece of a call to the hop.
mkdir -p "$work/hop/sketch"
python3 -B - "$sketch/include/sketch/band_meter.h" "$work/hop/sketch/band_meter.h" <<'EOF'
import pathlib, sys
text = pathlib.Path(sys.argv[1]).read_text()
for old, new in (("= m < std::numeric_limits<S>::min() ? S{} : m;", "= m;"),
                 ("                    take(st);\n", "                    for (S& level : st.level) {\n"
                  "                        level = level < std::numeric_limits<S>::min() ? S{} : level;\n"
                  "                    }\n                    take(st);\n")):
    assert text.count(old) == 1, old
    text = text.replace(old, new)
pathlib.Path(sys.argv[2]).write_text(text)
EOF

# build PROGRAM [NAME FLAG...]: by both compilers, linked by the first.
build() {
    source=$here/$1.cpp
    name=${2:-$1}
    shift
    [ $# -eq 0 ] || shift
    # shellcheck disable=SC2086
    clang++-18 $flags $strict "$@" $paths -fsyntax-only "$source"
    # shellcheck disable=SC2086
    g++ $flags $strict "$@" $paths "$source" "$work"/objects/*.o -o "$work/$name"
}
build moves
build rest
build bank
build holder
build floor
build floor floor_at_the_hop -isystem "$work/hop"

for program in moves rest bank holder; do
    "$work/$program" >"$out/$program.txt"
done
{
    echo "The level raised to nothing at the end of every piece of a call, as the sketch has it:"
    "$work/floor"
    echo "Raised at the hop alone:"
    "$work/floor_at_the_hop"
} >"$out/floor.txt"

# The errors a refused band prints, by compiler.
{
    echo "What multiband_of() prints of a band it refuses: how many errors, and g++'s first"
    number=0
    for fault in "a latency of a half frame" "a band that bursts" "another ratio" "planar channels" "another format"; do
        number=$((number + 1))
        for compiler in g++ clang++-18; do
            # shellcheck disable=SC2086
            if $compiler $flags $paths -DAUDIT_CASE=$number -fsyntax-only "$here/refused.cpp" >"$work/$compiler.log" 2>&1; then
                echo "checks.sh: $fault compiled" >&2
                exit 1
            fi
        done
        printf '  %-26s g++ %s, clang++ %s: %s\n' "$fault" "$(grep -c ' error: ' "$work/g++.log")" \
            "$(grep -c ' error: ' "$work/clang++-18.log")" \
            "$(grep -m 1 ' error: ' "$work/g++.log" | sed 's/.*assertion failed: //')"
    done
} >"$out/refused.txt"

python3 -B "$here/counts.py" >"$out/counts.txt"

# The stack of each designer's largest frame, on the M4F at -Os.
if command -v arm-none-eabi-g++ >/dev/null; then
    {
        echo "The largest stack frame of one function in each designer's source, bytes, arm-none-eabi-g++ -Os, the M4F"
        for source in "$sketch/crossover/crossover_design.cpp" "$sketch/bank/filter_bank_design.cpp" "$root/src/svf_design.cpp"; do
            name=$(basename "$source" .cpp)
            # shellcheck disable=SC2086
            arm-none-eabi-g++ -std=c++17 -Os -mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -ffp-contract=off \
                -fno-exceptions -fno-rtti -Wno-psabi $paths -fstack-usage -c "$source" -o "$work/$name.arm.o"
            printf '  %-20s' "$name"
            for type in float double; do
                printf ' %s %s' "$type" "$(grep "R = $type" "$work/$name.arm.su" | cut -f2 | sort -n | tail -1)"
            done
            echo
        done
    } >"$out/stack.txt"
fi
echo "checks.sh: $(ls "$out" | wc -l) files in $out"
