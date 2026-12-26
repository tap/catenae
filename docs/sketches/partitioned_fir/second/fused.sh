#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/second): which functions of the counted images hold a
# fused multiply-add, read from the objects. The stage's kernel and the library's core are built
# with contraction off; pfir2_main.cpp, and with it every template of the stage's header, is built
# at the compiler's default, which for GCC in C++ is to fuse. An image's checksum is one on every
# key only if no fused instruction is in the stage's own arithmetic.
#
#   sh fused.sh TREE [REGEX]
#
# TREE is a cross tree of the workloads (CMakeLists.txt), REGEX chooses them by name (all of them
# unless given). Prints, for each image, each function that holds VFMA, VFMS, VFNMA or VFNMS (the
# scalar and the MVE forms have these names) or MVE's VCMLA or VCMUL, with the count; then how many
# images hold one in each function. Reads only: nothing is run.
set -eu
tree=$1
only=${2:-.}
prefix=catenae_icount_callmax_
lines=$(for image in "$tree"/${prefix}*; do
    name=${image##*/$prefix}
    echo "$name" | grep -Eq "$only" || continue
    arm-none-eabi-objdump -d -C "$image" | awk -v name="$name" '
        /^[0-9a-f]+ <.*>:$/ { fn = $2; sub(/:$/, "", fn) }
        /\tvfn?m[as][ .]|\tvcmla|\tvcmul/ { held[fn]++ }
        END {
            line = ""
            for (f in held) line = line " " f " " held[f]
            print name ":" (line == "" ? " none" : line)
        }'
done)
printf '%s\n' "$lines"
printf '%s\n' "$lines" | awk '
    { for (i = 2; i + 1 <= NF; i += 2) images[$i]++; total++ }
    END {
        printf "of %d images, a fused instruction is held in:", total
        any = 0
        for (f in images) { printf " %s (%d images)", f, images[f]; any = 1 }
        if (!any) printf " no function"
        print ""
    }'
