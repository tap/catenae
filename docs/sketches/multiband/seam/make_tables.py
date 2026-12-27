#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Writes include/sketch/seam_tables.h, the constants bands.h and nodes.h read.

  python3 seam/make_tables.py            writes the header
  python3 seam/make_tables.py --check    fails where the committed header is not what it writes

Two tables, each number correctly rounded from 60 decimal digits (the standard library's decimal
module; nothing else is imported):

  10^(m/10) for m = 0 to 50   the exact base-10 centres IEC 61260-1 gives a third-octave band, 1 Hz
                              to 100 kHz; an octave band's are every third. In double and in float,
                              each rounded once from the exact value.
  1 / (2 sin((2j + 1) pi / (2N)))   the Qs of the Butterworth low-pass of order N = 1 to 16
                              (Oppenheim and Schafer, "Discrete-Time Signal Processing", 7.2), each
                              order's in ascending order, the sharpest last, as src/svf_design.cpp
                              holds orders 4 and 8. In double; a float one is its cast, as the
                              library's are.

The literals are hexadecimal, so no compiler's decimal conversion is in the path.
"""
import pathlib
import sys
from decimal import Decimal, getcontext
from fractions import Fraction

getcontext().prec = 60
HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE.parent / "include" / "sketch" / "seam_tables.h"
CENTRES = 51
MAX_ORDER = 16


def pi():
    """pi to the context's precision (the decimal module's own recipe)."""
    getcontext().prec += 4
    three = Decimal(3)
    lasts, t, s, n, na, d, da = 0, three, 3, 1, 0, 0, 24
    while s != lasts:
        lasts = s
        n, na = n + na, na + 8
        d, da = d + da, da + 32
        t = (t * n) / d
        s += t
    getcontext().prec -= 4
    return +s


def sin(x):
    """sin(x) to the context's precision (the decimal module's own recipe)."""
    getcontext().prec += 4
    i, lasts, s, fact, num, sign = 1, 0, x, 1, x, 1
    while s != lasts:
        lasts = s
        i += 2
        fact *= i * (i - 1)
        num *= x * x
        sign *= -1
        s += num / fact * sign
    getcontext().prec -= 4
    return +s


def rounded(value, bits):
    """`value`, a Fraction above 0, rounded to the nearest number of `bits` significant bits, ties
    to even; exact as a Python float for 24 and 53."""
    exponent = 0
    while value >= Fraction(2) ** (exponent + 1):
        exponent += 1
    while value < Fraction(2) ** exponent:
        exponent -= 1
    unit = Fraction(2) ** (exponent - (bits - 1))
    mantissa = round(value / unit)  # half to even
    return float(mantissa * unit)


def tenth_decade(m):
    """10^(m/10), exactly where it is rational."""
    if m % 10 == 0:
        return Fraction(10) ** (m // 10)
    return Fraction(Decimal(10) ** (Decimal(m) / Decimal(10)))


def butterworth_q(order, j):
    """The j-th Q of order `order` counted from the sharpest, 1 / (2 sin((2j + 1) pi / (2N)))."""
    return Fraction(Decimal(1) / (2 * sin(Decimal(2 * j + 1) * pi() / Decimal(2 * order))))


def literal(x, suffix=""):
    return f"{x.hex()}{suffix}"


def text():
    lines = []
    out = lines.append
    out("// Copyright 2026 Timothy Place")
    out("")
    out("// Written by seam/make_tables.py, which says what each table is; not edited by hand.")
    out("// `python3 seam/make_tables.py --check` fails where this file is not what it writes.")
    out("")
    out("#ifndef SKETCH_SEAM_TABLES_H")
    out("#define SKETCH_SEAM_TABLES_H")
    out("")
    out("#include <array>")
    out("#include <cstddef>")
    out("")
    out("// clang-format off: the layout is the generator's")
    out("")
    out("namespace sketch {")
    out("namespace detail {")
    out("")
    out(f"    /// 10^(m/10) for m = 0 to {CENTRES - 1}, each the double nearest it.")
    out(f"    inline constexpr std::array<double, {CENTRES}> k_tenth_decades_f64 = {{")
    for m in range(CENTRES):
        value = rounded(tenth_decade(m), 53)
        out(f"        {literal(value)}, // m = {m}: {value!r}")
    out("    };")
    out("")
    out(f"    /// 10^(m/10) for m = 0 to {CENTRES - 1}, each the float nearest it.")
    out(f"    inline constexpr std::array<float, {CENTRES}> k_tenth_decades_f32 = {{")
    for m in range(CENTRES):
        value = rounded(tenth_decade(m), 24)
        out(f"        {literal(value, 'f')}, // m = {m}: {value!r}")
    out("    };")
    out("")
    total = sum(order // 2 for order in range(1, MAX_ORDER + 1))
    out(f"    /// The Butterworth Qs of orders 1 to {MAX_ORDER}, order N's N / 2 of them from index")
    out("    /// (N - 1)^2 / 4 (the quotient), ascending, the sharpest last; each the double nearest it.")
    out(f"    inline constexpr std::array<double, {total}> k_butterworth_q = {{")
    for order in range(1, MAX_ORDER + 1):
        pairs = order // 2
        for i in range(pairs):
            j = pairs - 1 - i
            value = rounded(butterworth_q(order, j), 53)
            out(f"        {literal(value)}, // order {order}, pair {i}: {value!r}")
    out("    };")
    out("")
    out("} // namespace detail")
    out("} // namespace sketch")
    out("")
    out("// clang-format on")
    out("")
    out("#endif // SKETCH_SEAM_TABLES_H")
    return "\n".join(lines) + "\n"


def main():
    made = text()
    if "--check" in sys.argv[1:]:
        if not OUT.exists() or OUT.read_text() != made:
            print(f"{OUT}: not what seam/make_tables.py writes", file=sys.stderr)
            return 1
        print(f"{OUT.name}: as written")
        return 0
    OUT.write_text(made)
    print(f"wrote {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
