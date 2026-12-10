#!/bin/sh
# Copyright 2026 Timothy Place
#
# Builds double_probe.cpp four ways for the Cortex-M4F and counts the software double routines
# each image links (a name with __aeabi_d, or a conversion to or from double), the bodies those
# names enter and the bytes of libgcc's double arithmetic in the image.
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
        # A name is an entry. Several entries are one body (add, sub and rsub; l2d and ul2d), so the
        # bodies are the entries' ranges merged where they overlap, and the bytes are of every routine
        # of libgcc's double arithmetic the image links, each byte counted once.
        counted=$(arm-none-eabi-nm -S "$image" | python3 -c '
import re, sys
entry = re.compile(r"__aeabi_(d|[a-z0-9]+2d$)")
routine = re.compile(r"__aeabi_(d|cd|[a-z0-9]+2d$)|__(add|sub|mul|div)df3$|__(float|floatun|fix|fixuns)[a-z]*d[fi]$|__extendsfdf2$|__truncdfsf2$|__(eq|ne|lt|le|gt|ge|cmp|unord)df2$")
rows = [line.split() for line in sys.stdin]
names = sum(1 for f in rows if entry.match(f[-1]))
def merged(pattern):
    spans = sorted((int(f[0], 16), int(f[0], 16) + int(f[1], 16)) for f in rows if len(f) == 4 and pattern.match(f[3]))
    out = []
    for lo, hi in spans:
        if out and lo < out[-1][1]:
            out[-1][1] = max(out[-1][1], hi)
        else:
            out.append([lo, hi])
    return out
print(names, len(merged(entry)), sum(hi - lo for lo, hi in merged(routine)))')
        count=${counted%% *}
        bytes=${counted##* }
        bodies=${counted#* }
        bodies=${bodies% *}
        text=$(arm-none-eabi-size "$image" | awk 'NR == 2 { print $1 }')
        name=$([ "$tone" = 1 ] && echo "tone      " || echo "oscillator")
        how=$([ "$runtime" = 1 ] && echo "made at run time" || echo "a constant      ")
        echo "$name  its design $how  double routines: $count names, $bodies bodies, $bytes bytes  .text: $text"
    done
done
