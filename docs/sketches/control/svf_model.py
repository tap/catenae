#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""A model of the state-variable filter of design/svf.md, as revised after the audit of 2026-12-06.

Throwaway evidence, as docs/sketches/config-state/ is: nothing in the library is built from it.
It was docs/sketches/svf/model.py, whose sections printed the numbers the design document quoted.
The document is now a notebook, design/svf.md, whose cells hold this model's double code and take
every float figure from the C++; the model stays here because this sketch's model.py and
model_as_audited.py import it, as svf_model.

    python3 docs/sketches/control/svf_model.py        # every section, about a quarter of an hour
    python3 docs/sketches/control/svf_model.py tails  # one of: responses words tails stall latency ramp float fixed

It needs numpy and nothing else. docs/sketches/svf/model_as_audited.py is the model the audit read.
"""

import math
import sys
from fractions import Fraction

import numpy as np

F32, F64 = np.float32, np.float64
K_MIN, K_MAX = 1.0 / 100.0, 16.0                 # the bounds on k = 1 / Q in every format
RESPONSES = ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak", "bell", "low_shelf", "high_shelf")
BUTTERWORTH_Q = {
    1: (0.70710678118654752,),
    2: (0.54119610014619698, 1.30656296487637653),
    4: (0.50979557910415917, 0.60134488693504529, 0.89997622313641570, 2.56291544774150618),
}


# --- The designer: a row is (g, k, m0, m1, m2), in the type t it is made in ---------------------

def g_of(f, t=F64):
    """g = tan(pi f), by its reciprocal above a quarter of the rate."""
    f = t(f)
    if f <= t(0.25):
        return np.tan(t(math.pi) * f)
    return t(1) / np.tan(t(math.pi) * (t(0.5) - f))


def row_of(response, g, k, a, position, t):
    """A section's row from its g, its k and the gain's A, by the document's section 3."""
    zero, one, two = t(0), t(1), t(2)
    if response == "lowpass":
        m = (zero, zero, one)
    elif response == "highpass":
        m = (one, -k, -one)
    elif response == "bandpass":
        m = (zero, one, zero)
    elif response == "notch":
        m = (one, -k, zero)
    elif response == "peak":
        m = (one, -k, -two)
    elif response == "allpass":
        m = (one, -two * k, zero)
    elif response == "bell":
        k = k / a
        m = (one, k * (a * a - one), zero)
    elif response == "low_shelf":
        g = g / np.sqrt(a)
        m = (one, k * (a - one), a * a - one)
    elif response == "high_shelf":
        g = g * np.sqrt(a)
        m0 = a * a
        m = (m0, k * (one - a) * a, one - m0)
    elif response == "morph":
        stop = ((zero, zero, one), (zero, one, zero), (one, -k, -one), (one, -k, zero), (zero, zero, one))
        p = min(max(t(position), zero), one) * t(4)
        i = min(int(p), 3)
        s = p - t(i)
        m = tuple(stop[i][j] + s * (stop[i + 1][j] - stop[i][j]) for j in range(3))
    else:
        raise ValueError(response)
    return (t(g), t(k)) + tuple(t(v) for v in m)


def rows_of(response, f, sections=1, q=0.70710678118654752, resonance=0.0, gain_db=0.0, position=0.0, t=F64):
    """The sections' rows in t: one section at its Q, or the Butterworth spread with a resonance."""
    g = g_of(f, t)
    a = np.exp(t(gain_db) * t(math.log(10.0) / 40.0))
    if sections == 1:
        return [row_of(response, g, t(1) / t(q), a, position, t)]
    rows = []
    for i, bq in enumerate(BUTTERWORTH_Q[sections]):
        k = t(1) / t(bq)
        if i == sections - 1:
            k = max(k * (t(1) - t(resonance)), t(K_MIN))
        rows.append(row_of(response, g, k, a, position, t))
    return rows


def stored(rows, t=F64):
    """What a stage of type t holds: each row with a1 and a2 beside it, as exact Python floats."""
    out = []
    for row in rows:
        g, k = t(row[0]), t(row[1])
        a1 = t(1) / (t(1) + g * (g + k))
        a2 = g * a1
        out.append(tuple(float(t(v)) for v in row) + (float(a1), float(a2)))
    return out


def design(response, f, sections=1, q=0.70710678118654752, resonance=0.0, gain_db=0.0, position=0.0, t=F64):
    return stored(rows_of(response, f, sections, q, resonance, gain_db, position, t), t)


def run(words, x, t=F64):
    """The kernel of section 2.1 over stored words, a frame at a time, in t."""
    words = [tuple(t(v) for v in w) for w in words]
    ic = [[t(0), t(0)] for _ in words]
    y = np.empty(len(x), dtype=t)
    two = t(2)
    for n, v0 in enumerate(np.asarray(x).astype(t)):
        for (g, k, m0, m1, m2, a1, a2), s in zip(words, ic):
            v3 = v0 - s[1]
            v1 = a1 * s[0] + a2 * v3
            v2 = s[1] + g * v1
            s[0] = two * v1 - s[0]
            s[1] = two * v2 - s[1]
            v0 = m0 * v0 + m1 * v1 + m2 * v2
        y[n] = v0
    return y


def biquad_of(row):
    """A section as b0, b1, b2, a1, a2 (section 2.1)."""
    g, k, m0, m1, m2 = (float(v) for v in row[:5])
    n2, n1, n0 = m0, m0 * k + m1, m0 + m2
    a0 = 1.0 + k * g + g * g
    return ((n2 + n1 * g + n0 * g * g) / a0, (-2.0 * n2 + 2.0 * n0 * g * g) / a0, (n2 - n1 * g + n0 * g * g) / a0,
            2.0 * (g * g - 1.0) / a0, (1.0 - k * g + g * g) / a0)


def response_of(rows, f):
    z = np.exp(-2j * np.pi * np.asarray(f))
    h = np.ones_like(z)
    for row in rows:
        b0, b1, b2, a1, a2 = biquad_of(row)
        h = h * (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z)
    return h


def cookbook(response, f, q, gain_db):
    """Bristow-Johnson's section, normalised."""
    w = 2.0 * math.pi * f
    c, s = math.cos(w), math.sin(w)
    al = s / (2.0 * q)
    a = 10.0 ** (gain_db / 40.0)
    r = 2.0 * math.sqrt(a) * al
    table = {
        "lowpass": ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al),
        "highpass": ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al),
        "bandpass": (s / 2, 0.0, -s / 2, 1 + al, -2 * c, 1 - al),
        "notch": (1.0, -2 * c, 1.0, 1 + al, -2 * c, 1 - al),
        "allpass": (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al),
        "bell": (1 + al * a, -2 * c, 1 - al * a, 1 + al / a, -2 * c, 1 - al / a),
        "low_shelf": (a * ((a + 1) - (a - 1) * c + r), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - r),
                      (a + 1) + (a - 1) * c + r, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - r),
        "high_shelf": (a * ((a + 1) + (a - 1) * c + r), -2 * a * ((a - 1) + (a + 1) * c),
                       a * ((a + 1) + (a - 1) * c - r), (a + 1) - (a - 1) * c + r, 2 * ((a - 1) - (a + 1) * c),
                       (a + 1) - (a - 1) * c - r),
    }
    b0, b1, b2, a0, a1, a2 = table[response]
    return (b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0)


def peak_db(rows, points=1 << 17):
    f = (np.arange(points) + 0.5) / (2.0 * points)
    return 20.0 * math.log10(float(np.max(np.abs(response_of(rows, f)))))


# --- 1. The responses --------------------------------------------------------------------------

def responses():
    print("== responses: the kernel is its transfer function, eight are the cookbook's, and what a cascade is")
    worst_kernel, cases, worst_cook = 0.0, 0, {}
    n = 1 << 15
    for response in RESPONSES + ("morph",):
        for f in (0.001, 0.01, 0.1, 0.25, 0.4, 0.49):
            for q in (0.5, 0.7071, 2.0, 10.0):
                for db in ((-12.0, 6.0, 24.0) if response in ("bell", "low_shelf", "high_shelf") else (0.0,)):
                    words = design(response, f, 1, q, gain_db=db, position=0.3)
                    if response not in ("peak", "morph"):
                        err = max(abs(u - v) for u, v in zip(biquad_of(words[0]), cookbook(response, f, q, db)))
                        worst_cook[response] = max(worst_cook.get(response, 0.0), err)
                    if f >= 0.01 and q <= 2.0:
                        x = np.zeros(n)
                        x[0] = 1.0
                        h = np.fft.rfft(run(words, x))
                        worst_kernel = max(worst_kernel, float(np.max(np.abs(h - response_of(words, np.arange(len(h)) / n)))))
                        cases += 1
    print(f"  the spectrum of the kernel's impulse response against its transfer function, {cases} designs: {worst_kernel:.2e}")
    for response, err in worst_cook.items():
        print(f"  {response:10s} coefficients against the cookbook's, largest difference: {err:.2e}")
    worst = 0.0
    for response in ("lowpass", "highpass"):
        for sections in (1, 2, 4):
            for f in (0.001, 0.02, 0.1, 0.25, 0.4):
                db = 20.0 * math.log10(abs(response_of(design(response, f, sections), [f])[0]))
                worst = max(worst, abs(db + 20.0 * math.log10(math.sqrt(2.0))))
    print(f"  low-pass and high-pass at 1, 2 and 4 sections, five frequencies: from -3.0103 dB at the cutoff by at most {worst:.1e} dB")
    for p in (0.0, 0.125, 0.25, 0.5, 0.75, 1.0):
        w = design("morph", 0.05, 1, 2.0, position=p)[0]
        print(f"  morph {p:5.3f}: mixes {w[2]:+.3f} {w[3]:+.3f} {w[4]:+.3f}")
    print("  a cascade at resonance 0 and 1, its largest gain in dB (corner 0.05):")
    for response in ("lowpass", "bandpass", "notch", "allpass", "peak"):
        cells = [f"{peak_db(design(response, 0.05, s, resonance=r)):+7.2f}" for s in (2, 4) for r in (0.0, 1.0)]
        print(f"    {response:9s} 2 sections {cells[0]} {cells[1]}   4 sections {cells[2]} {cells[3]}")
    for s in (2, 4):
        print(f"  {s} sections: a resonance above {1.0 - K_MIN * BUTTERWORTH_Q[s][-1]:.5f} changes nothing (the floor on k)")
    print("  the morph's largest gain in dB between two stops, at 0.125 and 0.375:")
    for s, q in ((1, 0.7071), (2, None), (4, None)):
        cells = [f"{peak_db(design('morph', 0.05, s, q or 1.0, position=p)):+6.2f}" for p in (0.125, 0.375)]
        print(f"    {s} section(s): {cells[0]} {cells[1]}")
    print("  white noise of unit power entering each section, its power at the output, sharpest last and first:")
    f = (np.arange(1 << 18) + 0.5) / (1 << 19)
    for r in (0.0, 0.9, 1.0):
        rows = design("lowpass", 0.05, 4, resonance=r)
        last = sum(float(np.mean(np.abs(response_of(rows[i:], f)) ** 2)) for i in range(4))
        rev = rows[::-1]
        first = sum(float(np.mean(np.abs(response_of(rev[i:], f)) ** 2)) for i in range(4))
        print(f"    low-pass, 4 sections, resonance {r}: {last:8.3f} and {first:8.3f} ({10 * math.log10(last / first):+.1f} dB)")


# --- 2. The words a stage holds: their damping --------------------------------------------------

def two_prod(a, b, t):
    """a b as its rounded value and the rounding's error, exactly (Dekker), in t alone."""
    split = t(4097.0) if t is F32 else t(134217729.0)
    p = a * b
    ca = split * a
    ah = ca - (ca - a)
    al = a - ah
    cb = split * b
    bh = cb - (cb - b)
    bl = b - bh
    return p, ((ah * bh - p) + ah * bl + al * bh) + al * bl


def damping(g, a1, a2, t):
    """p = 1 - a1, q = g a2 and x = 2 (1 - a1 - g a2): 1 less the determinant of the transition the words give."""
    g, a1, a2 = t(g), t(a1), t(a2)
    p = t(1) - a1
    ep = (t(1) - p) - a1                         # what the subtraction rounded away, exactly (a1 <= 1)
    q, e = two_prod(g, a2, t)
    return p, q, t(2) * ((p - q) + (ep - e))


def damping_exact(w):
    g, a1, a2 = Fraction(w[0]), Fraction(w[5]), Fraction(w[6])
    return 2 * (1 - a1 - g * a2)


def accepted(w, t):
    """make()'s rule: the stored words' damping is the row's own, 2 k a2, within an eighth."""
    _, _, x = damping(w[0], w[5], w[6], t)
    ideal = t(2) * t(w[1]) * t(w[6])
    return bool(abs(x - ideal) <= ideal / t(8))


def words():
    print("== words: the damping of what a float stage holds, against the damping its row asks for")
    freqs = [10.0 ** e for e in np.linspace(-4.0, math.log10(0.25), 80)] + [0.5 - 10.0 ** e for e in np.linspace(-4.0, math.log10(0.25), 80)]
    worst_alg = 0.0
    for q in (1.0 / K_MAX, 0.7071, 10.0, 50.0, 1.0 / K_MIN):
        worst, at, refused = 0.0, None, 0
        for f in freqs:
            w = design("lowpass", f, 1, q, t=F32)[0]
            exact = damping_exact(w)
            ideal = 2 * Fraction(w[1]) * Fraction(w[6])
            err = abs(float((exact - ideal) / ideal))
            if err > worst:
                worst, at = err, f
            _, _, x = damping(w[0], w[5], w[6], F32)
            worst_alg = max(worst_alg, abs(float(x) - float(exact)) / float(exact))
            refused += not accepted(w, F32)
        print(f"  Q {q:8.4f}, 160 frequencies from 1e-4 to 1/2 - 1e-4: off by at most {100 * worst:.3f} % (at {at:.6g}); refused {refused}")
    print(f"  the damping computed in float alone against its exact value, the same designs: {worst_alg:.1e} relative")
    for q, lo in ((1000.0, 1e-4), (1e4, 1e-4), (1000.0, 1e-5), (100.0, 1e-5)):
        refused = unstable = slipped = 0
        for f in [10.0 ** e for e in np.linspace(math.log10(lo), math.log10(lo * 10.0), 400)]:
            w = design("lowpass", f, 1, q, t=F32)[0]
            bad = damping_exact(w) <= 0
            unstable += bad
            ok = accepted(w, F32)
            refused += not ok
            slipped += bad and ok
        print(f"  outside the bounds, Q {q:g} from {lo:g} to {10 * lo:g}, 400 designs: {unstable} not stable, {refused} refused, {slipped} not stable and accepted")
    w = design("lowpass", 1e-5, 1, 100.0, t=F64)[0]
    print(f"  double at 1e-5, Q 100: off by {abs(float((damping_exact(w) - 2 * Fraction(w[1]) * Fraction(w[6])) / damping_exact(w))):.1e}")


# --- 3. The tails ------------------------------------------------------------------------------

def kernel_matrix(words):
    """Zero input: the cascade's states a frame on, as the kernel computes them from its stored words."""
    count = len(words)
    t = np.zeros((2 * count, 2 * count))
    u = np.zeros(2 * count)                      # this section's input as a row over the old state
    for i, (g, k, m0, m1, m2, a1, a2) in enumerate(words):
        o = 2 * i
        v3 = u.copy()
        v3[o + 1] -= 1.0
        v1 = a2 * v3
        v1[o] += a1
        v2 = g * v1
        v2[o + 1] += 1.0
        t[o] = 2.0 * v1
        t[o, o] -= 1.0
        t[o + 1] = 2.0 * v2
        t[o + 1, o + 1] -= 1.0
        u = m0 * u + m1 * v1 + m2 * v2
    return t


def true_tail(words, nepers):
    """One past the last n at which ln ||T^n||_inf is not below -nepers, T the stored words' transition."""
    t = kernel_matrix(words)
    goal = -nepers

    def scaled(m, scale):
        s = float(np.max(np.abs(m)))
        return (m / s, scale + math.log(s)) if s > 0.0 else (m, -math.inf)

    def power(n):
        result, scale = np.eye(len(t)), 0.0
        base, bscale = t.copy(), 0.0
        while n:
            if n & 1:
                result, scale = scaled(result @ base, scale + bscale)
            base, bscale = scaled(base @ base, 2.0 * bscale)
            n >>= 1
        return result, scale

    def norm_log(m, scale):
        s = float(np.max(np.sum(np.abs(m), axis=1)))
        return scale + math.log(s) if s > 0.0 else -math.inf

    hi = 1
    while norm_log(*power(hi)) >= goal:
        hi *= 2
    lo = hi // 2
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if norm_log(*power(mid)) >= goal:
            lo = mid
        else:
            hi = mid
    last_fail = lo
    period = max(math.pi / math.atan(w[0]) for w in words)          # frames a cycle at the lowest corner
    m, scale = power(hi)
    for n in range(hi, hi + int(min(max(2048.0, 3.0 * period), 40000.0))):
        if norm_log(m, scale) >= goal:
            last_fail = n
        m, scale = scaled(m @ t, scale)
    return last_fail + 1


def section_decay(g, a1, a2, t):
    """Nepers a frame of the slower pole of the stored words, with no difference of nearly equal numbers.

    None where the words are not damped. With q = g a2 and h = 1 - a1 - q the transition's trace is
    2 (a1 - q) and its determinant 1 - 2 h, so its poles are a1 - q +- sqrt(h^2 - 4 a1 q): complex where
    that is negative, of radius sqrt(1 - 2 h); else real, the upper 1 - 2 q (1 + 2 a1 / (h + r)) and the
    lower 2 a1 (1 + 2 q / (h + r)) - 1, each a sum of positive terms.
    """
    _, q, x = damping(g, a1, a2, t)
    a1 = t(a1)
    h = x / t(2)
    cap = t(1.0 - 2.0 ** -20)
    if not h > t(0):
        return None
    s2 = h * h - t(4) * a1 * q
    if s2 < t(0):
        return -np.log1p(-min(x, cap)) / t(2)
    r = np.sqrt(s2)
    margin = t(2) * min(q * (t(1) + t(2) * a1 / (h + r)), a1 * (t(1) + t(2) * q / (h + r)))
    return -np.log1p(-min(margin, cap))


def section_constants(w, t):
    """What the tail and the residue take from a section's stored words, in t; None where it is not damped."""
    g, k, m0, m1, m2, a1, a2 = (t(v) for v in w)
    dec = section_decay(g, a1, a2, t)
    if dec is None:
        return None
    gap = abs(t(2) - k)
    kappa = np.sqrt((t(2) + k) / gap) if gap > t(1e-6) else t(1e6)
    ga2 = g * a2
    return {"dec": dec, "rho": np.exp(-dec), "kappa": kappa, "b": t(2) * a2 * np.sqrt(t(1) + g * g),
            "c": np.hypot(m1 * a1 + m2 * g * a1, -m1 * a2 + m2 * (t(1) - ga2)), "d": abs(m0 + m1 * a2 + m2 * ga2)}


def tail_bound(words, nepers, t=F64):
    """The designer's tail (section 7.2), in t: frames for every state to fall by exp(-nepers)."""
    consts = [section_constants(w, t) for w in words]
    if any(c is None for c in consts):
        return None
    slowest = min(c["dec"] for c in consts)
    need = t(nepers) + t(0.5 * math.log(2.0))

    def growth(n):
        drive, radius, worst = t(0), t(0), t(0)
        for c in consts:
            rho = c["rho"]
            kap = min(c["kappa"], (t(1) + t(math.sqrt(2.0)) * n) / rho)
            top = max(rho, radius)
            gap = abs(rho - radius)
            conv = (n if gap * n <= top else top / gap) / top
            mine = kap * (t(1) + c["b"] * drive * conv)
            drive, radius, worst = c["c"] * mine + c["d"] * drive, top, max(worst, mine)
        return np.log(worst)

    n = need / slowest
    for _ in range(64):
        after = (need + growth(n)) / slowest
        if after - n < t(0.5):
            n = after
            break
        n = after
    n = float(n) * (1.0 + 2.0 ** -10)
    if not n < 2.0 ** 62:
        return (1 << 64) - 1                     # saturated, as decay_frames saturates
    return int(math.ceil(n)) + 2 * len(words)


FLUSHED = (7.0, 6.0, 5.0, 3.0, 3.0, 2.0, 5.0)    # what a frame's flushes add, in smallest normal values
ROUNDED = (1.0, 1.0, 1.0, 0.5, 0.5, 0.5, 0.5)    # what a frame's two roundings add, in the state's last bit


def stall_numbers(words, t=F64, adds=FLUSHED):
    """The level a frame's small errors can hold the states at, and the output's (section 7.3), in the errors' unit.

    A flushed result is wrong by less than the smallest normal value, and a rounded one by at most
    half the last bit, so the kernel a stage runs is the exact kernel with something added to each
    state every frame: under flush-to-zero at most 7 units to ic1 and 6 g + 5 to ic2, in fixed point
    1 and g + 1. What that can sum to is its size times the sum of the norms of the transition's
    powers, which is at most kappa / (1 - rho), or 1 / (rho (1 - rho)) + sqrt(2) / (1 - rho)^2
    where kappa is large.
    Returns (the smallest section's own level, each section's states' bound, the output's bound).
    """
    e1, e2g, e2, d1, d2g, d2, dout = (t(v) for v in adds)
    own, states, feed = [], [], t(0)
    for w in words:
        c = section_constants(w, t)
        g, k, m0, m1, m2, a1, a2 = (t(v) for v in w)
        away = -np.expm1(-c["dec"])              # 1 - rho
        total = min(c["kappa"] / away, t(1) / (c["rho"] * away) + t(math.sqrt(2.0)) / (away * away))
        level = total * np.hypot(e1, e2g * g + e2)
        state = t(2) * level + total * c["b"] * feed
        v1 = (a1 + a2) * state + a2 * feed + d1
        v2 = state + g * v1 + d2
        feed = abs(m0) * feed + abs(m1) * v1 + abs(m2) * v2 + dout
        own.append(float(level))
        states.append(float(state))
    return min(own), states, float(feed)


def tail_grid(t):
    """Stored designs across the responses, in t."""
    for sections in (1, 2, 4):
        for f in (1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49, 0.4999):
            if sections == 1:
                for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
                    for q in (1.0 / K_MAX, 0.3, 0.5, 0.52, 0.7071, 2.0, 20.0, 100.0):
                        yield (sections, f, response, q), design(response, f, 1, q, t=t)
                for response in ("bell", "low_shelf", "high_shelf"):
                    for q in (0.5, 0.7071, 20.0):
                        for db in (-24.0, 12.0, 24.0):
                            yield (sections, f, response, q, db), design(response, f, 1, q, gain_db=db, t=t)
                for p in (0.1, 0.3, 0.6, 0.9):
                    for q in (0.5, 20.0):
                        yield (sections, f, "morph", q, p), design("morph", f, 1, q, position=p, t=t)
            else:
                for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak", "morph"):
                    for r in (0.0, 0.5, 0.95, 1.0):
                        yield (sections, f, response, r), design(response, f, sections, resonance=r, position=0.3, t=t)


def tails():
    print("== tails: the designer's bound against the frames the stored words' own transition takes")
    spans = {F32: math.log(3.4028234e38) - math.log(1.17549435e-38), F64: math.log(1.7976931348623157e308) - math.log(2.2250738585072014e-308)}
    for t, name in ((F32, "float"), (F64, "double")):
        for label, nepers in (("its whole range", spans[t]), ("120 dB", -math.log(1e-6))):
            count = short = refused = 0
            worst_long, where = 0.0, None
            for key, w in tail_grid(t):
                if not all(accepted(s, t) for s in w):
                    refused += 1
                    continue
                truth = true_tail(w, nepers)
                bound = tail_bound(w, nepers, t)
                count += 1
                short += bound < truth
                if bound / truth > worst_long and truth > 64:
                    worst_long, where = bound / truth, key
            print(f"  {name}, {label} ({nepers:.2f} nepers): {count} designs ({refused} refused), the bound shorter in {short}; "
                  f"longest x{worst_long:.3f} at {where}")
    for f, s in ((0.01, 1), (0.01, 4), (1e-4, 1)):
        w = design("lowpass", f, s, t=F32)
        print(f"  float low-pass, {s} section(s) at {f}: {tail_bound(w, spans[F32], F32)} against {true_tail(w, spans[F32])} "
              f"over the whole range; {tail_bound(w, -math.log(1e-6), F32)} against {true_tail(w, -math.log(1e-6))} for 120 dB")
    w = design("lowpass", 0.25, 1, 0.5, t=F32)
    print(f"  the deadbeat row (float, 0.25, Q 0.5: g {w[0][0]}, k {w[0][1]}): {tail_bound(w, spans[F32], F32)} frames")
    w = design("lowpass", 1e-5, 4, resonance=1.0, t=F64)
    print(f"  double, 4 sections at 1e-5, resonance 1: {tail_bound(w, spans[F64], F64)} frames (2^32 is {1 << 32})")
    rng = np.random.default_rng(5)
    cases = []
    for f in (1e-4, 1.3e-4, 2e-4, 5e-4, 1e-3, 0.499, 0.4995, 0.4999):
        for q in (0.7071, 10.0, 50.0, 100.0):
            w = design("lowpass", f, 1, q, t=F32)
            cases += [(w[0], tail_bound(w, 12.0, F32))] * 6
    g, a1, a2 = (np.array([c[0][i] for c in cases], dtype=F32) for i in (0, 5, 6))
    angle = rng.uniform(0.0, 2.0 * math.pi, len(cases))
    ic1, ic2, two = np.cos(angle).astype(F32), np.sin(angle).astype(F32), F32(2)
    last = np.zeros(len(cases), dtype=np.int64)
    frames = max(c[1] for c in cases)
    for n in range(frames + 512):
        v1 = a1 * ic1 - a2 * ic2
        v2 = ic2 + g * v1
        ic1 = two * v1 - ic1
        ic2 = two * v2 - ic2
        if (n & 255) == 255:
            last[np.hypot(ic1.astype(F64), ic2.astype(F64)) >= math.exp(-12.0)] = n + 1
    worst = max((l + 256) / c[1] for l, c in zip(last, cases))
    print(f"  the float kernel itself, rounding as it does, 8 corners from 1e-4 to 0.4999 by 4 Qs to 100 by 6 starts of norm 1: "
          f"the frames to fall 12 nepers are at most {worst:.4f} of the bound's")


# --- 4. The level the states stall at -----------------------------------------------------------

def stall():
    print("== stall: zero input under flush-to-zero, where a float stage's states stop, against the level the design states")
    tiny = float(np.finfo(F32).tiny)
    worst, count = 0.0, 0
    for f in (1e-4, 0.01, 0.25, 0.45, 0.4999):
        for q in (1.0 / K_MAX, 0.3, 0.49, 0.5, 0.51, 0.7071, 5.0, 100.0):
            if q == 100.0 and f in (1e-4, 0.4999):
                continue                                           # 32 million terms each
            w = design("lowpass", f, 1, q)[0]
            c = section_constants(w, F64)
            away = -math.expm1(-float(c["dec"]))
            stated = min(float(c["kappa"]) / away, 1.0 / (float(c["rho"]) * away) + math.sqrt(2.0) / (away * away))
            m = np.array([[2 * w[5] - 1, -2 * w[6]], [2 * w[0] * w[5], 1 - 2 * w[0] * w[6]]])
            total, power = 0.0, np.eye(2)
            while True:
                norm = float(np.linalg.norm(power, 2))
                total += norm
                if norm < 1e-13 * total:
                    break
                power = power @ m
            worst, count = max(worst, total / stated), count + 1
    print(f"  the sum of the norms of the transition's powers against what the design states for it, {count} designs: at most {worst:.3f} of it")

    cases = []
    for f in (1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49, 0.499, 0.4999):
        for q in (1.0 / K_MAX, 0.3, 0.5, 0.7071, 2.0, 20.0, 100.0):
            if (q == 100.0 and not 0.01 <= f <= 0.49) or (q == 20.0 and not 1e-3 <= f <= 0.499):
                continue                                           # the frames of the slowest set the run's length
            for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
                cases.append(design(response, f, 1, q, t=F32)[0])
            if 0.5 <= q <= 20.0:
                for response in ("bell", "low_shelf", "high_shelf"):
                    for db in (-24.0, 24.0):
                        w = design(response, f, 1, q, gain_db=db, t=F32)[0]
                        if accepted(w, F32):
                            cases.append(w)
    numbers = [stall_numbers([w], F32) for w in cases]
    level = np.array([n[1][0] for n in numbers]) * tiny
    residue = np.array([n[2] for n in numbers]) * tiny
    bound = np.array([tail_bound([w], math.log(1e4), F32) for w in cases])
    g, m1, m2, a1, a2 = (np.array([w[i] for w in cases], dtype=F32) for i in (0, 3, 4, 5, 6))
    rng = np.random.default_rng(9)
    angle = rng.uniform(0.0, 2.0 * math.pi, len(cases))
    start = 0.5 * 1e4 * np.array([n[0] for n in numbers]) * tiny
    two, zero = F32(2), F32(0)
    frames = int(bound.max()) + 40000
    for mode in ("on", "off"):
        def z(v):
            return np.where(np.abs(v) < tiny, zero, v) if mode == "on" else v

        ic1, ic2 = (start * np.cos(angle)).astype(F32), (start * np.sin(angle)).astype(F32)
        last = np.zeros(len(cases), dtype=np.int64)
        top_state = np.zeros(len(cases))
        top_out = np.zeros(len(cases))
        rest = np.zeros(len(cases))
        with np.errstate(under="ignore"):
            for n in range(frames):
                v1 = z(z(a1 * ic1) - z(a2 * ic2))
                v2 = z(ic2 + z(g * v1))
                ic1 = z(two * v1 - ic1)
                ic2 = z(two * v2 - ic2)
                big = np.maximum(np.abs(ic1), np.abs(ic2)).astype(F64)
                over = big > level
                last[over] = n + 1
                late = n >= bound
                top_state = np.where(late, np.maximum(top_state, big), top_state)
                top_out = np.where(late, np.maximum(top_out, np.abs((m1 * v1 + m2 * v2).astype(F64))), top_out)
                if n >= frames - 2000:
                    rest = np.maximum(rest, big)
        print(f"  flush-to-zero {mode}, {len(cases)} runs from 5,000 times the level: after the tail's frames the states are at most "
              f"{float(np.max(top_state / level)):.4f} of the stated bound and the output {float(np.max(top_out / residue)):.4f} of the residue; "
              f"the last frame above the bound is at most {float(np.max(last / bound)):.3f} of the tail; "
              f"where they stop, at most {float(np.max(rest / level)):.4f} of the bound ({float(np.max(rest)) / tiny:.3g} smallest normal values)")
    print("  the audit's estimate of the level, the smallest normal value times 1 / a1 + 1 / a2, flush-to-zero on:")
    for f, q in ((0.01, 1.0 / K_MAX), (0.4999, 10.0)):
        w = design("lowpass", f, 1, q, t=F32)
        gg, aa1, aa2 = F32(w[0][0]), F32(w[0][5]), F32(w[0][6])
        guess = tiny * (1.0 / float(aa1) + 1.0 / float(aa2))
        frames = tail_bound(w, math.log(1e-30 / guess), F32)
        ic1, ic2, last, big = F32(1e-30), F32(1e-30), 0, 0.0

        def zf(v):
            return F32(0) if abs(float(v)) < tiny else v

        for n in range(4 * frames + 4000):
            v1 = zf(zf(aa1 * ic1) + zf(aa2 * zf(-ic2)))
            v2 = zf(ic2 + zf(gg * v1))
            ic1 = zf(zf(two * v1) - ic1)
            ic2 = zf(zf(two * v2) - ic2)
            big = max(abs(float(ic1)), abs(float(ic2)))
            if big > guess:
                last = n + 1
        print(f"    low-pass at {f}, Q {q:g}: the states stop at {big / guess:.2f} of it, and were last above it at {last / frames:.2f} "
              f"of the frames the decay to it takes; of this design's bound they stop at {big / (stall_numbers(w, F32)[1][0] * tiny):.3f}")
    print("  the level a state can be held at and the residue, in smallest normal values (low-pass, Q 0.7071; then four sections):")
    for f in (1e-4, 1e-3, 0.01, 0.25, 0.4999):
        one = stall_numbers(design("lowpass", f, 1, 0.7071, t=F32), F32)
        four = stall_numbers(design("lowpass", f, 4, t=F32), F32)
        print(f"    {f}: {one[1][0]:.3g} and {one[2]:.3g}; four sections {max(four[1]):.3g} and {four[2]:.3g}")
    worst = max(stall_numbers(w, F32)[2] for _, w in tail_grid(F32)) * tiny
    print(f"  the largest residue over the tails section's 1,112 float designs: {worst:.3g} ({20 * math.log10(worst):.0f} dB re 1)")
    span = math.log(3.4028234e38 / tiny)
    w = design("lowpass", 0.01, 1, 0.7071, t=F32)
    lv = stall_numbers(w, F32)[0]
    print(f"  float low-pass at 0.01: the tail to its level, {span - math.log(lv):.2f} nepers, is {tail_bound(w, span - math.log(lv), F32)} frames; "
          f"over the whole range, {span:.2f} nepers, {tail_bound(w, span, F32)}")
    print("  four sections, flush-to-zero on, the states and the output against what the design states:")
    for response, f, r in (("lowpass", 1e-3, 0.0), ("highpass", 0.01, 0.9), ("bandpass", 0.3, 1.0), ("peak", 0.49, 0.5)):
        ws = design(response, f, 4, resonance=r, t=F32)
        own, states, out = stall_numbers(ws, F32)
        words32 = [tuple(F32(v) for v in w) for w in ws]
        ic = [[F32(1e-30), F32(-1e-30)] for _ in ws]
        frames = tail_bound(ws, math.log(1e-30 / (own * tiny)), F32)

        def zs(v):
            return F32(0) if abs(float(v)) < tiny else v

        top_s, top_o = 0.0, 0.0
        for n in range(frames + 3000):
            v0 = F32(0)
            for (gg, k, m0, mm1, mm2, aa1, aa2), st in zip(words32, ic):
                v1 = zs(zs(aa1 * st[0]) + zs(aa2 * zs(v0 - st[1])))
                v2 = zs(st[1] + zs(gg * v1))
                st[0] = zs(two * v1 - st[0])
                st[1] = zs(two * v2 - st[1])
                v0 = zs(zs(zs(m0 * v0) + zs(mm1 * v1)) + zs(mm2 * v2))
            if n >= frames:
                top_s = max(top_s, max(max(abs(float(st[0])), abs(float(st[1]))) / (b * tiny) for st, b in zip(ic, states)))
                top_o = max(top_o, abs(float(v0)) / (out * tiny))
        print(f"    {response} at {f}, resonance {r}: {top_s:.4f} and {top_o:.4f}, after {frames} frames")


# --- 5. Latency --------------------------------------------------------------------------------

def group_delay(rows, f, h=1e-7):
    ph = np.unwrap(np.angle(response_of(rows, [f - h, f + h])))
    return float(-(ph[1] - ph[0]) / (2.0 * h * 2.0 * math.pi))


def numerator(row):
    g, k, m0, m1, m2 = row[:5]
    return m0, m0 * k + m1, m0 + m2              # n2, n1, n0


def section_delay_at(row, x):
    """A section's group delay in frames at prototype frequency x = tan(pi f) / g; x may be inf."""
    g, k = row[0], row[1]
    n2, n1, n0 = numerator(row)
    if math.isinf(x):
        num = n1 / n2 if n2 != 0.0 else (n0 / n1 if n1 != 0.0 else 0.0)
        return (k - num) * g / 2.0
    warp = (1.0 + g * g * x * x) / (2.0 * g)
    den = k * (1.0 + x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
    re, im = n0 - n2 * x * x, n1 * x
    num = n1 * (n0 + n2 * x * x) / (re * re + im * im) if (re * re + im * im) > 0.0 else 0.0
    return (den - num) * warp


def gain2_at(rows, x):
    """The cascade's power gain at the first section's prototype frequency x (a shelf is one section)."""
    out = 1.0
    for row in rows:
        k = row[1]
        n2, n1, n0 = numerator(row)
        if math.isinf(x):
            out *= n2 * n2
        else:
            out *= ((n0 - n2 * x * x) ** 2 + n1 * n1 * x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
    return out


def delay_at(rows, x):
    return sum(section_delay_at(row, x) for row in rows)


GRID = [0.0] + [2.0 ** (j / 8.0) for j in range(-32, 33)] + [math.inf]
THRESHOLD = 0.5 * (1.0 - 1.0 / 64.0)             # half power less a sixty-fourth: a tie at -3.0103 dB is inside


def reference_of(response, position):
    """Where the nominal is taken (section 6): 0 is DC, 1 the corner, inf Nyquist."""
    if response == "highpass":
        return math.inf
    if response == "bandpass" or (response == "morph" and position <= 0.5):
        return 1.0
    return 0.0


def known_points(rows):
    """The frequencies a design knows its features are at: its peaks, its numerator's corner, their skirts."""
    pts = []
    for row in rows:
        k = row[1]
        n2, n1, n0 = numerator(row)
        centres = [(1.0, k)]
        if n0 * n2 > 0.0:
            xz = math.sqrt(n0 / n2)
            centres.append((xz, abs(n1) / math.sqrt(n0 * n2)))
        for c, width in centres:
            for step in (0.0, 0.25, 0.5, 1.0, 2.0):
                for sign in (-1.0, 1.0):
                    x = c * (1.0 + sign * step * min(width, 1.0) / 2.0)
                    if x > 0.0:
                        pts.append(x)
        if k * k < 2.0:
            x = math.sqrt(1.0 - k * k / 2.0)
            pts += [x, 1.0 / x]
    return pts


def latency_numbers(rows, response, position=0.0, everything=None):
    """{nominal, deviation} by section 6: the grid, the points the design knows, and the band's edges."""
    if everything is None:
        everything = response in ("allpass", "bell", "low_shelf", "high_shelf")
    nominal = delay_at(rows, reference_of(response, position))
    pts = sorted(set(GRID + known_points(rows)))
    gains = [gain2_at(rows, x) for x in pts]
    floor = THRESHOLD * max(gains)
    inside = [everything or gg >= floor for gg in gains]
    extra = []
    for i in range(len(pts) - 1):
        if inside[i] != inside[i + 1] and not math.isinf(pts[i + 1]) and pts[i] > 0.0:
            lo, hi = (pts[i], pts[i + 1]) if inside[i] else (pts[i + 1], pts[i])       # lo is inside
            for _ in range(24):
                mid = math.sqrt(lo * hi)
                if gain2_at(rows, mid) >= floor:
                    lo = mid
                else:
                    hi = mid
            extra.append(lo)
    best = 0.0
    for x, ok in list(zip(pts, inside)) + [(x, True) for x in extra]:
        if ok:
            best = max(best, abs(delay_at(rows, x) - nominal))
    return nominal, best, len(pts) + len(extra)


DENSE = np.concatenate(([0.0], np.logspace(-4, 4, 400001)))


def dense_deviation(rows, response, position=0.0):
    everything = response in ("allpass", "bell", "low_shelf", "high_shelf")
    nominal = delay_at(rows, reference_of(response, position))
    x = DENSE
    gain = np.ones_like(x)
    delay = np.zeros_like(x)
    for row in rows:
        g, k = row[0], row[1]
        n2, n1, n0 = numerator(row)
        gain *= ((n0 - n2 * x * x) ** 2 + n1 * n1 * x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
        den = k * (1.0 + x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
        mag = (n0 - n2 * x * x) ** 2 + (n1 * x) ** 2
        num = np.where(mag > 0.0, n1 * (n0 + n2 * x * x) / np.where(mag > 0.0, mag, 1.0), 0.0)
        delay += (den - num) * (1.0 + g * g * x * x) / (2.0 * g)
    inside = np.ones_like(x, dtype=bool) if everything else gain >= THRESHOLD * float(np.max(gain))
    return float(np.max(np.abs(delay[inside] - nominal)))


def latency():
    print("== latency: the nominal by its closed forms; the deviation over the grid, the known points and the band's edges")
    worst = 0.0
    for response in ("lowpass", "notch", "allpass", "bell", "low_shelf", "high_shelf", "peak"):
        for f in (0.001, 0.01, 0.1, 0.3):
            for q in (0.5, 0.7071, 4.0):
                w = design(response, f, 1, q, gain_db=6.0)
                worst = max(worst, abs(delay_at(w, 0.0) - group_delay(w, 1e-6)) / max(abs(group_delay(w, 1e-6)), 1e-3))
    print(f"  nominal at DC against a numeric derivative at 1e-6, 84 designs: {worst:.2e} relative")
    w = design("highpass", 0.01, 1, 0.7071)
    print(f"  high-pass at Nyquist: closed {delay_at(w, math.inf):.6f}, numeric {group_delay(w, 0.5 - 1e-6):.6f}")
    w = design("bandpass", 0.01, 1, 4.0)
    print(f"  band-pass at its corner: closed {delay_at(w, 1.0):.4f}, numeric {group_delay(w, 0.01):.4f}")
    under, over, most = {}, {}, 0

    def score(response, w, position=0.0):
        nonlocal most
        _, mine, used = latency_numbers(w, response, position)
        dense = dense_deviation(w, response, position)
        most = max(most, used)
        if dense > 1e-9:
            under[response] = max(under.get(response, 0.0), (dense - mine) / dense)
            over[response] = max(over.get(response, 0.0), (mine - dense) / dense)

    counts = 0
    for f in (1e-3, 0.01, 0.1, 0.25, 0.4):
        for q in (1.0 / K_MAX, 0.3, 0.5, 0.7071, 2.0, 5.8, 10.0, 20.0, 50.0, 100.0):
            for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
                score(response, design(response, f, 1, q))
                counts += 1
            for response in ("bell", "low_shelf", "high_shelf"):
                for db in (-24.0, -7.3, 6.0, 12.0, 24.0):
                    score(response, design(response, f, 1, q, gain_db=db))
                    counts += 1
            for p in (0.05, 0.125, 0.3, 0.45, 0.55, 0.7, 0.9):
                score("morph", design("morph", f, 1, q, position=p), p)
                counts += 1
        for s in (2, 4):
            for r in (0.0, 0.5, 0.9, 1.0):
                for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
                    score(response + " cascade", design(response, f, s, resonance=r))
                    counts += 1
    print(f"  {counts} designs against 400,002 points under the same rule; at most {most} points a design:")
    for response in under:
        print(f"    {response:17s} at most {100 * under[response]:6.2f} % under, {100 * over[response]:5.2f} % over")
    for s in (2, 4):
        a = latency_numbers(design("highpass", 0.01, s, t=F32), "highpass")[1]
        b = latency_numbers(design("highpass", 0.01, s, t=F64), "highpass")[1]
        print(f"  high-pass, {s} sections at 0.01, the float design's deviation and the double's: {a:.3f} and {b:.3f}")
    print("  the morph's nominal about its band-pass stop and its high-pass stop (0.01, Q 0.7071):")
    for p in (0.2, 0.249999, 0.25, 0.4, 0.5, 0.500001, 0.75):
        w = design("morph", 0.01, 1, 0.7071, position=p)
        print(f"    position {p}: {latency_numbers(w, 'morph', p)[0]:.3f}")
    for response, db in (("bell", 12.0), ("low_shelf", -12.0), ("high_shelf", 12.0)):
        print(f"  a nominal below 0: {response} of {db:+.0f} dB at 0.01, Q 0.7071: {latency_numbers(design(response, 0.01, 1, 0.7071, gain_db=db), response)[0]:.1f} frames")


# --- 6. The ramp, and a design that moves --------------------------------------------------------

def state_sum(w, frames=4000000):
    """The largest a state can reach for an input within 1: the sum of magnitudes of its impulse response."""
    g, a1, a2 = w[0], w[5], w[6]
    ic1, ic2, v0, s1, s2 = 0.0, 0.0, 1.0, 0.0, 0.0
    for n in range(frames):
        v3 = v0 - ic2
        v1 = a1 * ic1 + a2 * v3
        v2 = ic2 + g * v1
        ic1, ic2, v0 = 2.0 * v1 - ic1, 2.0 * v2 - ic2, 0.0
        s1 += abs(ic1)
        s2 += abs(ic2)
        if n > 64 and abs(ic1) + abs(ic2) < 1e-13 * (s1 + s2):
            break
    return max(s1, s2)


def ramp():
    print("== ramp: what a moving design can and cannot do to the states")
    rng = np.random.default_rng(3)
    worst = -math.inf
    for _ in range(400):
        ic1, ic2 = rng.uniform(-1.0, 1.0, 2)
        for _ in range(200):
            g = 10.0 ** rng.uniform(-4.0, 3.5)
            k = 10.0 ** rng.uniform(-2.0, math.log10(K_MAX))
            a1 = 1.0 / (1.0 + g * (g + k))
            a2 = g * a1
            before = ic1 * ic1 + ic2 * ic2
            v1 = a1 * ic1 - a2 * ic2
            v2 = ic2 + g * v1
            ic1, ic2 = 2.0 * v1 - ic1, 2.0 * v2 - ic2
            worst = max(worst, (ic1 * ic1 + ic2 * ic2 - before) / before)
    print(f"  zero input, a new g and k every frame, 80,000 frames: ic1^2 + ic2^2 grows by at most {worst:.1e} of itself")
    four = [design("lowpass", 0.0005, 1, 20.0)[0], design("lowpass", 0.49, 1, 20.0)[0], design("bandpass", 0.2, 1, 50.0)[0],
            design("lowpass", 0.02, 1, 0.5)[0]]
    steady = max(state_sum(w) for w in four)
    x = np.random.default_rng(1).uniform(-1.0, 1.0, 20000)
    for label, pick in (("noise, a design in turn every 7 frames", None), ("input and design chosen each frame to raise the states", "greedy")):
        ic1 = ic2 = 0.0
        top = 0.0
        for n in range(20000):
            options = [(four[(n // 7) % 4], float(x[n]))] if pick is None else [(w, s) for w in four for s in (-1.0, 1.0)]
            best = None
            for w, v0 in options:
                v1 = w[5] * ic1 + w[6] * (v0 - ic2)
                v2 = ic2 + w[0] * v1
                cand = (2.0 * v1 - ic1, 2.0 * v2 - ic2)
                if best is None or cand[0] ** 2 + cand[1] ** 2 > best[0] ** 2 + best[1] ** 2:
                    best = cand
            ic1, ic2 = best
            top = max(top, abs(ic1), abs(ic2))
        print(f"  four extreme designs, a jump at each change; {label}: largest state {top:.1f}")
    print(f"  the largest any of the four reaches alone, on its own worst input: {steady:.1f}")
    lo, hi = float(g_of(1e-4, F32)), float(g_of(0.4999, F32))
    for frames in (1 << 16, 1 << 24):
        step = (F32(hi) - F32(lo)) / F32(frames)
        below = sum(1 for left in range(frames - 1, frames - 4097, -1) if float(F32(hi) - step * F32(left)) < lo)
        print(f"  float, g ramped from 1e-4 to 0.4999 of the rate over {frames} frames: of the first 4,096 words, {below} are below the start")
    start, goal = F32(0.3), F32(1.7)
    step = (goal - start) / F32(1000)
    print(f"  a ramp of 1,000 frames from 0.3 to 1.7 in float: the first frame's word is {float(goal - step * F32(999)):.6f} "
          f"(a thousandth of the way is {0.3 + 1.4 / 1000:.6f}); the last is the goal, copied")


# --- 7. Float ----------------------------------------------------------------------------------

def tdf2_float(b, x):
    b0, b1, b2, a1, a2 = (F32(v) for v in b)
    z1 = z2 = F32(0)
    y = np.empty(len(x), dtype=F32)
    for n, v in enumerate(x.astype(F32)):
        out = b0 * v + z1
        z1 = b1 * v - a1 * out + z2
        z2 = b2 * v - a2 * out
        y[n] = out
    return y


def float_():
    print("== float: a design made in float, its low frequencies, and where it gives way")
    worst = {"tan(pi f)": 0.0, "the two forms": 0.0}
    for f in [10.0 ** e for e in np.linspace(-5.0, math.log10(0.25), 200)] + [0.5 - 10.0 ** e for e in np.linspace(-4.0, math.log10(0.25), 200)]:
        exact = math.tan(math.pi * float(F32(f)))                      # of the frequency the float holds
        worst["tan(pi f)"] = max(worst["tan(pi f)"], abs(float(np.tan(F32(math.pi) * F32(f))) - exact) / exact)
        worst["the two forms"] = max(worst["the two forms"], abs(float(g_of(f, F32)) - exact) / exact)
    for name, err in worst.items():
        print(f"  g in float by {name}, 400 frequencies from 1e-5 to 1/2 - 1e-4, against the g of the float's own frequency: {err:.1e}")
    print("  settled gain in dB of an order-2 Butterworth low-pass from a step (exactly 0), designed and run in float:")
    print("    frequency   level    this form    direct form (transposed II, its coefficients made in double)")
    for f in (1e-3, 2e-4, 1e-4):
        n = int(40.0 / f)
        words = design("lowpass", f, 1, 0.70710678118654752, t=F32)
        direct = biquad_of(design("lowpass", f, 1, 0.70710678118654752)[0])
        for db in (0.0, -40.0, -80.0):
            level = 10.0 ** (db / 20.0)
            x = np.full(n, level)
            a = float(np.mean(run(words, x, F32)[-n // 8:].astype(F64)))
            b = float(np.mean(tdf2_float(direct, x)[-n // 8:].astype(F64)))
            print(f"    {f:9.0e}  {db:5.0f}    {20 * math.log10(abs(a) / level):+9.5f}    {20 * math.log10(abs(b) / level):+9.5f}")
    print("  a tone at a quarter of the corner riding on a DC of 0.5, through the same low-pass: the tone's gain in dB")
    for f, n in ((1e-3, 60000), (1e-4, 400000)):
        cells = []
        for db in (-40, -60, -80, -100):
            amp = 0.5 * 10.0 ** (db / 20.0)
            t = np.arange(n)
            x = 0.5 + amp * np.sin(2.0 * math.pi * (f / 4.0) * t)
            y = run(design("lowpass", f, 1, 0.70710678118654752, t=F32), x, F32).astype(F64)[n // 2:]
            y = y - np.mean(y)
            c = 2.0 * np.mean(y * np.cos(2.0 * math.pi * (f / 4.0) * t[n // 2:]))
            s = 2.0 * np.mean(y * np.sin(2.0 * math.pi * (f / 4.0) * t[n // 2:]))
            got = math.hypot(c, s)
            cells.append(f"{db} dB: {20 * math.log10(got / amp):+.3f}" if got > 0.0 else f"{db} dB: gone")
        print(f"    at {f:g}, the tone under the DC by " + "; ".join(cells))


# --- 8. Fixed point ----------------------------------------------------------------------------

def rnd(v, shift):
    """v / 2^shift, rounded half up."""
    return (v + (1 << (shift - 1))) >> shift


class Fixed:
    """The integer kernel of section 10: states in a 64-bit word, the same kernel for q15, q31 and Q4.27.

    The states have `above` bits over the format's own range and the rest of the word below it; g, k and
    the mixes are Q5.26, a1 and a2 Q1.30. The two states saturate at STATE of the format's full scales
    and what one section hands the next at JOINT, so that no node leaves the word.
    """

    STATE, JOINT = 180, 64

    def __init__(self, sample_bits, sample_frac, above=8):
        self.sample_bits, self.sample_frac = sample_bits, sample_frac
        self.frac = 63 - above - (sample_bits - 1 - sample_frac)     # of one unit of the format
        self.up = self.frac - sample_frac
        self.full = 1 << (63 - above)                                 # the format's full scale, in a state
        self.word = 1 << 63
        self.overflowed = False

    @staticmethod
    def quantise(row):
        return tuple(int(round(float(v) * (1 << 26))) for v in row[:5])

    @staticmethod
    def reciprocal(gq, kq):
        """a1 = 1 / (1 + g (g + k)) in Q1.30: a 32-bit quotient, then one Newton step in exact products."""
        d = (1 << 52) + gq * (gq + kq)                    # Q.52, exactly
        r = (1 << 50) // (d >> 32)                        # Q.30, some 20 bits right
        return (r * ((1 << 83) - d * r)) >> 82, d

    @staticmethod
    def newton(r, d):
        """Two Newton steps from the frame before's a1."""
        for _ in range(2):
            r = (r * ((1 << 83) - d * r)) >> 82
        return r

    def words(self, row):
        gq, kq, m0, m1, m2 = self.quantise(row)
        a1, _ = self.reciprocal(gq, kq)
        return gq, kq, m0, m1, m2, a1, rnd(gq * a1, 26)

    def sat(self, v, limit):
        return max(-limit, min(limit, v))

    def frame(self, w, ic, v0):
        """One section, one frame: the new states in place, the output in the states' format."""
        gq, kq, m0, m1, m2, a1, a2 = w
        v3 = v0 - ic[1]
        v1 = rnd(a1 * ic[0] + a2 * v3, 30)
        self.overflowed |= abs(v3) >= self.word or abs(v1) >= self.word
        v2 = self.sat(ic[1] + rnd(gq * v1, 26), self.word - 1)
        ic[0] = self.sat(2 * v1 - ic[0], self.STATE * self.full)
        ic[1] = self.sat(2 * v2 - ic[1], self.STATE * self.full)
        return m0 * v0 + m1 * v1 + m2 * v2                 # Q.26 over the states' format, exactly

    def run(self, rows, x, ic=None, trace=None):
        ws = [self.words(r) for r in rows]
        ic = ic if ic is not None else [[0, 0] for _ in ws]
        top, y = 0, []
        hi, lo = (1 << (self.sample_bits - 1)) - 1, -(1 << (self.sample_bits - 1))
        for s in x:
            v0 = int(s) << self.up
            for i, w in enumerate(ws):
                acc = self.frame(w, ic[i], v0)
                if i < len(ws) - 1:
                    v0 = self.sat(rnd(acc, 26), self.JOINT * self.full)
            y.append(max(lo, min(hi, rnd(acc, 26 + self.up))))
            top = max(top, max(abs(v) for s2 in ic for v in s2))
        if trace is not None:
            trace["top"] = top / self.full
            trace["state"] = ic
        return y

    def model(self, rows):
        """The double model of the rounded words."""
        out = []
        for r in rows:
            gq, kq, m0, m1, m2, a1, a2 = self.words(r)
            out.append((gq / 2.0 ** 26, kq / 2.0 ** 26, m0 / 2.0 ** 26, m1 / 2.0 ** 26, m2 / 2.0 ** 26, a1 / 2.0 ** 30, a2 / 2.0 ** 30))
        return out


def state_sums(words, frames=None):
    """The sums of magnitudes of the impulse responses from the stage's input to each section's two
    states and to each section's output: what an input within 1 can drive them to. Over `frames`
    frames, or until what is left is nothing."""
    ic = [[0.0, 0.0] for _ in words]
    s = [[0.0, 0.0] for _ in words]
    joint = [0.0] * len(words)
    v_in, n = 1.0, 0
    while frames is None or n < frames:
        v0, live = v_in, 0.0
        for i, (g, k, m0, m1, m2, a1, a2) in enumerate(words):
            v3 = v0 - ic[i][1]
            v1 = a1 * ic[i][0] + a2 * v3
            v2 = ic[i][1] + g * v1
            ic[i] = [2.0 * v1 - ic[i][0], 2.0 * v2 - ic[i][1]]
            v0 = m0 * v0 + m1 * v1 + m2 * v2
            s[i][0] += abs(ic[i][0])
            s[i][1] += abs(ic[i][1])
            joint[i] += abs(v0)
            live += abs(ic[i][0]) + abs(ic[i][1])
        v_in, n = 0.0, n + 1
        if frames is None and n > 64 and live < 1e-13 * max(max(p) for p in s):
            break
    return [max(p) for p in s], joint


def counted(words):
    """make()'s count (section 10.5): over the practical tail's frames, and a 1024th more."""
    states, joints = state_sums(words, tail_bound(words, math.log(1e6)))
    scale = 1.0 + 2.0 ** -10
    return max(states) * scale, (max(joints[:-1]) * scale if len(words) > 1 else 0.0)


def fits(words):
    state, joint = counted(words)
    return state <= Fixed.STATE and joint <= Fixed.JOINT


def sums_grid(designs):
    """state_sums for many designs of one section count at once: the largest state sum and joint sum of each."""
    count = len(designs[0])
    cols = [[np.array([d[i][j] for d in designs]) for j in range(7)] for i in range(count)]
    ic = [[np.zeros(len(designs)), np.zeros(len(designs))] for _ in range(count)]
    s = [[np.zeros(len(designs)), np.zeros(len(designs))] for _ in range(count)]
    joint = [np.zeros(len(designs)) for _ in range(count)]
    frames = max(tail_bound(d, math.log(1e6)) for d in designs)
    v_in = np.ones(len(designs))
    for n in range(frames):
        v0 = v_in
        for i, (g, k, m0, m1, m2, a1, a2) in enumerate(cols):
            v1 = a1 * ic[i][0] + a2 * (v0 - ic[i][1])
            v2 = ic[i][1] + g * v1
            ic[i][0] = 2.0 * v1 - ic[i][0]
            ic[i][1] = 2.0 * v2 - ic[i][1]
            v0 = m0 * v0 + m1 * v1 + m2 * v2
            s[i][0] += np.abs(ic[i][0])
            s[i][1] += np.abs(ic[i][1])
            joint[i] += np.abs(v0)
        v_in = np.zeros(len(designs))
    state = np.max(np.array([np.maximum(a, b) for a, b in s]), axis=0)
    between = np.max(np.array(joint[:-1]), axis=0) if count > 1 else np.zeros(len(designs))
    return state, between


def fixed():
    print("== fixed: one 64-bit kernel; states Q8.55 under q15 and q31, Q12.51 under Q4.27")
    rng = np.random.default_rng(2)
    g_lo, g_hi = math.log2(math.tan(math.pi * 1e-4) * 2 ** 26), 31.0
    k_lo, k_hi = math.log2(K_MIN * 2 ** 26), 30.0
    lo_err, hi_err, bad = 0.0, 0.0, 0
    for _ in range(100000):
        gq, kq = int(2.0 ** rng.uniform(g_lo, g_hi)), int(2.0 ** rng.uniform(k_lo, k_hi))
        r, d = Fixed.reciprocal(gq, kq)
        err = r - Fraction(1 << 82, d)
        lo_err, hi_err = min(lo_err, float(err)), max(hi_err, float(err))
        a2 = rnd(gq * r, 26)
        x = 2 * (((1 << 30) - r) * (1 << 26) - gq * a2)            # Q.56: 2 (1 - a1 - g a2), exactly
        ideal = 2 * kq * a2
        bad += not (x > 0 and abs(x - ideal) * 8 <= ideal)
    edge = [Fixed.reciprocal(gq, kq)[0] for gq in (int(2 ** g_lo), (1 << 31) - 1) for kq in (int(2 ** k_lo), 1 << 30)]
    print(f"  the reciprocal, 100,000 words from 1e-4 of the rate to g of 32 and k from 1/100 to 16: from {lo_err:+.4f} to {hi_err:+.4f} LSB "
          f"of Q1.30 of the exact one; at the four corners {edge} (2^30 is {1 << 30})")
    print(f"  those words' damping, 2 (1 - a1 - g a2), outside an eighth of 2 k a2 or not above 0: {bad} of them")
    worst, seeded, divided = 0.0, 0, 0
    for _ in range(300):
        g0, g1 = (int(2.0 ** rng.uniform(g_lo, g_hi)) for _ in range(2))
        k0, k1 = (int(2.0 ** rng.uniform(k_lo, k_hi)) for _ in range(2))
        frames = int(2.0 ** rng.uniform(0.0, 14.0))
        r, d_before = Fixed.reciprocal(g0, k0)
        for left in range(frames - 1, -1, -1):
            gq = g1 - ((((g1 - g0) << 30) // frames) * left >> 30)
            kq = k1 - ((((k1 - k0) << 30) // frames) * left >> 30)
            d = (1 << 52) + gq * (gq + kq)
            if abs(d - d_before) <= d_before >> 8:
                r = Fixed.newton(r, d)
                seeded += 1
            else:
                r = Fixed.reciprocal(gq, kq)[0]
                divided += 1
            worst = max(worst, abs(float(r - Fraction(1 << 82, d))))
            d_before = d
    print(f"  followed through 300 random ramps, two Newton steps from the frame before's where d moved by under 2^-8 of itself: "
          f"within {worst:.2f} LSB; {seeded} frames so, {divided} by the quotient")

    for name, fx in (("q15", Fixed(16, 15)), ("q31", Fixed(32, 31)), ("Q4.27", Fixed(32, 27))):
        full = 1 << fx.sample_frac                                   # the sample's 1.0
        top = (1 << (fx.sample_bits - 1)) - 1
        settle = math.log(2.0) * (fx.sample_bits + 3)                # nepers to fall below the last bit
        f0 = 1e-4
        print(f"  {name}: states Q{63 - fx.frac}.{fx.frac}, {fx.up} bits below the sample's last")
        cases = [("lowpass", f0, 0.7071, 0.37 * f0), ("lowpass", f0, 50.0, f0), ("bandpass", f0, 50.0, f0), ("lowpass", 0.01, 8.0, 0.01),
                 ("highpass", 0.1, 0.7071, 0.4), ("lowpass", 0.4, 0.7071, 0.31830988), ("high_shelf", 0.01, 0.7071, 0.0237)]
        floor_words, floor_ideal = [], []
        for response, f, q, tone in cases:
            rows = rows_of(response, f, 1, q, gain_db=(12.0 if response == "high_shelf" else 0.0))
            n = int(min(max(60.0 * q / f, 4000.0), 120000.0))
            level = 0.5 / max(1.0, 10.0 ** (peak_db(stored(rows)) / 20.0))
            x = [int(round(level * full * math.sin(2.0 * math.pi * tone * i))) for i in range(n)]
            y = np.array(fx.run(rows, x), dtype=np.float64)[n // 2:] / full
            xr = np.array(x, dtype=np.float64) / full
            floor_words.append(20 * math.log10(float(np.sqrt(np.mean((y - run(fx.model(rows), xr)[n // 2:]) ** 2))) + 1e-300))
            floor_ideal.append(20 * math.log10(float(np.sqrt(np.mean((y - run(stored(rows), xr)[n // 2:]) ** 2))) + 1e-300))
        print(f"    7 tones, corners at resonance among them: error against the double model of its words {max(floor_words):.1f} to {min(floor_words):.1f} dBFS rms; "
              f"against the ideal design {max(floor_ideal):.1f} to {min(floor_ideal):.1f}")
        wrong = runs = 0
        for f, sections, q, levels in ((10 * f0, 1, 0.5, 9), (10 * f0, 1, 0.7071, 9), (10 * f0, 1, 1.0, 9), (10 * f0, 4, None, 9),
                                       (f0, 1, 0.5, 3), (f0, 1, 0.7071, 3), (f0, 4, None, 2)):
            rows = rows_of("lowpass", f, sections, q or 1.0)
            frames = tail_bound(stored(rows), settle)
            fixed_levels = [top, -top - 1, 1, -1, 327 if name == "q15" else 327 << 16, -7345 if name == "q15" else -(7345 << 16) - 5]
            for level in (fixed_levels + [int(v) for v in rng.integers(-top, top, 3)])[:levels]:
                tail = fx.run(rows, [level] * (frames + 64))[-64:]
                wrong += set(tail) != {level}
                runs += 1
        print(f"    low-pass at {f0:g} and {10 * f0:g}, Q 0.5, 0.7071, 1 and four sections, {runs} steps held for the frames of {settle:.1f} nepers: "
              f"not settled on the input, exactly, in {wrong}")
        nonzero = runs = 0
        for response, f, q, db in (("lowpass", f0, 0.5, 0.0), ("low_shelf", 2 * f0, 0.7071, 24.0), ("low_shelf", 10 * f0, 0.5412, 24.0),
                                   ("high_shelf", 10 * f0, 1.0, 24.0), ("bell", 10 * f0, 0.5, 24.0), ("lowpass", 0.01, 64.0, 0.0),
                                   ("highpass", 0.02, 50.0, 0.0), ("allpass", 0.01, 0.7071, 0.0)):
            rows = rows_of(response, f, 1, q, gain_db=db)
            if not fits(stored(rows)):
                print(f"    ({response} at {f:g}, Q {q:g}, {db:+g} dB is not accepted)")
                continue
            frames = tail_bound(stored(rows), settle + math.log(64.0))
            for _ in range(4):
                ic = [[int(rng.integers(-fx.full, fx.full)), int(rng.integers(-fx.full, fx.full))]]
                nonzero += set(fx.run(rows, [0] * (frames + 256), ic)[-256:]) != {0}
                runs += 1
        print(f"    zero input from random states within a full scale, shelves of +24 dB and Q to 64 among them, {runs} runs: an output not 0 at rest in {nonzero}")
        silent = total = 0
        loudest, held = 0.0, 0.0
        for response, f, sections, q, r, db in [(resp, f, 1, q, 0.0, 0.0) for resp in ("lowpass", "highpass", "bandpass", "peak")
                                                for f in (1e-4, 1e-3, 0.01, 0.1, 0.4) for q in (0.5, 0.7071, 5.0, 30.0, 100.0)] + \
                                               [(resp, f, 4, 1.0, r, 0.0) for resp in ("lowpass", "allpass") for f in (1e-4, 0.01, 0.3) for r in (0.0, 0.9)] + \
                                               [("low_shelf", f, 1, 0.7071, 0.0, 24.0) for f in (1e-4, 0.01)]:
            rows = rows_of(response, f, sections, q, resonance=r, gain_db=db)
            _, states, out = stall_numbers(fx.model(rows), F64, ROUNDED)
            total += 1
            silent += out < 2.0 ** (fx.up - 1)
            loudest = max(loudest, out / 2.0 ** fx.up)
        for response, f, q in (("lowpass", 1e-3, 0.7071), ("lowpass", 0.01, 30.0), ("highpass", 0.2, 5.0)):
            rows = rows_of(response, f, 1, q)
            _, states, out = stall_numbers(fx.model(rows), F64, ROUNDED)
            trace = {}
            frames = tail_bound(stored(rows), math.log(fx.full / states[0]) + 3.0) + 2000
            fx.run(rows, [0] * frames, [[fx.full // 3, -fx.full // 5]], trace)
            held = max(held, max(abs(v) for v in trace["state"][0]) / states[0])
        print(f"    what the two roundings can hold at the output, by the design's own bound: under half the sample's last bit in {silent} of {total} designs; "
              f"at most {loudest:.3g} of that bit; the states at rest in 3 runs are at most {held:.3f} of their bound")
        stuck = runs = 0
        fx.overflowed = False
        rows = rows_of("lowpass", 0.01, 1, 50.0)
        limit = Fixed.STATE * fx.full
        for _ in range(60):
            ic = [[int(rng.integers(-limit, limit)), int(rng.integers(-limit, limit))]]
            trace = {}
            fx.run(rows, [0] * 40000, ic, trace)
            stuck += max(abs(v) for v in trace["state"][0]) > fx.full >> 8
            runs += 1
        loud = runs2 = 0
        for response, f, q in (("lowpass", 0.01, 100.0), ("bandpass", 0.3, 100.0), ("lowpass", 0.45, 30.0), ("highpass", 0.49, 5.0)):
            rows = rows_of(response, f, 1, q)
            x = [int(v) for v in rng.choice([top, -top - 1], 6000)] + [0] * tail_bound(stored(rows), settle + math.log(512.0))
            square = [top if (i * f) % 1.0 < 0.5 else -top - 1 for i in range(6000)] + x[6000:]
            for drive in (x, square):
                loud += set(fx.run(rows, drive)[-64:]) != {0}
                runs2 += 1
        print(f"    zero input from states anywhere within the limit, low-pass 0.01 Q 50, {runs} runs of 40,000 frames: not decayed in {stuck}; "
              f"driven into the limit by full-scale noise and a square at the corner, then zero input, {runs2} runs: not back at 0 in {loud}; "
              f"a node past the word in any of them: {fx.overflowed}")

    print("  make()'s count over the practical tail's frames against the whole sum:")
    worst = 0.0
    for response, f, s, q, r in (("lowpass", 0.01, 1, 0.5, 0.0), ("lowpass", 0.01, 1, 20.0, 0.0), ("bandpass", 0.25, 1, 100.0, 0.0),
                                 ("lowpass", 0.01, 4, 1.0, 0.9), ("peak", 0.1, 2, 1.0, 0.5), ("allpass", 0.4, 4, 1.0, 0.0)):
        w = design(response, f, s, q, resonance=r)
        whole = max(state_sums(w)[0])
        worst = max(worst, abs(whole - counted(w)[0] / (1.0 + 2.0 ** -10)) / whole)
    print(f"    6 designs: the frames past it hold at most {worst:.1e} of the sum")
    w = design("lowpass", 0.01, 1, 20.0)
    print(f"    low-pass at 0.01, Q 20: {tail_bound(w, math.log(1e6))} frames counted, a state's sum {counted(w)[0]:.2f}; "
          f"at 1e-4, Q 100: {tail_bound(design('lowpass', 1e-4, 1, 100.0), math.log(1e6))} frames")
    print(f"  one section, an input within full scale: the largest Q of the listed whose states stay within {Fixed.STATE} full scales, by corner:")
    qs = (1.0, 2.0, 4.0, 6.0, 8.0, 10.0, 15.0, 20.0, 25.0, 30.0, 40.0, 50.0, 60.0, 70.0, 80.0, 90.0, 100.0)
    fs = (0.01, 0.1, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.48, 0.49)
    grid = [design("lowpass", f, 1, q) for f in fs for q in qs]
    state, _ = sums_grid(grid)
    state = state.reshape(len(fs), len(qs)) * (1.0 + 2.0 ** -10)
    print("    " + "; ".join(f"{f}: {max([q for q, v in zip(qs, row) if v <= Fixed.STATE], default=0):g}" for f, row in zip(fs, state)))
    print(f"    the sum at Q 100 and the lowest of them is {state[0][-1]:.1f}, and 4 Q / pi is {400.0 / math.pi:.1f}")
    res = (0.0, 0.5, 0.7, 0.8, 0.85, 0.9, 0.92, 0.94, 0.95, 0.96, 0.97, 0.98, 1.0)
    fs = (0.01, 0.1, 0.25, 0.4)
    print(f"  cascades: the largest resonance of the listed that is accepted (states within {Fixed.STATE}, joints within {Fixed.JOINT}), at {fs}:")
    for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
        cells = []
        for sections in (2, 4):
            grid = [design(response, f, sections, resonance=r) for f in fs for r in res]
            state, joint = sums_grid(grid)
            ok = ((state * (1.0 + 2.0 ** -10) <= Fixed.STATE) & (joint * (1.0 + 2.0 ** -10) <= Fixed.JOINT)).reshape(len(fs), len(res))
            cells.append(" ".join(f"{max([r for r, good in zip(res, row) if good], default=-1):g}" for row in ok))
        print(f"    {response:9s} 2 sections: {cells[0]};  4 sections: {cells[1]}")
    print("  cascades at resonance 0: the largest state and the largest joint, in full scales, at 0.01 and 0.4:")
    for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
        cells = []
        for sections in (2, 4):
            for f in (0.01, 0.4):
                states, joints = state_sums(design(response, f, sections))
                cells.append(f"{max(states):.1f}/{max(joints[:-1]):.1f}")
        print(f"    {response:9s} 2 sections: {cells[0]} {cells[1]};  4 sections: {cells[2]} {cells[3]}")
    print("  the mixes against Q5.26's 32: the lowest Q a shelf or a bell of +24 dB can have, and the highest corner:")
    a = 10.0 ** (24.0 / 40.0)
    print(f"    high shelf: Q above {(a - 1.0) * a / 32.0:.3f}; bell: Q above {(a * a - 1.0) / (a * 32.0):.3f}; "
          f"a high shelf's own g below 32 up to {math.atan(32.0 / math.sqrt(a)) / math.pi:.4f} of the rate; a plain section's up to {math.atan(32.0) / math.pi:.4f}")
    for response, db in (("bell", 24.0), ("bell", 12.0), ("low_shelf", 24.0), ("high_shelf", 24.0)):
        cells = []
        for f in (0.01, 0.1, 0.25):
            grid = [design(response, f, 1, q, gain_db=db) for q in qs]
            state, _ = sums_grid(grid)
            cells.append(f"{max([q for q, v in zip(qs, state) if v * (1.0 + 2.0 ** -10) <= Fixed.STATE], default=0):g}")
        print(f"    {response} of {db:+g} dB: the largest Q accepted at 0.01, 0.1, 0.25: {', '.join(cells)}")
    print("  the ramp's step with 30 bits of fraction, g's words at 48 kHz:")
    for a_hz, b_hz, frames in ((20, 30, 48000), (100, 200, 480000), (20, 20000, 48)):
        w0, w1 = (int(round(math.tan(math.pi * hz / 48000.0) * (1 << 26))) for hz in (a_hz, b_hz))
        step = ((w1 - w0) << 30) // frames
        first = w1 - ((step * (frames - 1)) >> 30)
        mid = w1 - ((step * (frames // 2)) >> 30)
        print(f"    {a_hz} to {b_hz} Hz over {frames} frames: words {w0} to {w1}; the first frame's {first}, half way {mid}, the last {w1 - ((step * 0) >> 30)}")


SECTIONS = {"responses": responses, "words": words, "tails": tails, "stall": stall, "latency": latency, "ramp": ramp,
            "float": float_, "fixed": fixed}

if __name__ == "__main__":
    for name in (sys.argv[1:] or SECTIONS):
        SECTIONS[name]()
