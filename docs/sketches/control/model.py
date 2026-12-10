#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""A model of the controls of docs/design/control.md, as revised after its two audits.

Throwaway evidence, as svf_model.py is: nothing in the library is built from it. Each
section prints the numbers the design document quotes; the document names the section. The
model as it was first audited is model_as_audited.py, which the first audit's checks run over;
the second audit's (audit2_checks.py) run over this file, whose functions they call give what
they gave then.

    python3 docs/sketches/control/model.py            # every section but `tables`, about an hour, most of
                                                      #   it `range` and `promise`
    python3 docs/sketches/control/model.py units      # one of: check units octaves tangent double states range
                                                      #   promise newton shelf ramp tables

It needs numpy, and mpmath for `octaves`, `double` and `tables`. It reads the filter's model beside it
(svf_model.py beside it, which was docs/sketches/svf/model.py) for the designer and the integer kernel, and the log domain's polynomial
from the library's own table (include/catenae/detail/log_domain_tables.h). `tables` writes
control_tables.h, the coefficients the C++ sketch beside this file is compiled with; no other
section writes anything. `range` and `promise` run four processes.
"""

import math
import multiprocessing
import pathlib
import re
import sys

import numpy as np
from numpy.polynomial import chebyshev as cheb
from numpy.polynomial import polynomial as poly

HERE = pathlib.Path(__file__).resolve().parent
REPO = HERE.parent.parent.parent
sys.path.insert(0, str(HERE))
import svf_model as svf  # noqa: E402  (the filter's model)

F32, F64 = np.float32, np.float64
RATE = 48000.0
# Twice svf_min_frequency and svf_max_frequency. Fixed point's highest is twice the float nearest 0.49, which
# is above 0.49: the q31 word 2,104,534,016.
C_LOW, C_HIGH_FLOAT, C_HIGH_FIXED = 2e-4, 0.9998, 2.0 * float(np.float32(0.49))


def cents(ratio):
    return 1200.0 * math.log2(ratio)


def mp_interpolant(fn, degree, digits=50):
    """The interpolant of fn at the Chebyshev points of [0, 1], as monomial coefficients, c[0] first,
    in mpmath at `digits` digits: its Chebyshev coefficients, then the series to monomials exactly."""
    import mpmath as mp
    mp.mp.dps = digits
    n = degree + 1
    nodes = [(1 + mp.cos(mp.pi * (2 * j + 1) / (2 * n))) / 2 for j in range(n)]
    values = [fn(u) for u in nodes]
    a = [2 / mp.mpf(n) * sum(values[j] * mp.cos(mp.pi * k * (2 * j + 1) / (2 * n)) for j in range(n)) for k in range(n)]
    a[0] /= 2
    t_prev, t_cur = [mp.mpf(1)], [mp.mpf(-1), mp.mpf(2)]  # T0 and T1 of z = 2u - 1, as polynomials in u
    mono = [a[0]] + [mp.mpf(0)] * degree
    for k in range(1, n):
        for i, v in enumerate(t_cur):
            mono[i] += a[k] * v
        nxt = [mp.mpf(0)] * (len(t_cur) + 1)
        for i, v in enumerate(t_cur):
            nxt[i] -= 2 * v
            nxt[i + 1] += 4 * v
        for i, v in enumerate(t_prev):
            nxt[i] -= v
        t_prev, t_cur = t_cur, nxt
    return mono


def mp_tan_quotient(u):
    """R(u) = tan(pi sqrt(u) / 2) (1 - u) / sqrt(u), in mpmath."""
    import mpmath as mp
    x = mp.sqrt(u)
    if x == 0:
        return mp.pi / 2
    if x == 1:
        return 4 / mp.pi
    return mp.tan(mp.pi * x / 2) * (1 - u) / x


def mp_exp2_quotient(f):
    """r(f) = (2^f - 1) / f, in mpmath: 2^f = 1 + f r(f)."""
    import mpmath as mp
    return mp.log(2) if f == 0 else (mp.mpf(2) ** f - 1) / f


TAN_DEGREE_F64, EXP2_DEGREE_F64 = 10, 10


# --- 1. Units ------------------------------------------------------------------------------------

def units():
    print("== units: each format's step, at 48 kHz")
    q15, q31 = RATE / 2 ** 16, RATE / 2 ** 32
    print(f"  a frequency's step: q15 {q15:.4f} Hz (fs / 65536), q31 {q31:.3e} Hz (fs / 2^32)")
    for f in (10000.0, 440.0, 55.0, 20.0, 0.1):
        a = f"{cents((f + q15) / f):.1f}" if f > q15 else "none"
        print(f"  at {f:8.1f} Hz: a q15 step is {a} cents, a q31 step {cents((f + q31) / f):.2e} cents")
    print(f"  0.1 Hz is log2(24000 / 0.1) = {math.log2(24000 / 0.1):.2f} octaves below Nyquist; the filter's lowest corner, "
          f"1e-4 of the rate, is {math.log2(0.5 / 1e-4):.2f}; q31's one step is {math.log2(2 ** 31):.0f}")
    print(f"  octaves in Q7.24: +-{2 ** 7} octaves in steps of 2^-24 octave, {1200 / 2 ** 24:.2e} cents")
    print(f"  a gain in Q4.27: up to {20 * math.log10(16):.2f} dB in steps of 2^-27; at unity a step is "
          f"{20 * math.log10(1 + 2 ** -27):.1e} dB, at -60 dB {20 * math.log10(1 + 2 ** -27 / 1e-3):.1e} dB")
    print(f"  a phase in q31: a cycle is 2^32 steps, {360 / 2 ** 32:.1e} degrees each")
    print(f"  in float, a frequency near Nyquist (c below 1) has a step of 2^-24 = {2 ** -24:.1e}, "
          f"{RATE / 2 * 2 ** -24:.1e} Hz at 48 kHz; at 0.1 Hz its step is 2^-24 of itself")


# --- 2. Octaves to a frequency --------------------------------------------------------------------

def exp2_quotient():
    """r of the log domain, c[0] first, in Q2.30: 2^f = 1 + f r(f)."""
    text = (REPO / "include/catenae/detail/log_domain_tables.h").read_text()
    body = text[text.index("k_exp2_quotient"):]
    return [int(v) for v in re.findall(r"^\s*(-?\d+),", body[:body.index("}};")], re.M)]


def horner_q2_30(c, f):
    acc = c[-1]
    for v in reversed(c[:-1]):
        acc = v + ((acc * f) >> 32)
    return acc


def octaves_to_q31(o, r):
    """c = 2^o in q31, of o in Q7.24: the log domain's exp2, its mantissa rounded once to Q0.31.
    The largest word at o >= 0; 0 where the result rounds below one step."""
    if o >= 0:
        return 2 ** 31 - 1
    n = o >> 24
    f = (o - (n << 24)) << 8                                     # Q0.32
    mant = (1 << 30) + ((horner_q2_30(r, f) * f) >> 32)          # Q2.30, in [1, 2)
    s = -n - 1                                                   # c 2^31 = mant 2^(n + 1)
    if s > 31:
        return 0
    return min(2 ** 31 - 1, mant if s == 0 else (mant + (1 << (s - 1))) >> s)


def exp2_float(o, t, r=None):
    """2^o in t by a quotient r (the log domain's where none is given), in floating point: the whole
    part by a scale. The ends are the stage's (design 5.3): an o that is not a number gives it back,
    one at or above 0 gives 1, and one below the type's lowest whole exponent gives 0, so that no
    result is subnormal."""
    lowest = -126.0 if t is F32 else -1022.0
    if not o < 0.0:
        return o if o != o else 1.0
    if o < lowest:
        return 0.0
    n = math.floor(o)
    f = t(o - n)
    r = [t(v / 2.0 ** 30) for v in exp2_quotient()] if r is None else [t(v) for v in r]
    acc = r[-1]
    for v in reversed(r[:-1]):
        acc = v + acc * f
    return float(np.ldexp(t(1) + f * acc, n))


def octaves():
    print("== octaves: octaves_to_frequency, o = log2 c in Q7.24 to c in q31")
    r = exp2_quotient()
    rng = np.random.default_rng(5)
    worst_rel, worst_lsb, worst_low = 0.0, 0.0, 0.0
    for o in np.concatenate([rng.integers(-(18 << 24), 0, 400000), np.arange(-(1 << 24), 0, 997)]):
        o = int(o)
        exact = 2.0 ** (o / 2.0 ** 24) * 2.0 ** 31
        got = octaves_to_q31(o, r)
        worst_lsb = max(worst_lsb, abs(got - exact))
        rel = abs(cents(got / exact))
        if o >= -(8 << 24):
            worst_rel = max(worst_rel, rel)
        worst_low = max(worst_low, rel)
    print(f"  over 18 octaves below Nyquist, 400,000 random words and a sweep of the top octave: "
          f"within {worst_lsb:.2f} LSB of q31 of 2^o")
    print(f"  as a pitch: within {worst_rel:.1e} cents over the top 8 octaves, and {worst_low:.2f} cents over all 18, "
          f"where q31's own step is the error (half a step at 2^-18 is {cents(1 + 0.5 / 2 ** 13):.2f} cents)")
    for label, o in (("o = 0", 0), ("o = -1 (a quarter of the rate)", -(1 << 24)), ("o = -2^-24", -1), ("o = -31", -(31 << 24)),
                     ("o = -32", -(32 << 24)), ("o = -33", -(33 << 24)), ("o = -128", -(128 << 24))):
        print(f"  {label}: the word {octaves_to_q31(o, r)}")
    mono = all(octaves_to_q31(o, r) <= octaves_to_q31(o + 1, r) for o in range(-(1 << 24), 0, 1))
    print(f"  over every word of the top octave it never falls as o rises: {mono}")
    own = [float(v) for v in mp_interpolant(mp_exp2_quotient, EXP2_DEGREE_F64)]
    for t, name, r in ((F32, "float, the log domain's quotient by Horner in the type", None),
                       (F64, "double, the same quotient", None),
                       (F64, f"double, a quotient of degree {EXP2_DEGREE_F64} made in mpmath", own)):
        worst = 0.0
        for o in rng.uniform(-18.0, 0.0, 200000):
            o = float(t(o))
            worst = max(worst, abs(exp2_float(o, t, r) / 2.0 ** o - 1))
        print(f"  in {name}: within {worst:.1e} of 2^o ({cents(1 + worst):.1e} cents) over 18 octaves, 200,000 values")
    import mpmath as mp
    grid = [mp.mpf(i) / 2000 for i in range(2001)]
    for degree in (5, 8, 9, 10, 11):
        m = mp_interpolant(mp_exp2_quotient, degree)
        err = max(abs(f * (sum(c * f ** i for i, c in enumerate(m)) - mp_exp2_quotient(f))) / mp.mpf(2) ** f for f in grid)
        print(f"  a quotient of degree {degree:2d}, interpolated at the Chebyshev points: 2^f within {float(err):.1e} of itself "
              f"({float(err) * 2 ** 53:.3g} of 2^-53) before any rounding")
    worst = 0.0
    for o in rng.uniform(-18.0, 0.0, 200000).astype(F32):
        worst = max(worst, abs(cents(float(np.exp2(o)) / 2.0 ** float(o))))
    print(f"  in float, exp2 of the maths library (numpy's here): within {worst:.1e} cents")
    print("  the ends, in float and in double:")
    for t, name, low in ((F32, "float", -126.0), (F64, "double", -1022.0)):
        tiny = float(np.nextafter(t(0), t(-1)))
        for label, o in (("not a number", math.nan), ("+infinity", math.inf), ("0", 0.0), ("the largest below 0", tiny),
                         ("-1", -1.0), (f"{low:g}", low), (f"the next below {low:g}", float(np.nextafter(t(low), t(-math.inf)))),
                         ("-infinity", -math.inf)):
            print(f"    {name:6s} o = {label:24s}: {exp2_float(o, t, None if t is F32 else own)!r}")


# --- 3. g from a frequency -------------------------------------------------------------------------

def quotient_r(u):
    """R(u) = tan(pi x / 2) (1 - x^2) / x at u = x^2: analytic on [0, 1], its nearest pole at u = 9."""
    x = np.sqrt(np.asarray(u, dtype=F64))
    with np.errstate(divide="ignore", invalid="ignore"):
        out = np.where(x < 1e-9, math.pi / 2, np.tan(math.pi * x / 2) * (1 - x * x) / np.where(x == 0, 1, x))
    # At x = 1 exactly the limit is 4 / pi.
    return np.where(np.abs(1 - x) < 1e-12, 4 / math.pi, out)


def fit_r(degree):
    """The interpolant of R at the Chebyshev points of [0, 1], as monomial coefficients in u, c[0] first."""
    series = cheb.Chebyshev.interpolate(quotient_r, degree, domain=[0, 1])
    return series.convert(kind=poly.Polynomial, domain=[-1, 1], window=[-1, 1]).coef


def g_exact(c):
    """tan(pi c / 2), in double, by its reciprocal above a half."""
    c = np.asarray(c, dtype=F64)
    return np.where(c <= 0.5, np.tan(math.pi * c / 2), 1.0 / np.tan(math.pi * (1 - c) / 2))


def g_fit(c, coef, t):
    """g = c R(c^2) / ((1 - c) (1 + c)), by Horner in t: five or so products and one division."""
    c = np.asarray(c, dtype=t)
    u = c * c
    acc = np.full_like(c, t(coef[-1]))
    for v in reversed(coef[:-1]):
        acc = t(v) + acc * u
    return (c * acc) / ((t(1) - c) * (t(1) + c))


def g_tan(c, t):
    """The designer's way in t, of c: tan(pi f) at f = c / 2, by its reciprocal above a quarter of the rate."""
    f = np.asarray(c, dtype=t) * t(0.5)
    with np.errstate(divide="ignore"):
        return np.where(f <= t(0.25), np.tan(t(math.pi) * f), t(1) / np.tan(t(math.pi) * (t(0.5) - f)))


def q_coefficients(coef):
    """A fit's coefficients in Q2.30."""
    return [int(round(v * 2 ** 30)) for v in coef]


def g_fixed(c, q, rounded=True):
    """g in Q5.26 of c in q31, in integers: u = c^2 in Q0.32, R by Horner in Q2.30 with each product
    floored, and one division of 64 bits by 32, rounded to the nearest (floored, as it was audited,
    where `rounded` is False)."""
    u = (c * c) >> 30
    r = horner_q2_30(q, u)
    d = (1 << 32) - u
    return (((c * r) >> 3) + (d >> 1 if rounded else 0)) // d


def designer_word(f):
    """The fixed-point designer's g of a corner f, a float in cycles per sample: tan in float, by its
    reciprocal above a quarter of the rate, rounded to Q5.26."""
    return int(np.rint(float(g_tan(F32(2) * F32(f), F32)) * 2.0 ** 26))


def control_word(f):
    """The q31 control for a corner f, a float in cycles per sample: 2 f, rounded to the nearest word."""
    return int(np.rint(2.0 * float(F32(f)) * 2.0 ** 31))


def tangent():
    print("== tangent: g = tan(pi c / 2) from a frequency c, a fraction of Nyquist")
    grid = np.concatenate([np.geomspace(C_LOW, 0.5, 200001), 1 - np.geomspace(1 - C_HIGH_FLOAT, 0.5, 200001)])
    grid = np.unique(grid.astype(F32)).astype(F64)             # the c a float holds, so each error is the method's
    exact = g_exact(grid)
    print("  the fit: g = c R(c^2) / ((1 - c) (1 + c)), R interpolated at the Chebyshev points of [0, 1]")
    for degree in (3, 4, 5, 6, 7):
        coef = fit_r(degree)
        dense = np.linspace(0, 1, 400001)
        ideal = np.max(np.abs(np.polyval(coef[::-1], dense) / quotient_r(dense) - 1))
        f32 = np.max(np.abs(g_fit(grid, coef, F32).astype(F64) / exact - 1))
        f64 = np.max(np.abs(g_fit(grid, coef, F64) / exact - 1))
        print(f"  degree {degree}: R within {ideal:.1e} of itself; g in float within {f32:.1e} ({f32 / 2 ** -24:.1f} of 2^-24, "
              f"{cents(1 + f32):.1e} cents), in double {f64:.1e}")
    tan32 = np.max(np.abs(g_tan(grid, F32).astype(F64) / exact - 1))
    print(f"  tan in float, the designer's way, over the same {len(grid)} floats from {C_LOW} to {C_HIGH_FLOAT}: "
          f"within {tan32:.1e} ({tan32 / 2 ** -24:.1f} of 2^-24, {cents(1 + tan32):.1e} cents)")
    coef = fit_r(5)
    same = np.mean(g_fit(grid, coef, F32) == g_tan(grid, F32))
    apart = np.max(np.abs(g_fit(grid, coef, F32).astype(F64) / g_tan(grid, F32).astype(F64) - 1))
    print(f"  the degree-5 fit and tan in float give the same word at {100 * same:.1f}% of the points, "
          f"and are never further apart than {apart:.1e} ({apart / 2 ** -24:.1f} of 2^-24)")
    # A change of g a float cannot make: what one step of c is, in g.
    top = F32(C_HIGH_FLOAT)
    print(f"  at the top of float's range c = {float(top):.6f}: g = {float(g_tan(top, F32)):.1f}, and one step of c "
          f"(2^-24) moves g by {float(g_exact(float(top) + 2 ** -24) / g_exact(float(top)) - 1):.1e} of itself")

    print("  fixed point: c in q31, g in Q5.26, R's coefficients in Q2.30")
    rng = np.random.default_rng(7)
    lo, hi = int(C_LOW * 2 ** 31), int(C_HIGH_FIXED * 2 ** 31)
    words = np.unique(np.concatenate([np.geomspace(lo, hi, 150000).astype(np.int64), rng.integers(lo, hi, 150000), [lo, hi]]))
    for degree, rounded in ((4, True), (5, False), (5, True), (6, True)):
        q = q_coefficients(fit_r(degree))
        worst_lsb, worst_low, worst_rel, total, count = 0.0, 0.0, 0.0, 0.0, 0
        for c in words:
            c = int(c)
            exact_g = float(g_exact(c / 2 ** 31)) * 2 ** 26
            got = g_fixed(c, q, rounded)
            worst_lsb = max(worst_lsb, abs(got - exact_g))
            if c <= 2 ** 30:
                worst_low = max(worst_low, abs(got - exact_g))
                total, count = total + got - exact_g, count + 1
            else:
                worst_rel = max(worst_rel, abs(got / exact_g - 1))
        print(f"  degree {degree}, the quotient {'rounded' if rounded else 'floored'}: over {len(words)} words from {C_LOW} to "
              f"{C_HIGH_FIXED:.9g}, within {worst_low:.2f} LSB of Q5.26 of tan up to a quarter of the rate (g at most 1), "
              f"{total / count:+.3f} in the mean, and {worst_lsb:.2f} LSB above it, which is {worst_rel:.1e} of g there")
    q = q_coefficients(fit_r(5))
    for low, high in ((1e-4, 1e-3), (1e-3, 1e-2), (1e-2, 0.1), (0.1, 0.25), (0.25, 0.49)):
        corners = np.unique(np.geomspace(low, high, 20000).astype(F32))
        same = {r: 0 for r in (False, True)}
        apart = {r: 0 for r in (False, True)}
        for f in corners:
            his = designer_word(f)
            for r in (False, True):
                mine = g_fixed(control_word(f), q, r)
                same[r] += mine == his
                apart[r] = max(apart[r], abs(mine - his))
        print(f"  the fit's word against the designer's, {len(corners)} float corners from {low:g} to {high:g} of the rate: the same at "
              f"{100 * same[True] / len(corners):.1f}% and at most {apart[True]} LSB apart with the quotient rounded; "
              f"{100 * same[False] / len(corners):.1f}% and {apart[False]} floored")
    q = q_coefficients(fit_r(5))
    print(f"  the largest word, {hi}, at c = {C_HIGH_FIXED:.9g}: g = {g_fixed(hi, q) / 2 ** 26:.3f} (below 32); "
          f"the smallest, at c = {C_LOW}: {g_fixed(lo, q)} LSB, where one step of Q5.26 is "
          f"{cents(1 + 1 / g_fixed(lo, q)):.2f} cents")
    mono = all(g_fixed(int(c), q) <= g_fixed(int(c) + 1, q) for c in words)
    print(f"  it never falls from a word to the next, at each of those words: {mono}")
    apart_lsb, apart_rel = 0, 0.0
    for c in words[::50]:
        mine, his = g_fixed(int(c), q), int(round(float(g_tan(F32(c / 2 ** 31), F32)) * 2 ** 26))
        apart_lsb, apart_rel = max(apart_lsb, abs(mine - his)), max(apart_rel, abs(mine / his - 1))
    top = C_HIGH_FIXED
    print(f"  against the designer's word, tan in float of the float nearest c, rounded to Q5.26: at most {apart_lsb} LSB apart, "
          f"{apart_rel:.1e} of the word ({cents(1 + apart_rel):.1e} cents); a float holds c to 2^-25 near 1, which at c = {top:.9g} "
          f"is {float(g_exact(top + 2 ** -25) - g_exact(top)) * 2 ** 26:.0f} LSB of g")

    print("  a fit over octaves: log2 g - o, o = log2 c, which is log2(pi / 2) far below Nyquist and has no bound at it")
    for top in (C_HIGH_FIXED, C_HIGH_FLOAT):
        o_lo, o_hi = math.log2(C_LOW), math.log2(top)

        def curve(o):
            return np.log2(g_exact(2.0 ** np.asarray(o))) - np.asarray(o)
        dense = np.linspace(o_lo, o_hi, 200001)
        line = []
        for degree in (8, 16, 32, 64):
            series = cheb.Chebyshev.interpolate(curve, degree, domain=[o_lo, o_hi])
            line.append(f"degree {degree}: {1200 * np.max(np.abs(series(dense) - curve(dense))):.2g} cents")
        print(f"    one polynomial from c = {C_LOW} to {top:.9g}: " + "; ".join(line))
    seg = []
    for a, b in ((-12.3, -4), (-4, -2), (-2, -1), (-1, math.log2(C_HIGH_FIXED))):
        dense = np.linspace(a, b, 20001)
        for degree in range(1, 40):
            series = cheb.Chebyshev.interpolate(lambda o: np.log2(g_exact(2.0 ** np.asarray(o))) - np.asarray(o), degree, domain=[a, b])
            if 1200 * np.max(np.abs(series(dense) - (np.log2(g_exact(2.0 ** dense)) - dense))) < 1e-3:
                seg.append(f"[{a:.1f}, {b:.2f}] degree {degree}")
                break
    print("    in four pieces to a thousandth of a cent: " + "; ".join(seg) + ", and then an exp2 of the sum")


# --- 4. The filter's states under a control --------------------------------------------------------

def derived(g, k):
    a1 = 1.0 / (1.0 + g * (g + k))
    return a1, g * a1


def frame(g, k, ic1, ic2, v0):
    a1, a2 = derived(g, k)
    v1 = a1 * ic1 + a2 * (v0 - ic2)
    v2 = ic2 + g * v1
    return 2.0 * v1 - ic1, 2.0 * v2 - ic2


def steady_sum(g, k):
    """The largest a state reaches at a g that does not move, for an input within 1: the sum of the
    magnitudes of its impulse response, in blocks by the transition's power."""
    a1, a2 = derived(g, k)
    a = np.array([[2 * a1 - 1, -2 * a2], [2 * g * a1, 1 - 2 * g * a2]])
    block = np.empty((2048, 2))
    x = np.array([2 * a2, 2 * g * a2])
    for n in range(2048):
        block[n] = x
        x = a @ x
    step = np.linalg.matrix_power(a, 2048).T
    total = np.zeros(2)
    while True:
        part = np.abs(block).sum(axis=0)
        total += part
        if part.max() < 1e-12 * total.max():
            return float(total.max())
        block = block @ step


def hardest_control(lo, hi, q, rungs=9, grid=8192):
    """The largest state a control inside [lo, hi] (of Nyquist) and an input within 1 can reach from
    rest, one section: value iteration on the adjoint over the direction of the functional, over
    every sequence of `rungs` values of g and both signs of the input. What is returned is the
    policy's sequence run forward through frame(), not the iteration's own value."""
    k = 1.0 / q
    ladder = np.geomspace(float(g_exact(lo)), float(g_exact(hi)), rungs)
    mats, ins = [], []
    for g in ladder:
        a1, a2 = derived(float(g), k)
        mats.append(np.array([[2 * a1 - 1, -2 * a2], [2 * g * a1, 1 - 2 * g * a2]]))
        ins.append(np.array([2 * a2, 2 * g * a2]))
    theta = (np.arange(grid) + 0.5) * math.pi / grid
    w = np.stack([np.cos(theta), np.sin(theta)], axis=1)
    gain, nxt, scale = [], [], []
    for a, b in zip(mats, ins):
        gain.append(np.abs(w @ b))
        w2 = w @ a
        scale.append(np.hypot(w2[:, 0], w2[:, 1]))
        ang = np.mod(np.arctan2(w2[:, 1], w2[:, 0]), math.pi)
        nxt.append(np.minimum((ang / math.pi * grid).astype(int), grid - 1))
    value = np.zeros(grid)
    for _ in range(200000):
        new = np.max([gn + sc * value[nx] for gn, sc, nx in zip(gain, scale, nxt)], axis=0)
        done = np.max(np.abs(new - value)) < 1e-10 * np.max(new)
        value = new
        if done:
            break
    policy = np.argmax([gn + sc * value[nx] for gn, sc, nx in zip(gain, scale, nxt)], axis=0)
    best = 0.0
    for j in (0, 1):
        v = np.array([1.0, 0.0]) if j == 0 else np.array([0.0, 1.0])
        seq = []
        for _ in range(60000):
            if math.hypot(v[0], v[1]) < 1e-13:
                break
            i = min(int(math.fmod(math.atan2(v[1], v[0]) + 2 * math.pi, math.pi) / math.pi * grid), grid - 1)
            c = int(policy[i])
            seq.append((c, 1.0 if float(v @ ins[c]) >= 0 else -1.0))
            v = v @ mats[c]
        ic1 = ic2 = 0.0
        for c, sign in reversed(seq):
            ic1, ic2 = frame(float(ladder[c]), k, ic1, ic2, sign)
        best = max(best, abs(ic1) if j == 0 else abs(ic2))
    return best


def steady_worst(lo, hi, q):
    """The largest steady sum over a range (of Nyquist): 601 corners, and the rate's fractions inside it."""
    k = 1.0 / q
    corners = list(np.geomspace(lo, hi, 601)) + [2 * f for f in rate_fractions(24) if lo < 2 * f < hi]
    return max(steady_sum(float(g_exact(c)), k) for c in corners)


def states():
    print("== states: one section, its g set every frame by a control, an input within 1")
    rng = np.random.default_rng(11)
    worst = -math.inf
    for _ in range(400):
        ic1, ic2 = rng.uniform(-1.0, 1.0, 2)
        k = 10.0 ** rng.uniform(-2.0, math.log10(16.0))
        for _ in range(500):
            g = float(g_exact(10.0 ** rng.uniform(math.log10(C_LOW), math.log10(C_HIGH_FLOAT))))
            before = ic1 * ic1 + ic2 * ic2
            ic1, ic2 = frame(g, k, ic1, ic2, 0.0)
            worst = max(worst, (ic1 * ic1 + ic2 * ic2 - before) / before)
    print(f"  no input, a new g every frame anywhere in float's range, 200,000 frames: ic1^2 + ic2^2 grows by at most "
          f"{worst:.1e} of itself")
    print(f"  the search's own check, a ladder of one g (0.3 of Nyquist, Q 2): steady {steady_sum(float(g_exact(0.3)), 0.5):.6f}, "
          f"reached {hardest_control(0.3, 0.3, 2.0, rungs=1):.6f}")
    print("  the largest state, in full scales, by the range the control moves over and the section's Q:")
    print("    range (of Nyquist)        Q   steady, worst g   two ends by turns   noise   sine at fs/4   the hardest control found")
    for lo, hi in ((C_LOW, 0.98), (0.01, 0.5), (0.02, 0.08), (0.2, 0.8), (0.25, 0.45), (0.42, 0.49), (0.44, 0.49),
                   (0.46, 0.498), (C_LOW, 0.498), (0.05, 0.498), (0.4, 0.56), (C_LOW, 0.58), (0.3, 0.33), (0.3, 0.34),
                   (0.6, 0.664), (C_LOW, 0.664)):
        for q in (0.7071, 20.0, 100.0):
            k = 1.0 / q
            g_lo, g_hi = float(g_exact(lo)), float(g_exact(hi))
            steady = steady_worst(lo, hi, q)
            frames = 60000
            x = rng.uniform(-1.0, 1.0, frames)
            tops = []
            for kind in ("turns", "noise", "sine"):
                ic1 = ic2 = top = 0.0
                for n in range(frames):
                    if kind == "turns":
                        g = g_lo if n % 2 == 0 else g_hi
                    elif kind == "noise":
                        g = float(g_exact(10.0 ** rng.uniform(math.log10(lo), math.log10(hi))))
                    else:
                        mid, half = (math.log2(lo) + math.log2(hi)) / 2, (math.log2(hi) - math.log2(lo)) / 2
                        g = float(g_exact(2.0 ** (mid + half * math.sin(math.pi / 2 * n + 0.3))))
                    ic1, ic2 = frame(g, k, ic1, ic2, float(x[n]))
                    top = max(top, abs(ic1), abs(ic2))
                tops.append(top)
            hardest = hardest_control(lo, hi, q)
            print(f"    {lo:<7g} to {hi:<7g}  {q:7.4g}   {steady:12.2f}   {tops[0]:14.1f}   {tops[1]:6.1f}   {tops[2]:10.1f}   "
                  f"{hardest:12.2f} ({100 * (hardest / steady - 1):+.1f} %)")


# --- 5. What a fixed-point make() counts over a range ----------------------------------------------

def cascade_sums(words, size=4096):
    """The sums of magnitudes of the impulse responses to each section's states and joints: the larger
    state's and the larger joint's. A block of `size` frames is made by doubling, and the rest by
    its transition's power."""
    n = len(words)
    eye = np.eye(2 * n)
    a = np.zeros((2 * n, 2 * n))
    b = np.zeros(2 * n)
    feed = np.zeros(2 * n)                     # what reaches this section's input, of the states before it
    through = 1.0                              # and of the stage's input
    joints_c, joints_d = [], []
    for i, (g, k, m0, m1, m2, a1, a2) in enumerate(words):
        v1 = a1 * eye[2 * i] - a2 * eye[2 * i + 1] + a2 * feed
        v1_in = a2 * through
        v2 = eye[2 * i + 1] + g * v1
        v2_in = g * v1_in
        a[2 * i] = 2 * v1 - eye[2 * i]
        a[2 * i + 1] = 2 * v2 - eye[2 * i + 1]
        b[2 * i], b[2 * i + 1] = 2 * v1_in, 2 * v2_in
        feed = m0 * feed + m1 * v1 + m2 * v2
        through = m0 * through + m1 * v1_in + m2 * v2_in
        joints_c.append(feed.copy())
        joints_d.append(through)
    c = np.array(joints_c)
    block = np.empty((size, 2 * n))
    block[0] = b
    power, done = a.copy(), 1
    while done < size:
        block[done:2 * done] = block[:done] @ power.T
        power, done = power @ power, 2 * done
    step = power.T
    state_total = np.zeros(2 * n)
    joint_total = np.abs(np.array(joints_d))
    while True:
        part = np.abs(block).sum(axis=0)
        state_total += part
        joint_total += np.abs(block @ c.T).sum(axis=0)
        if part.max() < 1e-12 * state_total.max():
            break
        block = block @ step
    return float(state_total.max()), (float(joint_total[:-1].max()) if n > 1 else 0.0)


def rate_fractions(largest):
    """The rate's fractions p / q below a half, in lowest terms, q at most `largest`, ascending."""
    return sorted({p / q for q in range(3, largest + 1) for p in range(1, (q + 1) // 2) if math.gcd(p, q) == 1})


def fraction_denominators(largest):
    """Each of rate_fractions(largest)'s denominator in lowest terms."""
    return np.array([min(q for q in range(3, largest + 1) if abs(f * q - round(f * q)) < 1e-9) for f in rate_fractions(largest)])


FRACTIONS, SIDE, PER_OCTAVE = 24, 2.0 ** (1.0 / 64.0), 2


def fraction_corners(largest, times=1.0):
    """The corners at which a row's g is the tangent of one of the rate's fractions to `largest`ths, the
    row's g being `times` the corner's tangent: the fractions themselves where `times` is 1, which it
    is for every response but a shelf."""
    return [math.atan(math.tan(math.pi * f) / times) / math.pi for f in rate_fractions(largest)]


def count_points(lo, hi, largest=FRACTIONS, times=1.0):
    """The corners, in cycles per sample, a fixed-point make() counts at over a range (design 6.5): its
    two ends; two to the octave below the upper one; and each corner at which the row's g is the tangent
    of one of the rate's fractions to `largest`ths, with the corners a 64th of an octave either side of
    it, where each of the three is inside the range. Such a corner just outside the range gives its
    side point inside it. `times` is what the row's g is of the corner's tangent: 1 but for a shelf."""
    points = {lo, hi}
    j = 1
    while hi * 2.0 ** (-j / PER_OCTAVE) > lo:
        points.add(hi * 2.0 ** (-j / PER_OCTAVE))
        j += 1
    for f in fraction_corners(largest, times):
        points.update(v for v in (f / SIDE, f, f * SIDE) if lo < v < hi)
    return sorted(points)


# A design the searches try: its response, sections, Q (one section's), resonance (a cascade's), morph
# position and gain in dB (a shelf's).
SHELVES = [(r, 1, 50.0, 0.0, 0.0, db) for r in ("high_shelf", "low_shelf") for db in (6.0, 12.0, 24.0, -6.0, -12.0, -24.0)]
RANGE_CASES = ([("lowpass", 1, q, 0.0, 0.0, 0.0) for q in (0.7071, 4.0, 25.0, 100.0)]
               + [(r, n, 0.7071, res, 0.0, 0.0) for r in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak")
                  for n in (2, 4) for res in (0.0, 1.0)]
               + [("morph", n, 0.7071, 1.0, pos, 0.0) for n in (2, 4) for pos in (0.125, 0.5)]
               + SHELVES)
DENSE_PER_OCTAVE, DENSE_LOW, DENSE_HIGH = 1920, 0.002, 0.49
G_LOW_FIXED, G_HIGH_FIXED = 3.1415e-4, 31.9      # detail::k_svf_g_low and k_svf_g_high of svf_design.h, fixed point's


def dense_grid(low=DENSE_LOW):
    count = int(math.floor(math.log2(DENSE_HIGH / low) * DENSE_PER_OCTAVE))
    return DENSE_HIGH * 2.0 ** (-np.arange(count, -1, -1) / DENSE_PER_OCTAVE)      # ascending, to DENSE_HIGH


def range_design(case, f):
    response, sections, q, resonance, position, gain_db = case
    return svf.design(response, float(f), sections, q, resonance, gain_db, position)


def row_times(case):
    """What the row's g is of its corner's tangent, by the filter's model: 1, or a shelf's sqrt(A) or its inverse."""
    return range_design(case, 0.1)[0][0] / math.tan(math.pi * 0.1)


def allowed_top(case, grid):
    """The last corner of the grid at which a fixed-point make() takes the row's g (a shelf's passes 31.9 below 0.49)."""
    return int(np.searchsorted(row_times(case) * np.tan(math.pi * grid), G_HIGH_FIXED, side="right")) - 1


SIDES = (1 / SIDE, 1.0, SIDE)


def range_work(case, low=DENSE_LOW):
    """One design's sums at every corner of the dense grid; at each fraction of the row's g and its two
    sides; and at each fraction of the corner and its two sides, the count as it was audited the second
    time, which is the same count for every response but a shelf."""
    dense = np.array([cascade_sums(range_design(case, f)) for f in dense_grid(low)])
    times = row_times(case)
    by_row = np.array([[cascade_sums(range_design(case, f * s)) for s in SIDES] for f in fraction_corners(32, times)])
    if abs(times - 1.0) < 1e-12:
        return dense, by_row, by_row
    by_corner = np.array([[cascade_sums(range_design(case, f * s)) for s in SIDES] for f in rate_fractions(32)])
    return dense, by_row, by_corner


def counted_over(grid, dense, at, corners, denominators, first, last, largest, outside):
    """The count's largest sums over the range from grid[first] to grid[last]: its two ends, two to the octave
    below the upper one (taken on the grid), and the fractions' corners to `largest`ths with their sides;
    `outside` counts a side point inside the range whether or not its fraction's corner is."""
    lo, hi = grid[first], grid[last]
    counted = np.maximum(dense[first], dense[last])
    for j in range(last - DENSE_PER_OCTAVE // PER_OCTAVE, first, -DENSE_PER_OCTAVE // PER_OCTAVE):
        counted = np.maximum(counted, dense[j])
    ok = denominators <= largest
    inside = ok & (corners > lo) & (corners < hi)
    for column, scale in enumerate(SIDES):
        where = ok & (corners * scale > lo) & (corners * scale < hi) & (inside | outside)
        if where.any():
            counted = np.maximum(counted, at[where, column].max(axis=0))
    return counted


def range_():
    print("== range: the sums a fixed-point make() counts, across the range a control moves over")
    print("  one section's larger state sum by its corner (cycles per sample), in full scales (the limit is 180):")
    corners = (1e-4, 1e-3, 0.01, 0.05, 0.1, 0.2, 0.24, 0.25, 0.26, 0.3, 0.4, 0.45, 0.49)
    print("        Q " + " ".join(f"{f:>8g}" for f in corners))
    for q in (0.5, 0.7071, 2.0, 10.0, 40.0, 93.0, 100.0):
        row = [cascade_sums(svf.design("lowpass", f, 1, q))[0] for f in corners]
        print(f"  {q:7.4g} " + " ".join(f"{v:8.2f}" for v in row))
    for q in (4.0, 25.0, 100.0):
        for f in (1 / 4, 1 / 3, 1 / 6, 1 / 8, 1 / 23, 1 / 24, 1 / 26, 1 / 40):
            peak = cascade_sums(svf.design("lowpass", f, 1, q))[0]
            near = [cascade_sums(svf.design("lowpass", f * 2.0 ** (s / 64.0), 1, q))[0] for s in (-4.0, -1.0, 1.0, 4.0)]
            print(f"  Q {q:g} at 1/{round(1 / f)} of the rate: {peak:.2f}; a 64th of an octave either side {near[1]:.2f} and {near[2]:.2f}, "
                  f"a 16th {near[0]:.2f} and {near[3]:.2f}")

    grid = dense_grid()
    steps = len(grid) - 1
    fractions = np.array(rate_fractions(32))
    denominators = fraction_denominators(32)
    print(f"  a search of {DENSE_PER_OCTAVE} corners to the octave from {DENSE_LOW} to {DENSE_HIGH} of the rate, {len(grid)} corners, of "
          f"{len(RANGE_CASES)} designs, against counts over 20,000 ranges of a 16th of an octave to all of it:")
    with multiprocessing.Pool(4) as pool:
        found = pool.map(range_work, RANGE_CASES)
    rng = np.random.default_rng(3)
    ranges = []
    for _ in range(20000):
        width = int(rng.uniform(DENSE_PER_OCTAVE / 16, steps))
        first = int(rng.integers(0, steps - width + 1))
        ranges.append((first, first + width))

    def miss(dense, at, corners, first, last, largest, outside):
        """How far the dense search's largest is above the count's."""
        counted = counted_over(grid, dense, at, corners, denominators, first, last, largest, outside)
        top = dense[first:last + 1].max(axis=0)
        return float(np.max(np.where(counted > 0, top / np.where(counted > 0, counted, 1.0) - 1, 0.0)))

    # A form: its name, the fractions' largest denominator, whether a side point counts without its fraction, and
    # whether the fractions are of the row's g (the count) or of the control's corner (as audited the second time).
    forms = (("the two ends and two to the octave, as first audited", 0, False, True),
             ("with the fractions to 12ths inside the range, a 64th either side", 12, False, True),
             ("to 24ths inside the range", 24, False, True),
             ("to 24ths, a side point inside the range counted whether or not its fraction is, the fractions the "
              "corner's: as audited the second time", 24, True, False),
             ("the same, the fractions the row's g's: the count", 24, True, True),
             ("to 32nds, the same way", 32, True, True))
    families = (("one section, Q 0.7071 to 100", lambda c: c[1] == 1 and c[5] == 0.0),
                ("cascades at resonance 0", lambda c: c[1] > 1 and c[3] == 0.0),
                ("cascades at resonance 1", lambda c: c[1] > 1 and c[3] == 1.0 and c[0] != "morph"), ("morph cascades", lambda c: c[0] == "morph"),
                ("shelves of 6, 12 and 24 dB either way, Q 50", lambda c: c[5] != 0.0))
    worst = {}
    for case, (dense, by_row, by_corner) in zip(RANGE_CASES, found):
        top = allowed_top(case, grid)
        mine = [(first, min(last, top)) for first, last in ranges if min(last, top) - first >= DENSE_PER_OCTAVE // 16]
        row_corners = np.array(fraction_corners(32, row_times(case)))
        for name, largest, outside, of_row in forms:
            at, corners = (by_row, row_corners) if of_row else (by_corner, fractions)
            worst[(case, name)] = max(miss(dense, at, corners, first, last, largest, outside) for first, last in mine)
    for name, _, _, _ in forms:
        line = "; ".join(f"{label} {100 * max(worst[(c, name)] for c in RANGE_CASES if pick(c)):.2f} %" for label, pick in families)
        print(f"    {name}: the search finds a sum above the count's largest by at most: {line}")
    print(f"    (a shelf's ranges end where its row's g is {G_HIGH_FIXED}, the makers' bound in fixed point)")

    print("  what the count costs, by the model's measure of a point's length, its design's tail to a millionth (frames):")
    for lo, hi in ((1e-4, 0.49), (1e-3, 0.49), (0.01, 0.49), (0.03, 0.49), (0.1, 0.4), (0.2, 0.3), (0.02, 0.08), (1e-4, 1e-3), (0.24, 0.26)):
        line = []
        for q in (0.7071, 100.0):
            tails = [svf.tail_bound(svf.design("lowpass", f, 1, q), math.log(1e6)) for f in count_points(lo, hi)]
            old = [svf.tail_bound(svf.design("lowpass", f, 1, q), math.log(1e6)) for f in count_points(lo, hi, 2)]
            line.append(f"Q {q:g}: {sum(tails)} frames, {sum(tails) / max(tails):.2f} times its longest point's "
                        f"({sum(old) / max(old):.2f} without the fractions, which add {sum(tails) - sum(old)} frames)")
        print(f"    {lo:g} to {hi:g} of the rate, {len(count_points(lo, hi))} points ({len(count_points(lo, hi, 2))} without the "
              f"fractions): " + "; ".join(line))
    for q, f in ((100.0, 1e-4), (100.0, 0.01), (20.0, 0.01), (20.0, 0.4)):
        words = svf.design("lowpass", f, 1, q)
        print(f"  the frames make() counts for a low-pass of Q {q:g} at {f:g}: {svf.tail_bound(words, math.log(1e6))}")
    print(f"  the fractions to {FRACTIONS}ths below a half: {len(rate_fractions(FRACTIONS))}, the lowest 1/{FRACTIONS}")


# --- 5b. The Promise: does a range the count accepts hold a corner past a limit? ---------------------

# The margin `promise` tests is S44's, 1/32. What it found is why the design's margin is 1/16 (S75), and the section
# is left testing 1/32: it is the evidence that choice was made on.
PROMISE_LOW, MARGIN = 0.02, 1.0 / 32.0
FORMAT_LIMITS = (("q31", 180.0, 64.0), ("q15", 45.0, 16.0))      # a state's and a joint's, in full scales
PROMISE_STEPS = (1, 2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256, 384, 512, 768, 960, 1920)


def promise_cases():
    """The designs `promise` tries beyond `range`'s: morphs at every 16th of a position and three more, and at
    every hundredth about those three; cascades at resonances between 0 and 1; one section at four Q; and the
    shelves at a higher Q."""
    positions = sorted({j / 16 for j in range(1, 16)} | {0.08, 0.34, 0.47})
    cases = [("morph", n, 0.7071, res, pos, 0.0) for n in (2, 4) for pos in positions for res in (0.9, 0.97, 1.0)]
    about = sorted({round(centre + j / 100, 2) for centre in (0.08, 0.34, 0.47) for j in range(-3, 4)} - set(positions) - {0.5})
    cases += [("morph", n, 0.7071, res, pos, 0.0) for n in (2, 4) for pos in about for res in (0.97, 1.0)]
    cases += [(r, n, 0.7071, res, 0.0, 0.0) for r in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak")
              for n in (2, 4) for res in (0.25, 0.5, 0.75, 0.9, 0.97)]
    cases += [("lowpass", 1, q, 0.0, 0.0, 0.0) for q in (2.0, 10.0, 50.0, 91.0)]
    cases += [(r, 1, 91.0, 0.0, 0.0, db) for r, _, _, _, _, db in SHELVES]
    return cases


def promise_family(case):
    response, sections, _, _, _, gain_db = case
    if gain_db != 0.0:
        return "shelves, one section"
    if sections == 1:
        return "one section"
    return f"{'morphs' if response == 'morph' else 'the six responses'}, {sections} sections"


def promise_name(case):
    response, sections, q, resonance, position, gain_db = case
    if sections == 1:
        return f"{response}, Q {q:g}" + (f", {gain_db:+g} dB" if gain_db != 0.0 else "")
    return f"{response}, {sections} sections, resonance {resonance:.6g}" + (f", position {position:g}" if response == "morph" else "")


def promise_ranges(grid, dense, corners):
    """The ranges a design is tried over, as pairs of the grid's indices: 20,000 at random, of a 16th of an
    octave to the whole grid, and about each place the sums stand highest beside a counted fraction (and
    the highest of all) every pair of PROMISE_STEPS below and above it."""
    steps = len(grid) - 1
    rng = np.random.default_rng(5)
    ranges = []
    for _ in range(20000):
        width = int(rng.uniform(DENSE_PER_OCTAVE / 16, steps))
        first = int(rng.integers(0, steps - width + 1))
        ranges.append((first, first + width))
    peaks = set()
    for column in (0, 1):
        peaks.add(int(dense[:, column].argmax()))
        for f in corners:
            if grid[0] < f < grid[-1]:
                near = int(np.searchsorted(grid, f))
                a, b = max(near - DENSE_PER_OCTAVE // 32, 0), min(near + DENSE_PER_OCTAVE // 32, steps)
                peaks.add(a + int(dense[a:b + 1, column].argmax()))
    for peak in sorted(peaks):
        for below in PROMISE_STEPS:
            for above in PROMISE_STEPS:
                if peak - below >= 0 and peak + above <= steps:
                    ranges.append((peak - below, peak + above))
    return ranges


def promise_work(case):
    """One design over its ranges: for its states and for its joints, the range in which the search's largest
    sum stands furthest above the count's; and, for each format, the first range the count accepts (each of
    its two largest, raised by the margin, within its limit) in which a sum of the search passes a limit."""
    grid = dense_grid(PROMISE_LOW)
    dense, by_row, _ = range_work(case, PROMISE_LOW)
    corners = np.array(fraction_corners(32, row_times(case)))
    denominators = fraction_denominators(32)
    top_index = allowed_top(case, grid)
    worst = [(0.0, None), (0.0, None)]
    broken = {name: None for name, _, _ in FORMAT_LIMITS}
    count = 0
    for first, last in promise_ranges(grid, dense, corners[denominators <= FRACTIONS]):
        last = min(last, top_index)
        if last <= first:
            continue
        count += 1
        counted = counted_over(grid, dense, by_row, corners, denominators, first, last, FRACTIONS, True)
        part = dense[first:last + 1]
        top = part.max(axis=0)
        for column in (0, 1):
            if counted[column] > 0 and top[column] / counted[column] - 1 > worst[column][0]:
                at = first + int(part[:, column].argmax())
                worst[column] = (float(top[column] / counted[column] - 1),
                                 (float(grid[first]), float(grid[last]), float(grid[at]), float(counted[column]), float(top[column])))
        for name, state_limit, joint_limit in FORMAT_LIMITS:
            limits = np.array([state_limit, joint_limit])
            if broken[name] is None and np.all(counted * (1 + MARGIN) <= limits) and np.any(top > limits):
                column = int(np.argmax(top / limits))
                at = first + int(part[:, column].argmax())
                broken[name] = (column, float(grid[first]), float(grid[last]), float(grid[at]), float(counted[column]), float(top[column]))
    return {"case": case, "worst": worst, "broken": broken, "ranges": count}


def promise_tune(task):
    """A design as `case` but for its damping (a cascade's resonance, one section's Q), set so that the sum that
    stood furthest above the count's stands at `target` at the same corner: by bisection, the sum rising with
    either. None where it does not reach the target, or stands above it at any damping tried."""
    case, column, corner, target = task
    response, sections, q, resonance, position, gain_db = case

    def with_damping(v):
        return (response, sections, v, resonance, position, gain_db) if sections == 1 else (response, sections, q, v, position, gain_db)

    def peak(v):
        return max(cascade_sums(range_design(with_damping(v), corner * 2.0 ** (j / DENSE_PER_OCTAVE)))[column] for j in range(-4, 5))

    low, high = (0.5, 100.0) if sections == 1 else (0.0, 1.0)
    if peak(high) < target or peak(low) > target:
        return None
    for _ in range(40):
        mid = (low + high) / 2
        low, high = (mid, high) if peak(mid) < target else (low, mid)
    return with_damping(high)


def promise():
    print("== promise: is there a range the count accepts with a steady corner inside it whose sum passes a limit?")
    cases = promise_cases()
    grid = dense_grid(PROMISE_LOW)
    with multiprocessing.Pool(4) as pool:
        found = pool.map(promise_work, cases)
        print(f"  {len(cases)} designs, each over {DENSE_PER_OCTAVE} corners to the octave from {PROMISE_LOW} to {DENSE_HIGH} of the rate "
              f"({len(grid)} corners) and {min(r['ranges'] for r in found)} to {max(r['ranges'] for r in found)} ranges: 20,000 at random and, "
              f"about each place the sums stand highest beside a counted fraction, every pair of {len(PROMISE_STEPS)} distances "
              f"from a 1920th of an octave to an octave below and above it")
        print("  how far the search's largest sum stands above the count's, at most, by family (a state's; a joint's), and where:")
        families = []
        for r in found:
            if promise_family(r["case"]) not in families:
                families.append(promise_family(r["case"]))
        kinds = ("state", "joint")
        for family in families:
            mine = [r for r in found if promise_family(r["case"]) == family]
            line = []
            for column in (0, 1):
                best = max(mine, key=lambda r: r["worst"][column][0])
                miss, where = best["worst"][column]
                if where is None:
                    line.append(f"{kinds[column]}s: none")
                    continue
                lo, hi, at, counted, top = where
                line.append(f"{kinds[column]}s {100 * miss:.2f} % ({promise_name(best['case'])}, over {lo:.5f} to {hi:.5f}: "
                            f"{top:.2f} at {at:.5f}, the count's largest {counted:.2f})")
            past = sum(1 for r in mine if max(r["worst"][0][0], r["worst"][1][0]) > MARGIN)
            print(f"    {family}, {len(mine)} designs, {past} of them past 1/32: " + "; ".join(line))
        every = max(max(r["worst"][0][0], r["worst"][1][0]) for r in found)
        print(f"  the largest of all: {100 * every:.2f} %; designs past 1/32: "
              f"{sum(1 for r in found if max(r['worst'][0][0], r['worst'][1][0]) > MARGIN)} of {len(found)}; past 1/16: "
              f"{sum(1 for r in found if max(r['worst'][0][0], r['worst'][1][0]) > 1 / 16)}")
        direct = [(r, name) for r in found for name, _, _ in FORMAT_LIMITS if r["broken"][name] is not None]
        print(f"  of those designs as they stand, an accepted range with a sum past a limit: {len(direct)}")
        for r, name in direct:
            column, lo, hi, at, counted, top = r["broken"][name]
            print(f"    {name}: {promise_name(r['case'])}, over {lo:.5f} to {hi:.5f}: the count's largest {kinds[column]} sum {counted:.3f}, "
                  f"raised by 1/32 {counted * (1 + MARGIN):.3f}; the search's {top:.3f} at {at:.5f}")

        # The second stage: each design past the margin, its damping set so that its sum stands just past a limit.
        tasks, labels = [], []
        for r in found:
            for column in (0, 1):
                miss, where = r["worst"][column]
                if miss > MARGIN:
                    for name, state_limit, joint_limit in FORMAT_LIMITS:
                        limit = (state_limit, joint_limit)[column]
                        tasks.append((r["case"], column, where[2], limit * (1 + (miss - MARGIN) / 2)))
                        labels.append((name, column, limit))
        tuned = pool.map(promise_tune, tasks)
        again = [(t, label) for t, label in zip(tuned, labels) if t is not None]
        print(f"  each design past 1/32, its damping set (a cascade's resonance, one section's Q) so that the sum that passed "
              f"stands just above a format's limit: {len(tasks)} to try, {len(again)} that reach the limit")
        results = pool.map(promise_work, [t for t, _ in again])
    witnesses = []
    for r, (_, (name, column, limit)) in zip(results, again):
        if r["broken"][name] is not None:
            witnesses.append((r, name))
    print(f"  of those, an accepted range with a sum past a limit: {len(witnesses)}")
    shown = set()
    for r, name in sorted(witnesses, key=lambda w: -w[0]["broken"][w[1]][5] / w[0]["broken"][w[1]][4]):
        key = (name, promise_family(r["case"]), r["broken"][name][0])
        if key in shown:
            continue
        shown.add(key)
        column, lo, hi, at, counted, top = r["broken"][name]
        limit = [v for n, *v in FORMAT_LIMITS if n == name][0][column]
        print(f"    {name}, limit {limit:g}: {promise_name(r['case'])}, over {lo:.6f} to {hi:.6f} of the rate: the count's largest "
              f"{kinds[column]} sum {counted:.3f}, raised by 1/32 {counted * (1 + MARGIN):.3f}, so accepted; the search's "
              f"{top:.3f} at {at:.6f} ({100 * (top / counted - 1):+.2f} %)")
    if witnesses:
        tuned_worst = max(max(r["worst"][0][0], r["worst"][1][0]) for r in results)
        print(f"  (one witness shown for each format, family and kind of sum; the largest miss among the designs so set "
              f"{100 * tuned_worst:.2f} %)")
    every = max([every] + [max(r["worst"][0][0], r["worst"][1][0]) for r in results])
    print(f"  what margin covers what was found: the largest miss of every design here, set or not, is {100 * every:.2f} %; "
          + "; ".join(f"1/{d} is {100 / d:.3f} %" for d in (32, 16, 8)))
    print("  what a margin costs one section: the largest Q at which a range that holds the corner is accepted, the sum there")

    def largest_q(corner, limit, margin):
        low, high = 0.5, 200.0
        for _ in range(60):
            mid = (low + high) / 2
            low, high = (mid, high) if cascade_sums(svf.design("lowpass", corner, 1, mid))[0] * (1 + margin) <= limit else (low, mid)
        return low
    for name, state_limit, _ in FORMAT_LIMITS:
        for corner, label in ((0.25, "a quarter"), (1 / 3, "a third")):
            line = "; ".join(f"raised by 1/{d}, Q {largest_q(corner, state_limit, 1 / d):.2f}" for d in (32, 16, 8))
            print(f"    {name}, at {label} of the rate: not raised, Q {largest_q(corner, state_limit, 0.0):.2f}; {line}")


# --- 6. The reciprocal under a control --------------------------------------------------------------

def newton():
    print("== newton: when a control lets a1 follow by two Newton steps (the divisor within 2^-8 of the frame before's)")
    corners = (0.001, 0.01, 0.05, 0.1, 0.2, 0.3, 0.4, 0.49)
    for rising in (True, False):
        print(f"  the fastest a control may {'rise' if rising else 'fall'}, in octaves a second at 48 kHz, for the test to pass at "
              f"every frame (any: no fall fails it):")
        print("        Q " + " ".join(f"{f:>9g}" for f in corners))
        for q in (0.5, 0.7071, 10.0, 100.0):
            k = 1.0 / q
            row = []
            for f in corners:
                g = math.tan(math.pi * f)
                d = 1 + g * (g + k)

                def passes(ratio):
                    moved = 1 + g * ratio * (g * ratio + k)
                    return moved <= d * (1 + 2.0 ** -8) if rising else moved >= d * (1 - 2.0 ** -8)
                # The ratio r of g a frame at which d(g r) leaves the test, then of c.
                near, far = 1.0, 1.0
                for _ in range(200):
                    far = far * 2.0 if rising else far / 2.0
                    if not passes(far):
                        break
                if passes(far):
                    row.append(None)
                    continue
                for _ in range(80):
                    mid = math.sqrt(near * far)
                    near, far = (mid, far) if passes(mid) else (near, mid)
                f2 = math.atan(g * near) / math.pi
                row.append(abs(math.log2(f2 / f)) * RATE)
            print(f"  {q:7.4g} " + " ".join(f"{'any':>9s}" if v is None else f"{v:9.0f}" for v in row))
    for label, rate_hz, depth in (("a sine of 5 Hz over +-2 octaves about 0.02", 5.0, 2.0), ("a sine of 100 Hz over +-1 octave about 0.02", 100.0, 1.0),
                                  ("a sine of 1 kHz over +-1 octave about 0.02", 1000.0, 1.0),
                                  ("a sine of 1 kHz over +-1 octave about 0.2", 1000.0, 1.0)):
        centre = 0.2 if label.endswith("0.2") else 0.02
        k, steps, n = 1.0 / 0.7071, 0, 48000
        before = None
        for i in range(n):
            f = min(0.49, centre * 2.0 ** (depth * math.sin(2 * math.pi * rate_hz * i / RATE)))
            g = math.tan(math.pi * f)
            d = 1 + g * (g + k)
            if before is not None and abs(d - before) <= before / 256:
                steps += 1
            before = d
        print(f"  {label}, Q 0.7071: {100 * steps / (n - 1):.1f}% of frames take the two steps")


# --- 7. A shelf's factor, and a new design's range during a ramp ------------------------------------

def shelf():
    print("== shelf: the corners a shelf's control may reach, its row's g being the corner's times or over sqrt(A)")
    # The makers' bounds of a row's g: detail::k_svf_g_low and k_svf_g_high of svf_design.h.
    for name, f_lo, f_hi, g_lo, g_hi in (("float", 1e-4, 0.4999, 3.1415e-4, 3184.0), ("fixed point", 1e-4, 0.49, G_LOW_FIXED, G_HIGH_FIXED)):
        print(f"  {name}: the makers' bounds of a row's g are {g_lo:.6g} to {g_hi:.6g}, and of a corner {f_lo:g} to {f_hi:g} of the rate")
        for db in (6.0, 12.0, 24.0, -6.0, -12.0, -24.0):
            root = 10.0 ** (db / 80.0)                 # sqrt(A), A = 10^(dB / 40)
            for kind, factor in (("high", root), ("low", 1.0 / root)):
                lo, hi = math.atan(g_lo / factor) / math.pi, math.atan(g_hi / factor) / math.pi
                print(f"    a {kind} shelf of {db:+5.1f} dB, factor {factor:.6f}: corners {max(lo, f_lo):.7g} to "
                      f"{min(hi, f_hi):.7g} of the rate")


def ramp_():
    print("== ramp: a new design's range during a ramp of k (4,800 frames), one low-pass section, the largest state in full scales")
    rng = np.random.default_rng(17)
    frames, before, after = 4800, 20000, 20000
    for (q0, hi0), (q1, hi1), asked in (((100.0, 0.2), (0.7071, 0.49), 0.49), ((100.0, 0.2), (0.7071, 0.49), 0.3),
                                         ((0.7071, 0.49), (100.0, 0.2), 0.49), ((20.0, 0.4), (2.0, 0.49), 0.49)):
        k0, k1 = 1.0 / q0, 1.0 / q1
        line = []
        for rule in ("the new range at once", "the two ranges' intersection until the ramp lands", "g ramped beside k, as today"):
            top = 0.0
            for drive in ("noise", "square at the old top", "square at the asked corner"):
                ic1 = ic2 = 0.0
                x = rng.uniform(-1.0, 1.0, before + frames + after)
                for n in range(before + frames + after):
                    t = min(max((n - before + 1) / frames, 0.0), 1.0)
                    k = k0 + (k1 - k0) * t
                    if rule.startswith("g ramped"):
                        g_from, g_to = math.tan(math.pi * min(asked, hi0)), math.tan(math.pi * min(asked, hi1))
                        g = g_from + (g_to - g_from) * t
                    else:
                        if n < before:
                            top_now = hi0
                        elif rule.startswith("the new") or t >= 1.0:
                            top_now = hi1
                        else:
                            top_now = min(hi0, hi1)
                        g = math.tan(math.pi * min(asked, top_now))
                    if drive == "noise":
                        v0 = float(x[n])
                    else:
                        f = min(asked, hi0) if drive.endswith("old top") else asked
                        v0 = 1.0 if math.sin(2 * math.pi * f * n + 0.1) >= 0 else -1.0
                    ic1, ic2 = frame(g, k, ic1, ic2, v0)
                    if n >= before:
                        top = max(top, abs(ic1), abs(ic2))
            line.append(f"{rule}: {top:.1f}")
        steady = [steady_sum(math.tan(math.pi * min(asked, h)), 1.0 / q) for q, h in ((q0, hi0), (q1, hi1))]
        print(f"  from Q {q0:g} over a range to {hi0:g} of the rate to Q {q1:g} over one to {hi1:g}, the control asking {asked:g} "
              f"(steady sums {steady[0]:.1f} before and {steady[1]:.1f} after): " + "; ".join(line))

    def held(k_from, k_to, length, schedule, drive, before=20000, after=20000):
        """The largest state from a ramp's first frame on: k ramps linearly over length frames, the corner each frame is
        schedule(n, t) with n counted from the ramp's first frame (negative before it), the input a square at drive."""
        g_of, ic1, ic2, top = {}, 0.0, 0.0, 0.0
        for n in range(-before, length + after):
            t = min(max((n + 1) / length, 0.0), 1.0)
            corner = schedule(n, t)
            if corner not in g_of:
                g_of[corner] = math.tan(math.pi * corner)
            v0 = 1.0 if math.sin(2 * math.pi * drive * n + 0.1) >= 0 else -1.0
            ic1, ic2 = frame(g_of[corner], k_from + (k_to - k_from) * t, ic1, ic2, v0)
            if n >= 0:
                top = max(top, abs(ic1), abs(ic2))
        return top

    lengths = (4800, 48000, 1 << 20)
    print("  two ranges that do not meet, a square at the held corner, by the ramp's length in frames (a state's limit is 180):")
    for (q0, r0), (q1, r1) in (((100.0, (0.0001, 0.1)), (0.7071, (0.3, 0.4))), ((0.7071, (0.3, 0.4)), (100.0, (0.0001, 0.1)))):
        k0, k1 = 1.0 / q0, 1.0 / q1
        old_end, new_end = (r0[1], r1[0]) if r0[1] < r1[0] else (r0[0], r1[1])
        new_rule = [held(k0, k1, n, lambda m, t: old_end if m < 0 else new_end, new_end) for n in lengths]
        old_rule = [held(k0, k1, n, lambda m, t: new_end if t >= 1.0 else old_end, old_end) for n in lengths]
        print(f"    from Q {q0:g} over {r0[0]:g} to {r0[1]:g} of the rate to Q {q1:g} over {r1[0]:g} to {r1[1]:g}: held at the new "
              f"range's nearest end, {new_end:g}, from the ramp's first frame: " + ", ".join(f"{v:.2f}" for v in new_rule)
              + f"; at the old range's, {old_end:g}, until it lands: " + ", ".join(f"{v:.2f}" for v in old_rule)
              + f" (steady sums: the old Q at {old_end:g} {steady_sum(math.tan(math.pi * old_end), k0):.2f} and at {new_end:g} "
              f"{steady_sum(math.tan(math.pi * new_end), k0):.2f}, the new Q at {old_end:g} "
              f"{steady_sum(math.tan(math.pi * old_end), k1):.2f} and at {new_end:g} {steady_sum(math.tan(math.pi * new_end), k1):.2f})")

    # A design set while a ramp runs: Q 100 over a range to 0.2, then Q 0.7071 over one to 0.49 with a ramp of 2^20 frames, and
    # 64 frames later that design set again. The second ramp starts from the k the first had reached.
    k0, k1, length, again = 1.0 / 100.0, 1.0 / 0.7071, 1 << 20, 64
    k_at = k0 + (k1 - k0) * again / length
    for rule, top_during in (("the two ranges of the ramp that runs, the second design's and the third's", 0.49),
                             ("the intersection of every range set since a ramp last landed", 0.2)):
        first = held(k0, k_at, again, lambda m, t: 0.2, top_during, after=0)
        # The second ramp, from k_at; the state the first 64 frames left is small beside what follows, so it starts from rest
        # on the same square, 20,000 frames of the first ramp's filter ahead of it.
        second = held(k_at, k1, length, lambda m, t: 0.2 if m < 0 else (0.49 if t >= 1.0 else top_during), top_during)
        print(f"  a design set while a ramp runs: Q 100 over a range to 0.2 of the rate, then Q 0.7071 over one to 0.49 with a ramp "
              f"of {length:,} frames, and {again} frames later that design again, the control asking 0.49, a square at the corner "
              f"held; the clamp {rule}: the largest state {max(first, second):.2f}")


# --- 8. The sketch's tables -------------------------------------------------------------------------

def tables():
    coef = fit_r(5)
    q = q_coefficients(coef)
    wide = {degree: [float(v) for v in mp_interpolant(mp_tan_quotient, degree)] for degree in (10, 11)}
    exp2 = [float(v) for v in mp_interpolant(mp_exp2_quotient, EXP2_DEGREE_F64)]
    lines = ["// Written by docs/sketches/control/model.py tables. Throwaway.", "//", "// Copyright 2026 Timothy Place",
             "#ifndef CATENAE_SKETCH_CONTROL_TABLES_H", "#define CATENAE_SKETCH_CONTROL_TABLES_H", "", "#include <array>",
             "#include <cstdint>", "", "namespace sketch {", "",
             "/// R, c[0] first: tan(pi c / 2) = c R(c^2) / ((1 - c) (1 + c)), degree 5.",
             "inline constexpr std::array<double, 6> k_tan_quotient = {{"]
    lines += [f"    {v!r}," for v in coef.tolist()]
    lines += ["}};", "", "/// The same in Q2.30.", "inline constexpr std::array<std::int32_t, 6> k_tan_quotient_q30 = {{"]
    lines += [f"    {v}," for v in q]
    lines += ["}};"]
    for degree, name in ((10, "k_tan_quotient_f64"), (11, "k_tan_quotient_f64_11")):
        lines += ["", f"/// R at degree {degree}, for double: interpolated in mpmath at 50 digits, each coefficient rounded once.",
                  f"inline constexpr std::array<double, {degree + 1}> {name} = {{{{"]
        lines += [f"    {v!r}," for v in wide[degree]]
        lines += ["}};"]
    lines += ["", f"/// r, c[0] first: 2^f = 1 + f r(f) on [0, 1), degree {EXP2_DEGREE_F64}, for double, made the same way.",
              f"inline constexpr std::array<double, {EXP2_DEGREE_F64 + 1}> k_exp2_quotient_f64 = {{{{"]
    lines += [f"    {v!r}," for v in exp2]
    lines += ["}};"]
    for degree in (3, 4, 6, 7):
        lines += ["", f"/// R at degree {degree}, for exhaust's table of the float fit by degree: interpolated in mpmath, rounded once.",
                  f"inline constexpr std::array<double, {degree + 1}> k_tan_quotient_{degree} = {{{{"]
        lines += [f"    {float(v)!r}," for v in mp_interpolant(mp_tan_quotient, degree)]
        lines += ["}};"]
    lines += ["", "} // namespace sketch", "", "#endif // CATENAE_SKETCH_CONTROL_TABLES_H", ""]
    (HERE / "control_tables.h").write_text("\n".join(lines))
    print("== tables: wrote control_tables.h (R at degree 5 in double and in Q2.30; R at degrees 10 and 11 and the exp2 "
          "quotient at degree 10, for double; R at degrees 3, 4, 6 and 7, for exhaust)")
    exact = [float(v) for v in mp_interpolant(mp_tan_quotient, 5)]
    print(f"  degree 5 by numpy's interpolation in double, as written, against mpmath's at 50 digits rounded once: the same six "
          f"float coefficients {all(F32(a) == F32(b) for a, b in zip(coef, exact))}; the same six Q2.30 words "
          f"{q == q_coefficients(np.array(exact))}; the same six doubles {all(float(a) == b for a, b in zip(coef, exact))}")
    for i, (v, w) in enumerate(zip(coef, q)):
        print(f"  R[{i}] = {v:+.12f}  {w}")


def check():
    print("== check: the words the C++ skeleton's host_check prints too")
    q = q_coefficients(fit_r(5))
    for c in (429497, 1 << 20, 1 << 28, 1 << 30, 1717986918, 2104533975, 2104534016):
        print(f"  fit_g_q26({c}) = {g_fixed(c, q)}")
    r = exp2_quotient()
    for o in (-1, -(1 << 24), -(3 << 24) - 5000000, -(12 << 24) - 12345, -(31 << 24), -(33 << 24)):
        print(f"  octaves_q31({o}) = {octaves_to_q31(o, r)}")


def double_():
    """The fit's degree for a double stage, R made in mpmath (numpy's own R is good to 1e-10 only)."""
    import mpmath as mp
    mp.mp.dps = 50
    print("== double: the fit's degree for a double stage, R interpolated in mpmath at 50 digits")
    print(f"  the rate Chebyshev's theory gives for a pole at u = 9: 17 + sqrt(288) = {17 + math.sqrt(288):.2f} a degree")
    grid = [mp.mpf(i) / 4000 for i in range(4001)]
    exact = [mp_tan_quotient(u) for u in grid]
    # Double's own range, 2e-5 to 0.99998 of Nyquist, dense at both ends.
    cs = np.unique(np.concatenate([np.geomspace(2e-5, 0.5, 2501), 1 - np.geomspace(2e-5, 0.5, 2501)]))
    g_true = [mp.tan(mp.pi * mp.mpf(float(c)) / 2) for c in cs]
    for degree in (5, 8, 9, 10, 11, 12):
        mono = mp_interpolant(mp_tan_quotient, degree)
        err = max(abs(sum(m * u ** i for i, m in enumerate(mono)) - e) / e for u, e in zip(grid, exact))
        g = g_fit(cs, [float(m) for m in mono], F64)
        worst = max(abs(mp.mpf(float(a_)) - b_) / b_ for a_, b_ in zip(g, g_true))
        print(f"  degree {degree:2d}: R within {float(err):.1e} of itself; g by Horner in double within {float(worst):.1e} "
              f"({float(worst) * 2 ** 53:.2f} of 2^-53) over {len(cs)} points from 2e-5 to 0.99998")
    t = g_tan(cs, F64)
    worst = max(abs(mp.mpf(float(a_)) - b_) / b_ for a_, b_ in zip(t, g_true))
    print(f"  tan in double, the designer's way, at the same points: within {float(worst):.1e} ({float(worst) * 2 ** 53:.2f} of 2^-53)")


SECTIONS = {"check": check, "units": units, "octaves": octaves, "tangent": tangent, "double": double_, "states": states,
            "range": range_, "promise": promise, "newton": newton, "shelf": shelf, "ramp": ramp_, "tables": tables}

if __name__ == "__main__":
    for name in (sys.argv[1:] or [n for n in SECTIONS if n != "tables"]):
        SECTIONS[name]()
