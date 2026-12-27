#!/bin/sh
# Copyright 2026 Timothy Place
#
# The bank's rows at MinSizeRel, a section's frame and a ramp's word always inlined, as the header has
# them, and left to the compiler.
#
#   bank/small.sh KEY...      run from docs/sketches/multiband; host, m4-softfp, m4f, m33 or m55
#
# It counts the rows of the bank's two forms (count.sh's instrument) in two trees of the build the
# boards take, -Os: this sketch's, and a copy's in which include/sketch/filter_bank.h asks for nothing to be
# inlined. It writes bank/out/small.txt from every key named (bank/small.py). PLUGIN, SKETCH_BUILD, CXX,
# GTEST_SOURCE and JOBS are count.sh's.
set -eu

[ $# -gt 0 ] || {
    echo "usage: bank/small.sh KEY..." >&2
    exit 2
}
here=$(cd "$(dirname "$0")/.." && pwd)
root=${CATENAE_ROOT:-$(cd "$here/../../.." && pwd)}
export CATENAE_ROOT="$root" TYPE=MinSizeRel LEVEL=boundary TESTS=0
build=${SKETCH_BUILD:-${TMPDIR:-/tmp}/catenae-sketch-multiband}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# The copy stands where its trees do, so a second run finds the source those trees were made from.
copy=$build/not-inlined/sketch
rm -rf "$copy"
mkdir -p "$copy"
cp -r "$here/build.sh" "$here/CMakeLists.txt" "$here/include" "$here/src" "$here/seam" "$here/bank" "$copy"
header=$copy/include/sketch/filter_bank.h
sed -i 's/CATENAE_ALWAYS_INLINE //' "$header"
for key in "$@"; do
    plugin=
    [ "$key" = host ] || plugin="--plugin ${PLUGIN:?PLUGIN names the counting plugin}"
    for which in inlined left; do
        from=$here
        trees=$build
        [ "$which" = inlined ] || {
            from=$copy
            trees=$build/not-inlined
        }
        KEY=$key "$from/build.sh" -B "$trees" bank >"$work/build.log" 2>&1 || {
            cat "$work/build.log" >&2
            exit 1
        }
        tree=$(KEY=$key "$from/build.sh" -B "$trees" -t)
        # shellcheck disable=SC2086
        python3 -B "$root/scripts/icount.py" --key "$key" --build-dir "$tree/icount/bank" --prefix sketch_icount_ \
            --report-only --record "$work/$which-$key.json" $plugin >/dev/null
    done
done
python3 -B "$here/bank/small.py" "$work" "$@" | tee "$here/bank/out/small.txt"
