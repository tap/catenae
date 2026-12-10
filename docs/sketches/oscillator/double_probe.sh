#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds double_probe.cpp four ways for the Cortex-M4F and counts the software double routines
# each image links (a name with __aeabi_d, or a conversion to or from double).
#
#   docs/sketches/oscillator/double_probe.sh BUILD_DIR OUT_DIR
#
# BUILD_DIR is a configured build of the sketch, for the library's generated config.h.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
build=$1
out=$2
mkdir -p "$out"
for tone in 0 1; do
    for runtime in 0 1; do
        image="$out/double_probe_${tone}_${runtime}.elf"
        arm-none-eabi-g++ -std=c++17 -O2 -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard \
            -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections \
            -DPROBE_TONE=$tone -DPROBE_RUNTIME=$runtime \
            -I "$root/include" -I "$build/catenae/generated/include" -I "$here" "$here/double_probe.cpp" \
            -nostartfiles -Wl,--gc-sections -Wl,-e,probe_main -o "$image"
        count=$(arm-none-eabi-nm "$image" | grep -c -E '__aeabi_(d|[a-z0-9]+2d$)' || true)
        text=$(arm-none-eabi-size "$image" | awk 'NR == 2 { print $1 }')
        name=$([ "$tone" = 1 ] && echo "tone      " || echo "oscillator")
        how=$([ "$runtime" = 1 ] && echo "made at run time" || echo "a constant      ")
        echo "$name  its design $how  double routines: $count  .text: $text"
    done
done
