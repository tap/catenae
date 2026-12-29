#!/bin/sh
# Copyright 2026 Timothy Place
#
# Makes a copy of catenae's tree that catenae's own bench builds the sketch's workloads in, so that
# they are counted as the ratchet's are (README.md).
#
#   ./apply.sh COPY
#
# COPY, a directory outside this repository, is made from this checkout's HEAD if it is not there. The
# sketch's headers, its compiled designers and the files of this directory go in COPY/bench/sketch, and
# one line, add_subdirectory(sketch), at the end of COPY/bench/CMakeLists.txt. Nothing else of the copy
# is changed. The sketch's headers go there four times: as they stand, and with the patches of patches/patched,
# patches/channel and patches/left applied, in include_patched, include_channel and include_left, which the rows
# and images of those names are built over. Run again it brings the copy's sketch up to date. catedyn's compressor comes from
# CATEDYN_ROOT (../catedyn beside this repository by default); without it the rows that hold a
# compressor are left out, and it says so.
set -eu

[ $# -eq 1 ] || {
    echo "usage: ./apply.sh COPY" >&2
    exit 2
}
here=$(cd "$(dirname "$0")" && pwd)
part=$(dirname "$here")
root=$(cd "$part/../../.." && pwd)
catedyn=${CATEDYN_ROOT:-$root/../catedyn}

if [ ! -e "$1/bench/CMakeLists.txt" ]; then
    mkdir -p "$1"
    git -C "$root" archive HEAD | tar -x -C "$1"
fi
copy=$(cd "$1" && pwd)
to=$copy/bench/sketch
mkdir -p "$to/include" "$to/src" "$to/catedyn"
cp -r -p "$part/include/sketch" "$to/include/"
for of in patched channel left; do
    rm -rf "$to/new"
    mkdir -p "$to/new/include" "$to/include_$of/sketch"
    cp -r "$part/include/sketch" "$to/new/include/"
    for change in "$here/patches/$of"/*.patch; do
        patch -s -p1 -d "$to/new" <"$change"
    done
    # Only what changed is copied, so that a second run rebuilds no more than it must.
    for header in "$to"/new/include/sketch/*.h; do
        cmp -s "$header" "$to/include_$of/sketch/${header##*/}" || cp "$header" "$to/include_$of/sketch/"
    done
    rm -rf "$to/new"
done
cp -p "$part/src/nodes.cpp" "$part/crossover/crossover_design.cpp" "$part/bank/filter_bank_design.cpp" "$to/src/"
cp -p "$here"/*.cpp "$here"/*.h "$here/CMakeLists.txt" "$to/"
cp -p "$here/probes.toml" "$to/workshop.toml" # what scripts/ceilings.py reads of a tree
if [ -e "$catedyn/include/catedyn/compressor.h" ]; then
    cp -r -p "$catedyn/include" "$catedyn/src" "$to/catedyn/"
    mkdir -p "$to/catedyn/examples"
    cp -p "$catedyn/examples/dynamics_tables.h" "$to/catedyn/examples/"
else
    echo "apply.sh: no catedyn at $catedyn: the rows that hold its compressor are left out" >&2
fi
line='add_subdirectory(sketch)'
grep -qxF "$line" "$copy/bench/CMakeLists.txt" || printf '%s\n' "$line" >>"$copy/bench/CMakeLists.txt"
echo "$copy"
