#!/bin/bash
# Copyright 2026 Timothy Place
#
# cost.sh KEY (m4f or m33): for each entry of cost.cpp, the instructions of its worst design of eight, counted by
# QEMU's plugin at -O3 and at -Os; how many of the eight it makes; the text it adds to a program that prints
# nothing, at -Os; and the routines of software double and of the maths library such a program links. The core
# is the patched tree's, built for the key (README.md).
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-rows
S=/tmp/claude-0/s/726186548417/scratchpad/next/w-design/docs/sketches/filter-surface/rows
W=$B/tree
P=/tmp/claude-0/s/726186548417/scratchpad/cq3/bench/plug/libinsncount.so
cd $S || exit 1
case $1 in
m4f) A="-mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard"; L=mps2_an386; M=mps2-an386;;
m33) A="-mcpu=cortex-m33 -mthumb -mfloat-abi=hard"; L=mps2_an505; M=mps2-an505;;
*) exit 1;;
esac
KEY=$1; BASE=; O=$B/cost-$KEY; mkdir -p $O
F="-std=c++17 -DNDEBUG -ffp-contract=off -fno-exceptions -fno-rtti -ffunction-sections -fdata-sections -I$W/include -I$W/src -I$B/gen -I$B/b-$KEY/generated/include -I$W/tools/probe"
T="$B/b-$KEY/libcatenae.a $B/b-$KEY/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.obj --specs=rdimon.specs -nostartfiles -Wl,--gc-sections -T$W/platform/$L.ld -x c $W/platform/cortexm_startup.c -x none"
printf "%-50s %9s %9s %5s %8s  %s\n" "$KEY" "O3 insn" "Os insn" "made" "Os text" "software double (count: the first few), libm"
row() { # name, case
  local n=$1 c=() made=
  for o in O3 Os; do
    arm-none-eabi-g++ $A -$o $F -DCASE=$2 cost.cpp $T -o $O/cost-$o.elf 2> $O/cost.err || { grep -m3 error $O/cost.err; return; }
    local out=$(timeout 300 qemu-system-arm -M $M -nographic -semihosting -d plugin -plugin $P -kernel $O/cost-$o.elf 2>&1)
    c+=($(echo "$out" | sed -nE "s/^CATENAE_CALL_MAX ([0-9]+) .*/\1/p"))
    made=$(echo "$out" | sed -nE "s/^done [0-9a-f]+ made ([0-9]+).*/\1/p")
  done
  arm-none-eabi-g++ $A -Os -DQUIET $F -DCASE=$2 cost.cpp $T -o $O/quiet.elf 2>/dev/null
  local size=$(arm-none-eabi-size $O/quiet.elf | awk 'NR==2{print $1}')
  local d=$(arm-none-eabi-nm $O/quiet.elf | awk '{print $NF}' | grep -E "^(__aeabi_d|__aeabi_[filu]+2d|__aeabi_d2|__adddf3|__muldf3|__divdf3|__subdf3)" | sort -u)
  local m=$(arm-none-eabi-nm $O/quiet.elf | awk '{print $NF}' | grep -E "^(__ieee754_[a-z0-9]+|sin|cos|tan|sqrt|log|log1p|expm1|exp|hypot|ldexp|log10|pow|atan2|sinf|cosf|tanf|sqrtf|logf|log1pf|expm1f|expf|hypotf|ldexpf)$" | sort -u | tr '\n' ' ')
  if [ -z "$BASE" ]; then BASE=$size; fi
  printf "%-50s %9s %9s %5s %8s  %s: %s; %s\n" "$n" "${c[0]}" "${c[1]}" "$made" "$((size-BASE))" "$(echo "$d" | grep -c .)" "$(echo $d | cut -d' ' -f1-4)" "$m"
}
row "the bracket alone" 0
row "biquad float from_table(rows, numbers)" 12
row "biquad float from_spec(biquad_spec), today's" 1
row "biquad float from_spec(biquad_rows<1>)" 2
row "biquad float from_spec(biquad_rows<1>, stated)" 3
row "the float path, float words" 5
row "the float path, float words, stated" 6
row "biquad float from_spec(biquad_rows<4>)" 9
row "the float path, four rows" 10
row "biquad q31 from_spec(biquad_rows<1>)" 4
row "svf float from_spec(svf_spec<float>), today's" 8
row "svf float from_spec(svf_rows<float, 1>)" 7
row "svf q31 from_spec(svf_rows<q31, 1>)" 11
