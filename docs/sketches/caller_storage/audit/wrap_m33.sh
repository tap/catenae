#!/bin/sh
# Throwaway (docs/sketches/caller_storage/audit): builds lead_stage.cpp for the M33 and runs its
# section `wrap` under qemu-arm, semihosted. $1 is the sketch's M33 build (its README), for the
# generated config.h, $2 the image, and $3 another source to build instead (the sketch's
# wrap_check.cpp, over the revised stage); run from the repository's root.
#
# Copyright 2026 Timothy Place
set -eu
build=$1
out=${2:-/tmp/lead_stage_m33.elf}
src=${3:-docs/sketches/caller_storage/audit/lead_stage.cpp}
arm-none-eabi-g++ -std=c++17 -O2 -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 \
    -ffp-contract=off -fno-exceptions -fno-rtti --specs=rdimon.specs \
    -I docs/sketches/caller_storage -I include -I "$build/catenae/generated/include" \
    "$src" -o "$out"
qemu-arm -cpu cortex-m33 "$out" wrap
