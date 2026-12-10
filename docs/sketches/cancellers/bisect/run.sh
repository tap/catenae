#!/bin/sh
#
# Copyright 2026 Timothy Place

# Throwaway evidence for docs/design/cancellers.md, sections 9.3 and 11.5: why MuTap's `pem_afc`
# `double` line differs on the Cortex-M33. Builds pem_afc_trace.cpp for x86-64 and for the M33 with
# MuTap's flags for each (its Release and its MinSizeRel), runs both, and prints the first block at
# which they part; then levinson_trace.cpp, which prints the first operation in that block whose
# result differs; then dsub_sweep.c and fsub_sweep.c on the M4 without its FPU, the M33 and the M0,
# counting by exponent difference the subtractions whose bits differ from x86-64's; and last
# libgcc_adddf3.py, a model of libgcc's routine, against the M4's and the M33's subtractions.
#
#   docs/sketches/cancellers/bisect/run.sh MUTAP_DIR [WORK_DIR]
#
# MUTAP_DIR is a MuTap checkout at c6ce7a7 with its submodule (DspTap 2137d86). Needs g++ and gcc
# (x86-64), arm-none-eabi-gcc 13.2.1 with newlib, and qemu-system-arm 8.2.2: Ubuntu 24.04's.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../../.." && pwd)
mutap=$(cd "$1" && pwd)
work=${2:-$(mktemp -d)}
mkdir -p "$work"
cd "$work"

inc="-I$mutap/tests -I$mutap/include -I$mutap/submodules/dsptap/include"
host="c++ $inc -O3 -DNDEBUG -std=gnu++20"
m33="arm-none-eabi-g++ -DGTEST_HAS_FILE_SYSTEM=0 -DGTEST_HAS_POSIX_RE=0 -DGTEST_HAS_STREAM_REDIRECTION=0 $inc
  -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -ffunction-sections -fdata-sections -Os -DNDEBUG -std=gnu++20
  --specs=rdimon.specs -nostartfiles -Wl,--gc-sections -T$mutap/platform/mps2_an505.ld
  -x c $mutap/platform/armv8m_startup.c -x none"
qemu_m33="qemu-system-arm -M mps2-an505 -nographic -semihosting -kernel"

for t in pem_afc_trace levinson_trace; do
    $host "$here/$t.cpp" -o "$t-host" 2> /dev/null
    "./$t-host" > "$t-host.txt"
    $m33 "$here/$t.cpp" -o "$t-m33.elf" 2> /dev/null
    $qemu_m33 "$t-m33.elf" > "$t-m33.txt"
done
grep '^FINGERPRINT' pem_afc_trace-host.txt pem_afc_trace-m33.txt
echo "the first block that differs (x86-64, then the M33):"
diff pem_afc_trace-host.txt pem_afc_trace-m33.txt | grep -m 1 '^< B '
diff pem_afc_trace-host.txt pem_afc_trace-m33.txt | grep -m 1 '^> B '
echo "the first operation that differs:"
diff levinson_trace-host.txt levinson_trace-m33.txt | grep '^[<>]' | head -2

m4="arm-none-eabi-gcc -mcpu=cortex-m4 -mthumb -mfloat-abi=soft -Os --specs=rdimon.specs -nostartfiles
  -T$root/platform/mps2_an386.ld $root/platform/cortexm_startup.c"
m0="arm-none-eabi-gcc -mcpu=cortex-m0 -mthumb -mfloat-abi=soft -Os --specs=rdimon.specs -nostartfiles
  -T$root/platform/mps2_an386.ld $root/platform/cortexm_startup.c"
m33c="arm-none-eabi-gcc -mcpu=cortex-m33 -mthumb -mfloat-abi=hard -Os --specs=rdimon.specs -nostartfiles
  -T$mutap/platform/mps2_an505.ld $mutap/platform/armv8m_startup.c"
for s in dsub_sweep fsub_sweep; do
    gcc -O2 "$here/$s.c" -o "$s-host"
    "./$s-host" > "$s-host.txt"
    $m4 "$here/$s.c" -o "$s-m4.elf"
    qemu-system-arm -M mps2-an386 -nographic -semihosting -kernel "$s-m4.elf" > "$s-m4.txt"
    $m33c "$here/$s.c" -o "$s-m33.elf"
    qemu-system-arm -M mps2-an505 -nographic -semihosting -kernel "$s-m33.elf" > "$s-m33.txt"
    $m0 "$here/$s.c" -o "$s-m0.elf"
    qemu-system-arm -M mps2-an385 -nographic -semihosting -kernel "$s-m0.elf" > "$s-m0.txt"
    for core in m4 m33 m0; do
        printf '%s on the %s, lines that differ from x86-64 by exponent difference: ' "$s" "$core"
        tr -d '\r' < "$s-$core.txt" | paste -d' ' "$s-host.txt" - | grep -v DONE \
            | awk '$2 != $4 { n[$1]++; t++ } END { for (d in n) printf "%s:%d ", d, n[d]; printf "(%d in all)\n", t }'
    done
done
for core in m4 m33; do
    printf 'libgcc_adddf3.py against the %s: ' "$core"
    tr -d '\r' < "dsub_sweep-$core.txt" > "dsub_sweep-$core.lines"
    python3 "$here/libgcc_adddf3.py" "dsub_sweep-$core.lines" | tail -n 1
done
python3 "$here/libgcc_adddf3.py" | head -n 1
