#!/bin/sh
# Copyright 2026 Timothy Place
# same_bits.sh UNPATCHED_TREE PATCHED_TREE OUT_DIR: today's designs keep their bits. Builds same_bits.cpp over
# each tree (every bit of today's Butterworth designs of even orders 2 to 16 in five formats, and of the svf's
# designs of 1, 2 and 4 sections, with the controlled design's numbers, over a grid of corners), runs both and
# compares the two outputs byte for byte. Prints the program's own count of designs made and refused over each
# tree, the comparison, each output's line count, its lines of designs made and of refusals, and its SHA-256. The two outputs (770 kB each) are left in OUT_DIR.
#   ./same_bits.sh /path/to/worktree /path/to/patched OUT > same_bits.txt
here=$(cd "$(dirname "$0")" && pwd)
"$here/build.sh" "$1" "$3/same.old" "$here/same_bits.cpp" >/dev/null 2>&1 || { echo "the unpatched build failed"; exit 1; }
"$here/build.sh" "$2" "$3/same.new" "$here/same_bits.cpp" >/dev/null 2>&1 || { echo "the patched build failed"; exit 1; }
echo "the unpatched tree: $("$3/same.old" 2>&1 > "$3/same.old.txt")"
echo "the patched tree:   $("$3/same.new" 2>&1 > "$3/same.new.txt")"
if cmp -s "$3/same.old.txt" "$3/same.new.txt"; then
    echo "the two outputs are the same bytes"
else
    echo "the two outputs DIFFER: $(cmp "$3/same.old.txt" "$3/same.new.txt" 2>&1)"
fi
for which in old new; do
    f="$3/same.$which.txt"
    echo "same.$which.txt: $(wc -l < "$f") lines, $(grep -vc refused "$f") lines of bits and $(grep -c refused "$f") lines of refusals, sha256 $(sha256sum < "$f" | cut -c1-64)"
done
