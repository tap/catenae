# Copyright 2026 Timothy Place
"""E6 of the third-band exploration (README.md, section 4): do the guard band filter's orders
still hold their rule when a three-path recursive stage by 3 is in the chain?

  python3 guard_band.py          # about a minute; numpy, scipy and mpmath

The rule, as the battery measures it (tests/test_guard_band_quality.cpp, worst_guard_band_alias):
over f in [p, 1/2] of the low rate, |H(1/2 - f / 2)| |G(f)| <= -A/2 dB, H the half-band at
divisor 1 with unity gain at DC and G the Chebyshev II; so a level relative to the tone that
aliases, and one alias, the half-band having no other. Here the same product is taken over
every alias a chain has. With the lowest rate 1 and a chain of stages whose higher rates are
R_i, a tone at F reaches the output at F folded onto [0, 1/2] with the gain

    E(F) = prod_i H_i(F / R_i),        and the aliases onto f are F = k - f and k + f, k >= 1.

An interpolating chain is the same E: a tone at f leaves the guard band filter at |G(f)| and
has its images at the same F with the same gains (each stage's gain of L taken out). So one
table serves both directions: "single" is the worst alias of one tone, or the worst image;
"sum" is the power sum over every F at one f, which for a decimator is every alias landing on
one output frequency (inputs of equal level), and for an interpolator all the images of one
tone together; "amplitudes" is their plain sum, tones of equal level meeting in phase. A
time-domain run of both directions checks the model at every F (section 0).

Printed: 0, the checks; 1, the existing table reproduced; 2, the stage by 3 alone at divisor 1;
3, every order of by 6, 12 and 24, with the aliases that land in the passband; 4, the verdict.
Nonlinear stages only: the near-linear stage by 3 does not exist yet (E7).
"""
import json
import math
import pathlib
import re
import time

import mpmath
import numpy as np
from scipy import signal

HERE = pathlib.Path(__file__).resolve().parent
TABLES = (HERE.parents[2] / "include" / "catenae" / "iir_tables.h").read_text()

PROFILES = [("super_economy", 70, 1, 3), ("economy", 70, 3, 8), ("balanced", 70, 19, 48),
            ("transparent", 120, 5, 12)]
# guard_band.h's guard_band_order: behind `nonlinear`, and behind the near-linear and the FIR half-band.
ORDERS = {"super_economy": (5, 7), "economy": (7, 7), "balanced": (7, 7), "transparent": (7, 11)}
# tests/test_guard_band_quality.cpp's pins (SampleRateTap's k_at_named), nonlinear and near-linear.
PINNED = {"nonlinear": (-40.11, -43.47, -40.23, -61.59), "near_linear": (-39.56, -39.17, -37.77, -64.63)}
MARGIN_DB = 1.0   # the designs meet A + 1 dB
RIPPLE_DB = 0.01  # the Chebyshev II's passband
POINTS = 20_000   # steps across the guard band, and across the passband (section 0 checks them)
CASCADES = {6: [(3, 2), (2, 3)],
            12: [(3, 2, 2), (2, 3, 2), (2, 2, 3)],
            24: [(3, 2, 2, 2), (2, 3, 2, 2), (2, 2, 3, 2), (2, 2, 2, 3)]}
BASELINES = [(2,), (2, 2), (2, 2, 2), (2, 2, 2, 2)]  # the half-band cascades the library has


def db(x):
    return 20.0 * np.log10(np.maximum(x, 1e-300))


# ---- The library's designs, read from iir_tables.h ----

def generated(struct):
    """{(A, num, den, key): {member: value}} of a generated design type (make_iir_vectors.py's reader)."""
    out = {}
    for m in re.finditer(r"struct " + struct + r"<(\d+), (\d+), (\d+), (\d+)> \{(.*?)\n\};", TABLES, re.S):
        body, members = m.group(5), {}
        for s in re.finditer(r"static constexpr (?:int|std::size_t|double) (\w+) = ([^;{]+);", body):
            v = s.group(2).strip()
            members[s.group(1)] = float.fromhex(v) if "0x" in v else int(v)
        for a in re.finditer(r"std::array<double, \d+> (\w+) = \{\{(.*?)\}\};", body, re.S):
            members[a.group(1)] = [float.fromhex(w.split(",")[0].strip()) for w in a.group(2).strip().split("\n")]
        out[tuple(int(g) for g in m.groups()[:4])] = members
    assert out, struct
    return out


NONLINEAR = generated("nonlinear_halfband_design")
NEAR_LINEAR = generated("near_linear_halfband_design")
CHEBY2 = generated("guard_band_cheby2_design")
FIR = generated("guard_band_fir_design")


# ---- Responses, each at f in cycles per sample of the stage's higher rate, unity at DC ----

def allpass1(c, w1):
    return (c + w1) / (1.0 + c * w1)


def halfband(coefs, f):
    """1/2 [A0(z^2) + z^-1 A1(z^2)]: ascending coefficients, even indices path 0's."""
    w1, z1 = np.exp(-4j * np.pi * f), np.exp(-2j * np.pi * f)
    a0, a1 = np.ones_like(w1), np.ones_like(w1)
    for c in coefs[0::2]:
        a0 = a0 * allpass1(c, w1)
    for c in coefs[1::2]:
        a1 = a1 * allpass1(c, w1)
    return 0.5 * (a0 + z1 * a1)


def near_linear_halfband(row, f):
    """1/2 [z^-2K + z^-1 A(z^2)], A in second-order sections and then a first-order one."""
    w1, z1 = np.exp(-4j * np.pi * f), np.exp(-2j * np.pi * f)
    secs, a, i, left = row["sections"], np.ones_like(w1), 0, row["order"]
    while left > 0:
        if left >= 2:
            a = a * (secs[i + 1] + secs[i] * w1 + w1 * w1) / (1.0 + secs[i] * w1 + secs[i + 1] * w1 * w1)
            i, left = i + 2, left - 2
        else:
            a = a * allpass1(secs[i], w1)
            i, left = i + 1, left - 1
    return 0.5 * (w1 ** row["delay"] + z1 * a)


def thirdband(coefs, split, f):
    """1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)]: the paths' sections end to end (third_band.py)."""
    w1, z1 = np.exp(-6j * np.pi * f), np.exp(-2j * np.pi * f)
    h, at = np.zeros_like(w1), 0
    for k, n in enumerate(split):
        a = np.ones_like(w1)
        for c in coefs[at:at + n]:
            a = a * allpass1(c, w1)
        at += n
        h = h + z1 ** k * a
    return h / 3.0


def sections(flat, f):
    z1 = np.exp(-2j * np.pi * f)
    r = np.ones_like(z1)
    for i in range(0, len(flat), 5):
        b0, b1, b2, a1, a2 = flat[i:i + 5]
        r = r * (b0 + b1 * z1 + b2 * z1 * z1) / (1.0 + a1 * z1 + a2 * z1 * z1)
    return r


def fir(taps, f):
    return signal.freqz(taps, 1.0, worN=f, fs=1.0)[1]


# ---- Designers ----

def cheby2(order, p, stop_db):
    """tools/tablegen/iir_design.h's design_cheby2_lowpass: (b0, b1, b2, a1, a2) by pole radius, flat."""
    n, m = order, (order - 1) // 2
    a10, r10 = 10.0 ** (stop_db / 10.0) - 1.0, 10.0 ** (RIPPLE_DB / 10.0) - 1.0
    os_ = math.tan(math.pi * p) * math.cosh(math.acosh(math.sqrt(a10 / r10)) / n)
    mu = math.asinh(math.sqrt(a10)) / n
    sh, ch, secs = math.sinh(mu), math.cosh(mu), []
    for k in range(1, m + 1):
        th = math.pi * (2 * k - 1) / (2 * n)
        zp = os_ / complex(-sh * math.sin(th), ch * math.cos(th))
        zp = (1 + zp) / (1 - zp)
        oz = os_ / math.cos(th)
        cz = (1 - oz * oz) / (1 + oz * oz)
        g = abs(1 - zp) ** 2 / (2 * (1 - cz))
        secs.append((abs(zp), [g, -2 * cz * g, g, -2 * zp.real, abs(zp) ** 2]))
    zr = -os_ / sh
    zr = (1 + zr) / (1 - zr)
    secs.append((abs(zr), [(1 - zr) / 2, (1 - zr) / 2, 0.0, -zr, 0.0]))
    secs.sort(key=lambda s: s[0])
    return [v for _, s in secs for v in s], math.atan(os_) / math.pi


def gazsi_q(f_pass):  # tools/reference/make_iir_vectors.py's, carried
    k = mpmath.tan(mpmath.pi * mpmath.mpf(f_pass)) ** 2
    kk = mpmath.sqrt(mpmath.sqrt(1 - k * k))
    e = (1 - kk) / (2 * (1 + kk))
    return k, e + 2 * e ** 5 + 15 * e ** 9 + 150 * e ** 13


def halfband_order(stop_db, f_pass):
    with mpmath.workdps(40):
        _, q = gazsi_q(f_pass)
        n = 3
        while 10 * mpmath.log10(1 + q ** (-mpmath.mpf(n) / 2) / 4) < stop_db:
            n += 2
        return n


def halfband_mp(order, f_pass, dps=60):
    with mpmath.workdps(dps):
        k, q = gazsi_q(f_pass)
        n, out = order, []
        for c in range(1, (order - 1) // 2 + 1):
            num = mpmath.fsum((-1) ** i * q ** (i * (i + 1)) * mpmath.sin((2 * i + 1) * c * mpmath.pi / n)
                              for i in range(20))
            den = 1 + 2 * mpmath.fsum((-1) ** i * q ** (i * i) * mpmath.cos(2 * i * c * mpmath.pi / n)
                                      for i in range(1, 20))
            w = 2 * q ** mpmath.mpf(0.25) * num / den
            x = mpmath.sqrt((1 - w * w * k) * (1 - w * w / k)) / (1 + w * w)
            out.append((1 - x) / (1 + x))
        return [float(v) for v in sorted(out)]


_halfbands = {}


def halfband_design(a, pn, pd, d):
    """The elliptic half-band at any divisor by the closed form, A + 1 dB as the library's are."""
    if (a, pn, pd, d) not in _halfbands:
        f_pass = mpmath.mpf(pn) / pd / (2 * d)
        _halfbands[(a, pn, pd, d)] = halfband_mp(halfband_order(a + MARGIN_DB, f_pass), f_pass)
    return _halfbands[(a, pn, pd, d)]


def halfband_coefficients(a, pn, pd, d):
    """iir_tables.h's nonlinear half-band where the library has the divisor, the closed form's where not."""
    key = (a, pn, pd, d)
    return NONLINEAR[key]["coefficients"] if key in NONLINEAR else halfband_design(a, pn, pd, d)


def thirdband_designs():
    """At each key, designs.json's smallest design that meets A + 1 dB, measured here on 400,001 points."""
    best = {}
    for e in json.loads((HERE / "designs.json").read_text()):
        f_pass = e["pass_num"] / e["pass_den"] / e["divisor"] / 3
        stop = np.linspace(1 / 3 - f_pass, 1 / 3 + f_pass, 400_001)
        peak = db(np.abs(thirdband(e["coefficients"], e["split"], stop)).max())
        key = (e["attenuation_db"], e["pass_num"], e["pass_den"], e["divisor"])
        meets = peak <= -(e["attenuation_db"] + MARGIN_DB)
        if meets and (key not in best or len(e["coefficients"]) < len(best[key][0])):
            best[key] = (e["coefficients"], e["split"], peak)
    return best


THIRDBANDS = thirdband_designs()


# ---- A chain ----

def stages(factors, a, pn, pd):
    """[(factor, higher rate, divisor, response)] from the high-rate end down; the lowest rate is 1."""
    out, rate = [], math.prod(factors)
    for m in factors:
        d = rate // m
        if m == 3:
            coefs, split, _ = THIRDBANDS[(a, pn, pd, d)]
            out.append((3, rate, d, lambda f, c=coefs, s=split: thirdband(c, s, f)))
        else:
            out.append((2, rate, d, lambda f, c=halfband_coefficients(a, pn, pd, d): halfband(c, f)))
        rate = d
    return out


def folds(total):
    """(k, sign): the tones k + sign f that fold onto f, up to total / 2."""
    out = []
    for k in range(1, total // 2 + 1):
        out.append((k, -1))
        if 2 * k + 1 <= total:
            out.append((k, +1))
    return out


def chain_gain(chain, big_f):
    e = np.ones(len(big_f))
    for _, rate, _, h in chain:
        e = e * np.abs(h(big_f / rate))
    return e


def aliases(chain, f):
    """|E| at every tone that folds onto each f: one row per tone."""
    return np.array([chain_gain(chain, k + s * f) for k, s in folds(chain[0][1])])


def measure(chain, p, points=POINTS):
    """The guard band's and the passband's aliases of a chain, before any guard band filter."""
    fg = p + (0.5 - p) * np.arange(points + 1) / points
    fp = p * np.arange(points + 1) / points
    return fg, aliases(chain, fg), fp, aliases(chain, fp)


def worst(rows, g):
    """Single, power sum and amplitude sum, in dB, each at its worst f, after the filter g."""
    power = np.sqrt((rows ** 2).sum(axis=0))
    return db((rows * g).max()), db((power * g).max()), db((rows.sum(axis=0) * g).max())


def guard(a, pn, pd, order, f):
    """The Chebyshev II of an order: iir_tables.h's where the library has it."""
    key = (a, pn, pd, order)
    return np.abs(sections(CHEBY2[key]["sections"] if key in CHEBY2 else cheby2(order, pn / pd, a)[0], f))


def linear(a, pn, pd, order, f):
    """The linear form of a setting: iir_tables.h's FIR in double."""
    return np.abs(fir(FIR[(a, pn, pd, order)]["taps"], f))


def lowest_order(rows, a, pn, pd, f, which):
    for order in range(3, 32, 2):
        if worst(rows, guard(a, pn, pd, order, f))[which] <= -a / 2:
            return order
    return None


# ---- 0. Checks ----

class time_stage:
    """A stage as its paths' allpass sections, run by scipy.signal.lfilter at the higher rate."""

    def __init__(self, factor, paths):
        self.factor, self.paths = factor, paths

    def __call__(self, x):
        m, y = self.factor, np.zeros(len(x))
        for k, coefs in enumerate(self.paths):
            v = x
            for c in coefs:
                v = signal.lfilter([c] + [0.0] * (m - 1) + [1.0], [1.0] + [0.0] * (m - 1) + [c], v)
            y[k:] += v[:len(v) - k]
        return y / m


def time_stages(factors, a, pn, pd):
    out, rate = [], math.prod(factors)
    for m in factors:
        d = rate // m
        if m == 3:
            coefs, split, _ = THIRDBANDS[(a, pn, pd, d)]
            ends = np.cumsum([0] + list(split))
            out.append(time_stage(3, [coefs[ends[i]:ends[i + 1]] for i in range(3)]))
        else:
            coefs = halfband_coefficients(a, pn, pd, d)
            out.append(time_stage(2, [coefs[0::2], coefs[1::2]]))
        rate = d
    return out


def sos(a, pn, pd, order):
    flat = CHEBY2[(a, pn, pd, order)]["sections"]
    return np.array([[*flat[i:i + 3], 1.0, *flat[i + 3:i + 5]] for i in range(0, len(flat), 5)])


def tone_level(x, f):
    """The amplitude at f by least squares, f on the span's grid."""
    n = np.arange(len(x))
    basis = np.stack([np.cos(2 * np.pi * f * n), np.sin(2 * np.pi * f * n)], axis=1)
    c, *_ = np.linalg.lstsq(basis, x, rcond=None)
    return float(np.hypot(c[0], c[1]))


def run_down(factors, a, pn, pd, order, big_f, span):
    """A tone at big_f through the decimating chain, then the Chebyshev II: its level at the output."""
    total = math.prod(factors)
    x = np.cos(2 * np.pi * big_f * np.arange(2 * span * total) / total)
    for stage in time_stages(factors, a, pn, pd):
        x = stage(x)[::stage.factor]
    return tone_level(signal.sosfilt(sos(a, pn, pd, order), x)[span:], big_f)


def run_up(factors, a, pn, pd, order, f, span):
    """A tone at f through the Chebyshev II, then the interpolating chain: the output at the highest rate."""
    total = math.prod(factors)
    x = signal.sosfilt(sos(a, pn, pd, order), np.cos(2 * np.pi * f * np.arange(2 * span)))
    for stage in reversed(time_stages(factors, a, pn, pd)):
        u = np.zeros(stage.factor * len(x))
        u[::stage.factor] = x
        x = stage.factor * stage(u)
    return x[span * total:]


def checks():
    print("0. Checks\n")
    worst_c = max(abs(x - y) for key, row in CHEBY2.items()
                  for x, y in zip(cheby2(key[3], key[1] / key[2], key[0])[0], row["sections"]))
    worst_e = max(abs(cheby2(key[3], key[1] / key[2], key[0])[1] - row["stop_edge"]) for key, row in CHEBY2.items())
    print(f"  the Chebyshev II designer here against iir_tables.h's six: coefficients within {worst_c:.1e}, "
          f"stop edges within {worst_e:.1e}")
    worst_h, orders = 0.0, True
    for key, row in NONLINEAR.items():
        mine = halfband_design(*key)
        orders = orders and 2 * len(mine) + 1 == row["order"]
        worst_h = max(worst_h, max(abs(x - y) for x, y in zip(mine, row["coefficients"])))
    print(f"  the closed-form half-band here against iir_tables.h's sixteen (divisors 1, 2, 4, 8): "
          f"orders {'equal' if orders else 'DIFFER'}, coefficients within {worst_h:.1e}")
    print("  the half-bands it designs at the divisors the library does not have (order, attained dB on 400,001\n"
          "  points):")
    for name, a, pn, pd in PROFILES:
        row = []
        for d in (3, 6, 12):
            c = halfband_design(a, pn, pd, d)
            stop = np.linspace(0.5 - pn / pd / (2 * d), 0.5, 400_001)
            row.append(f"d = {d}: {2 * len(c) + 1}, {db(np.abs(halfband(c, stop)).max()):.1f}")
        print(f"    {name:14s}" + ";  ".join(row))
    print("  the third-bands taken from designs.json (coefficients, attained dB), d = 1, 2, 4, 8:")
    for name, a, pn, pd in PROFILES:
        took = [THIRDBANDS[(a, pn, pd, d)] for d in (1, 2, 4, 8)]
        print(f"    {name:14s}" + ";  ".join(f"{len(coefs)}, {peak:.1f}" for coefs, _, peak in took))
    # The grid: every chain's reported levels again on four times the points.
    moved = 0.0
    for name, a, pn, pd in PROFILES:
        for factors in ALL:
            chain = stages(factors, a, pn, pd)
            coarse, fine = measure(chain, pn / pd), measure(chain, pn / pd, 4 * POINTS)
            for order in set(ORDERS[name]):
                for form in (guard, linear):
                    x = worst(coarse[1], form(a, pn, pd, order, coarse[0]))
                    y = worst(fine[1], form(a, pn, pd, order, fine[0]))
                    moved = max(moved, max(abs(u - v) for u, v in zip(x, y)))
            moved = max(moved, max(abs(u - v) for u, v in zip(worst(coarse[3], 1.0), worst(fine[3], 1.0))))
    print(f"  the grid: {POINTS} steps across each band against {4 * POINTS}, every chain, profile, order and form:\n"
          f"  no reported level moves by more than {moved:.1e} dB")
    # The model against a run, at the f of the worst sum (on the run's grid): every tone that folds onto it.
    print("  the model against a time-domain run in double, both directions, at the f of each chain's worst sum:\n"
          "  every tone F that folds onto f (decimating: the tone at F, read at f; interpolating: the tone at f,\n"
          "  its image read at F), those the model puts above -160 dB re the tone:")
    span, apart = 4096, 0.0
    for name, a, pn, pd in PROFILES:
        order, count, here = ORDERS[name][0], 0, 0.0
        for factors in ALL:
            chain = stages(factors, a, pn, pd)
            fg, rows, _, _ = measure(chain, pn / pd, 2000)
            f = round(fg[np.argmax((rows ** 2).sum(axis=0) * guard(a, pn, pd, order, fg) ** 2)] * span) / span
            up = run_up(factors, a, pn, pd, order, f, span)
            for k, s in folds(chain[0][1]):
                model = db(chain_gain(chain, np.array([k + s * f]))[0] * guard(a, pn, pd, order, np.array([f]))[0])
                if model > -160.0:
                    down = db(run_down(factors, a, pn, pd, order, k + s * f, span))
                    image = db(tone_level(up, (k + s * f) / chain[0][1]))
                    count, here = count + 1, max(here, abs(model - down), abs(model - image))
        print(f"    {name:13s} order {order}: {len(ALL)} chains, {count:3d} tones, each way: the largest difference "
              f"{here:.1e} dB")
        apart = max(apart, here)
    print(f"    the largest of all: {apart:.1e} dB")


# ---- 1. The existing table ----

def existing():
    print("\n1. The existing table: the worst guard band alias behind a half-band by 2 at divisor 1, dB, by the\n"
          "   Chebyshev II's order, on the battery's 1001 points; the lowest odd order at or below -A/2\n")
    print("   half-band    profile        -A/2      3       5       7       9      11      13    lowest  card  "
          "at the card's / pinned")
    for kind, table, response in (("nonlinear", NONLINEAR, lambda r, f: halfband(r["coefficients"], f)),
                                  ("near_linear", NEAR_LINEAR, near_linear_halfband)):
        for i, (name, a, pn, pd) in enumerate(PROFILES):
            p = pn / pd
            f = p + (0.5 - p) * np.arange(1001) / 1000
            h = np.abs(response(table[(a, pn, pd, 1)], 0.5 - f / 2))
            levels = {order: db((h * guard(a, pn, pd, order, f)).max()) for order in range(3, 15, 2)}
            lowest = min(order for order, v in levels.items() if v <= -a / 2)
            card = ORDERS[name][0 if kind == "nonlinear" else 1]
            print(f"   {kind:12s} {name:13s} {-a / 2:5.0f}  " + " ".join(f"{v:7.2f}" for v in levels.values())
                  + f"   {lowest:3d}    {card:3d}   {levels[card]:.2f} / {PINNED[kind][i]:.2f}"
                  + ("" if lowest == card else "   DIFFERS"))


# ---- 2. The stage by 3 alone ----

def alone():
    print("\n2. The stage by 3 alone at divisor 1, nonlinear, behind each of the profile's guard band orders: dB re\n"
          "   the tone. low: the alias from 1/3 - f/3 of the higher rate (the band about 1/6); high: from\n"
          "   1/3 + f/3 (the band up to Nyquist); sum: their power sum at one f; ampl: their plain sum.\n"
          "   Decimating, sum is both aliases on one output frequency; interpolating, low and high are the two\n"
          "   images of one tone, and the worse of them is the worst image. margin: -A/2 less the sum.\n"
          "   by 2: the half-band's one alias or image, as section 1. linear: the sum behind the linear form\n"
          "   of the same setting. lowest: the lowest odd order that holds -A/2, by the sum and by ampl.\n")
    print("   profile        order  -A/2      low     high      sum  margin     ampl  margin     by 2   linear  lowest")
    for name, a, pn, pd in PROFILES:
        chain = stages((3,), a, pn, pd)
        fg, rows, _, _ = measure(chain, pn / pd)
        hb = np.abs(halfband(NONLINEAR[(a, pn, pd, 1)]["coefficients"], 0.5 - fg / 2))
        for order in sorted(set(ORDERS[name])):
            g = guard(a, pn, pd, order, fg)
            _, total, amplitude = worst(rows, g)
            print(f"   {name:13s} {order:5d}  {-a / 2:5.0f} {db((rows[0] * g).max()):8.2f} "
                  f"{db((rows[1] * g).max()):8.2f} {total:8.2f} {-a / 2 - total:7.2f} {amplitude:8.2f} "
                  f"{-a / 2 - amplitude:7.2f} {db((hb * g).max()):8.2f} "
                  f"{worst(rows, linear(a, pn, pd, order, fg))[1]:8.2f}  {lowest_order(rows, a, pn, pd, fg, 1):3d}, "
                  f"{lowest_order(rows, a, pn, pd, fg, 2)}")
    print("\n   With no guard band filter (the limit the card states): the worst alias or image from the guard\n"
          "   band, with the half-band's beside it; and the worst that lands in, or comes from, the passband:\n")
    print("   profile        guard band: low    high     sum    at f    by 2 |  passband: single     sum     -A")
    for name, a, pn, pd in PROFILES:
        fg, rows, _, rows_p = measure(stages((3,), a, pn, pd), pn / pd)
        single, total, _ = worst(rows_p, 1.0)
        hb = np.abs(halfband(NONLINEAR[(a, pn, pd, 1)]["coefficients"], 0.5 - fg / 2))
        print(f"   {name:13s} {db(rows[0].max()):15.2f} {db(rows[1].max()):7.2f} {worst(rows, 1.0)[1]:7.2f} "
              f"{fg[np.argmax((rows ** 2).sum(axis=0))]:7.4f} {db(hb.max()):7.2f} | {single:17.2f} {total:7.2f} "
              f"{-a:6d}")


# ---- 3. The cascades ----

def cascades():
    print("\n3. Chains, nonlinear, each stage at its own divisor, the order written from the high-rate end down\n"
          "   (an interpolating chain runs it reversed and has the same numbers: section 0). Guard band, behind\n"
          "   each of the profile's two orders: the worst single alias or image, the worst power sum, the margin\n"
          "   of the sum to -A/2, the sum behind the linear form (lin). lowest: the lowest odd Chebyshev II order\n"
          "   whose sum holds. Passband: what lands in (0, p), no guard band filter counted, against -A.\n"
          "   Half-bands at the divisors 3, 6 and 12 are section 0's.\n")
    print("   by  order         profile        divisors   order  single     sum  margin     lin |"
          " order  single     sum  margin     lin | lowest | pass: single     sum    -A")
    table = {}
    for group in list(CASCADES.values()) + [[(3,)], BASELINES]:
        if group is BASELINES:
            print("\n   The half-band chains the library has, by the same measure (iir_tables.h's designs):\n")
        for factors in group:
            for name, a, pn, pd in PROFILES:
                chain = stages(factors, a, pn, pd)
                fg, rows, _, rows_p = measure(chain, pn / pd)
                line = (f"   {math.prod(factors):2d}  {str(list(factors)):13s} {name:13s}  "
                        f"{','.join(str(d) for _, _, d, _ in chain):9s}")
                for order in ORDERS[name]:
                    cell = worst(rows, guard(a, pn, pd, order, fg))
                    lin = worst(rows, linear(a, pn, pd, order, fg))
                    lowest = [lowest_order(rows, a, pn, pd, fg, which) for which in range(3)]
                    table[(factors, name, order)] = (cell, lin, *lowest)
                    line += f" {order:5d} {cell[0]:7.2f} {cell[1]:7.2f} {-a / 2 - cell[1]:7.2f} {lin[1]:7.2f} |"
                table[(factors, name, "pass")] = worst(rows_p, 1.0)
                if group[0] != (3,):
                    print(line + f" {table[(factors, name, order)][3]:6d} | {table[(factors, name, 'pass')][0]:12.2f} "
                          f"{table[(factors, name, 'pass')][1]:7.2f} {-a:5d}")
    return table


# ---- 4. The verdict ----

def verdict(table):
    settings = [(name, order) for name, _, _, _ in PROFILES for order in sorted(set(ORDERS[name]))]
    half = {name: a / 2 for name, a, _, _ in PROFILES}
    print("\n4. Verdict, the same for both directions: the margin to -A/2, dB, at each of the six settings (positive\n"
          "   holds), of the worst power sum in the guard band behind the Chebyshev II; in brackets, of the worst\n"
          "   single alias or image; after the stroke, of the power sum behind the linear form.\n")
    print("   chain            " + "".join(f"{(name + ' ' + str(order)):>25s}" for name, order in settings))
    for factors in ALL + BASELINES:
        label = ("by 3 alone" if factors == (3,) else str(list(factors))) + ("" if 3 in factors else " *")
        print(f"   {label:17s}" + "".join(
            f"{-half[n] - table[(factors, n, o)][0][1]:9.2f} [{-half[n] - table[(factors, n, o)][0][0]:5.2f}] /"
            f"{-half[n] - table[(factors, n, o)][1][1]:6.2f}" for n, o in settings))
    print("   * the half-band chains the library has\n")
    fails = [(f, n, o) for f in ALL for n, o in settings
             if max(table[(f, n, o)][0][1], table[(f, n, o)][1][1]) > -half[n]]
    if not fails:
        print("   Every chain with a stage by 3 holds -A/2 at all six settings, single and summed, behind both forms.")
    for f, n, o in fails:
        cell, lin, need_single, need_sum, _ = table[(f, n, o)]
        print(f"   FAILS: {list(f)} at {n}, order {o}: sum {cell[1]:.2f} dB (linear form {lin[1]:.2f}), single "
              f"{cell[0]:.2f}, against {-half[n]:.0f}; the lowest odd order that holds: {need_sum} summed, "
              f"{need_single} single")
    coherent = [(f, n, o) for f in ALL + BASELINES for n, o in settings if table[(f, n, o)][0][2] > -half[n]]
    print("   By the plain sum of amplitudes (tones of equal level meeting in phase), over -A/2:"
          + ("  none" if not coherent else ""))
    for f, n, o in coherent:
        print(f"     {str(list(f)):13s} at {n}, order {o}: {table[(f, n, o)][0][2]:.2f} dB against {-half[n]:.0f}; "
              f"the lowest odd order that holds it: {table[(f, n, o)][4]}")
    print("   In the passband, against -A (a tone's alias or image, iir_halfband.h's measure), the worst chain:")
    for name, a, _, _ in PROFILES:
        f3 = max(ALL, key=lambda f: table[(f, name, "pass")][0])
        s3 = max(ALL, key=lambda f: table[(f, name, "pass")][1])
        s2 = max(BASELINES, key=lambda f: table[(f, name, "pass")][1])
        print(f"     {name:13s} single {table[(f3, name, 'pass')][0]:8.2f} dB at {str(list(f3)):13s} against {-a}; "
              f"summed {table[(s3, name, 'pass')][1]:8.2f} at {str(list(s3)):13s} (the library's own chains: "
              f"{table[(s2, name, 'pass')][1]:.2f} at {list(s2)})")
    over = [(f, n) for f in ALL for n, a, _, _ in PROFILES if table[(f, n, "pass")][0] > -a]
    print("   A single alias or image over -A in the passband: " + ("none" if not over else str(over)))
    print("   Not measured: the near-linear stage by 3 (it does not exist; the orders 7, 7, 7 and 11 are here behind\n"
          "   nonlinear stages), fixed point, and the linear form's Q15 rows.")


ALL = [(3,)] + [c for group in CASCADES.values() for c in group]

if __name__ == "__main__":
    start = time.time()
    checks()
    existing()
    alone()
    verdict(cascades())
    print(f"\n   ({time.time() - start:.0f} s)")
