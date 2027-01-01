#!/bin/bash
# Copyright 2026 Timothy Place
#
# cost.sh KEY (m4f or m33): the instructions of one point, the worst of 41 bracketed calls, counted by QEMU's
# plugin at -O3 and at -Os; the text the point adds to a program that prints nothing, at -Os; and the routines
# of software floating point and of the maths library that such a program links. The core is the unpatched
# tree's, built for the key (README.md); the reader's headers are $B/reader's, copies of this directory's.
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-response
S=/tmp/claude-0/s/726186548417/scratchpad/next/w-design/docs/sketches/filter-surface/response
W=$B/before
P=/tmp/claude-0/s/726186548417/scratchpad/cq3/bench/plug/libinsncount.so
cd $S || exit 1
case $1 in
m4f) A="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard"; L=mps2_an386; M=mps2-an386;;
m33) A="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard"; L=mps2_an505; M=mps2-an505;;
*) exit 1;;
esac
KEY=$1; BASE=; O=$B/cost-$KEY; mkdir -p $O
F="-std=c++17 -DNDEBUG -ffp-contract=off -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -I$W/include -I$B/reader -I$B/b-$KEY-before/generated/include -I$W/tools/probe"
T="$B/b-$KEY-before/libcatenae.a $B/b-$KEY-before/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.obj --specs=rdimon.specs -nostartfiles -Wl,--gc-sections -T$W/platform/$L.ld -x c $W/platform/cortexm_startup.c -x none"
printf "%-38s %8s %8s %8s  %s\n" "$KEY" "O3 insn" "Os insn" "Os text" "software floating point, libm"
row() { # name, defines
  local n=$1; shift; local c=()
  for o in O3 Os; do
    arm-none-eabi-g++ $A -$o $F "$@" cost.cpp $T -o $O/cost-$o.elf 2> $O/cost.err || { head -5 $O/cost.err; return; }
    c+=($(timeout 120 qemu-system-arm -M $M -nographic -semihosting -d plugin -plugin $P -kernel $O/cost-$o.elf 2>&1 | sed -nE "s/^CATENAE_CALL_MAX ([0-9]+) .*/\1/p"))
  done
  arm-none-eabi-g++ $A -Os -DQUIET $F "$@" cost.cpp $T -o $O/quiet.elf 2>/dev/null
  local size=$(arm-none-eabi-size $O/quiet.elf | awk 'NR==2{print $1}')
  local syms=$(arm-none-eabi-nm $O/quiet.elf | awk '{print $NF}' | grep -E "^(__aeabi_[df]|__aeabi_l2[df]|__ieee754|__kernel|sinf?$|cosf?$|tanf?$|sqrtf?$)" | sort | tr '\n' ' ')
  if [ -z "$BASE" ]; then BASE=$size; fi
  printf "%-38s %8s %8s %8s  %s\n" "$n" "${c[0]}" "${c[1]}" "$((size-BASE))" "$syms"
}
row "bracket alone" -DCASE=0
row "the point alone, float" -DCASE=10
row "biquad float, response" -DCASE=1
row "biquad float, response, plain sums" -DCASE=1 -DSKETCH_RESPONSE_PLAIN_SUMS
row "biquad float, delay" -DCASE=3
row "biquad float, delay, plain sums" -DCASE=3 -DSKETCH_RESPONSE_PLAIN_SUMS
row "svf float, response" -DCASE=2
row "svf float, response, plain sums" -DCASE=2 -DSKETCH_RESPONSE_PLAIN_SUMS
row "svf float, delay" -DCASE=4
row "biquad q31 read in float, response" -DCASE=1 -DFORMAT=q31
row "svf q31 read in float, response" -DCASE=2 -DFORMAT=q31
row "svf q31 read in float, delay" -DCASE=4 -DFORMAT=q31
row "gain float" -DCASE=9
row "fir float, 63 taps, response" -DCASE=5
row "fir float, 63 taps, delay" -DCASE=6
row "fft_fir float, hop 64, response" -DCASE=7
row "fft_fir float, hop 512, response" -DCASE=8
row "biquad double, response" -DCASE=1 -DREAL=double
row "biquad float read in double" -DCASE=1 -DREAL=double -DFORMAT=float
