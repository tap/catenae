#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway evidence for docs/design/cancellers.md, sections 9.3 and 11.5.

A model in Python of libgcc's soft-float double addition on Arm (libgcc/config/arm/ieee754-df.S,
adddf3, the same text from GCC 13 to its master), its steps as the source writes them, for normal
operands whose exponents differ by 2 to 54: the shift of the smaller mantissa with its leftover bits
in ip (the two paths, below 32 and from 32), the negation of a negative sum, one shift right or
left, and the rounding on ip's top bit. It prints the bits the model gives for 1 - k^2 in block 166's
13th step of Levinson-Durbin, then compares it with dsub_sweep.c's lines from a target:

    libgcc_adddf3.py [SWEEP_LINES]

With the M4's or the M33's lines (run.sh writes them), every line from d = 2 to 54 is the model's,
so the target runs the routine as written; the model's lines at d = 33 that are not the value
correctly rounded are the routine's, not the emulator's.
"""

import struct
import sys
from fractions import Fraction

M32 = 0xFFFFFFFF


def adddf3(x, y):
    ex, ey = (x >> 52) & 0x7FF, (y >> 52) & 0x7FF
    if ey > ex:
        x, y, ex, ey = y, x, ey, ex
    d = ex - ey
    assert 2 <= d <= 54 and ey != 0, "the model covers normal operands, exponents 2 to 54 apart"

    def signed(v):
        m = (1 << 52) | (v & ((1 << 52) - 1))
        return -m if v >> 63 else m

    mx, my = signed(x), signed(y)
    r4 = ex - 1  # the exponent, less the implicit bit that the packing adds back
    if d <= 32:  # Lad_x: ip keeps every bit of yl shifted out
        ip = (my & M32) << (32 - d) & M32 if d < 32 else my & M32
    else:  # label 1: one bit of yh per step past 32, and yl folded into a sticky 2
        ip = ((my >> 32) & M32) << (64 - d) & M32
        if my & M32:
            ip |= 2
    acc = mx + (my >> d)
    value = acc * (1 << 32) + ip
    sign = 1 if value < 0 else 0
    value = -value if sign else value
    acc, ip = value >> 32, value & M32
    if acc >= 1 << 53:  # shift right: rrx carries xl's low bit into ip, and drops ip's own
        ip = ((acc & 1) << 31) | (ip >> 1)
        acc >>= 1
        r4 += 1
    elif acc < 1 << 52:  # Lad_a: one shift left, ip's top bit into the mantissa
        acc = (acc << 1) | (ip >> 31)
        ip = (ip << 1) & M32
        r4 -= 1
        assert acc >= 1 << 52, "exponents 2 or more apart lose at most one bit"
    if ip > 0x80000000 or (ip == 0x80000000 and acc & 1):  # Lad_e
        acc += 1
    return (sign << 63) | (acc + (r4 << 52))


def nearest(x, y):
    a = struct.unpack("<d", struct.pack("<Q", x))[0]
    b = struct.unpack("<d", struct.pack("<Q", y))[0]
    return struct.unpack("<Q", struct.pack("<d", a + b))[0]


def sweep():  # dsub_sweep.c's pairs, in its order
    s = 0x9E3779B97F4A7C15
    mask = (1 << 64) - 1

    def nxt():
        nonlocal s
        s ^= (s << 13) & mask
        s ^= s >> 7
        s ^= (s << 17) & mask
        return s

    for d in range(61):
        for n in range(400):
            r = nxt()
            ma = (r & 0xFFFFF) if n & 1 else (r >> 12)
            mb = nxt() >> 12
            yield d, 0x3FF0000000000000 | ma, ((1023 - d) << 52) | mb


def main():
    one, kk = 0x3FF0000000000000, 0x3DEF3C18515724A1
    got = adddf3(one, kk | 1 << 63)
    print(f"1 - k^2: the model {got:016x}, correctly rounded {nearest(one, kk | 1 << 63):016x}")
    if len(sys.argv) < 2:
        return
    with open(sys.argv[1], encoding="utf-8", errors="replace") as f:
        lines = [line.split() for line in f if line[:1].isdigit()]
    same = differ = wrong = 0
    for (d, a, b), (ld, bits) in zip(sweep(), lines):
        assert int(ld) == d
        if not 2 <= d <= 54:
            continue
        model = adddf3(a, b | 1 << 63)
        same += model == int(bits, 16)
        differ += model != int(bits, 16)
        wrong += model != nearest(a, b | 1 << 63)
    print(f"d = 2 to 54: the target's line is the model's {same} times, not {differ}; "
          f"the model is not the value correctly rounded {wrong} times")


if __name__ == "__main__":
    main()
