#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Writes tools/tablegen/control_rows.h: the committed rows the table generator
(tools/tablegen/control_tables.cpp) carries into include/catenae/detail/control_tables.h, the
tables of the stages that take or make a control.

Its tables are two quotients. The first is the one `octaves_to_frequency<double>` evaluates: r of
degree 10 with 2^f = 1 + f r(f) on [0, 1), r(f) = (2^f - 1) / f and r(0) = ln 2. A polynomial of
double's worth, since double is the golden model: the log domain's own quotient, of degree 5, is
within 5.7e-09 of 2^f in double, where this one's interpolation error is below 0.1 of 2^-53 before
any rounding.

The second is the tangent's, by which a state-variable filter's g follows a control of frequency c,
a fraction of Nyquist: g = tan(pi c / 2) = c R(c^2) / ((1 - c)(1 + c)), with
R(u) = tan(pi sqrt(u) / 2) (1 - u) / sqrt(u), R(0) = pi / 2 and R(1) = 4 / pi. R has no pole on
[0, 1], the tangent's pole at c = 1 being the division's. It is written three times: of degree 5 as
six floats, each correctly rounded once, and as six Q2.30 words, each rounded once to the nearest;
and of degree 10 as eleven doubles.

The method is the log domain's (tools/tablegen/log_domain_tables.cpp): the polynomial that
interpolates r at the Chebyshev points of the first kind on [0, 1], n + 1 of them for degree n
(Trefethen, "Approximation Theory and Approximation Practice", SIAM, 2013, ch. 2-4), its monomial
coefficients solved from the Vandermonde system. Here every step is in mpmath at 60 digits, so
nothing a host's libm or long double rounds enters the coefficients, and each is rounded once to
the nearest double: the rows are the same text on any host, and --check compares them as text.
Each row's comment is the coefficient at 20 digits before that rounding, and the header states
the interpolant's own largest error over 2^f, measured on 4001 points of [0, 1] at 60 digits.

    python3 tools/reference/make_control_tables.py            # writes the rows
    python3 tools/reference/make_control_tables.py --check    # fails if they are not this output

with mpmath at notebooks/requirements.txt's pin.
"""
import argparse
import pathlib
import sys

import mpmath as mp

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "tools" / "tablegen" / "control_rows.h"

DIGITS = 60
EXP2_DEGREE = 10
TAN_DEGREE = 5
TAN_DEGREE_F64 = 10
ERROR_POINTS = 4001


def exp2_quotient(f):
    """r(f) = (2^f - 1) / f, and ln 2 at 0: 2^f = 1 + f r(f)."""
    return mp.log(2) if f == 0 else (mp.mpf(2) ** f - 1) / f


def tan_quotient(u):
    """R(u) = tan(pi sqrt(u) / 2) (1 - u) / sqrt(u), pi / 2 at 0 and 4 / pi at 1: g = c R(c^2) / (1 - c^2)."""
    if u == 0:
        return mp.pi / 2
    if u == 1:
        return 4 / mp.pi
    x = mp.sqrt(u)
    return mp.tan(mp.pi * x / 2) * (1 - u) / x


def to_float32(v):
    """v rounded once to the nearest float, as a Python float (which holds it exactly)."""
    with mp.workprec(24):
        return float(+v)


def float32_text(v):
    """The shortest decimal that reads back as the float v, with C++'s suffix."""
    import struct
    for digits in range(6, 10):
        text = f"{v:.{digits}g}"
        if struct.unpack("f", struct.pack("f", float(text)))[0] == v:
            return text + ("f" if any(ch in text for ch in ".e") else ".0f")
    raise AssertionError(v)


def interpolant(fn, degree):
    """The interpolant of fn at the Chebyshev points of the first kind on [0, 1], as monomial
    coefficients, c[0] first: the Vandermonde system at those points, solved in mpmath."""
    n = degree + 1
    nodes = [(1 + mp.cos(mp.pi * (2 * j + 1) / (2 * n))) / 2 for j in range(n)]
    vandermonde = mp.matrix([[u ** k for k in range(n)] for u in nodes])
    values = mp.matrix([fn(u) for u in nodes])
    return list(mp.lu_solve(vandermonde, values))


def horner(c, f):
    acc = mp.mpf(0)
    for v in reversed(c):
        acc = v + acc * f
    return acc


def exp2_error(c):
    """The largest |1 + f c(f) - 2^f| / 2^f over ERROR_POINTS points of [0, 1], at DIGITS digits."""
    worst = mp.mpf(0)
    for i in range(ERROR_POINTS):
        f = mp.mpf(i) / (ERROR_POINTS - 1)
        worst = max(worst, abs(1 + f * horner(c, f) - mp.mpf(2) ** f) / mp.mpf(2) ** f)
    return worst


def tan_error(c):
    """The largest |c(u) / R(u) - 1| over ERROR_POINTS points of [0, 1], at DIGITS digits."""
    worst = mp.mpf(0)
    for i in range(ERROR_POINTS):
        u = mp.mpf(i) / (ERROR_POINTS - 1)
        worst = max(worst, abs(horner(c, u) / tan_quotient(u) - 1))
    return worst


def aligned(values, texts, name):
    """One row a value, its comment the exact coefficient at 20 digits, aligned as clang-format aligns them."""
    width = max(len(t) + 1 for t in texts)
    return [f"        {t + ',':<{width}} // {name}[{i}]: {mp.nstr(w, 20)}" for i, (t, w) in enumerate(zip(texts, values))]


def tan_rows():
    """The tangent's three tables, as rows."""
    narrow = interpolant(tan_quotient, TAN_DEGREE)
    wide = interpolant(tan_quotient, TAN_DEGREE_F64)
    f32 = [to_float32(v) for v in narrow]
    q30 = [int(mp.nint(v * 2 ** 30)) for v in narrow]
    f64 = [float(v) for v in wide]
    e5, e10 = tan_error(narrow), tan_error(wide)
    e_f32 = tan_error([mp.mpf(v) for v in f32])
    e_q30 = tan_error([mp.mpf(v) / 2 ** 30 for v in q30])
    e_f64 = tan_error([mp.mpf(v) for v in f64])
    lines = [
        "",
        f"    /// R, c[0] first: tan(pi c / 2) = c R(c^2) / ((1 - c)(1 + c)), degree {TAN_DEGREE}, the Chebyshev",
        f"    /// interpolant at {DIGITS} digits, each coefficient rounded once to a float. R is within",
        f"    /// {mp.nstr(e5, 3)} of itself before the rounding and {mp.nstr(e_f32, 3)} after it, on {ERROR_POINTS} points.",
        f"    inline constexpr float tan_quotient_f32[{TAN_DEGREE + 1}] = {{",
        *aligned(narrow, [float32_text(v) for v in f32], "R"),
        "    };",
        "",
        f"    /// The same polynomial in Q2.30, each coefficient rounded once to the nearest word. R is within",
        f"    /// {mp.nstr(e_q30, 3)} of itself after the rounding.",
        f"    inline constexpr int tan_quotient_q30[{TAN_DEGREE + 1}] = {{",
        *aligned(narrow, [str(v) for v in q30], "R"),
        "    };",
        "",
        f"    /// R, c[0] first, degree {TAN_DEGREE_F64}, made the same way and each coefficient rounded once to a",
        f"    /// double. R is within {mp.nstr(e10, 3)} of itself before the rounding and {mp.nstr(e_f64, 3)} after it.",
        f"    inline constexpr double tan_quotient_f64[{TAN_DEGREE_F64 + 1}] = {{",
        *aligned(wide, [repr(v) for v in f64], "R"),
        "    };",
    ]
    return lines


def render():
    mp.mp.dps = DIGITS
    exact = interpolant(exp2_quotient, EXP2_DEGREE)
    rounded = [float(v) for v in exact]
    before = exp2_error(exact)
    after = exp2_error([mp.mpf(v) for v in rounded])
    lines = [
        "/// @file control_rows.h",
        "/// @brief The committed rows the table generator carries into catenae/detail/control_tables.h:",
        "/// the tables of the stages that take or make a control.",
        "//",
        "// Copyright 2026 Timothy Place",
        "//",
        "// Written by tools/reference/make_control_tables.py, which says how each is made; `--check` fails",
        "// when this file is not its output. Every value is printed so that the double is exact.",
        "",
        "#ifndef CATENAE_TOOLS_TABLEGEN_CONTROL_ROWS_H",
        "#define CATENAE_TOOLS_TABLEGEN_CONTROL_ROWS_H",
        "",
        "namespace catenae_tablegen {",
        "",
        f"    /// r, c[0] first: 2^f = 1 + f r(f) on [0, 1), degree {EXP2_DEGREE}, the Chebyshev interpolant at",
        f"    /// {DIGITS} digits, each coefficient rounded once to a double. 1 + f r(f) is within",
        f"    /// {mp.nstr(before * 2 ** 53, 3)} of 2^-53 of 2^f before the rounding and {mp.nstr(after * 2 ** 53, 3)} after it, "
        f"on {ERROR_POINTS} points.",
        f"    inline constexpr double exp2_quotient_f64[{EXP2_DEGREE + 1}] = {{",
    ]
    # The comments aligned, as clang-format aligns them.
    width = max(len(f"{v!r},") for v in rounded)
    for i, (v, w) in enumerate(zip(rounded, exact)):
        lines.append(f"        {f'{v!r},':<{width}} // r[{i}]: {mp.nstr(w, 20)}")
    lines += ["    };", *tan_rows()]
    lines += [
        "",
        "} // namespace catenae_tablegen",
        "",
        "#endif // CATENAE_TOOLS_TABLEGEN_CONTROL_ROWS_H",
        "",
    ]
    return "\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail if the rows are not this output")
    args = parser.parse_args()
    text = render()
    if not args.check:
        OUT.write_text(text)
        return 0
    if not OUT.is_file() or OUT.read_text() != text:
        print(f"{OUT.relative_to(ROOT)} is not make_control_tables.py's output", file=sys.stderr)
        return 1
    print(f"{OUT.relative_to(ROOT)} is make_control_tables.py's output")
    return 0


if __name__ == "__main__":
    sys.exit(main())
