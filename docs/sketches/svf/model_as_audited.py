#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The model of docs/design/svf.md as it was audited on 2026-12-06 (at face855), kept so that audit_checks.py runs.

Throwaway evidence, as docs/sketches/config-state/ is: nothing in the library is built from it.
Each section prints the numbers the design document quotes; the document names the section.

    python3 docs/sketches/svf/model.py            # every section
    python3 docs/sketches/svf/model.py tails      # one of: responses tails latency ramp float fixed

It needs numpy and nothing else.
"""

import math
import sys

import numpy as np

RESPONSES = ("lowpass", "highpass", "bandpass", "notch", "peak", "allpass", "bell", "low_shelf", "high_shelf")
BUTTERWORTH_Q = {
    1: (0.70710678118654752,),
    2: (0.54119610014619698, 1.30656296487637653),
    4: (0.50979557910415918, 0.60134488693504529, 0.89997622313641570, 2.56291544774150610),
}


# --- The design: a section is (g, k, m0, m1, m2) ----------------------------------------------

def section(response, f, q, gain_db=0.0, morph=0.0):
    """One section's row, by the document's section 3."""
    g = math.tan(math.pi * f)
    k = 1.0 / q
    a = 10.0 ** (gain_db / 40.0)
    if response == "lowpass":
        m = (0.0, 0.0, 1.0)
    elif response == "highpass":
        m = (1.0, -k, -1.0)
    elif response == "bandpass":
        m = (0.0, 1.0, 0.0)
    elif response == "notch":
        m = (1.0, -k, 0.0)
    elif response == "peak":
        m = (1.0, -k, -2.0)
    elif response == "allpass":
        m = (1.0, -2.0 * k, 0.0)
    elif response == "bell":
        k = 1.0 / (q * a)
        m = (1.0, k * (a * a - 1.0), 0.0)
    elif response == "low_shelf":
        g = g / math.sqrt(a)
        m = (1.0, k * (a - 1.0), a * a - 1.0)
    elif response == "high_shelf":
        g = g * math.sqrt(a)
        m = (a * a, k * (1.0 - a) * a, 1.0 - a * a)
    elif response == "morph":
        corner = ((0.0, 0.0, 1.0), (0.0, 1.0, 0.0), (1.0, -k, -1.0), (1.0, -k, 0.0), (0.0, 0.0, 1.0))
        p = min(max(morph, 0.0), 1.0) * 4.0
        i = min(int(p), 3)
        t = p - i
        m = tuple(corner[i][j] + t * (corner[i + 1][j] - corner[i][j]) for j in range(3))
    else:
        raise ValueError(response)
    return (g, k) + m


def cascade(response, f, sections, resonance=0.0, morph=0.0):
    """Two or four sections: the Butterworth spread, the last sharpened by the resonance."""
    rows = []
    for i, q in enumerate(BUTTERWORTH_Q[sections]):
        k = 1.0 / q
        if i == sections - 1:
            k = max(k * (1.0 - resonance), 0.01)
        rows.append(section(response, f, 1.0 / k, morph=morph))
    return rows


def derived(g, k):
    a1 = 1.0 / (1.0 + g * (g + k))
    return a1, g * a1


def run(rows, x, dtype=np.float64, der=None):
    """The kernel, a frame at a time, in dtype; `der` gives a1 and a2 where they are not derived here."""
    t = dtype
    rows = [tuple(t(v) for v in r) for r in rows]
    if der is None:
        der = [(t(1) / (t(1) + g * (g + k)),) for (g, k, _, _, _) in rows]
        der = [(a1, rows[i][0] * a1) for i, (a1,) in enumerate(der)]
    ic = [[t(0), t(0)] for _ in rows]
    y = np.empty(len(x), dtype=t)
    two = t(2)
    for n, v0 in enumerate(x.astype(t)):
        for (g, k, m0, m1, m2), (a1, a2), s in zip(rows, der, ic):
            v3 = v0 - s[1]
            v1 = a1 * s[0] + a2 * v3
            v2 = s[1] + g * v1
            s[0] = two * v1 - s[0]
            s[1] = two * v2 - s[1]
            v0 = m0 * v0 + m1 * v1 + m2 * v2
        y[n] = v0
    return y


def biquad_of(row):
    """The section as b0, b1, b2, a1, a2 (the document's section 3.4)."""
    g, k, m0, m1, m2 = row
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


# --- 1. The responses --------------------------------------------------------------------------

def responses():
    print("== responses: the kernel is its transfer function, and eight are the cookbook's")
    worst_kernel = 0.0
    worst_cook = {}
    n = 1 << 15
    for response in RESPONSES:
        for f in (0.001, 0.01, 0.1, 0.25, 0.4, 0.49):
            for q in (0.5, 0.7071, 2.0, 10.0):
                for db in ((-12.0, 6.0, 24.0) if response in ("bell", "low_shelf", "high_shelf") else (0.0,)):
                    row = section(response, f, q, db)
                    mine = biquad_of(row)
                    if response != "peak":
                        ref = cookbook(response, f, q, db)
                        err = max(abs(u - v) for u, v in zip(mine, ref))
                        worst_cook[response] = max(worst_cook.get(response, 0.0), err)
                    if f >= 0.01 and q <= 2.0:
                        x = np.zeros(n)
                        x[0] = 1.0
                        h = np.fft.rfft(run([row], x))
                        fr = np.arange(len(h)) / n
                        worst_kernel = max(worst_kernel, float(np.max(np.abs(h - response_of([row], fr)))))
    print(f"  kernel's impulse response against its transfer function, largest difference: {worst_kernel:.2e}")
    for response, err in worst_cook.items():
        print(f"  {response:10s} coefficients against the cookbook's, largest difference: {err:.2e}")
    for sections in (1, 2, 4):
        rows = cascade("lowpass", 1000.0 / 48000.0, sections) if sections > 1 else [section("lowpass", 1000.0 / 48000.0, 0.70710678118654752)]
        db = 20.0 * math.log10(abs(response_of(rows, [1000.0 / 48000.0])[0]))
        print(f"  low-pass, {sections} section(s), at its cutoff: {db:.4f} dB")
    for p in (0.0, 0.125, 0.25, 0.5, 0.75, 1.0):
        row = section("morph", 0.05, 2.0, morph=p)
        print(f"  morph {p:5.3f}: mixes {row[2]:+.3f} {row[3]:+.3f} {row[4]:+.3f}")


# --- 2. The tails ------------------------------------------------------------------------------

def cascade_matrix(rows):
    """Zero input: the cascade's states (ic1, ic2 a section) a frame on, s' = T s."""
    count = len(rows)
    t = np.zeros((2 * count, 2 * count))
    u = np.zeros(2 * count)                      # this section's input as a row over the old state
    for i, (g, k, m0, m1, m2) in enumerate(rows):
        a1, a2 = derived(g, k)
        a3 = g * a2
        o = 2 * i
        v1 = a2 * u
        v2 = a3 * u
        v1[o], v1[o + 1] = v1[o] + a1, v1[o + 1] - a2
        v2[o], v2[o + 1] = v2[o] + a2, v2[o + 1] + 1.0 - a3
        t[o] = 2.0 * v1
        t[o, o] -= 1.0
        t[o + 1] = 2.0 * v2
        t[o + 1, o + 1] -= 1.0
        u = m0 * u + m1 * v1 + m2 * v2
    return t


def true_tail(rows, nepers):
    """One past the last n at which ln ||T^n||_inf is not below -nepers (the norm ripples)."""
    t = cascade_matrix(rows)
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
    m, scale = power(hi)
    for n in range(hi, hi + 2048):
        if norm_log(m, scale) >= goal:
            last_fail = n
        m, scale = scaled(m @ t, scale)
    return last_fail + 1


def pole_radius(g, k):
    if k < 2.0:
        return math.sqrt((1.0 - g * k + g * g) / (1.0 + g * k + g * g))
    root = math.sqrt(k * k - 4.0)
    return max(abs((1.0 + g * lam) / (1.0 - g * lam)) for lam in ((-k + root) / 2.0, (-k - root) / 2.0))


def bound_tail(rows, nepers):
    """The document's bound (section 5.2): no search and no matrix, a recurrence over the sections.

    Each section's zero-input step is C, the same matrix in the integrators' outputs and in the
    stored states, with ||C^m||_2 <= min(kappa rho^m, (1 + sqrt(2) m) rho^(m - 1)); the section
    after it is driven by its output. The result is an n with every state below exp(-nepers) of
    the largest any state began at.
    """
    consts = []
    for g, k, m0, m1, m2 in rows:
        a1, a2 = derived(g, k)
        a3 = g * a2
        kappa = math.sqrt((2.0 + k) / abs(2.0 - k)) if k != 2.0 else math.inf
        consts.append((pole_radius(g, k), kappa, 2.0 * a2 * math.sqrt(1.0 + g * g),
                       math.hypot(m1 * a1 + m2 * a2, -m1 * a2 + m2 * (1.0 - a3)), abs(m0 + m1 * a2 + m2 * a3)))
    decay = -math.log(max(c[0] for c in consts))
    need = nepers + 0.5 * math.log(2.0)              # a state's 2-norm from its largest component

    def growth(n):
        drive, radius, worst = 0.0, 0.0, 0.0
        for rho, kappa, b, c, d in consts:
            kap = min(kappa, (1.0 + math.sqrt(2.0) * n) / rho)
            top = max(rho, radius)
            conv = min(n, top / abs(rho - radius)) / top if rho != radius else n / top
            mine = kap * (1.0 + b * drive * conv)
            drive, radius, worst = c * mine + d * drive, top, max(worst, mine)
        return math.log(worst)

    n = need / decay
    for _ in range(64):
        after = (need + growth(n)) / decay
        if after - n < 0.5:
            n = after
            break
        n = after
    return max(int(math.ceil(n)) + 1, 2 * len(rows))


def tails():
    print("== tails: the closed form is never shorter than the search, and by how much longer")
    exact = math.log(3.4028234e38) - math.log(1.17549435e-38)   # float: its largest value to its smallest normal
    practical = -math.log(1e-6)
    for name, nepers in (("exact (float)", exact), ("practical", practical)):
        worst_short, worst_long, where = 0.0, 0.0, None
        count = 0
        for sections in (1, 2, 4):
            for f in (1e-4, 1e-3, 0.01, 0.1, 0.25, 0.4, 0.49):
                for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
                    variants = ([("q", q) for q in (0.3, 0.5, 0.52, 0.7071, 2.0, 20.0)] if sections == 1
                                else [("res", r) for r in (0.0, 0.5, 0.95)])
                    for kind, v in variants:
                        rows = ([section(response, f, v)] if kind == "q" else cascade(response, f, sections, v))
                        if max(pole_radius(r[0], r[1]) for r in rows) < 1e-9:
                            continue  # deadbeat (g = 1, k = 2): both poles at 0, done in 2 frames a section
                        t = true_tail(rows, nepers)
                        b = bound_tail(rows, nepers)
                        count += 1
                        ratio = b / t
                        if ratio < 1.0 and 1.0 - ratio > worst_short:
                            worst_short = 1.0 - ratio
                        if ratio > worst_long:
                            worst_long, where = ratio, (sections, f, response, kind, v, t, b)
        print(f"  {name}: {count} designs; shorter than the search in none" if worst_short == 0.0
              else f"  {name}: {count} designs; SHORTER by up to {100 * worst_short:.1f} %")
        print(f"    longest against the search: x{worst_long:.3f} at {where}")
    for sections, f in ((1, 0.01), (4, 0.01), (1, 1e-4)):
        rows = [section("lowpass", f, 0.7071)] if sections == 1 else cascade("lowpass", f, sections)
        print(f"  low-pass, {sections} section(s) at {f}: exact {true_tail(rows, exact)} by search, "
              f"{bound_tail(rows, exact)} by the form; practical {true_tail(rows, practical)} and {bound_tail(rows, practical)}")


# --- 3. Latency --------------------------------------------------------------------------------

def group_delay(rows, f, h=1e-7):
    ph = np.unwrap(np.angle(response_of(rows, [f - h, f + h])))
    return float(-(ph[1] - ph[0]) / (2.0 * h * 2.0 * math.pi))


def section_delay_at(row, x):
    """A section's group delay in frames at prototype frequency x = tan(pi f) / g; x may be inf."""
    g, k, m0, m1, m2 = row
    n2, n1, n0 = m0, m0 * k + m1, m0 + m2
    if math.isinf(x):
        # The limit: d x / d omega -> g x^2 / 2, the denominator's delay -> k / x^2, the numerator's
        # -> n1 / (n2 x^2), or n0 / (n1 x^2) where n2 is 0, or 0 where n1 is too.
        num = n1 / n2 if n2 != 0.0 else (n0 / n1 if n1 != 0.0 else 0.0)
        return (k - num) * g / 2.0
    warp = (1.0 + g * g * x * x) / (2.0 * g)
    den = k * (1.0 + x * x) / ((1.0 - x * x) ** 2 + k * k * x * x)
    re, im = n0 - n2 * x * x, n1 * x
    num = n1 * (n0 + n2 * x * x) / (re * re + im * im) if (re * re + im * im) > 0.0 else 0.0
    return (den - num) * warp


def latency():
    print("== latency: the nominal is a closed form; the deviation is 67 points about the corner")
    worst = 0.0
    for response in ("lowpass", "notch", "allpass", "bell", "low_shelf", "high_shelf", "peak"):
        for f in (0.001, 0.01, 0.1, 0.3):
            for q in (0.5, 0.7071, 4.0):
                row = section(response, f, q, 6.0)
                closed = section_delay_at(row, 0.0)
                numeric = group_delay([row], 1e-6)
                worst = max(worst, abs(closed - numeric) / max(abs(numeric), 1e-3))
    print(f"  nominal at DC against a numeric derivative, largest relative difference: {worst:.2e}")
    row = section("highpass", 0.01, 0.7071)
    print(f"  high-pass at Nyquist: closed {section_delay_at(row, math.inf):.6f}, numeric {group_delay([row], 0.5 - 1e-6):.6f}")
    row = section("bandpass", 0.01, 4.0)
    print(f"  band-pass at its centre: closed {section_delay_at(row, 1.0):.4f}, numeric {group_delay([row], 0.01):.4f}")
    points = [0.0] + [2.0 ** (j / 8.0) for j in range(-32, 33)] + [math.inf]
    worst_under, worst_over = 0.0, 0.0
    for f in (0.001, 0.01, 0.1, 0.3):
        for q in (0.5, 0.7071, 2.0, 10.0, 40.0):
            row = section("allpass", f, q)
            ref = section_delay_at(row, 0.0)
            mine = max(abs(section_delay_at(row, x) - ref) for x in points)
            dense = max(abs(section_delay_at(row, xx) - ref) for xx in np.logspace(-4, 4, 200001))
            worst_under = max(worst_under, (dense - mine) / dense)
            worst_over = max(worst_over, (mine - dense) / dense)
    print(f"  all-pass deviation, 67 points against 200,001 points over eight decades: at most {100 * worst_under:.2f} % under, {100 * worst_over:.2f} % over")


# --- 4. The ramp -------------------------------------------------------------------------------

def ramp():
    print("== ramp: lands on the goal; a section part way is of the family; the fastest sweep")
    start, goal = section("lowpass", 0.004, 0.7071), section("high_shelf", 0.4, 2.0, 24.0)
    frames = 96
    steps = [(b - a) / frames for a, b in zip(start, goal)]
    last = [gv - s * 0 for gv, s in zip(goal, steps)]
    print(f"  the last frame's row is the goal's bit for bit: {last == list(goal)}")
    part = [gv - s * (frames // 2) for gv, s in zip(goal, steps)]
    print(f"  half way: g {part[0]:.4f} and k {part[1]:.4f}, both above 0; pole radius {pole_radius(part[0], part[1]):.6f}")
    rng = np.random.default_rng(1)
    x = rng.uniform(-1.0, 1.0, 20000)
    designs = [section("lowpass", 0.0005, 20.0), section("lowpass", 0.49, 20.0), section("bandpass", 0.2, 50.0),
               section("lowpass", 0.02, 0.5)]
    for ramp_frames in (0, 1, 4, 64):
        cur = list(designs[0])
        ic = [0.0, 0.0]
        peak = 0.0
        which, left, step, goalrow = 0, 0, [0.0] * 5, list(designs[0])
        for n, v0 in enumerate(x):
            if n % 7 == 0:
                which = (which + 1) % len(designs)
                goalrow = list(designs[which])
                if ramp_frames == 0:
                    cur, left = list(goalrow), 0
                else:
                    step = [(gv - c) / ramp_frames for gv, c in zip(goalrow, cur)]
                    left = ramp_frames
            if left:
                left -= 1
                cur = [gv - s * left for gv, s in zip(goalrow, step)]
            g, k = cur[0], cur[1]
            a1, a2 = derived(g, k)
            v3 = v0 - ic[1]
            v1 = a1 * ic[0] + a2 * v3
            v2 = ic[1] + g * v1
            ic = [2.0 * v1 - ic[0], 2.0 * v2 - ic[1]]
            peak = max(peak, abs(v1), abs(v2))
        print(f"  a new design every 7 frames among four extremes, ramp {ramp_frames:2d}: largest node {peak:9.2f} for noise in [-1, 1]")


# --- 5. Float ----------------------------------------------------------------------------------

def tdf2_float(b, x):
    t = np.float32
    b0, b1, b2, a1, a2 = (t(v) for v in b)
    z1 = z2 = t(0)
    y = t(0)
    for v in x.astype(t):
        y = b0 * v + z1
        z1 = b1 * v - a1 * y + z2
        z2 = b2 * v - a2 * y
    return float(y)


def float_():
    print("== float: a design made in float, and the settled gain of a low-pass from a step")
    worst = 0.0
    for f in (1e-5, 1e-4, 1e-3, 0.01, 0.1, 0.4, 0.49, 0.4999):
        for q in (0.5, 0.7071, 10.0):
            g64 = math.tan(math.pi * f)
            g32 = float(np.tan(np.float32(np.pi) * np.float32(f)))
            worst = max(worst, abs(g32 - g64) / g64)
    print(f"  g = tan(pi f) in float against double, largest relative difference: {worst:.2e}")
    print("  settled gain in dB of an order-2 Butterworth low-pass from a step, float against the exact 0 dB:")
    print("    frequency   level    this form    direct form (transposed II)")
    for f in (1e-3, 2e-4, 1e-4):
        frames = int(40.0 / f)
        for level_db in (0, -40, -80):
            level = 10.0 ** (level_db / 20.0)
            x = np.full(frames, level)
            row = section("lowpass", f, 0.70710678118654752)
            svf = float(run([row], x, np.float32)[-1])
            direct = tdf2_float(cookbook("lowpass", f, 0.70710678118654752, 0.0), x)
            print(f"    {f:9.0e}   {level_db:4d}   {20 * math.log10(abs(svf) / level):+10.5f}   {20 * math.log10(abs(direct) / level):+10.5f}")


# --- 6. Fixed point ----------------------------------------------------------------------------

def rnd(v, shift):
    """v / 2^shift, rounded half up."""
    return (v + (1 << (shift - 1))) >> shift


class Fixed:
    """The integer kernel of the document's section 7: states Q7.F in a 32- or 64-bit word."""

    def __init__(self, sample_bits):
        self.sample_frac = sample_bits - 1
        self.word = 32 if sample_bits == 16 else 64
        self.frac = self.word - 8           # Q7.F
        self.up = self.frac - self.sample_frac

    def quantise(self, row):
        g, k, m0, m1, m2 = row
        return (round(g * (1 << 26)), round(k * (1 << 27)), round(m0 * (1 << 27)), round(m1 * (1 << 27)), round(m2 * (1 << 27)))

    @staticmethod
    def reciprocal(gq, kq):
        """a1 = 1 / (1 + g (g + k)) in Q1.30 from Q5.26 and Q4.27: a 32-bit quotient, refined once."""
        d = (1 << 52) + ((gq * ((gq << 1) + kq)) >> 1)   # Q.52: 1 + g (g + k), g + k in Q.27
        d20 = d >> 32                                    # Q.20, at least 2^20
        shift = max(d20.bit_length() - 32, 0)
        r = ((1 << 50) // (d20 >> shift)) >> shift       # Q.30, some 20 bits right
        r = (r * ((1 << 83) - d * r)) >> 82              # one Newton step in exact products: r (2 - d r)
        return r

    def run(self, row, x, trace=None):
        gq, kq, m0, m1, m2 = self.quantise(row)
        a1 = self.reciprocal(gq, kq)
        a2 = rnd(gq * a1, 26)                            # Q1.30
        ic1 = ic2 = 0
        lim = 1 << (self.word - 1)
        y = []
        top = 0
        for s in x:
            v0 = int(s) << self.up
            v3 = v0 - ic2
            v1 = rnd(a1 * ic1 + a2 * v3, 30)
            v2 = ic2 + rnd(gq * v1, 26)
            ic1 = 2 * v1 - ic1
            ic2 = 2 * v2 - ic2
            top = max(top, abs(ic1), abs(ic2))
            out = rnd(m0 * v0 + m1 * v1 + m2 * v2, 27 + self.up)
            y.append(max(-(1 << self.sample_frac), min((1 << self.sample_frac) - 1, out)))
        if trace is not None:
            trace["top"] = top / (1 << self.frac)
            trace["wrapped"] = top >= lim
            trace["state"] = (ic1, ic2)
        return np.array(y, dtype=object)

    def model(self, row):
        """The double model of the rounded words: the row, and a1 and a2 as the kernel holds them."""
        gq, kq, m0, m1, m2 = self.quantise(row)
        a1 = self.reciprocal(gq, kq)
        a2 = rnd(gq * a1, 26)
        return ((gq / (1 << 26), kq / (1 << 27), m0 / (1 << 27), m1 / (1 << 27), m2 / (1 << 27)),
                (a1 / (1 << 30), a2 / (1 << 30)))


def fixed():
    print("== fixed: states Q7.24 in 32 bits under q15 and Q7.56 in 64 under q31")
    worst = 0
    rng = np.random.default_rng(2)
    for _ in range(20000):
        g = math.tan(math.pi * 10 ** rng.uniform(-4, math.log10(0.49)))
        k = 10 ** rng.uniform(-2, 1)
        gq, kq = round(g * (1 << 26)), round(k * (1 << 27))
        exact = (1 << 30) / (1.0 + (gq / (1 << 26)) * (gq / (1 << 26) + kq / (1 << 27)))
        worst = max(worst, abs(Fixed.reciprocal(gq, kq) - exact))
    print(f"  the reciprocal, a 32-bit quotient refined once, against the exact one over 20,000 (g, k): within {worst:.2f} LSB of Q1.30")
    for bits, lowest in ((16, 1e-3), (32, 1e-4)):
        fx = Fixed(bits)
        full = (1 << fx.sample_frac) - 1
        print(f"  q{bits - 1}:")
        for f in (lowest, 0.01, 0.1, 0.4):
            for response, q in (("lowpass", 0.7071), ("lowpass", 8.0), ("highpass", 0.7071)):
                row = section(response, f, q)
                frames = min(int(60.0 / f), 60000)
                tone = max(f, 0.0037) if response == "lowpass" else min(max(4 * f, 0.03), 0.45)
                amp = 0.5 if q < 1 else 0.05
                n = np.arange(frames)
                x = np.round(amp * full * np.sin(2 * math.pi * tone * n)).astype(np.int64)
                trace = {}
                y = fx.run(row, x, trace).astype(np.float64) / (1 << fx.sample_frac)
                words, der = fx.model(row)
                ref = run([words], x.astype(np.float64) / (1 << fx.sample_frac), der=[der])
                err = y[frames // 2:] - ref[frames // 2:]
                rms = math.sqrt(float(np.mean(err * err)))
                print(f"    {response:8s} Q {q:6.4f} at {f:7.0e}, a tone at {tone:.4f} and {amp}: error {20 * math.log10(max(rms, 1e-30)):7.1f} dBFS rms, "
                      f"largest state {trace['top']:7.3f} full scales")
        row = section("lowpass", lowest, 0.7071)
        frames = int(30.0 / lowest)
        for level in (full, 1):
            y = fx.run(row, np.full(frames, level, dtype=np.int64))
            print(f"    a step of {level} through a low-pass at {lowest:.0e} settles at {int(y[-1])}")
        trace = {}
        x = np.concatenate([np.round(0.9 * full * np.sin(2 * math.pi * lowest * 3 * np.arange(2000))).astype(np.int64),
                            np.zeros(int(40.0 / lowest), dtype=np.int64)])
        y = fx.run(row, x, trace)
        nz = np.nonzero(y)[0]
        print(f"    zero input after a tone: the output's last frame that is not 0 is {int(nz[-1]) - 2000} after it stops; the states end at {trace['state']}")
    fx = Fixed(16)
    print("  the largest state against (1 + g) max(1, 1/k), a square wave at the corner, q15:")
    for f, q in ((0.01, 0.7071), (0.01, 8.0), (0.25, 2.0), (0.4, 2.0), (0.45, 4.0)):
        row = section("lowpass", f, q)
        period = max(int(round(1.0 / f)), 2)
        n = np.arange(40 * period + 4000)
        x = np.where((n % period) < period / 2, 1, -1) * (1 << 12)     # 1/8 of full scale
        trace = {}
        fx.run(row, x, trace)
        g, k = row[0], row[1]
        print(f"    f {f:5.2f} Q {q:6.4f}: {8 * trace['top']:8.3f} per unit input; (1 + g) max(1, 1/k) = {(1 + g) * max(1.0, 1 / k):8.3f}")


SECTIONS = {"responses": responses, "tails": tails, "latency": latency, "ramp": ramp, "float": float_, "fixed": fixed}

if __name__ == "__main__":
    for name in (sys.argv[1:] or list(SECTIONS)):
        SECTIONS[name]()
