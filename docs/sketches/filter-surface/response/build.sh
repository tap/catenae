#!/bin/bash
# Copyright 2026 Timothy Place
#
# build.sh TREE SOURCE [flags]: a host program over the reader, TREE being before or after (the
# unpatched copy of the tree or the patched one; README.md says how each is made and built).
# The reader's two headers are found in the patched tree, where mend.patch puts them, and for the unpatched
# one in $B/reader, copies of this directory's (README.md).
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-response
S=/tmp/claude-0/s/726186548417/scratchpad/next/w-design/docs/sketches/filter-surface/response
cd $S || exit 1
T=$1; P=$2; shift 2
g++ -std=gnu++17 -O2 -ffp-contract=off -Wall -Wextra -Wconversion -Wdouble-promotion -I$B/$T/include -I$B/reader \
    -I$B/b-$T/catenae/generated/include -I$B/$T/examples $P.cpp \
    $B/b-$T/catenae/libcatenae.a $B/b-$T/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o \
    -lquadmath "$@" -o $B/bin/$P-$T
