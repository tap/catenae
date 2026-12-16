#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/echo): the equal-power mix's fit, E7. The mix x (0 dry, 1 wet) gives
the dry gain c(x) and the wet gain c(1 - x), c(x) ~ cos(pi x / 2), written

    c(x) = (1 - u) q(u),  u = x^2,  q(u) = 1 + u (r0 + r1 u + ... ),

so c(0) = 1 and c(1) = 0 exactly in any format, and the mix's ends are the dry and the wet
signals themselves. r is fitted by Lawson's reweighted least squares to the minimax error of c
over 4001 points of [0, 1], at each degree; then each coefficient is rounded once to float, and
the float evaluation (Horner, contraction off, numpy's float32) is measured: its largest error
against the cosine and its largest power error |c(x)^2 + c(1 - x)^2 - 1|.

    python3 fit_mix.py        # prints the table and the float rows the sketch carries

numpy only, at double: the library's generator would work in mpmath, as make_control_tables.py
does. The figures it prints are the design's section 6.
"""
import numpy as np

X = np.linspace(0.0, 1.0, 4001)


def fit(degree):
    u = X * X
    target = np.cos(np.pi * X / 2)
    # c = (1 - u)(1 + u r(u)): the error in c is (1 - u) u (r(u) - r*(u)), linear in r's coefficients.
    basis = np.stack([(1 - u) * u * u**k for k in range(degree + 1)], axis=1)
    rhs = target - (1 - u)
    w = np.ones_like(X)
    for _ in range(400):
        coef, *_ = np.linalg.lstsq(basis * w[:, None], rhs * w, rcond=None)
        err = np.abs(basis @ coef - rhs)
        w = w * (err + 1e-300) ** 0.5
        w /= w.max()
    return coef


def c_float(coef, x):
    x = np.float32(x)
    u = np.float32(x * x)
    r = np.float32(coef[-1])
    for k in coef[-2::-1]:
        r = np.float32(np.float32(r * u) + np.float32(k))
    q = np.float32(np.float32(u * r) + np.float32(1.0))
    return np.float32(np.float32(np.float32(1.0) - u) * q)


def main():
    print("degree  minimax |c - cos|  float |c - cos|  float power error  (r's coefficients, in float)")
    for degree in range(1, 6):
        coef = fit(degree)
        coef32 = [float(np.float32(c)) for c in coef]
        exact = (1 - X * X) * (1 + X * X * np.polyval(coef[::-1], X * X))
        xs = X.astype(np.float32)
        cf = np.array([c_float(coef32, x) for x in xs], dtype=np.float64)
        cw = np.array([c_float(coef32, np.float32(1.0) - x) for x in xs], dtype=np.float64)
        ref = np.cos(np.pi * xs.astype(np.float64) / 2)
        power = np.abs(cf * cf + cw * cw - 1.0)
        print(f"{degree + 1:6d}  {np.max(np.abs(exact - np.cos(np.pi * X / 2))):17.3e}  "
              f"{np.max(np.abs(cf - ref)):15.3e}  {np.max(power):17.3e}  "
              + ", ".join(f"{c:.9g}" for c in coef32))
    # The double rows the sketch carries: seven coefficients, whose minimax, 2.2e-16, is double's
    # floor of evaluation and not the fit's (the audit's finding 26).
    coef = fit(6)
    exact = (1 - X * X) * (1 + X * X * np.polyval(coef[::-1], X * X))
    print(f"     7  {np.max(np.abs(exact - np.cos(np.pi * X / 2))):17.3e}  (double: double's floor)  "
          + ", ".join(repr(float(c)) for c in coef))


if __name__ == "__main__":
    main()
