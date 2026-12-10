<!-- Copyright 2026 Timothy Place -->

# A draft report to GCC

Throwaway, for the maintainer to file in GCC's Bugzilla (product gcc, component libgcc, target
arm-none-eabi), as choice P of `docs/design/cancellers.md` section 14 has it. Nothing here has been
filed. The text below the line is the report; `gcc_case.c` is its attachment, and `run.sh` with
`libgcc_adddf3.py` are what to offer if asked for more.

---
**Summary:** [arm] soft-float `__aeabi_dsub` (`adddf3`) rounds down when the exponents differ by 33
and the result is shifted left

On Arm with no double-precision unit, `__aeabi_dsub` and `__aeabi_dadd` (`__adddf3`, from
`libgcc/config/arm/ieee754-df.S`, its ARM and Thumb-2 forms) return a value one unit in the last
place below the correctly rounded difference for some operands whose exponents differ by exactly 33,
when the difference loses its leading bit and is normalized by one shift left.

```
$ arm-none-eabi-gcc -marm -mcpu=arm926ej-s -mfloat-abi=soft -O2 --specs=rdimon.specs gcc_case.c
$ qemu-arm a.out
1 - 0x1.f3c18515724a1p-33 = 0x3fefffffffe0c3e7, rounded to nearest 0x3fefffffffe0c3e8: misrounded
```

The exact difference lies 0.68 of a unit above `0x3fefffffffe0c3e7`, so round-to-nearest gives
`0x3fefffffffe0c3e8`, as x86-64 does. The same happens with `-mthumb -mcpu=cortex-a9` under
`qemu-arm`, and with `-mthumb -mcpu=cortex-m4` and `-mcpu=cortex-m33` under `qemu-system-arm`
(mps2-an386, mps2-an505). `-mcpu=cortex-m0`, whose Thumb-1 routine is another, gives the correctly
rounded value, and the single-precision routine misrounded none of 62,000 subtractions over exponent
differences 0 to 30.

What the source does: in `adddf3`, for an exponent difference r5 above 32 (the code after `1:` under
"Shift yh-yl right per r5"), the bits of the smaller operand shifted out are kept as `ip = yh << (64
- r5)`, with all of `yl` folded into a sticky bit (`orrcs ip, ip, #2`). At r5 = 33 that keeps a
single bit of `yh` in ip's top bit and nothing below it. When the sum then needs one shift left
(`Lad_a`), that bit becomes the result's last bit, and the bit `Lad_e` rounds on (ip's new top bit)
is 0, though the true rounding bit was `yl`'s top bit. At r5 of 34 and more ip keeps two or more
bits of `yh`; at 32 and below, `ip = yl << (32 - r5)` keeps them too.

Measured: of 400 subtractions a - b at each exponent difference from 0 to 60, a in [1, 2) and b's
mantissa random, half of them with a at the bottom of its binade, 58 differ from x86-64's at a
difference of 33 and none at any other, on the Cortex-M4 without its FPU and the Cortex-M33 alike. A
model in Python of the routine's steps as the source writes them gives the targets' bits for all
21,200 subtractions at differences 2 to 54, so the emulator is not the cause.

Seen with Ubuntu 24.04's arm-none-eabi-gcc 13.2.1 (15:13.2.rel1-2) with newlib, and QEMU 8.2.2; the
code is the same in GCC's master.
