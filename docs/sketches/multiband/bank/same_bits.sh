#!/bin/sh
# Copyright 2026 Timothy Place
#
# Which designs of an analyzer's two lists the held edge changed: the designer as it stands beside the
# designer at a commit from before it (bank/README.md).
#
#   bank/same_bits.sh [COMMIT]      07e11a7 by default, the last commit whose designer refuses an
#                                   edge past Nyquist; run from docs/sketches/multiband
#
# It builds bank/list_bits.cpp twice, over this tree and over the commit's own, with the settings
# ./build.sh takes, and writes bank/out/same_bits.txt: every design whose fingerprint differs, and
# how many do not; then three sharp bands, centred past the held edge, as each answers them.
set -eu

here=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$here/../../.." && pwd)
commit=${1:-07e11a7}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

TESTS=0 "$here/build.sh" bank >"$work/build.log" 2>&1 || {
    cat "$work/build.log" >&2
    exit 1
}
tree=$("$here/build.sh" -t)
git -C "$root" archive "$commit" docs/sketches/multiband | tar -x -C "$work"
for which in before now; do
    [ "$which" = now ] && from=$here || from=$work/docs/sketches/multiband
    "${CXX:-g++}" -std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic \
        -I"$from/include" -I"$tree/catenae/generated/include" -I"$root/include" "$here/bank/list_bits.cpp" \
        "$from"/src/*.cpp "$from/bank/filter_bank_design.cpp" "$tree/catenae/libcatenae.a" \
        "$root"/src/handler/*.cpp -o "$work/$which"
    "$work/$which" >"$work/$which.txt"
    "$work/$which" sharp >"$work/$which-sharp.txt"
done
{
    echo "The designs of an analyzer's two lists, at $commit and as they stand (bank/same_bits.sh)."
    echo "$(grep -Fxc -f "$work/before.txt" "$work/now.txt") of $(wc -l <"$work/now.txt" | tr -d ' ') are the same bits. The others:"
    diff "$work/before.txt" "$work/now.txt" | grep '^[<>]' | sed 's/^</before:/; s/^>/now:   /' || true
    echo "Bands whose centre is past 0.49 of the rate and whose edges are both under the format's highest frequency:"
    sed 's/^/before: /' "$work/before-sharp.txt"
    sed 's/^/now:    /' "$work/now-sharp.txt"
} >"$here/bank/out/same_bits.txt"
cat "$here/bank/out/same_bits.txt"
