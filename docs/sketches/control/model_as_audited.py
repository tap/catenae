#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""A model of the controls of docs/design/control.md.

Throwaway evidence, as svf_model.py is: nothing in the library is built from it. Each
section prints the numbers the design document quotes; the document names the section.

    python3 docs/sketches/control/model.py            # every section, about four minutes
    python3 docs/sketches/control/model.py units      # one of: units octaves tangent states range newton tables check

It needs numpy and nothing else. It reads the filter's model beside it (svf_model.py, which was docs/sketches/svf/model.py)
for the designer and the integer kernel, and the log domain's polynomial from the library's own
table (include/catenae/detail/log_domain_tables.h). `tables` writes control_tables.h, the
coefficients the C++ sketch beside this file is compiled with.
"""

import math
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
C_LOW, C_HIGH_FLOAT, C_HIGH_FIXED = 2e-4, 0.9998, 0.98   # twice svf_min_frequency and svf_max_frequency


def cents(ratio):
    return 1200.0 * math.log2(ratio)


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


def exp2_float(o, t):
    """2^o in t for o <= 0 by the same quotient, in floating point: the whole part by a scale."""
    n = math.floor(o)
    f = t(o - n)
    r = [t(v / 2.0 ** 30) for v in exp2_quotient()]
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
    for t, name in ((F32, "float"), (F64, "double")):
        worst = 0.0
        for o in rng.uniform(-18.0, 0.0, 200000):
            o = float(t(o))
            worst = max(worst, abs(cents(exp2_float(o, t) / 2.0 ** o)))
        print(f"  in {name}, the same quotient by Horner in the type: within {worst:.1e} cents of 2^o over 18 octaves")
    worst = 0.0
    for o in rng.uniform(-18.0, 0.0, 200000).astype(F32):
        worst = max(worst, abs(cents(float(np.exp2(o)) / 2.0 ** float(o))))
    print(f"  in float, exp2 of the maths library (numpy's here): within {worst:.1e} cents")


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


def g_fixed(c, q):
    """g in Q5.26 of c in q31, in integers: u = c^2 in Q0.32, R by Horner in Q2.30 with each product
    floored, and one division of 64 bits by 32, toward zero."""
    u = (c * c) >> 30
    r = horner_q2_30(q, u)
    return ((c * r) >> 3) // ((1 << 32) - u)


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
    for degree in (4, 5, 6):
        q = q_coefficients(fit_r(degree))
        worst_lsb, worst_low, worst_rel = 0.0, 0.0, 0.0
        for c in words:
            c = int(c)
            exact_g = float(g_exact(c / 2 ** 31)) * 2 ** 26
            got = g_fixed(c, q)
            worst_lsb = max(worst_lsb, abs(got - exact_g))
            if c <= 2 ** 30:
                worst_low = max(worst_low, abs(got - exact_g))
            else:
                worst_rel = max(worst_rel, abs(got / exact_g - 1))
        print(f"  degree {degree}: over {len(words)} words from {C_LOW} to {C_HIGH_FIXED}, within {worst_low:.2f} LSB of Q5.26 of tan "
              f"up to a quarter of the rate (g at most 1) and {worst_lsb:.2f} LSB above it, which is {worst_rel:.1e} of g there")
    q = q_coefficients(fit_r(5))
    print(f"  the largest word, at c = {C_HIGH_FIXED}: g = {g_fixed(hi, q) / 2 ** 26:.3f} (below 32); "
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
          f"{apart_rel:.1e} of the word ({cents(1 + apart_rel):.1e} cents); a float holds c to 2^-25 near 1, which at c = {top} "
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
        print(f"    one polynomial from c = {C_LOW} to {top}: " + "; ".join(line))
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
    print("  the largest state, in full scales, by the range the control moves over and the section's Q:")
    print("    range (of Nyquist)        Q   steady, worst g   two ends by turns   noise   sine at fs/4   chosen each frame")
    for lo, hi in ((C_LOW, C_HIGH_FIXED), (0.01, 0.5), (0.02, 0.08), (0.2, 0.8)):
        for q in (0.7071, 20.0, 100.0):
            k = 1.0 / q
            g_lo, g_hi = float(g_exact(lo)), float(g_exact(hi))
            ladder = np.geomspace(g_lo, g_hi, 9)
            steady = max(steady_sum(float(g), k) for g in np.geomspace(g_lo, g_hi, 49))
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
            # The control and the input's sign both chosen each frame to raise the states most.
            ic1 = ic2 = top = 0.0
            for n in range(20000):
                best = None
                for g in ladder:
                    for v0 in (-1.0, 1.0):
                        cand = frame(float(g), k, ic1, ic2, v0)
                        if best is None or cand[0] ** 2 + cand[1] ** 2 > best[0] ** 2 + best[1] ** 2:
                            best = cand
                ic1, ic2 = best
                top = max(top, abs(ic1), abs(ic2))
            print(f"    {lo:<7g} to {hi:<7g}  {q:7.4g}   {steady:12.1f}   {tops[0]:14.1f}   {tops[1]:6.1f}   {tops[2]:10.1f}   {top:14.1f}")


# --- 5. What a fixed-point make() counts over a range ----------------------------------------------

def cascade_sums(words):
    """The sums of magnitudes of the impulse responses to each section's states and joints, in blocks."""
    n = len(words)
    a = np.zeros((2 * n, 2 * n))
    b = np.zeros(2 * n)
    feed = np.zeros(2 * n)                     # what reaches this section's input, of the states before it
    through = 1.0                              # and of the stage's input
    joints_c, joints_d = [], []
    for i, (g, k, m0, m1, m2, a1, a2) in enumerate(words):
        v1 = a1 * np.eye(2 * n)[2 * i] - a2 * np.eye(2 * n)[2 * i + 1] + a2 * feed
        v1_in = a2 * through
        v2 = np.eye(2 * n)[2 * i + 1] + g * v1
        v2_in = g * v1_in
        a[2 * i] = 2 * v1 - np.eye(2 * n)[2 * i]
        a[2 * i + 1] = 2 * v2 - np.eye(2 * n)[2 * i + 1]
        b[2 * i], b[2 * i + 1] = 2 * v1_in, 2 * v2_in
        feed = m0 * feed + m1 * v1 + m2 * v2
        through = m0 * through + m1 * v1_in + m2 * v2_in
        joints_c.append(feed.copy())
        joints_d.append(through)
    c = np.array(joints_c)
    size = 2048
    block = np.empty((size, 2 * n))
    x = b.copy()
    for j in range(size):
        block[j] = x
        x = a @ x
    step = np.linalg.matrix_power(a, size).T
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


def range_():
    print("== range: the sums a fixed-point make() counts, across the range a control moves over")
    print("  one section's larger state sum by its corner (cycles per sample), in full scales (the limit is 180):")
    corners = (1e-4, 1e-3, 0.01, 0.05, 0.1, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.49)
    print("        Q " + " ".join(f"{f:>8g}" for f in corners))
    for q in (0.5, 0.7071, 2.0, 10.0, 40.0, 100.0):
        row = [cascade_sums(svf.design("lowpass", f, 1, q))[0] for f in corners]
        print(f"  {q:7.4g} " + " ".join(f"{v:8.2f}" for v in row))
    dense = np.geomspace(1e-4, 0.49, 400)
    falls, where = 0.0, None
    for q in (0.0625, 0.5, 0.7071, 2.0, 10.0, 40.0, 100.0):
        sums = np.array([cascade_sums(svf.design("lowpass", float(f), 1, q))[0] for f in dense])
        dip = np.maximum.accumulate(sums) / sums - 1
        if float(dip.max()) > falls:
            falls, where = float(dip.max()), (q, float(dense[int(dip.argmax())]))
    print(f"  over 400 corners from 1e-4 to 0.49 at seven Qs from 1/16 to 100, a state's sum at a corner is below the "
          f"largest at any lower corner by at most {falls:.1e} of itself (Q {where[0]:g} at {where[1]:.3f})")
    print("  cascades, the larger state's sum and the larger joint's (limits 180 and 64), at the range's two ends and the "
          "largest over 60 corners between:")
    worst_miss = 0.0
    for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
        for sections in (2, 4):
            for resonance in (0.0, 0.9):
                grid = np.geomspace(0.001, 0.4, 60)
                both = [cascade_sums(svf.design(response, float(f), sections, resonance=resonance)) for f in grid]
                s = np.array([v[0] for v in both])
                j = np.array([v[1] for v in both])
                ends_s, ends_j = max(s[0], s[-1]), max(j[0], j[-1])
                miss = max(s.max() / ends_s, j.max() / ends_j) - 1
                worst_miss = max(worst_miss, miss)
                print(f"    {response:8s} {sections} sections, resonance {resonance}: states {s[0]:7.2f} {s[-1]:7.2f} {s.max():7.2f}, "
                      f"joints {j[0]:6.2f} {j[-1]:6.2f} {j.max():6.2f}")
    print(f"  the largest over a range is above the larger of its two ends by at most {worst_miss:.1e} of it, over those")
    # What a count at the two ends and at points between misses, of a dense search.
    rng = np.random.default_rng(13)
    cases = [("lowpass", 1, q, 0.0) for q in (0.5, 0.7071, 10.0, 100.0)]
    cases += [(r, n, 0.7071, res) for r in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak") for n in (2, 4)
              for res in (0.0, 0.9)]
    ranges = []
    for case in cases:
        for _ in range(3):
            lo = 10.0 ** rng.uniform(-3.0, -1.3)
            ranges.append((case, lo, min(0.49, lo * 2.0 ** rng.uniform(0.5, 7.0))))
    fine = {}
    for (response, sections, q, resonance), lo, hi in ranges:
        fine[(response, sections, q, resonance, lo)] = [cascade_sums(svf.design(response, float(f), sections, q, resonance))
                                                         for f in np.geomspace(lo, hi, 120)]
    for per_octave in (1, 2, 4):
        miss, frames_ratio = 0.0, 0.0
        for (response, sections, q, resonance), lo, hi in ranges:
            points = [hi * 2.0 ** (-j / per_octave) for j in range(0, 400) if hi * 2.0 ** (-j / per_octave) > lo] + [lo]
            coarse = [cascade_sums(svf.design(response, float(f), sections, q, resonance)) for f in points]
            dense = fine[(response, sections, q, resonance, lo)]
            for i in (0, 1):
                top = max(v[i] for v in coarse)
                if top > 0:
                    miss = max(miss, max(v[i] for v in dense) / top - 1)
            tails = [svf.tail_bound(svf.design(response, float(f), sections, q, resonance), math.log(1e6)) for f in points]
            frames_ratio = max(frames_ratio, sum(tails) / max(tails))
        print(f"  counted at a range's two ends and at {per_octave} to the octave below its upper one, over {len(ranges)} random "
              f"ranges of half an octave to seven: a dense search of 120 corners finds a sum above the count's largest by at most "
              f"{miss:.1e} of it; the frames counted are at most {frames_ratio:.2f} times its longest point's")
    for q, f in ((100.0, 1e-4), (100.0, 0.01), (20.0, 0.01), (20.0, 0.4)):
        words = svf.design("lowpass", f, 1, q)
        print(f"  the frames make() counts for a low-pass of Q {q:g} at {f:g}: {svf.tail_bound(words, math.log(1e6))}")


# --- 6. The reciprocal under a control --------------------------------------------------------------

def newton():
    print("== newton: when a control lets a1 follow by two Newton steps (the divisor within 2^-8 of the frame before's)")
    print("  the fastest a control may move, in octaves a second at 48 kHz, for the test to pass at every frame:")
    print("        Q " + " ".join(f"{f:>9g}" for f in (0.001, 0.01, 0.05, 0.1, 0.2, 0.3, 0.4, 0.49)))
    for q in (0.5, 0.7071, 10.0, 100.0):
        k = 1.0 / q
        row = []
        for f in (0.001, 0.01, 0.05, 0.1, 0.2, 0.3, 0.4, 0.49):
            g = math.tan(math.pi * f)
            d = 1 + g * (g + k)
            # d(g r) = d (1 + 2^-8): the ratio r of g a frame, then of c.
            lo, hi = 1.0, 2.0
            for _ in range(60):
                mid = (lo + hi) / 2
                if 1 + g * mid * (g * mid + k) <= d * (1 + 2.0 ** -8):
                    lo = mid
                else:
                    hi = mid
            f2 = math.atan(g * lo) / math.pi
            row.append(math.log2(f2 / f) * RATE)
        print(f"  {q:7.4g} " + " ".join(f"{v:9.0f}" for v in row))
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


# --- 7. The sketch's tables -------------------------------------------------------------------------

def tables():
    coef = fit_r(5)
    q = q_coefficients(coef)
    lines = ["// Written by docs/sketches/control/model.py tables. Throwaway.", "//", "// Copyright 2026 Timothy Place",
             "#ifndef CATENAE_SKETCH_CONTROL_TABLES_H", "#define CATENAE_SKETCH_CONTROL_TABLES_H", "", "#include <array>",
             "#include <cstdint>", "", "namespace sketch {", "",
             "/// R, c[0] first: tan(pi c / 2) = c R(c^2) / ((1 - c) (1 + c)), degree 5.",
             "inline constexpr std::array<double, 6> k_tan_quotient = {{"]
    lines += [f"    {v!r}," for v in coef.tolist()]
    lines += ["}};", "", "/// The same in Q2.30.", "inline constexpr std::array<std::int32_t, 6> k_tan_quotient_q30 = {{"]
    lines += [f"    {v}," for v in q]
    lines += ["}};", "", "} // namespace sketch", "", "#endif // CATENAE_SKETCH_CONTROL_TABLES_H", ""]
    (HERE / "control_tables.h").write_text("\n".join(lines))
    print("== tables: wrote control_tables.h (R at degree 5, in double and in Q2.30)")
    for i, (v, w) in enumerate(zip(coef, q)):
        print(f"  R[{i}] = {v:+.12f}  {w}")


def check():
    print("== check: the words the C++ skeleton's host_check prints too")
    q = q_coefficients(fit_r(5))
    for c in (429497, 1 << 20, 1 << 28, 1 << 30, 1717986918, 2104533975):
        print(f"  fit_g_q26({c}) = {g_fixed(c, q)}")
    r = exp2_quotient()
    for o in (-1, -(1 << 24), -(3 << 24) - 5000000, -(12 << 24) - 12345, -(31 << 24), -(33 << 24)):
        print(f"  octaves_q31({o}) = {octaves_to_q31(o, r)}")


def double_():
    """The fit's degree for a double stage, R made in mpmath at 40 digits (numpy's own R is good to 1e-10 only)."""
    import mpmath as mp
    mp.mp.dps = 40

    def r(u):
        x = mp.sqrt(u)
        if x == 0:
            return mp.pi / 2
        if x == 1:
            return 4 / mp.pi
        return mp.tan(mp.pi * x / 2) * (1 - u) / x

    print("== double: the fit's degree for a double stage, R in mpmath at 40 digits")
    print(f"  the rate Chebyshev's theory gives for a pole at u = 9: 17 + sqrt(288) = {17 + math.sqrt(288):.2f} a degree")
    grid = [mp.mpf(i) / 4000 for i in range(4001)]
    exact = [r(u) for u in grid]
    cs = np.linspace(0.0002, 0.9998, 200001)
    g_true = [mp.tan(mp.pi * mp.mpf(float(c)) / 2) for c in cs[::40]]
    for degree in (5, 8, 10, 11, 12, 13):
        n = degree + 1
        nodes = [(1 + mp.cos(mp.pi * (2 * j + 1) / (2 * n))) / 2 for j in range(n)]
        values = [r(u) for u in nodes]
        # Chebyshev coefficients in mpmath, then the series to monomials in u exactly.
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
        err = max(abs(sum(m * u ** i for i, m in enumerate(mono)) - e) / e for u, e in zip(grid, exact))
        coef = [float(m) for m in mono]
        g = g_fit(cs[::40], coef, F64)
        worst = max(abs(mp.mpf(float(a_)) - b_) / b_ for a_, b_ in zip(g, g_true))
        print(f"  degree {degree:2d}: R within {float(err):.1e} of itself; g by Horner in double within {float(worst):.1e} "
              f"({float(worst) * 2 ** 53:.1f} of 2^-53) over 5001 points from 0.0002 to 0.9998")
    t = g_tan(cs[::40], F64)
    worst = max(abs(mp.mpf(float(a_)) - b_) / b_ for a_, b_ in zip(t, g_true))
    print(f"  tan in double, the designer's way, at the same points: within {float(worst):.1e} ({float(worst) * 2 ** 53:.1f} of 2^-53)")


SECTIONS = {"check": check, "units": units, "octaves": octaves, "tangent": tangent, "double": double_, "states": states,
            "range": range_, "newton": newton, "tables": tables}

if __name__ == "__main__":
    for name in (sys.argv[1:] or list(SECTIONS)):
        SECTIONS[name]()
