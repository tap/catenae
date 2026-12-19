#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Writes tools/tablegen/feedback_delay_rows.h: the committed rows the table generator
(tools/tablegen/feedback_delay_tables.cpp) carries into include/catenae/detail/feedback_delay_tables.h,
the feedback delay's equal-power mix.

The mix x, 0 its input to 1 its repeats, gives the input's gain c(x) and the repeats' c(1 - x),
c an approximation of cos(pi x / 2) written

    c(x) = (1 - u)(1 + u r(u)),   u = x^2,

so c(0) = 1 and c(1) = 0 exactly in any format, and the mix's ends are the input and the repeats
themselves. r is fitted to the least largest error of c over POINTS points of [0, 1], equally
spaced, by Lawson's reweighted least squares (C. L. Lawson, "Contributions to the Theory of Linear
Least Maximum Approximation", PhD thesis, UCLA, 1961; J. R. Rice and K. H. Usow, "The Lawson
algorithm and extensions", Mathematics of Computation 22, 1968): from equal weights, ITERATIONS
weighted least-squares solves, each point's weight multiplied by its error after each and the
weights scaled to a largest of 1. The error of c is (1 - u) u (r(u) - r*(u)), linear in r's
coefficients, so each solve is linear. Every step is in mpmath at DIGITS digits from a fixed start
in fixed counts, so nothing a host's libm or long double rounds enters the coefficients, and each
is rounded once to the nearest float or double: the rows are the same text on any host, and
--check compares them as text.

r has three coefficients for `float`, seven for `double` (docs/design/feedback_delay.md 6.2) and
five for q15, q31 and Q4.27, each of those rounded once, half up, to Q0.31 in an int32 (8.2.6).
Each row's comment is the coefficient at 20 digits before that rounding, and the header states c's
largest error against the cosine over the points, exact, before the rounding and after it.

    python3 tools/reference/make_feedback_delay_rows.py            # writes the rows
    python3 tools/reference/make_feedback_delay_rows.py --check    # fails if they are not this output

with mpmath at notebooks/requirements.txt's pin.
"""
import argparse
import pathlib
import struct
import sys

import mpmath as mp

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "tools" / "tablegen" / "feedback_delay_rows.h"

DIGITS = 40
POINTS = 4001
ITERATIONS = 400
COUNT_F32 = 3
COUNT_F64 = 7
COUNT_Q31 = 5


def points():
    """x on [0, 1], u = x^2, the cosine, and what r must add, (cos - (1 - u)) / ((1 - u) u)."""
    rows = []
    for i in range(POINTS):
        x = mp.mpf(i) / (POINTS - 1)
        u = x * x
        rows.append((x, u, mp.cos(mp.pi * x / 2)))
    return rows


def c_of(r, u):
    acc = mp.mpf(0)
    for v in reversed(r):
        acc = v + acc * u
    return (1 - u) * (1 + u * acc)


def fit(count, rows):
    """r's `count` coefficients, r[0] first, by Lawson's reweighted least squares over `rows`."""
    basis = [[(1 - u) * u * u ** k for k in range(count)] for (_, u, _) in rows]
    rhs = [c - (1 - u) for (_, u, c) in rows]
    weight = [mp.mpf(1)] * len(rows)
    coef = None
    for _ in range(ITERATIONS):
        normal = mp.matrix(count, count)
        right = mp.matrix(count, 1)
        for b, y, w in zip(basis, rhs, weight):
            for j in range(count):
                wb = w * b[j]
                right[j] += wb * y
                for k in range(j, count):
                    normal[j, k] += wb * b[k]
        for j in range(count):
            for k in range(j):
                normal[j, k] = normal[k, j]
        coef = list(mp.lu_solve(normal, right))
        error = [abs(sum(cj * bj for cj, bj in zip(coef, b)) - y) for b, y in zip(basis, rhs)]
        weight = [w * e for w, e in zip(weight, error)]
        most = max(weight)
        weight = [w / most for w in weight]
    return coef


def largest_error(r, rows):
    """c's largest |c(x) - cos(pi x / 2)| over the points, at DIGITS digits."""
    return max(abs(c_of(r, u) - c) for (_, u, c) in rows)


def to_float32(v):
    """v rounded once to the nearest float, as a Python float (which holds it exactly)."""
    with mp.workprec(24):
        return float(+v)


def float32_text(v):
    """The shortest decimal that reads back as the float v, with C++'s suffix."""
    for digits in range(6, 10):
        text = f"{v:.{digits}g}"
        if struct.unpack("f", struct.pack("f", float(text)))[0] == v:
            return text + ("f" if any(ch in text for ch in ".e") else ".0f")
    raise AssertionError(v)


def to_q31(v):
    """v in Q0.31, rounded once, half up: floor(v 2^31 + 1/2)."""
    return int(mp.floor(v * 2 ** 31 + mp.mpf(1) / 2))


def aligned(values, texts, name):
    """One row a value, its comment the exact coefficient at 20 digits, aligned as clang-format aligns them."""
    width = max(len(t) + 1 for t in texts)
    return [f"        {t + ',':<{width}} // {name}[{i}]: {mp.nstr(w, 20)}" for i, (t, w) in enumerate(zip(texts, values))]


def render():
    mp.mp.dps = DIGITS
    rows = points()
    narrow = fit(COUNT_F32, rows)
    wide = fit(COUNT_F64, rows)
    fixed = fit(COUNT_Q31, rows)
    q31 = [to_q31(v) for v in fixed]
    e5 = largest_error(fixed, rows)
    e_q31 = largest_error([mp.mpf(v) / 2 ** 31 for v in q31], rows)
    f32 = [to_float32(v) for v in narrow]
    f64 = [float(v) for v in wide]
    e3, e7 = largest_error(narrow, rows), largest_error(wide, rows)
    e_f32 = largest_error([mp.mpf(v) for v in f32], rows)
    e_f64 = largest_error([mp.mpf(v) for v in f64], rows)
    lines = [
        "/// @file feedback_delay_rows.h",
        "/// @brief The committed rows the table generator carries into",
        "/// catenae/detail/feedback_delay_tables.h: the feedback delay's equal-power mix.",
        "//",
        "// Copyright 2026 Timothy Place",
        "//",
        "// Written by tools/reference/make_feedback_delay_rows.py, which says how each is made; `--check`",
        "// fails when this file is not its output. Every value is printed so that the float or double is",
        "// exact.",
        "",
        "#ifndef CATENAE_TOOLS_TABLEGEN_FEEDBACK_DELAY_ROWS_H",
        "#define CATENAE_TOOLS_TABLEGEN_FEEDBACK_DELAY_ROWS_H",
        "",
        "#include <cstdint>",
        "",
        "namespace catenae_tablegen {",
        "",
        f"    /// r, r[0] first: cos(pi x / 2) ~ (1 - u)(1 + u r(u)), u = x^2, {COUNT_F32} coefficients by Lawson's",
        f"    /// reweighted least squares over {POINTS} points of [0, 1] at {DIGITS} digits, each rounded once to a",
        f"    /// float. c is within {mp.nstr(e3, 3)} of the cosine before the rounding and {mp.nstr(e_f32, 3)} after it, exactly.",
        f"    inline constexpr float mix_quotient_f32[{COUNT_F32}] = {{",
        *aligned(narrow, [float32_text(v) for v in f32], "r"),
        "    };",
        "",
        f"    /// r, r[0] first, {COUNT_F64} coefficients made the same way and each rounded once to a double. c is",
        f"    /// within {mp.nstr(e7, 3)} of the cosine before the rounding and {mp.nstr(e_f64, 3)} after it, exactly.",
        f"    inline constexpr double mix_quotient_f64[{COUNT_F64}] = {{",
        *aligned(wide, [repr(v) for v in f64], "r"),
        "    };",
        "",
        f"    /// r, r[0] first, {COUNT_Q31} coefficients made the same way and each rounded once, half up, to Q0.31",
        f"    /// for q15, q31 and Q4.27. c is within {mp.nstr(e5, 3)} of the cosine before the rounding and",
        f"    /// {mp.nstr(e_q31, 3)} after it, exactly.",
        f"    inline constexpr std::int32_t mix_quotient_q31[{COUNT_Q31}] = {{",
        *aligned(fixed, [str(v) for v in q31], "r"),
        "    };",
        "",
        "} // namespace catenae_tablegen",
        "",
        "#endif // CATENAE_TOOLS_TABLEGEN_FEEDBACK_DELAY_ROWS_H",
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
        print(f"{OUT.relative_to(ROOT)} is not make_feedback_delay_rows.py's output", file=sys.stderr)
        return 1
    print(f"{OUT.relative_to(ROOT)} is make_feedback_delay_rows.py's output")
    return 0


if __name__ == "__main__":
    sys.exit(main())
