#!/bin/bash
# Copyright 2026 Timothy Place
#
# The analysis chain's instructions, a frame of its input at the full rate and in its worst call of 48
# frames, on the Cortex-M4F, M33 and M55 under QEMU with the repository's counting plugin:
#   bash count.sh BUILD PLUGIN.so [KEY ...]
# BUILD holds a generated catenae/config.h under generated/include (run.sh makes one). The workloads are
# built whole from the library's sources at -O3 and at -Os, contraction off, by arm-none-eabi-g++.
set -e
here="$(cd "$(dirname "$0")" && pwd)"
root="${CATENAE_ROOT:-$(cd "$here/../../.." && pwd)}"
build="$1"
plugin="$2"
shift 2
work="$build/count"
mkdir -p "$work"
printf '%-4s %-3s %-34s %9s %10s %9s  %s\n' key opt workload "a frame" "worst call" bytes "period x1000"
for key in ${@:-m4f m33 m55}; do
    case $key in
        m4f) cpu="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard" machine=mps2-an386 script=mps2_an386.ld ;;
        m33) cpu="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard" machine=mps2-an505 script=mps2_an505.ld ;;
        m55) cpu="-mcpu=cortex-m55 -mthumb -mfloat-abi=hard" machine=mps3-an547 script=mps3_an547.ld ;;
    esac
    flags="$cpu -std=c++17 -DNDEBUG -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -ffp-contract=off -Wno-psabi
           -I$root/include -I$build/generated/include -I$root/tools/probe -I$here"
    for opt in -O3 -Os; do
        arm-none-eabi-gcc $cpu $opt -c "$root/platform/cortexm_startup.c" -o "$work/start.o"
        link="$root/src/biquad_design.cpp $root/src/handler/trap.cpp $work/start.o --specs=rdimon.specs -nostartfiles
              -Wl,--gc-sections -T$root/platform/$script"
        while read -r name defines; do
            arm-none-eabi-g++ $flags $opt $defines "$here/yin_main.cpp" $link -o "$work/image" 2> "$work/errors" \
                || { cat "$work/errors"; exit 1; }
            said=$(timeout 300 qemu-system-arm -M $machine -nographic -semihosting -d plugin -plugin "$plugin" \
                   -kernel "$work/image" 2>&1 < /dev/null)
            sed -n 's/.*CATENAE_CALL_MAX \([0-9]*\) .*calls=\([0-9]*\) total=\([0-9]*\).*/\1 \2 \3/p' <<< "$said" |
                awk -v k=$key -v o=$opt -v n="$name" -v b="$(grep -oP 'memory=\K[0-9]+' <<< "$said")" \
                    -v p="$(grep -oP 'period=\K-?[0-9]+' <<< "$said")" \
                    '{ printf "%-4s %-3s %-34s %9.1f %10d %9d  %s\n", k, o, n, $3 / ($2 * 48), $1, b, p }'
        done << 'ROWS'
by_4_noise_none_found -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=0
by_4_saw_220_Hz -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=220
by_4_saw_41_Hz -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=41
by_4_no_detector -DYIN_FACTOR=4 -DYIN_PART=1 -DYIN_HERTZ=0
by_2_noise_none_found -DYIN_FACTOR=2 -DYIN_PART=0 -DYIN_HERTZ=0
by_16_noise_none_found -DYIN_FACTOR=16 -DYIN_PART=0 -DYIN_HERTZ=0
by_2_noise_again -DYIN_FACTOR=2 -DYIN_PART=0 -DYIN_HERTZ=0 -DYIN_AGAIN=299
by_4_noise_again -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=0 -DYIN_AGAIN=299
by_16_noise_again -DYIN_FACTOR=16 -DYIN_PART=0 -DYIN_HERTZ=0 -DYIN_AGAIN=299
by_4_219_64_256_noise -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=0 -DYIN_SMALL=1
by_4_219_64_256_noise_again -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=0 -DYIN_SMALL=1 -DYIN_AGAIN=218
by_4_noise_depth_by_sinc -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=0 -DYIN_SINC_DEPTH=1
by_4_noise_again_depth_by_sinc -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=0 -DYIN_AGAIN=299 -DYIN_SINC_DEPTH=1
by_4_saw_41_Hz_depth_by_sinc -DYIN_FACTOR=4 -DYIN_PART=0 -DYIN_HERTZ=41 -DYIN_SINC_DEPTH=1
ROWS
    done
    [ $key = m55 ] && continue # its unit has double: no routine would be missed
    arm-none-eabi-g++ $flags -Os -DYIN_FACTOR=4 -DYIN_PART=2 -DYIN_HERTZ=0 "$here/yin_main.cpp" "$root/src/handler/trap.cpp" \
        --specs=nosys.specs -Wl,--gc-sections -o "$work/designed" > "$work/errors" 2>&1 || { cat "$work/errors"; exit 1; }
    echo "$key: a detector designed at run time: $(arm-none-eabi-nm "$work/designed" | grep -cE '__aeabi_d|__aeabi_[a-z0-9]*2d|(add|sub|mul|div)df3' || true) routines of software double"
done
