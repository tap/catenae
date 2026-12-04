# Copyright 2026 Timothy Place
"""E7 of the third-band exploration: is there a near-linear three-path stage by 3 worth having?

The structure is H(z) = 1/P [z^(-P K) + sum_{i=1}^{P-1} z^-i A_i(z^P)], path 0 a pure delay of K
path samples and each A_i a real allpass of order N_i in w = z^P that approximates a delay of
K - i/P over the passband. P = 2 is the library's near-linear half-band (Renfors and Saramaki
1987), P = 3 the stage in question.

The designer: each allpass is its denominator's coefficients, started from the linear least
squares fit of its phase to the delay (sum_k a_k sin(k w + beta) = 0, Lang and Laakso 1994), then
Lawson's reweighted least squares on the complex stopband response of the summed structure, each
step Levenberg-Marquardt with an analytic Jacobian, until the peak is within 0.1 % of the
weighted mean it bounds. One start, no random numbers. The polynomial is factored at 50 digits
into second-order sections by pole radius and a first-order one, the library's form
(detail/iir_allpass.h), and everything reported is measured from those sections.

  python3 near_linear.py            # measures near_linear_designs.json: about 1 minute
  python3 near_linear.py --design   # the search again, writes the JSON, then measures: about 5 minutes
  python3 near_linear.py --probe    # stable designs below the natural delay: about 3 minutes

The search: the half-bands at the library's sixteen keys (against the committed rows of
tools/tablegen/iir_carried.h) and at the divisors 3, 6 and 12; the third-bands at the sixteen
keys, the fewest multiplies N1 + N2 and then the smallest K that hold A + 1 dB on
1/3 +- p / (3 d) of the higher rate, over every split of the orders (within 3 of each other past
8 multiplies) and every K to the larger order plus 2. A design with a pole outside the unit
circle is not a design. Beside each, the same structure one order higher.

Measured for each design, from its sections: the stopband's peak on at least 1,000,001 points and
at the peaks again at 50 digits; the passband delay's deviation as the half-band's
`delay_deviation` is defined (the largest |group delay of H - P K| over [0, f_pass], in samples
of the higher rate; it reproduces the sixteen committed values), and the magnitude ripple; |H|
at the higher rate's Nyquist and at 1/6; the largest pole radius; and the L1 norm of the impulse
response to each section's output, which bounds what a full-scale input drives that joint to.
"""
import argparse
import json
import math
import multiprocessing
import pathlib
import re
import time

import mpmath as mp
import numpy as np
from scipy.optimize import least_squares
from scipy.signal import lfilter

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parents[2]
JSON = HERE / "near_linear_designs.json"
PROFILES = ["super_economy", "economy", "balanced", "transparent"]
MARGIN_DB = 1.0
mp.mp.dps = 50


# ---- What the repository says: the profiles, the FIR's m, the committed half-bands ----

def read_pins():
    """Each profile's A, passband and its FIR m at band 3 by divisor (detail/rational_pins.h)."""
    text = (ROOT / "include/catenae/detail/rational_pins.h").read_text()
    pins = {}
    for name in PROFILES:
        m = re.search(r"k_%s_pins = \{(\d+),\s*(\d+),\s*(\d+),\s*\{\{(.*?)\}\}," % name, text, re.S)
        rows = {int(r.group(1)): [int(v) for v in r.group(2).split(",")]
                for r in re.finditer(r"\{(\d+), \{([\d, ]+)\}\}", m.group(4))}
        pins[name] = {"a": int(m.group(1)), "num": int(m.group(2)), "den": int(m.group(3)),
                      "m3": {d: row[1] for d, row in rows.items()}, "m2": {d: row[0] for d, row in rows.items()}}
    return pins


def read_carried():
    """The sixteen committed near-linear half-bands (tools/tablegen/iir_carried.h)."""
    text = (ROOT / "tools/tablegen/iir_carried.h").read_text()
    number = r"-?\d+\.\d+(?:e[-+]?\d+)?"
    arrays = {m.group(1): [float(v) for v in re.findall(number, m.group(2))]
              for m in re.finditer(r"carried_near_linear_(\d+_\d+_\d+_\d+)\[\] = \{(.*?)\};", text, re.S)}
    body = re.search(r"carried_near_linear_rows\[\] = \{(.*?)\n    \};", text, re.S).group(1)
    rows = {}
    for m in re.finditer(r"\{(\d+), (\d+), (\d+), (\d+), (\d+), (\d+), carried_near_linear_(\w+), \d+, (%s), (%s),\s*(%s)\}"
                         % (number, number, number), body):
        a, num, den, d, order, delay = (int(v) for v in m.group(1, 2, 3, 4, 5, 6))
        rows[(a, num, den, d)] = {"order": order, "delay": delay, "sections": arrays[m.group(7)],
                                  "stopband_db": float(m.group(8)), "delay_deviation": float(m.group(9)),
                                  "pole_radius": float(m.group(10))}
    return rows


# ---- The designer ----

def stop_grid(paths, f_pass, points):
    """The stopband, dense toward its edges: [1/2 - f_pass, 1/2] or 1/3 +- f_pass."""
    u = 0.5 * (1.0 - np.cos(np.linspace(0.0, np.pi, points)))
    return 0.5 - f_pass + f_pass * u if paths == 2 else 1.0 / 3.0 - f_pass + 2.0 * f_pass * u


def allpass_poly(a, e):
    """A and its denominator D at e = w^-1 on the unit circle, D = 1 + sum a_k e^k."""
    den = np.ones_like(e)
    power = np.ones_like(e)
    for c in a:
        power = power * e
        den = den + c * power
    return e ** len(a) * np.conj(den) / den, den


def phase_start(order, delay, edge, points=400):
    """The linear least squares fit of an allpass's phase to a delay over (0, edge]."""
    w = np.linspace(edge / points, edge, points)
    beta = 0.5 * (delay - order) * w
    k = np.arange(1, order + 1)
    return np.linalg.lstsq(np.sin(np.outer(w, k) + beta[:, None]), -np.sin(beta), rcond=None)[0]


def pole_radius_poly(a):
    return float(max(abs(np.roots(np.concatenate([[1.0], a]))))) if len(a) else 0.0


def lawson(paths, delay, orders, f_pass, target=10.0 ** -1.5, iterations=80):
    """The minimax design; None when the first, unweighted least squares error is already past
    `target` (it bounds the minimax error from below), "unstable" when that fit has a pole past
    a radius of 1.02.

    Returns the peak on the design grid, the weighted mean that bounds the optimum from below,
    and each path's denominator coefficients."""
    f = stop_grid(paths, f_pass, max(401, 20 * (sum(orders) + 2) + 1))
    z1 = np.exp(-2j * np.pi * f)
    e = z1 ** paths
    lead = [z1 ** i for i in range(1, paths)]
    cut = np.cumsum([0] + list(orders))
    x = np.concatenate([phase_start(n, delay - i / paths, 2.0 * np.pi * paths * f_pass)
                        for i, n in enumerate(orders, 1)])

    def response(x):
        h = e ** delay
        for i in range(paths - 1):
            h = h + lead[i] * allpass_poly(x[cut[i]:cut[i + 1]], e)[0]
        return h / paths

    def residual(x, root_w):
        h = response(x) * root_w
        return np.concatenate([h.real, h.imag])

    def jacobian(x, root_w):
        jac = np.empty((len(f), len(x)), complex)
        for i in range(paths - 1):
            a, den = allpass_poly(x[cut[i]:cut[i + 1]], e)
            n = orders[i]
            scale = lead[i] * root_w / (den * paths)
            for k in range(1, n + 1):
                jac[:, cut[i] + k - 1] = scale * (e ** (n - k) - a * e ** k)
        return np.concatenate([jac.real, jac.imag])

    weights = np.ones_like(f)
    best = None
    with np.errstate(all="ignore"):
        for step in range(iterations):
            root_w = np.sqrt(weights / weights.sum())
            x = least_squares(residual, x, jac=jacobian, args=(root_w,), method="lm",
                              xtol=1e-15, ftol=1e-15, gtol=1e-15, max_nfev=200).x
            mag = np.abs(response(x))
            if not np.all(np.isfinite(mag)):
                break
            peak = float(mag.max())
            lower = float(np.sqrt((weights * mag ** 2).sum() / weights.sum()))
            if step == 0 and lower > target:
                return None
            if step == 0 and max(pole_radius_poly(x[cut[i]:cut[i + 1]]) for i in range(paths - 1)) > 1.02:
                return "unstable"
            if best is None or peak < best[0]:
                best = (peak, lower, x.copy())
            if peak < 1.001 * lower:
                break
            weights = weights * mag / peak
            weights = np.maximum(weights / weights.max(), 1e-30)
    if best is None:
        return None
    return {"peak": best[0], "lower": best[1], "polys": [best[2][cut[i]:cut[i + 1]] for i in range(paths - 1)]}


def sections_of(poly):
    """The library's form: (c1, c2) per second-order section by pole radius, then the first-order
    section's c when the order is odd, its pole the real one of largest radius. Factored at 50
    digits, rounded to double."""
    if len(poly) == 0:
        return []
    roots = mp.polyroots([mp.mpf(1)] + [mp.mpf(float(c)) for c in poly], maxsteps=500, extraprec=400)
    real = sorted((r.real for r in roots if abs(r.imag) < mp.mpf(10) ** -30), key=abs)
    upper = [r for r in roots if r.imag >= mp.mpf(10) ** -30]
    first = [real.pop()] if len(real) % 2 else []
    pairs = [(abs(r), -2 * r.real, abs(r) ** 2) for r in upper]
    pairs += [(max(abs(real[i]), abs(real[i + 1])), -(real[i] + real[i + 1]), real[i] * real[i + 1])
              for i in range(0, len(real), 2)]
    flat = []
    for _, c1, c2 in sorted(pairs, key=lambda p: p[0]):
        flat += [float(c1), float(c2)]
    return flat + [float(-first[0])] if first else flat


# ---- Measuring a design from its sections ----

def split_sections(flat, order):
    return [(flat[2 * i], flat[2 * i + 1]) for i in range(order // 2)], (flat[-1] if order % 2 else None)


def allpass_sections(flat, order, e):
    """A at e = w^-1, and its group delay in path samples."""
    second, first = split_sections(flat, order)
    a = np.ones_like(e)
    tau = np.zeros(e.shape)
    for c1, c2 in second:
        den = 1.0 + c1 * e + c2 * e * e
        a = a * (c2 + c1 * e + e * e) / den
        tau = tau + 2.0 - 2.0 * ((c1 * e + 2.0 * c2 * e * e) / den).real
    if first is not None:
        den = 1.0 + first * e
        a = a * (first + e) / den
        tau = tau + 1.0 - 2.0 * (first * e / den).real
    return a, tau


def response(design, f, with_delay=False):
    """H at f, cycles per sample of the higher rate; with its group delay in those samples."""
    paths = design["paths"]
    z1 = np.exp(-2j * np.pi * f)
    e = z1 ** paths
    h = e ** design["delay"]
    weighted = paths * design["delay"] * h
    for i, (flat, order) in enumerate(zip(design["sections"], design["orders"]), 1):
        a, tau = allpass_sections(flat, order, e)
        term = z1 ** i * a
        h = h + term
        weighted = weighted + (i + paths * tau) * term
    return (h / paths, (weighted / h).real) if with_delay else h / paths


def response_mp(design, f, with_delay=False):
    """|H| at one f, or the group delay there, at 50 digits, from the doubles as they are."""
    paths = design["paths"]
    z1 = mp.expjpi(-2 * mp.mpf(f))
    e = z1 ** paths
    h = e ** design["delay"]
    weighted = paths * design["delay"] * h
    for i, (flat, order) in enumerate(zip(design["sections"], design["orders"]), 1):
        second, first = split_sections([mp.mpf(c) for c in flat], order)
        a, tau = mp.mpf(1), mp.mpf(0)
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
        weighted += (i + paths * tau) * term
    return (weighted / h).real if with_delay else abs(h) / paths


def joints(flat, order):
    """The L1 norm of the impulse response to each section's output, in the path's order, and the
    largest of a section's two difference nodes (x - y2 and x1 - y1; x - y1 at first order)."""
    second, first = split_sections(flat, order)
    radius = pole_radius_sections(flat, order)
    length = max(4000, int(6.0 * 40.0 / -math.log10(radius))) if radius > 0.0 else 4000
    signal = np.zeros(length)
    signal[0] = 1.0
    norms, difference = [], 0.0
    for c1, c2 in second:
        out = lfilter([c2, c1, 1.0], [1.0, c1, c2], signal)
        d2 = signal - np.concatenate([[0.0, 0.0], out[:-2]])
        d1 = np.concatenate([[0.0], signal[:-1]]) - np.concatenate([[0.0], out[:-1]])
        difference = max(difference, float(np.abs(d2).sum()), float(np.abs(d1).sum()))
        signal = out
        norms.append(float(np.abs(signal).sum()))
    if first is not None:
        out = lfilter([first, 1.0], [1.0, first], signal)
        difference = max(difference, float(np.abs(signal - np.concatenate([[0.0], out[:-1]])).sum()))
        signal = out
        norms.append(float(np.abs(signal).sum()))
    return norms, difference


def pole_radius_sections(flat, order):
    second, first = split_sections(flat, order)
    worst = abs(first) if first is not None else 0.0
    for c1, c2 in second:
        worst = max(worst, float(max(abs(np.roots([1.0, c1, c2])))))
    return worst


def db(x):
    return 20.0 * math.log10(x)


def measure(design):
    """Everything the tables print, from the sections alone."""
    paths, f_pass = design["paths"], design["f_pass"]
    centre = 1.0 / paths
    points = 1_000_001 if paths == 2 else 2_000_001
    f = np.linspace(centre - f_pass, 0.5 if paths == 2 else centre + f_pass, points)
    mag = np.abs(response(design, f))
    peaks = np.flatnonzero((mag[1:-1] >= mag[:-2]) & (mag[1:-1] > mag[2:])) + 1
    checked = sorted(set([0, points - 1] + list(peaks) + list(range(0, points, points // 500))))
    stop_mp = max(response_mp(design, f[i]) for i in checked)
    out = {"stopband_db": db(float(mag.max())), "stopband_points": points,
           "stopband_db_50_digits": float(20 * mp.log10(stop_mp)), "stopband_points_50_digits": len(checked)}

    f = np.linspace(0.0, f_pass, 200_001)
    h, tau = response(design, f, with_delay=True)
    nominal = paths * design["delay"]
    worst = int(np.argmax(np.abs(tau - nominal)))
    out["delay_deviation"] = float(np.abs(tau - nominal).max())
    out["delay_deviation_50_digits"] = float(abs(response_mp(design, f[worst], with_delay=True) - nominal))
    out["delay_at_dc"] = float(tau[0])
    out["delay_deviation_from_dc"] = float(np.abs(tau - tau[0]).max())
    lowest = min(response_mp(design, v) for v in f[::100])
    out["passband_ripple_db"] = float(-20 * mp.log10(lowest))

    out["nyquist"] = float(abs(response(design, np.array([0.5]))[0]))
    out["sixth"] = float(abs(response(design, np.array([1.0 / 6.0]))[0]))
    out["pole_radius"] = max(pole_radius_sections(s, n) for s, n in zip(design["sections"], design["orders"]))
    per_path = [joints(s, n) for s, n in zip(design["sections"], design["orders"])]
    out["joints_l1"] = [p[0] for p in per_path]
    out["worst_joint"] = max(max(p[0]) for p in per_path)
    out["worst_difference"] = max(p[1] for p in per_path)
    return out


# ---- The search ----

def make_design(paths, key, delay, orders, polys):
    name, a, num, den, divisor = key
    return {"paths": paths, "profile": name, "attenuation_db": a, "pass_num": num, "pass_den": den,
            "divisor": divisor, "f_pass": num / den / divisor / paths, "delay": delay, "orders": list(orders),
            "sections": [sections_of(p) for p in polys]}


def fine_peak(paths, delay, polys, f_pass):
    f = np.linspace(1.0 / paths - f_pass, 0.5 if paths == 2 else 1.0 / paths + f_pass, 20001)
    z1 = np.exp(-2j * np.pi * f)
    e = z1 ** paths
    h = e ** delay
    for i, a in enumerate(polys, 1):
        h = h + z1 ** i * allpass_poly(a, e)[0]
    return float(np.abs(h).max()) / paths


def attempt(paths, delay, orders, f_pass, target=10.0 ** -1.5):
    """A stable design's peak and polynomials; ("unstable", ...) or None otherwise."""
    made = lawson(paths, delay, orders, f_pass, target)
    if made is None:
        return None
    if made == "unstable" or max(pole_radius_poly(p) for p in made["polys"]) >= 0.9995:
        return ("unstable", None, None)
    return ("stable", fine_peak(paths, delay, made["polys"], f_pass), made)


def bad_parity(delay, orders):
    """Three paths: |H| is 1 at the higher rate's Nyquist, and 0 at 1/6."""
    return len(orders) == 2 and (delay - orders[1]) % 2 == 0 and (delay - orders[0]) % 2 == 1


def search(args):
    """The fewest multiplies, then the smallest delay, that hold A + 1 dB; and what misses."""
    paths, key = args
    name, a, num, den, divisor = key
    f_pass = num / den / divisor / paths
    target = 10.0 ** (-(a + MARGIN_DB) / 20.0)
    started = time.time()
    unstable = 0
    for total in range(paths - 1, 60):
        splits = splits_of(paths, total)
        found = []
        for orders in splits:
            for delay in range(1, max(orders) + 3):
                got = attempt(paths, delay, orders, f_pass, target)
                if got is None:
                    continue
                if got[0] == "unstable":
                    unstable += 1
                    continue
                if got[1] <= target:
                    found.append((delay, bad_parity(delay, orders), got[1], orders, got[2]))
        if found:
            found.sort(key=lambda c: c[:3])
            delay, _, _, orders, made = found[0]
            design = make_design(paths, key, delay, orders, made["polys"])
            design["search"] = {
                "design_grid_peak_db": db(made["peak"]), "lower_bound_db": db(made["lower"]),
                "others_at_this_cost": [[list(c[3]), c[0], round(db(c[2]), 3), c[1]] for c in found[1:]],
                "unstable_candidates_met_by_least_squares": unstable}
            # What one multiply fewer reaches: the deepest stable stopband within 30 dB of A + 1.
            best = None
            for fewer in (splits_of(paths, total - 1) if total > paths - 1 else []):
                for d in range(1, max(fewer) + 3):
                    got = attempt(paths, d, fewer, f_pass, target * 10.0 ** 1.5)
                    if got and got[0] == "stable" and (best is None or got[1] < best[0]):
                        best = (got[1], list(fewer), d)
            design["search"]["one_multiply_fewer"] = [round(db(best[0]), 3), best[1], best[2]] if best else None
            # The same structure one order higher on every path, at its natural delay.
            more_orders = tuple(n + 1 for n in orders)
            got = attempt(paths, delay + 1, more_orders, f_pass)
            higher = make_design(paths, key, delay + 1, more_orders, got[2]["polys"]) if got and got[0] == "stable" else None
            design["search"]["seconds"] = round(time.time() - started, 1)
            return design, higher
    raise RuntimeError("no design below 60 multiplies at %s" % (key,))


def splits_of(paths, total):
    if paths == 2:
        return [(total,)]
    return [(n1, total - n1) for n1 in range(1, total) if total <= 8 or abs(2 * n1 - total) <= 3]


def run_design(pins):
    halves = [(2, (n, pins[n]["a"], pins[n]["num"], pins[n]["den"], d)) for n in PROFILES for d in (1, 2, 4, 8, 3, 6, 12)]
    thirds = [(3, (n, pins[n]["a"], pins[n]["num"], pins[n]["den"], d)) for n in PROFILES for d in (1, 2, 4, 8)]
    with multiprocessing.Pool(4) as pool:
        made = pool.map(search, halves + thirds, chunksize=1)
    out = {"note": "Written by near_linear.py --design. sections: per path, (c1, c2) per second-order "
                   "section by pole radius, then c of the first-order one when the order is odd; "
                   "(c2 + c1 w^-1 + w^-2) / (1 + c1 w^-1 + c2 w^-2) and (c + w^-1) / (1 + c w^-1). "
                   "Path 0 is a delay of `delay` path samples. `measured` is near_linear.py's own output.",
           "half_band": [m[0] for m in made[:len(halves)]],
           "third_band": [m[0] for m in made[len(halves):]],
           "half_band_one_order_more": [m[1] for m in made[:len(halves)] if m[1]],
           "third_band_one_order_more": [m[1] for m in made[len(halves):] if m[1]]}
    return out


# ---- The probe: is a shorter delay to be had from a higher order, its poles kept inside? ----

def constrained(paths, delay, orders, f_pass, start, radius=0.97, points=400, iterations=30):
    """Lawson over sections, every pole within `radius`: per second-order section the variables
    are t and c2, c1 = t (radius + c2 / radius), in a box; from the pole lists `start`."""
    f = stop_grid(paths, f_pass, points)
    z1 = np.exp(-2j * np.pi * f)
    e = z1 ** paths
    x, low, high = [], [], []
    for poles, n in zip(start, orders):
        flat = sections_from_poles(poles)
        for i in range(n // 2):
            c1, c2 = flat[2 * i], flat[2 * i + 1]
            x += [c1 / (radius + c2 / radius), c2]
            low += [-1.0, -radius * radius]
            high += [1.0, radius * radius]
        if n % 2:
            x.append(flat[-1])
            low.append(-radius)
            high.append(radius)
    low, high = np.array(low), np.array(high)
    x = np.clip(np.array(x), low + 1e-9, high - 1e-9)

    def unpack(x):
        out, at = [], 0
        for n in orders:
            flat = []
            for _ in range(n // 2):
                flat += [x[at] * (radius + x[at + 1] / radius), x[at + 1]]
                at += 2
            if n % 2:
                flat.append(x[at])
                at += 1
            out.append(flat)
        return out

    def resp(x):
        h = e ** delay
        for i, (flat, n) in enumerate(zip(unpack(x), orders), 1):
            h = h + z1 ** i * allpass_sections(flat, n, e)[0]
        return h / paths

    def residual(x, root_w):
        h = resp(x) * root_w
        return np.concatenate([h.real, h.imag])

    weights = np.ones_like(f)
    best = (np.inf, None)
    for _ in range(iterations):
        root_w = np.sqrt(weights / weights.sum())
        x = least_squares(residual, x, args=(root_w,), method="trf", bounds=(low, high),
                          xtol=1e-14, ftol=1e-14, gtol=1e-14, max_nfev=300).x
        mag = np.abs(resp(x))
        peak = float(mag.max())
        if peak < best[0]:
            best = (peak, unpack(x))
        if peak < 1.003 * float(np.sqrt((weights * mag ** 2).sum() / weights.sum())):
            break
        weights = weights * mag / peak
        weights = np.maximum(weights / weights.max(), 1e-30)
    return best


def sections_from_poles(poles):
    """As sections_of, from a list of poles in double (a conjugate pair listed once, as its upper one)."""
    real = sorted((p.real for p in poles if abs(p.imag) < 1e-12), key=abs)
    first = [real.pop()] if len(real) % 2 else []
    pairs = [(abs(p), -2.0 * p.real, abs(p) ** 2) for p in poles if p.imag >= 1e-12]
    pairs += [(max(abs(real[i]), abs(real[i + 1])), -(real[i] + real[i + 1]), real[i] * real[i + 1])
              for i in range(0, len(real), 2)]
    flat = []
    for _, c1, c2 in sorted(pairs, key=lambda p: p[0]):
        flat += [c1, c2]
    return flat + [-first[0]] if first else flat


def probe_key(args):
    """At the longest delay that is half the FIR's latency: the natural design of that order, and
    what one and two more orders a path reach with every pole within 0.97, from three starts
    (the natural design's poles, the extra ones on the negative real axis, or in the band the
    passband leaves free at radius 0.7 or 0.9)."""
    key, limit, natural = args
    name, a, num, den, divisor = key
    f_pass = num / den / divisor / 3
    base = lawson(3, limit, (limit, limit), f_pass, target=1.0)
    base_poles = [[r for r in np.roots(np.concatenate([[1.0], p])) if r.imag >= -1e-12] for p in base["polys"]]
    rows = [(limit, db(fine_peak(3, limit, base["polys"], f_pass)))]
    edge = 2.0 * np.pi * 3 * f_pass
    for extra in (1, 2):
        best = np.inf
        for kind in range(3):
            start = []
            for poles in base_poles:
                if kind == 0 or extra == 1:
                    added = [complex(-(0.3 + 0.3 * kind) - 0.1 * j, 0.0) for j in range(extra)]
                else:
                    angle = 0.5 * (edge + np.pi)
                    added = [(0.7 if kind == 1 else 0.9) * np.exp(1j * angle)]
                start.append(list(poles) + added)
            best = min(best, constrained(3, limit, (limit + extra, limit + extra), f_pass, start)[0])
        rows.append((limit + extra, db(best)))
    return key, limit, natural, rows


def run_probe(pins, designs):
    jobs = []
    for d in designs["third_band"]:
        m = pins[d["profile"]]["m3"][d["divisor"]]
        limit = (3 * m - 1) // 6  # the largest K at most half of (3 m - 1) / 3
        if d["delay"] > limit >= 1:
            jobs.append(((d["profile"], d["attenuation_db"], d["pass_num"], d["pass_den"], d["divisor"]), limit, d["delay"]))
    with multiprocessing.Pool(4) as pool:
        done = pool.map(probe_key, jobs, chunksize=1)
    print("Where the cheapest design's delay is past half the FIR's latency: the stopband a stable design")
    print("reaches at the longest delay K that is not, orders N1 = N2 = N (poles within 0.97 past N = K).")
    print("profile        d  A+1   needs K   at K   N = K      N = K+1    N = K+2")
    for key, limit, natural, rows in done:
        print(f"{key[0]:13s} {key[4]:2d}  {key[1] + 1:3d}   {natural:7d}   {limit:4d}   "
              + "   ".join(f"{r[1]:8.2f}" for r in rows))


# ---- The tables ----

def measure_all(designs):
    groups = ["half_band", "third_band", "half_band_one_order_more", "third_band_one_order_more"]
    flat = [d for g in groups for d in designs[g]]
    with multiprocessing.Pool(4) as pool:
        measured = pool.map(measure, flat, chunksize=1)
    for d, m in zip(flat, measured):
        d["measured"] = m


def find(rows, profile, divisor):
    for r in rows:
        if r["profile"] == profile and r["divisor"] == divisor:
            return r
    return None


def print_tables(pins, carried, designs):
    print("1. The half-bands, H = 1/2 [z^-2K + z^-1 A1(z^2)]: this designer against the committed rows")
    print("   (the committed row's own numbers in brackets; coefficients: the largest difference).")
    print("profile        d   N  K   stopband dB (50 digits)      deviation            pole radius      |dc|max   joint")
    for d in designs["half_band"]:
        m = d["measured"]
        c = carried.get((d["attenuation_db"], d["pass_num"], d["pass_den"], d["divisor"]))
        line = (f"{d['profile']:13s} {d['divisor']:2d}  {d['orders'][0]:2d} {d['delay']:2d}  "
                f"{m['stopband_db']:8.3f} ({m['stopband_db_50_digits']:8.3f})")
        if c:
            same = c["order"] == d["orders"][0] and c["delay"] == d["delay"]
            diff = max(abs(x - y) for x, y in zip(c["sections"], d["sections"][0])) if same else float("nan")
            line += (f" [{c['order']:2d} {c['delay']:2d} {c['stopband_db']:8.3f}]  {m['delay_deviation']:.3e} [{c['delay_deviation']:.3e}]"
                     f"  {m['pole_radius']:.4f} [{c['pole_radius']:.4f}]  {diff:.1e}")
        else:
            line += f" {'':16s}  {m['delay_deviation']:.3e} {'':11s}  {m['pole_radius']:.4f} {'':8s}  {'':7s}"
        print(line + f"  {m['worst_joint']:.3f}")

    print("\n2. The third-bands, H = 1/3 [z^-3K + z^-1 A1(z^3) + z^-2 A2(z^3)]: the fewest multiplies, then the")
    print("   smallest K, that hold A + 1 dB on 1/3 +- p / (3 d). Deviation in samples of the higher rate, as")
    print("   the half-band's is; /3 and /2 make each frames of the lower rate.")
    print("profile        d  N1 N2  K   stopband dB (50 digits)  one fewer   ripple dB   |H(1/2)| |H(1/6)|  radius  joint  diff")
    for d in designs["third_band"]:
        m, s = d["measured"], d["search"]
        fewer = f"{s['one_multiply_fewer'][0]:8.2f}" if s["one_multiply_fewer"] else "       -"
        print(f"{d['profile']:13s} {d['divisor']:2d}  {d['orders'][0]:2d} {d['orders'][1]:2d} {d['delay']:2d}  "
              f"{m['stopband_db']:8.3f} ({m['stopband_db_50_digits']:8.3f})      {fewer}   {m['passband_ripple_db']:.2e}   "
              f"{m['nyquist']:.4f}   {m['sixth']:.4f}   {m['pole_radius']:.4f}  {m['worst_joint']:.3f}  {m['worst_difference']:.3f}")

    print("\n3. The delay's deviation, the largest |group delay - nominal| over the passband: the third-band's")
    print("   beside the half-band's of this designer at the same profile and divisor (the committed design")
    print("   at the sixteen keys, to the digits of table 1), and the third-band one order higher.")
    print("                  third-band                    half-band                    ratio            third-band, K + 1")
    print("profile        d  K   samples    frames     N  K   samples    frames     samples frames   K   stopband  samples    frames   ratio")
    for d in designs["third_band"]:
        m = d["measured"]
        h = find(designs["half_band"], d["profile"], d["divisor"])
        hm = h["measured"]
        more = find(designs["third_band_one_order_more"], d["profile"], d["divisor"])
        line = (f"{d['profile']:13s} {d['divisor']:2d}  {d['delay']:2d}  {m['delay_deviation']:.3e}  {m['delay_deviation'] / 3:.3e}"
                f"  {h['orders'][0]:2d} {h['delay']:2d}  {hm['delay_deviation']:.3e}  {hm['delay_deviation'] / 2:.3e}"
                f"   {m['delay_deviation'] / hm['delay_deviation']:6.2f}  {m['delay_deviation'] / 3 / (hm['delay_deviation'] / 2):6.2f}")
        if more:
            mm = more["measured"]
            line += (f"  {more['delay']:2d}  {mm['stopband_db']:8.2f}  {mm['delay_deviation']:.3e}  {mm['delay_deviation'] / 3:.3e}"
                     f"  {mm['delay_deviation'] / 3 / (hm['delay_deviation'] / 2):6.2f}")
        print(line)

    print("\n4. Against the linear-phase FIR down3 (4 m + 1 multiplies an output, (3 m - 1) / 3 frames of the")
    print("   lower rate of latency; m from detail/rational_pins.h, band 3). The test: multiplies at most 2/3,")
    print("   latency at most 1/2, deviation (in frames of the lower rate) at most the half-band's.")
    print("profile        d   m  FIR mult  ours  ratio   FIR latency  ours  ratio  latency  deviation   one order more: mult ratio, latency ratio, deviation")
    for d in designs["third_band"]:
        m = d["measured"]
        fir_m = pins[d["profile"]]["m3"][d["divisor"]]
        fir_mult, fir_lat = 4 * fir_m + 1, (3 * fir_m - 1) / 3
        ours = sum(d["orders"])
        hm = find(designs["half_band"], d["profile"], d["divisor"])["measured"]
        dev_ok = m["delay_deviation"] / 3 <= hm["delay_deviation"] / 2
        line = (f"{d['profile']:13s} {d['divisor']:2d}  {fir_m:2d}  {fir_mult:8d}  {ours:4d}  {ours / fir_mult:5.3f}   "
                f"{fir_lat:11.2f}  {d['delay']:4d}  {d['delay'] / fir_lat:5.3f}  "
                f"{'pass' if d['delay'] <= fir_lat / 2 else 'FAIL':7s}  {'pass' if dev_ok else 'FAIL':9s}")
        more = find(designs["third_band_one_order_more"], d["profile"], d["divisor"])
        if more:
            mm = more["measured"]
            line += (f"   {sum(more['orders']) / fir_mult:5.3f}, {more['delay'] / fir_lat:5.3f}, "
                     f"{'pass' if mm['delay_deviation'] / 3 <= hm['delay_deviation'] / 2 else 'FAIL'}")
        print(line)

    print("\n5. The parity rule. A real allpass of order N is (-1)^N at w = -1, and a delay of 3K is (-1)^K at")
    print("   z = -1, so H(-1) = 1/3 [(-1)^K - (-1)^N1 + (-1)^N2]: 1 when K and N2 share a parity that N1 does")
    print("   not, and then H is 0 at 1/6; 1/3 otherwise, and 2/3 at 1/6. Every design above has N1 = N2 = K.")
    print("   Each at this cost that held A + 1 dB, as [N1, N2], K, stopband dB, bad parity:")
    for d in designs["third_band"]:
        print(f"   {d['profile']:13s} {d['divisor']:2d}  chosen {d['orders']}, {d['delay']}; others {d['search']['others_at_this_cost']}; "
              f"unstable candidates {d['search']['unstable_candidates_met_by_least_squares']}")

    print("\n6. Each path's joints, the L1 norm of the impulse response to each section's output in order:")
    for d in designs["third_band"]:
        m = d["measured"]
        print(f"   {d['profile']:13s} {d['divisor']:2d}  " + "  |  ".join(" ".join(f"{v:.3f}" for v in p) for p in m["joints_l1"]))


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--design", action="store_true", help="search again and write the JSON")
    parser.add_argument("--probe", action="store_true", help="stable designs below the natural delay")
    args = parser.parse_args()
    started = time.time()
    pins, carried = read_pins(), read_carried()
    if args.design:
        designs = run_design(pins)
        JSON.write_text(json.dumps(designs, indent=1) + "\n")
        print(f"designed in {time.time() - started:.0f} s")
    else:
        designs = json.loads(JSON.read_text())
    if args.probe:
        run_probe(pins, designs)
    else:
        measure_all(designs)
        if args.design:
            JSON.write_text(json.dumps(designs, indent=1) + "\n")
        print_tables(pins, carried, designs)
    print(f"\n{time.time() - started:.0f} s")


if __name__ == "__main__":
    main()
