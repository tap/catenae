#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Writes tools/tablegen/iir_thirdband_rows.h: the sixteen near-linear recursive third-bands, the
committed rows the table generator carries into iir_tables.h (PLAN.md section 10, CT; D56).

The structure is the near-linear half-band's (Renfors and Saramaki 1987) for three paths:

    H(z) = 1/3 [z^-3K + z^-1 w^-q1 A1(w) + z^-2 w^-q2 A2(w)],   w = z^3

path 0 a pure delay of K path frames, and A_i a real allpass of order N_i behind q_i pure path
delays that approximates a delay of K - i/3 over the passband. A path costs N_i multiplies and
its pure delays none.

At each profile and design divisor (the keys of tools/tablegen/iir_tables.cpp) the design is the
one of fewest multiplies N1 + N2, and then of smallest K, that holds the profile's A with 1 dB to
spare on 1/3 +- p / (3 d) of the higher rate, where p is the profile's passband edge over its
own rate. The search is over every split of the orders (within 3 of each other past 8
multiplies), every K up to the larger order plus 2, and each path bare or behind the delays that
bring its order to K. Two things are not designs: one with a pole at a radius of 0.9995 or more,
and one whose three paths agree at the higher rate's Nyquist frequency, where the stage's card
states a magnitude of 1/3 (iir_thirdband.h, "Limits").

The designer. Each allpass is its denominator's coefficients, started from the linear least
squares fit of its phase to the delay (Lang and Laakso 1994: sum_k a_k sin(k w + beta) = -sin
beta), then Lawson's iteratively reweighted least squares (Lawson 1961) on the complex stopband
response of the sum, each step a Levenberg-Marquardt solve (Marquardt 1963) with the analytic
Jacobian, until the peak is within 0.1 % of the weighted mean that bounds the optimum from below,
or 80 steps. One start and no random numbers. The denominator is factored at 50 digits into
second-order sections by pole radius, then a first-order one when the order is odd, the form
detail/iir_allpass.h runs, and each coefficient is rounded to a double.

Its bits. The search only chooses a structure (the orders, K and the pads) and runs its least
squares through LAPACK, whose rounding a host's kernels decide: a design that holds or misses its
attenuation by less than that rounding could choose differently, and none was seen to (the same
sixteen under OpenBLAS's Nehalem kernels as under the host's own). The chosen structure is then
designed again with nothing a host could round differently: the cosines and sines come from
mpmath, correctly rounded; the model is IEEE additions, multiplications and divisions on real
arrays; every sum of products is math.fsum, exact; and the least squares is a Householder
factorization written here over those. So the rows are the same text on any host, and --check
compares them as text. What a row states beside its coefficients is measured from the doubles
at 50 digits: the stopband's peak on 16385 points, the passband delay's largest stray from 3K on
1025 points of [0, p / (3 d)], in frames of the higher rate, and the largest pole radius.

    python3 tools/reference/make_iir_thirdband_rows.py            # writes the header: minutes
    python3 tools/reference/make_iir_thirdband_rows.py --check    # fails if it is not this output

with numpy and mpmath at notebooks/requirements.txt's pins.
"""
import argparse
import math
import multiprocessing
import os
import pathlib
import re
import sys

# The search's matrices are small and a key has a process of its own: LAPACK's threads only wait
# on each other.
for _threads in ("OPENBLAS_NUM_THREADS", "OMP_NUM_THREADS", "MKL_NUM_THREADS"):
    os.environ.setdefault(_threads, "1")

import mpmath  # noqa: E402
import numpy as np  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "tools" / "tablegen" / "iir_thirdband_rows.h"
GENERATOR = ROOT / "tools" / "tablegen" / "iir_tables.cpp"

DIVISORS = (1, 2, 4, 8)
PATHS = 3
MARGIN_DB = 1.0
DPS = 50
DESIGN_POINTS = 801     # the design grid over the stopband, dense toward its edges
START_POINTS = 400      # the phase fit's grid over the passband
LAWSON_STEPS = 80
LM_STEPS = 100          # a least squares' damped steps at most
LAWSON_CLOSE = 1.001    # the peak over the weighted mean at which Lawson's iteration stops
MAX_RADIUS = 0.9995
MAX_MULTIPLIES = 60
STOPBAND_POINTS = 16385
DELAY_POINTS = 1025

mpmath.mp.dps = DPS


def profiles():
    """The four keys of the table generator: (name, A, passband numerator, denominator)."""
    body = re.search(r"constexpr spec k_specs\[\] = \{(.*?)\};", GENERATOR.read_text(), re.S).group(1)
    found = [(m.group(4), int(m.group(1)), int(m.group(2)), int(m.group(3)))
             for m in re.finditer(r'\{(\d+), (\d+), (\d+), "(\w+)"\}', body)]
    assert len(found) == 4, f"k_specs of {GENERATOR} has {len(found)} profiles"
    return found


# ---- The grids: every cosine and sine from mpmath, rounded once ----

class Grid:
    """Frequencies f in cycles per frame of the higher rate, and cos and sin of 2 pi f n for the
    integers n a design asks for: z^-n = c(n) - j s(n)."""

    def __init__(self, f):
        self.f = [float(v) for v in f]
        self._c = {}
        self._s = {}

    def _fill(self, n):
        if n not in self._c:
            turns = [2 * mpmath.mpf(v) * n for v in self.f]
            self._c[n] = np.array([float(mpmath.cospi(t)) for t in turns])
            self._s[n] = np.array([float(mpmath.sinpi(t)) for t in turns])

    def c(self, n):
        self._fill(n)
        return self._c[n]

    def s(self, n):
        self._fill(n)
        return self._s[n]


def design_grid(f_pass):
    """The stopband 1/3 +- f_pass on DESIGN_POINTS Chebyshev nodes."""
    third = mpmath.mpf(1) / 3
    last = DESIGN_POINTS - 1
    return Grid(third - f_pass * mpmath.cospi(mpmath.mpf(m) / last) for m in range(DESIGN_POINTS))


class Start:
    """sin(pi f_pass j n / START_POINTS) for the phase fit: the passband's frequencies j / START_POINTS
    of its edge, in sixths of a path frame's phase so that every argument is an integer n."""

    def __init__(self, f_pass):
        self.f_pass = f_pass
        self._s = {}

    def s(self, n):
        if n not in self._s:
            self._s[n] = np.array([float(mpmath.sinpi(self.f_pass * j * n / START_POINTS))
                                   for j in range(1, START_POINTS + 1)])
        return self._s[n]


# ---- Sums and least squares, as LAPACK has them or as no host can round differently ----

def total(values):
    return math.fsum(values.tolist())


def solve_lapack(a, b):
    return np.linalg.lstsq(a, b, rcond=None)[0]


def solve_exact(a, b):
    """min |a x - b| by Householder reflections: each inner product math.fsum, every other step an
    IEEE operation on its own."""
    a = a.copy()
    b = b.copy()
    rows, columns = a.shape
    for j in range(columns):
        v = a[j:, j].copy()
        norm = math.sqrt(total(v * v))
        if norm == 0.0:
            return None
        alpha = -norm if v[0] >= 0.0 else norm
        v[0] -= alpha
        vv = total(v * v)
        for k in range(j + 1, columns):
            a[j:, k] -= (2.0 * total(v * a[j:, k]) / vv) * v
        b[j:] -= (2.0 * total(v * b[j:]) / vv) * v
        a[j, j] = alpha
    x = np.zeros(columns)
    for i in range(columns - 1, -1, -1):
        x[i] = (b[i] - total(a[i, i + 1:] * x[i + 1:])) / a[i, i]
    return x


def column_norms(a, exact):
    if exact:
        return np.array([math.sqrt(total(a[:, k] * a[:, k])) for k in range(a.shape[1])])
    return np.sqrt((a * a).sum(axis=0))


# ---- The model: H on a grid and its Jacobian, in real arithmetic ----

class Model:
    """A structure on a grid: K, each path's order and pad. x is path 1's denominator coefficients
    a_1 .. a_N1 (D = 1 + sum a_k w^-k), then path 2's. Every step is an addition, a multiplication
    or a division of one element by another, and each sum over k runs in k's order."""

    def __init__(self, grid, delay, orders, pads):
        self.orders = orders
        self.cut = [0, orders[0], orders[0] + orders[1]]
        self.c0 = grid.c(PATHS * delay)
        self.s0 = grid.s(PATHS * delay)
        self.paths = []
        for i in (1, 2):
            n = orders[i - 1]
            lead = i + PATHS * (pads[i - 1] + n)  # the term is z^-lead conj(D) / D
            steps = range(1, n + 1)
            self.paths.append({
                "c": np.array([grid.c(PATHS * k) for k in steps]), "s": np.array([grid.s(PATHS * k) for k in steps]),
                "cl": grid.c(lead), "sl": grid.s(lead),
                "ck": np.array([grid.c(lead - PATHS * k) for k in steps]),
                "sk": np.array([grid.s(lead - PATHS * k) for k in steps])})

    def response(self, x, jacobian=False):
        """(Re H, Im H) on the grid, and with `jacobian` their derivatives, a row a coefficient."""
        re = self.c0.copy()
        im = -self.s0
        rows_re = []
        rows_im = []
        for i in (0, 1):
            t = self.paths[i]
            a = x[self.cut[i]:self.cut[i + 1]]
            # D = dr - j di, and conj(D) / D = pr + j pi
            dr = np.ones_like(re)
            di = np.zeros_like(re)
            for k in range(self.orders[i]):
                dr = dr + a[k] * t["c"][k]
                di = di + a[k] * t["s"][k]
            mag2 = dr * dr + di * di
            pr = (dr * dr - di * di) / mag2
            pi = (2.0 * dr * di) / mag2
            tr = t["cl"] * pr + t["sl"] * pi
            ti = t["cl"] * pi - t["sl"] * pr
            re = re + tr
            im = im + ti
            if jacobian:
                # d term / d a_k = (z^-(lead - 3k) - term z^-3k) / D
                ur = t["ck"] - (tr * t["c"] + ti * t["s"])
                ui = -t["sk"] - (ti * t["c"] - tr * t["s"])
                rows_re.append((ur * dr - ui * di) / mag2 / PATHS)
                rows_im.append((ur * di + ui * dr) / mag2 / PATHS)
        if jacobian:
            return re / PATHS, im / PATHS, np.vstack(rows_re), np.vstack(rows_im)
        return re / PATHS, im / PATHS

    def weighted(self, x, root_w):
        """The residual [Re H, Im H] root_w and its Jacobian."""
        re, im, rows_re, rows_im = self.response(x, jacobian=True)
        r = np.concatenate([re * root_w, im * root_w])
        jac = np.ascontiguousarray(np.hstack([rows_re * root_w, rows_im * root_w]).T)
        return r, jac

    def magnitude(self, x):
        re, im = self.response(x)
        return np.sqrt(re * re + im * im)


def phase_start(start, order, pad, delay, i):
    """The least squares fit of an allpass's phase to a delay of K - q - i/3 over the passband."""
    offset = PATHS * (delay - pad - order) - i  # 6 beta / w
    a = np.empty((START_POINTS, order))
    for k in range(1, order + 1):
        a[:, k - 1] = start.s(2 * PATHS * k + offset)
    return a, -start.s(offset)


def levenberg_marquardt(model, x, root_w, exact):
    """Marquardt's damped Gauss-Newton on |weighted(x)|^2, the damping scaled by the columns' norms."""
    solve = solve_exact if exact else solve_lapack
    r, jac = model.weighted(x, root_w)
    cost = total(r * r)
    damping = 1e-3
    scale = column_norms(jac, exact)
    for _ in range(LM_STEPS):
        scale = np.maximum(scale, column_norms(jac, exact))
        if not np.all(scale > 0.0):
            return None
        a = np.vstack([jac, np.diag(math.sqrt(damping) * scale)])
        step = solve(a, np.concatenate([-r, np.zeros(x.size)]))
        if step is None or not np.all(np.isfinite(step)):
            return None
        trial = x + step
        r_trial, jac_trial = model.weighted(trial, root_w)
        cost_trial = total(r_trial * r_trial) if np.all(np.isfinite(r_trial)) else math.inf
        if cost_trial < cost:
            settled = cost - cost_trial <= 1e-13 * cost
            x, r, jac, cost = trial, r_trial, jac_trial, cost_trial
            damping = max(damping / 5.0, 1e-12)
            if settled:
                break
        else:
            damping *= 4.0
            if damping > 1e12:
                break
    return x


def stable_within(poly, radius):
    """Whether every root of z^n + a_1 z^(n-1) + .. + a_n lies inside `radius`: the step-down
    recursion's reflection coefficients, all below 1 in magnitude (Schur and Cohn)."""
    a = [1.0]
    scale = 1.0
    for c in poly:
        scale /= radius
        a.append(float(c) * scale)
    while len(a) > 1:
        k = a[-1]
        if not abs(k) < 1.0:
            return False
        n = len(a) - 1
        a = [(a[m] - k * a[n - m]) / (1.0 - k * k) for m in range(n)]
    return True


def lawson(key_grids, delay, orders, pads, target, exact):
    """The minimax design of a structure: None when the first, unweighted least squares error is
    already past `target` (it bounds the minimax error from below), "unstable" when that fit has a
    pole past a radius of 1.02; else the design grid's peak and the coefficients."""
    grid, start = key_grids
    model = Model(grid, delay, orders, pads)
    solve = solve_exact if exact else solve_lapack
    parts = []
    for i in (1, 2):
        fit = solve(*phase_start(start, orders[i - 1], pads[i - 1], delay, i))
        if fit is None:
            return None
        parts.append(fit)
    x = np.concatenate(parts)
    weights = np.ones(len(grid.f))
    best = None
    with np.errstate(all="ignore"):
        for step in range(LAWSON_STEPS):
            root_w = np.sqrt(weights / total(weights))
            x = levenberg_marquardt(model, x, root_w, exact)
            if x is None:
                break
            mag = model.magnitude(x)
            if not np.all(np.isfinite(mag)):
                break
            peak = float(mag.max())
            lower = math.sqrt(total(weights * mag * mag) / total(weights))
            if step == 0 and lower > target:
                return None
            if step == 0 and not all(stable_within(x[model.cut[i]:model.cut[i + 1]], 1.02) for i in (0, 1)):
                return "unstable"
            if best is None or peak < best[0]:
                best = (peak, x.copy())
            if peak < LAWSON_CLOSE * lower:
                break
            weights = weights * mag / peak
            weights = np.maximum(weights / weights.max(), 1e-30)
    if best is None:
        return None
    return {"peak": best[0], "polys": [best[1][model.cut[i]:model.cut[i + 1]] for i in (0, 1)]}


# ---- The search: which structure ----

def fine_peak(delay, orders, pads, polys, f_pass):
    """The stopband's peak on 20001 points, for the search's comparison with A + 1 dB."""
    f = np.linspace(1.0 / 3.0 - f_pass, 1.0 / 3.0 + f_pass, 20001)
    z1 = np.exp(-2j * np.pi * f)
    e = z1 ** PATHS
    h = e ** delay
    for i, a in enumerate(polys, 1):
        den = np.ones_like(e)
        power = np.ones_like(e)
        for c in a:
            power = power * e
            den = den + c * power
        h = h + z1 ** i * e ** (pads[i - 1] + len(a)) * np.conj(den) / den
    return float(np.abs(h).max()) / PATHS


def passes_nyquist(delay, orders, pads):
    """Whether the three paths agree at the higher rate's Nyquist frequency, so that |H| is 1 there
    and 0 at 1/6: path i's term is (-1)^(i + q_i + N_i) and path 0's (-1)^K."""
    n1, n2 = orders[0] + pads[0], orders[1] + pads[1]
    return (delay - n2) % 2 == 0 and (delay - n1) % 2 == 1


def candidates(multiplies):
    """Every (orders, K, pads) of that many multiplies."""
    for n1 in range(1, multiplies):
        orders = (n1, multiplies - n1)
        if multiplies > 8 and abs(2 * n1 - multiplies) > 3:
            continue
        for delay in range(1, max(orders) + 3):
            options = [sorted({0, max(0, delay - n)}) for n in orders]
            for q1 in options[0]:
                for q2 in options[1]:
                    if not passes_nyquist(delay, orders, (q1, q2)):
                        yield orders, delay, (q1, q2)


_GRIDS = {}


def grids_of(key):
    """A key's design grid and phase fit, made once a process."""
    if key not in _GRIDS:
        _, _, num, den, divisor = key
        f_pass = mpmath.mpf(num) / (den * divisor * PATHS)
        _GRIDS.clear()
        _GRIDS[key] = (f_pass, design_grid(f_pass), Start(f_pass))
    return _GRIDS[key]


def target_of(key):
    return 10.0 ** (-(key[1] + MARGIN_DB) / 20.0)


def attempt(args):
    """A candidate's (K, peak, orders, pads) if LAPACK's least squares finds it a design that holds
    A + 1 dB on 20001 points of the stopband, else None."""
    key, orders, delay, pads = args
    f_pass, grid, start = grids_of(key)
    made = lawson((grid, start), delay, orders, pads, target_of(key), exact=False)
    if made is None or made == "unstable" or not all(stable_within(p, MAX_RADIUS) for p in made["polys"]):
        return None
    peak = fine_peak(delay, orders, pads, made["polys"], float(f_pass))
    return (delay, peak, orders, pads) if peak <= target_of(key) else None


def search(key, pool):
    """The structure of fewest multiplies, then of smallest K, then of lowest peak, that holds A + 1
    dB."""
    for multiplies in range(2, MAX_MULTIPLIES + 1):
        tried = [(key, orders, delay, pads) for orders, delay, pads in candidates(multiplies)]
        found = [got for got in pool.map(attempt, tried, chunksize=4) if got is not None]
        if found:
            delay, _, orders, pads = min(found)
            return delay, orders, pads
    raise RuntimeError(f"no design of up to {MAX_MULTIPLIES} multiplies at {key}")


# ---- The design: the chosen structure again, in exact steps, and its sections ----

def sections_of(poly):
    """The library's form: (c1, c2) per second-order section by pole radius, then the first-order
    section's c when the order is odd, its pole the real one of largest radius. Factored at 50
    digits and rounded to double."""
    roots = mpmath.polyroots([mpmath.mpf(1)] + [mpmath.mpf(float(c)) for c in poly], maxsteps=500, extraprec=400)
    tiny = mpmath.mpf(10) ** -30
    real = sorted((r.real for r in roots if abs(r.imag) < tiny), key=abs)
    upper = [r for r in roots if r.imag >= tiny]
    first = [real.pop()] if len(real) % 2 else []
    pairs = [(abs(r), -2 * r.real, abs(r) ** 2) for r in upper]
    pairs += [(max(abs(real[i]), abs(real[i + 1])), -(real[i] + real[i + 1]), real[i] * real[i + 1])
              for i in range(0, len(real), 2)]
    flat = []
    for _, c1, c2 in sorted(pairs, key=lambda p: p[0]):
        flat += [float(c1), float(c2)]
    return flat + [float(-first[0])] if first else flat


def split_sections(flat, order):
    return [(flat[2 * i], flat[2 * i + 1]) for i in range(order // 2)], (flat[-1] if order % 2 else None)


def response_mp(row, f, with_delay=False):
    """|H| at f, cycles per frame of the higher rate, or its group delay there in those frames, at
    50 digits from the sections' doubles."""
    z1 = mpmath.expjpi(-2 * mpmath.mpf(f))
    e = z1 ** PATHS
    h = e ** row["delay"]
    weighted = PATHS * row["delay"] * h
    for i in (1, 2):
        second, first = split_sections([mpmath.mpf(c) for c in row["sections"][i - 1]], row["orders"][i - 1])
        a = e ** row["pads"][i - 1]
        tau = mpmath.mpf(row["pads"][i - 1])
        for c1, c2 in second:
            den = 1 + c1 * e + c2 * e * e
            a *= (c2 + c1 * e + e * e) / den
            tau += 2 - 2 * ((c1 * e + 2 * c2 * e * e) / den).real
        if first is not None:
            den = 1 + first * e
            a *= (first + e) / den
            tau += 1 - 2 * (first * e / den).real
        term = z1 ** i * a
        h += term
        weighted += (i + PATHS * tau) * term
    return (weighted / h).real if with_delay else abs(h) / PATHS


def pole_radius(row):
    worst = mpmath.mpf(0)
    for flat, order in zip(row["sections"], row["orders"]):
        second, first = split_sections([mpmath.mpf(c) for c in flat], order)
        for c1, c2 in second:
            disc = c1 * c1 - 4 * c2
            worst = max(worst, mpmath.sqrt(c2) if disc < 0 else (abs(c1) + mpmath.sqrt(disc)) / 2)
        if first is not None:
            worst = max(worst, abs(first))
    return worst


def design(args):
    """A key's row: the search's structure, designed in exact steps and measured at 50 digits."""
    key, (delay, orders, pads) = args
    name, a, num, den, divisor = key
    f_pass, grid, start = grids_of(key)
    made = lawson((grid, start), delay, orders, pads, target_of(key), exact=True)
    assert isinstance(made, dict), f"{key}: the exact design of {orders}, K = {delay}, {pads} gave {made}"
    row = {"profile": name, "stop_db": a, "pass_num": num, "pass_den": den, "divisor": divisor, "delay": delay,
           "orders": list(orders), "pads": list(pads), "sections": [sections_of(p) for p in made["polys"]]}
    third = mpmath.mpf(1) / 3
    last = STOPBAND_POINTS - 1
    peak = max(response_mp(row, third - f_pass + 2 * f_pass * m / last) for m in range(STOPBAND_POINTS))
    row["stopband_db"] = float(20 * mpmath.log10(peak))
    nominal = PATHS * delay
    row["delay_deviation"] = float(max(abs(response_mp(row, f_pass * m / (DELAY_POINTS - 1), with_delay=True)
                                           - nominal) for m in range(DELAY_POINTS)))
    row["pole_radius"] = float(pole_radius(row))
    assert row["stopband_db"] <= -(a + MARGIN_DB), f"{key}: {row['stopband_db']} dB, short of A + 1"
    assert row["pole_radius"] < MAX_RADIUS, f"{key}: a pole at {row['pole_radius']}"
    return row


# ---- The header ----

def number(v):
    return repr(float(v))


def render(rows):
    out = [
        "/// @file iir_thirdband_rows.h",
        "/// @brief The committed near-linear recursive third-bands the table generator carries into",
        "/// iir_tables.h: at each profile and design divisor the design of fewest multiplies, then of",
        "/// smallest delay, that holds the profile's A with 1 dB to spare.",
        "//",
        "// Copyright 2026 Timothy Place",
        "//",
        "// Written by tools/reference/make_iir_thirdband_rows.py, which says how each is found and",
        "// measured; `--check` fails when this file is not its output. Every value is printed so that the",
        "// double is exact.",
        "",
        "#ifndef CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_ROWS_H",
        "#define CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_ROWS_H",
        "",
        "#include <cstddef>",
        "",
        "namespace catenae_tablegen {",
        "",
        "    /// A near-linear three-path third-band: path 0 the pure delay of `delay` path frames, and path",
        "    /// i (1 or 2) an allpass of order `order[i - 1]` in w = z^3 behind `pad[i - 1]` more, as",
        "    /// sections: (c1, c2) per second-order section ordered by pole radius, then c1 alone for the",
        "    /// first-order one when the order is odd.",
        "    struct near_linear_thirdband_row {",
        "        int           stop_db;",
        "        int           pass_num;",
        "        int           pass_den;",
        "        int           divisor;",
        "        int           delay;",
        "        int           order[2];",
        "        int           pad[2];",
        "        const double* sections[2];",
        "        double        stopband_db;     ///< attained on %d points of 1/3 +- f_pass, at 50 digits" % STOPBAND_POINTS,
        "        double        delay_deviation; ///< the largest stray from 3 `delay` over the passband, high-rate frames",
        "        double        pole_radius;     ///< the largest, in path frames",
        "    };",
    ]
    for row in rows:
        for i in (1, 2):
            tag = "near_linear_thirdband_%d_%d_%d_%d_path%d" % (row["stop_db"], row["pass_num"], row["pass_den"],
                                                                row["divisor"], i)
            values = row["sections"][i - 1]
            width = max(len(number(v)) for v in values)
            out += ["", "    inline constexpr double %s[] = {" % tag]
            out += ["        %s // c[%d]" % ((number(v) + ",").ljust(width + 1), k) for k, v in enumerate(values)]
            out += ["    };"]
    out += ["", "    /// The sixteen rows, by profile and then by design divisor.",
            "    inline constexpr near_linear_thirdband_row near_linear_thirdband_rows[] = {"]
    for row in rows:
        key = "%d, %d, %d, %d" % (row["stop_db"], row["pass_num"], row["pass_den"], row["divisor"])
        tag = "near_linear_thirdband_" + key.replace(", ", "_")
        # A member a line, as clang-format lays out a row that holds braces.
        members = [str(row[k]) for k in ("stop_db", "pass_num", "pass_den", "divisor", "delay")]
        members += ["{%d, %d}" % tuple(row["orders"]), "{%d, %d}" % tuple(row["pads"]),
                    "{%s_path1, %s_path2}" % (tag, tag), number(row["stopband_db"]), number(row["delay_deviation"]),
                    number(row["pole_radius"])]
        out += ["        // %s at design divisor %d" % (row["profile"], row["divisor"]), "        {%s," % members[0]]
        out += ["         %s," % m for m in members[1:-1]]
        out += ["         %s}," % members[-1]]
    out += ["    };", "", "} // namespace catenae_tablegen", "", "#endif // CATENAE_TOOLS_TABLEGEN_IIR_THIRDBAND_ROWS_H"]
    return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail if the header is not this output")
    parser.add_argument("--processes", type=int, default=4, help="worker processes")
    args = parser.parse_args()
    keys = [(name, a, num, den, d) for name, a, num, den in profiles() for d in DIVISORS]
    with multiprocessing.Pool(args.processes) as pool:
        structures = [search(key, pool) for key in keys]
        rows = pool.map(design, list(zip(keys, structures)), chunksize=1)
    text = render(rows)
    if not args.check:
        OUT.write_text(text)
        return 0
    if not OUT.is_file() or OUT.read_text() != text:
        print(f"{OUT.relative_to(ROOT)} is not make_iir_thirdband_rows.py's output", file=sys.stderr)
        return 1
    print(f"{OUT.relative_to(ROOT)} is make_iir_thirdband_rows.py's output")
    return 0


if __name__ == "__main__":
    sys.exit(main())
