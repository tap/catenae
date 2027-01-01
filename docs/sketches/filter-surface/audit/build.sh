#!/bin/bash
# Copyright 2026 Timothy Place
#
# build.sh TREE SOURCE [flags]: a host program over a patched copy of the tree and its core, as rows/build.sh
# builds one. B names the directory that holds the copies (README.md says how each is made and built): TREE is
# `tree` (mend.patch and rows.patch) or `roots` (those and scan_roots.patch). The binary is $B/bin/SOURCE-TREE.
: "${B:?set B to the directory of the build copies}"
S=$(cd "$(dirname "$0")" && pwd)
T=$1; P=$2; shift 2
g++ -std=gnu++17 -O2 -ffp-contract=off -Wall -Wextra -I$B/$T/include -I$B/b-$T/catenae/generated/include \
    -I$B/$T/examples -I$B/$T/src -I$S/../rows "$S/$P.cpp" $B/b-$T/catenae/libcatenae.a \
    $B/b-$T/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o -lquadmath "$@" -o $B/bin/$P-$T
