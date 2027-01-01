#!/bin/bash
# Copyright 2026 Timothy Place
# build.sh TREE OUT SOURCE [flags...]: a program over TREE's headers and its two designers, by the library's flags
# (C++17, no exceptions, no RTTI, contraction off); the sketch's cfg/ stands for the build's generated config.h.
# CXX names another compiler, CONTRACT another contraction for the PROGRAM alone (the designers keep it off;
# CONTRACT= gives the compiler its own default).
T=$(cd "$1" && pwd); O=$2; S=$3; shift 3; H=$(cd "$(dirname "$0")" && pwd)
CXX=${CXX:-g++}; C=${CONTRACT--ffp-contract=off}
F="-std=c++17 -O2 -fno-exceptions -fno-rtti -I$H/cfg -I$T/include -I$T/src -I$H"
set -e
mkdir -p "$(dirname "$O")"
for u in svf_design biquad_design; do $CXX $F -ffp-contract=off -c "$T/src/$u.cpp" -o "$O.$u.o"; done
$CXX $F -ffp-contract=off -c "$T/src/handler/"*.cpp -o "$O.handler.o"
$CXX $F $C "$@" "$S" "$O.svf_design.o" "$O.biquad_design.o" "$O.handler.o" -o "$O"
rm -f "$O.svf_design.o" "$O.biquad_design.o" "$O.handler.o"
