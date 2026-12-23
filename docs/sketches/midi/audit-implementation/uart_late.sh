#!/bin/sh
# Copyright 2026 Timothy Place
#
# The lead's check of what catenae_midi_uart can tell, for the audit of the MIDI implementation
# (docs/audits/2026-12-22-midi-implementation.md). Throwaway evidence: not library code.
#
# The image is built twice for the Cortex-M4F, from the tree's own tests/bare_metal/uart.cpp with
# the build's own flags: over the library, and over a copy of play.h in which every packet falls
# due ten buffers after its frame (640 frames added to its stamp). Each is run three times as
# CTest runs it. The image prints "ok" for both.
#
# This is the script as audited: it builds the tests/bare_metal/uart.cpp of the tree at 4d50f86e.
# Since the corrections that source is a GoogleTest test, linked with tests/bare_metal_main.cpp and
# GoogleTest, neither of which the lines below name, so it is not run over the corrected tree.
#
#   cmake -S . -B build-midi-m4f -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-m4-mps2.cmake \
#         -DCATENAE_M4_FPU=ON -DCMAKE_BUILD_TYPE=MinSizeRel
#   cmake --build build-midi-m4f --target catenae_midi_uart
#   sh docs/sketches/midi/audit-implementation/uart_late.sh
set -eu
root=$(cd "$(dirname "$0")/../../../.." && pwd)
build=$root/build-midi-m4f
work=$build/audit-implementation
mkdir -p "$work/late/catenae"
sed 's/front->stamp + latency - first/front->stamp + latency + 640u - first/' "$root/include/catenae/play.h" \
    > "$work/late/catenae/play.h"
cmp -s "$root/include/catenae/play.h" "$work/late/catenae/play.h" && { echo "play.h was not changed"; exit 1; }
cpu="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard -ffunction-sections -fdata-sections -Os -DNDEBUG"
for which in library late; do
    first=""
    [ "$which" = late ] && first="-I$work/late"
    # shellcheck disable=SC2086
    arm-none-eabi-g++ $cpu -std=c++17 -fno-exceptions -fno-rtti -ffp-contract=off -Wno-psabi $first \
        -I"$build/tests/midi_stream" -I"$root/examples" -I"$root/tests/support" -I"$build/generated/include" \
        -I"$root/include" -c "$root/tests/bare_metal/uart.cpp" -o "$work/uart_$which.o"
    # shellcheck disable=SC2086
    arm-none-eabi-g++ $cpu --specs=rdimon.specs -nostartfiles -Wl,--gc-sections -T"$root/platform/mps2_an386.ld" \
        -x c "$root/platform/cortexm_startup.c" -x none "$work/uart_$which.o" \
        "$build/tests/CMakeFiles/catenae_midi_uart.dir/support/catenae_test/floating_point.cpp.obj" \
        "$build/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.obj" -o "$work/uart_$which" \
        "$build/libcatenae.a"
    for run in 1 2 3; do
        printf '%s, run %s: ' "$which" "$run"
        timeout 300 qemu-system-arm -M mps2-an386 -display none -monitor none -semihosting \
            -chardev "file,id=midi,path=$work/serial,input-path=$build/tests/midi_stream/midi_stream.bin" \
            -serial chardev:midi -kernel "$work/uart_$which" | grep "catenae_midi_uart" || echo "(no summary)"
    done
done
