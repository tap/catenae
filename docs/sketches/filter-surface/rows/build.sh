#!/bin/bash
# Copyright 2026 Timothy Place
#
# build.sh SOURCE [flags]: a host program over the patched copy of the tree (README.md says how the copy is
# made and its core built). The binary is $B/bin/SOURCE, or $B/bin/$OUT where OUT is set.
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-rows
S=/tmp/claude-0/s/726186548417/scratchpad/next/w-design/docs/sketches/filter-surface/rows
cd $S || exit 1
P=$1; shift
g++ -std=gnu++17 -O2 -ffp-contract=off -Wall -Wextra -Wconversion -Wdouble-promotion -I$B/tree/include \
    -I$B/b-tree/catenae/generated/include -I$B/tree/examples -I$B/tree/src -I$B/gen $P.cpp \
    $B/b-tree/catenae/libcatenae.a $B/b-tree/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o \
    "$@" -o $B/bin/${OUT:-$P}
