#!/bin/sh
# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/second): what the revised stage links on a Cortex-M4F,
# with arm-none-eabi-g++ over a cross build of the library (TREE holds catenae/libcatenae.a and
# catenae/generated/include, as the first sketch's cross tree does).
#
#   1  the stage's object (arm_stage.cpp) at -Os and -O2, the share closed and stepped, step and
#      fade: the symbols it leaves undefined (nm -u), and the division routines among them; and
#      the same for a Cortex-A8, which has no divide instruction, the division routines alone
#      (the library refuses a Cortex-M0, which has no lock-free 32-bit atomic: catenae/compiler.h)
#   2  an image that makes a float design by the own-type designer and runs the stage, and one
#      that makes it by the double designer (arm_designer.cpp), each read by scripts/link_gate.py
#   3  arm_sizes.cpp under qemu-system-arm: the bytes where a pointer is 32 bits, and the
#      designer's refusal of sizes that do not fit
#
#   arm.sh CATENAE_ROOT TREE OUT
set -u
root=$1
tree=$2
out=$3
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out"
m4f="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard"
common="-ffunction-sections -fdata-sections -DNDEBUG -std=c++17 -fno-exceptions -fno-rtti -Wno-psabi"
inc="-I$here -I$tree/catenae/generated/include -I$root/include"
divisions='__aeabi_uidiv|__aeabi_uidivmod|__aeabi_idiv|__aeabi_idivmod|__aeabi_uldivmod|__aeabi_ldivmod|__udivsi3|__divsi3|__udivdi3|__divdi3'

echo "1. The stage's object: what it leaves undefined"
for core in m4f a8; do
    case $core in
    m4f) target=$m4f ;;
    *) target="-mcpu=cortex-a8 -mthumb -mfpu=vfpv3 -mfloat-abi=hard" ;;
    esac
    for opt in -Os -O2; do
        for fade in 0 1; do
            for stepped in 0 1; do
                for spread in 63 64; do
                    obj="$out/stage.$core$opt.fade$fade.stepped$stepped.spread$spread.o"
                    # shellcheck disable=SC2086
                    arm-none-eabi-g++ $target $common $opt $inc -DARM_FADE=$fade -DARM_SPREAD=$spread \
                        -DSKETCH2_SHARE_STEPPED=$stepped -c "$here/arm_stage.cpp" -o "$obj" || exit 1
                    all=$(arm-none-eabi-nm -u "$obj" | awk '{print $2}' | sort | tr '\n' ' ')
                    div=$(arm-none-eabi-nm -u "$obj" | awk '{print $2}' | grep -E "^($divisions)\$" | sort | tr '\n' ' ')
                    share=closed
                    [ $stepped = 1 ] && share=stepped
                    kind=step
                    [ $fade = 1 ] && kind=fade
                    if [ $core = m4f ]; then
                        echo "  cortex-m4f $opt, $kind, spread $spread, share $share: division routines: ${div:-none}"
                        echo "      undefined: $all"
                    else
                        echo "  cortex-a8  $opt, $kind, spread $spread, share $share: division routines: ${div:-none}"
                    fi
                done
            done
        done
    done
done

echo
echo "2. The images: a float design made at run time and the float stage run"
# shellcheck disable=SC2086
arm-none-eabi-g++ $m4f $common -Os -ffp-contract=off $inc -c "$here/partitioned_fir_kernel2.cpp" -o "$out/kernel2.o" || exit 1
# shellcheck disable=SC2086
arm-none-eabi-g++ $m4f $common -Os $inc -c "$root/src/handler/trap.cpp" -o "$out/trap.o" || exit 1
# shellcheck disable=SC2086
arm-none-eabi-gcc $m4f -ffunction-sections -fdata-sections -Os -c "$root/platform/cortexm_startup.c" \
    -o "$out/startup.o" || exit 1
for designer in 0 1; do
    name=own
    [ $designer = 1 ] && name=double
    # shellcheck disable=SC2086
    arm-none-eabi-g++ $m4f $common -Os $inc -DARM_DOUBLE_DESIGNER=$designer -c "$here/arm_designer.cpp" \
        -o "$out/designer_$name.o" || exit 1
    # shellcheck disable=SC2086
    arm-none-eabi-g++ $m4f $common -Os --specs=rdimon.specs -nostartfiles -Wl,--gc-sections \
        -T"$root/platform/mps2_an386.ld" "$out/startup.o" "$out/designer_$name.o" "$out/kernel2.o" "$out/trap.o" "$tree/catenae/libcatenae.a" \
        -o "$out/designer_$name.elf" || exit 1
    echo "  the $name designer's image: $(arm-none-eabi-size "$out/designer_$name.elf" | tail -1 | awk '{print $1}') bytes of text"
    held=$(arm-none-eabi-nm --defined-only "$out/designer_$name.elf" | awk '{print $3}' | grep -E '^__aeabi_' | sort | tr '\n' ' ')
    echo "      the Arm run-time routines it holds: ${held:-none}"
    echo "      scripts/link_gate.py: $(python3 "$root/scripts/link_gate.py" "$out/designer_$name.elf" 2>&1 | tr '\n' ' ')"
    timeout 120 qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel "$out/designer_$name.elf" > /dev/null 2>&1
    echo "      under qemu-system-arm it returned $?"
done

echo
echo "3. Where a pointer is 32 bits (qemu-system-arm, mps2-an386)"
# shellcheck disable=SC2086
arm-none-eabi-g++ $m4f $common -Os $inc -c "$here/arm_sizes.cpp" -o "$out/sizes.o" || exit 1
# shellcheck disable=SC2086
arm-none-eabi-g++ $m4f $common -Os --specs=rdimon.specs -nostartfiles -Wl,--gc-sections \
    -T"$root/platform/mps2_an386.ld" "$out/startup.o" "$out/sizes.o" "$out/kernel2.o" "$out/trap.o" "$tree/catenae/libcatenae.a" -o "$out/sizes.elf" || exit 1
timeout 120 qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel "$out/sizes.elf"
