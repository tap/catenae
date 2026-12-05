#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Writes tests/support/iir_vectors.h and tests/support/iir_thirdband_vectors.h: the reference
independent of both libraries that C7's third part checks the recursive half-bands and the guard
band filter against (CAT-IIR-HALFBAND-006, CAT-GUARD-BAND-005), and the one CT checks the recursive
third-bands against (CAT-IIR-THIRDBAND-005).

A port of SampleRateTap's two scipy legs (rational/tools/reference/make_iir_reference_vectors.py
and make_guard_band_reference_vectors.py at 4496888, NOTICE.md), carrying the parts of DspTap's
mpmath designs they import (tools/iir/iir_design.py at 4b30a02: halfband_order, halfband_mp,
cheby2_mp, sections_mag_mp):

  - each half-band by 2, nonlinear and near-linear, down and up, at the four profiles and the
    design divisors 1, 2, 4 and 8, as ONE direct-form b(z) / a(z), its paths' allpass sections
    multiplied out at 60 digits, through scipy.signal.lfilter at the higher rate around
    down-sampling (y[k] = (H x)[2k]) or zero-stuffing (y = 2 H (x stuffed)): no commutator, no
    paths at the lower rate, no section cascade. The nonlinear coefficients are Gazsi's explicit
    formulas at 60 digits, at the order this script selects (A + 1 dB, checked against the order
    catenae's iir_tables.h carries); the near-linear ones are DspTap's committed rows, read from
    catenae's iir_tables.h, where the table generator carries them;
  - the guard band filter at its six settings: the Chebyshev II designed by scipy.signal.cheby2 at
    the stop edge the order sets (Antoniou's closed form at 60 digits), as scipy's own sections
    through sosfilt, checked here to be DspTap's design within 1e-12 on 4097 frequencies and its
    stop edge the committed rows'; the FIR, the committed row through lfilter, and in Q15 at 70 dB
    DspTap's Q15 row.

The third-bands' header is catenae's own, by the same method:

  - each third-band by 3, nonlinear and near-linear, down and up, at the same sixteen keys, as ONE
    direct-form b(z) / a(z) of H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)], its three paths'
    allpass sections multiplied out at 60 digits (near-linear, A0 the delay z^-3K and each other
    path's pure delays ahead of its sections), through scipy.signal.lfilter at the higher rate
    around down-sampling (y[k] = (H x)[3k]) or zero-stuffing (y = 3 H (x stuffed)). The designs
    have no closed form: their coefficients are catenae's own rows, read from iir_tables.h, where
    the table generator writes them, with each path's count and the passband edge, which is
    checked to be the key's.

Each case carries scipy's group delay at DC and at the passband edge, in the stage's output
frames. The input is SampleRateTap's: integers in Q15 at 0.9 of full scale, k / 32768 in float
and double; 192 frames decimating (96 interpolating by 2 and 64 by 3, the first of them), seed
0x1D2C3B4A, and 256 for the guard band, seed 0x2E3D4C5B. The outputs are stored in double.

    python3 tools/reference/make_iir_vectors.py            # writes the two headers
    python3 tools/reference/make_iir_vectors.py --check    # fails if either is not this output

with numpy, scipy and mpmath at notebooks/requirements.txt's pins.
"""
import argparse
import os
import pathlib
import re
import sys

# OpenBLAS, under numpy, picks its kernels by the processor, and scipy's Chebyshev II design
# finds its roots through LAPACK, so its last bits followed the runner (SkylakeX's kernels and
# Haswell's differ). The header is written over one kernel set that every x86-64 processor runs,
# whatever this one is; numpy's own dispatch does not move it. Set before numpy loads OpenBLAS.
os.environ["OPENBLAS_CORETYPE"] = "Prescott"

import mpmath  # noqa: E402 (after the pin)
import numpy as np  # noqa: E402
from scipy import signal  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "tests" / "support" / "iir_vectors.h"
OUT_THIRDBAND = ROOT / "tests" / "support" / "iir_thirdband_vectors.h"
TABLES = ROOT / "include" / "catenae" / "iir_tables.h"

PROFILES = [("super_economy", 70, 1, 3), ("economy", 70, 3, 8), ("balanced", 70, 19, 48),
            ("transparent", 120, 5, 12)]
DIVISORS = (1, 2, 4, 8)
SETTINGS = [("super_economy behind the nonlinear half-band", 70, 1, 3, 5),
            ("super_economy behind the others", 70, 1, 3, 7), ("economy", 70, 3, 8, 7),
            ("balanced", 70, 19, 48, 7), ("transparent behind the nonlinear half-band", 120, 5, 12, 7),
            ("transparent behind the others", 120, 5, 12, 11)]
MARGIN_DB = 1.0
RIPPLE_DB = 0.01
N_DOWN = 192
N_UP = 96
N_UP3 = 64
N_GUARD = 256
DPS = 60
COLUMN_LIMIT = 120


# ---- DspTap's mpmath designs (tools/iir/iir_design.py at 4b30a02), carried ----

def gazsi_q(f_pass):
    k = mpmath.tan(mpmath.pi * mpmath.mpf(f_pass)) ** 2
    kk = mpmath.sqrt(mpmath.sqrt(1 - k * k))
    e = (1 - kk) / (2 * (1 + kk))
    return k, e + 2 * e ** 5 + 15 * e ** 9 + 150 * e ** 13


def halfband_order(stop_db, f_pass):
    """The smallest odd N >= 3 with 10 log10(1 + q^(-N/2) / 4) >= stop_db."""
    with mpmath.workdps(40):
        _, q = gazsi_q(f_pass)
        n = 3
        while 10 * mpmath.log10(1 + q ** (-mpmath.mpf(n) / 2) / 4) < stop_db:
            n += 2
        return n


def halfband_mp(order, f_pass, dps=DPS):
    """The (order - 1) / 2 allpass coefficients, ascending, as mpf (Gazsi 1985)."""
    with mpmath.workdps(dps):
        k, q = gazsi_q(f_pass)
        n = order
        out = []
        for c in range(1, (order - 1) // 2 + 1):
            num = mpmath.fsum((-1) ** i * q ** (i * (i + 1)) * mpmath.sin((2 * i + 1) * c * mpmath.pi / n)
                              for i in range(20))
            den = 1 + 2 * mpmath.fsum((-1) ** i * q ** (i * i) * mpmath.cos(2 * i * c * mpmath.pi / n)
                                      for i in range(1, 20))
            w = 2 * q ** mpmath.mpf(0.25) * num / den
            w2 = w * w
            x = mpmath.sqrt((1 - w2 * k) * (1 - w2 / k)) / (1 + w2)
            out.append((1 - x) / (1 + x))
        return sorted(out)


def cheby2_mp(order, p, stop_db, rp=RIPPLE_DB, dps=40):
    """[(b0, b1, b2, a1, a2, radius)] as mpf, and the stop edge (Antoniou 2006)."""
    with mpmath.workdps(dps):
        n = order
        m = (n - 1) // 2
        a10 = mpmath.mpf(10) ** (mpmath.mpf(stop_db) / 10) - 1
        r10 = mpmath.mpf(10) ** (mpmath.mpf(rp) / 10) - 1
        op = mpmath.tan(mpmath.pi * mpmath.mpf(p))
        os_ = op * mpmath.cosh(mpmath.acosh(mpmath.sqrt(a10 / r10)) / n)
        mu = mpmath.asinh(mpmath.sqrt(a10)) / n
        sh, ch = mpmath.sinh(mu), mpmath.cosh(mu)
        secs = []
        for k in range(1, m + 1):
            th = mpmath.pi * (2 * k - 1) / (2 * n)
            cheb = mpmath.mpc(-sh * mpmath.sin(th), ch * mpmath.cos(th))
            pz = os_ / cheb
            zp = (1 + pz) / (1 - pz)
            oz = os_ / mpmath.cos(th)
            cz = (1 - oz * oz) / (1 + oz * oz)
            g = abs(1 - zp) ** 2 / (2 * (1 - cz))
            secs.append((g, -2 * cz * g, g, -2 * zp.real, abs(zp) ** 2, abs(zp)))
        pr = -os_ / sh
        zr = (1 + pr) / (1 - pr)
        g = (1 - zr) / 2
        secs.append((g, g, mpmath.mpf(0), -zr, mpmath.mpf(0), abs(zr)))
        secs.sort(key=lambda s: s[5])
        return secs, mpmath.atan(os_) / mpmath.pi


def sections_mag_mp(secs, f):
    zi = mpmath.expj(-2 * mpmath.pi * f)
    zi2 = zi * zi
    r = mpmath.mpc(1)
    for b0, b1, b2, a1, a2, *_ in secs:
        r *= (b0 + b1 * zi + b2 * zi2) / (1 + a1 * zi + a2 * zi2)
    return abs(r)


# ---- The committed rows, as catenae's iir_tables.h carries them ----

def generated(struct, key_name):
    """{(A, num, den, key): {member: value}} of a generated design type: its scalars and arrays,
    an array of counts on its one line."""
    text = TABLES.read_text()
    out = {}
    pattern = r"struct " + struct + r"<(\d+), (\d+), (\d+), (\d+)> \{(.*?)\n\};"
    for m in re.finditer(pattern, text, re.S):
        body = m.group(5)
        members = {}
        for s in re.finditer(r"static constexpr (?:int|std::size_t|double) (\w+) = ([^;{]+);", body):
            v = s.group(2).strip()
            members[s.group(1)] = float.fromhex(v) if "0x" in v else int(v)
        for a in re.finditer(r"std::array<double, \d+> (\w+) = \{\{(.*?)\}\};", body, re.S):
            members[a.group(1)] = [float.fromhex(w.split(",")[0].strip()) for w in a.group(2).strip().split("\n")]
        for a in re.finditer(r"std::array<std::size_t, \d+> (\w+) = \{\{([^{}]*)\}\};", body):
            members[a.group(1)] = [int(w) for w in a.group(2).split(",")]
        out[tuple(int(g) for g in m.groups()[:4])] = members
    assert out, f"no {struct} in {TABLES} ({key_name})"
    return out


# ---- The direct form ----

def poly_mul(p, q):
    out = [mpmath.mpf(0)] * (len(p) + len(q) - 1)
    for i, a in enumerate(p):
        for j, b in enumerate(q):
            out[i + j] += a * b
    return out


def poly_add(p, q):
    n = max(len(p), len(q))
    return [(p[i] if i < len(p) else 0) + (q[i] if i < len(q) else 0) for i in range(n)]


def stretch(p, m):
    out = [mpmath.mpf(0)] * ((len(p) - 1) * m + 1)
    for i, a in enumerate(p):
        out[i * m] = a
    return out


def cascade(sections):
    num, den = [mpmath.mpf(1)], [mpmath.mpf(1)]
    for n, d in sections:
        num, den = poly_mul(num, n), poly_mul(den, d)
    return num, den


def allpass1(a):
    return [a, mpmath.mpf(1)], [mpmath.mpf(1), a]


def allpass2(c1, c2):
    return [c2, c1, mpmath.mpf(1)], [mpmath.mpf(1), c1, c2]


def two_path(path0, path1):
    """H(z) = 1/2 [A0(z^2) + z^-1 A1(z^2)] from the paths' (num, den) in w = z^2."""
    n0, d0 = stretch(path0[0], 2), stretch(path0[1], 2)
    n1, d1 = stretch(path1[0], 2), stretch(path1[1], 2)
    b = poly_add(poly_mul(n0, d1), [mpmath.mpf(0)] + poly_mul(n1, d0))
    return [x / 2 for x in b], poly_mul(d0, d1)


def three_path(paths):
    """H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)] from the paths' (num, den) in w = z^3."""
    n = [stretch(path[0], 3) for path in paths]
    d = [stretch(path[1], 3) for path in paths]
    b = []
    for k in range(3):
        i, j = (m for m in range(3) if m != k)
        b = poly_add(b, [mpmath.mpf(0)] * k + poly_mul(poly_mul(n[k], d[i]), d[j]))
    return [x / 3 for x in b], poly_mul(poly_mul(d[0], d[1]), d[2])


def nonlinear_transfer(stop_db, p, d):
    f_pass = p / (2.0 * d)
    order = halfband_order(stop_db + MARGIN_DB, f_pass)
    coefs = halfband_mp(order, f_pass)
    path0 = cascade([allpass1(c) for c in coefs[0::2]])
    path1 = cascade([allpass1(c) for c in coefs[1::2]])
    return two_path(path0, path1), order


def near_linear_transfer(row):
    order, delay, secs = row["order"], row["delay"], [mpmath.mpf(v) for v in row["sections"]]
    sections, i, left = [], 0, order
    while left > 0:
        if left >= 2:
            sections.append(allpass2(secs[i], secs[i + 1]))
            i, left = i + 2, left - 2
        else:
            sections.append(allpass1(secs[i]))
            i, left = i + 1, left - 1
    path0 = ([mpmath.mpf(0)] * delay + [mpmath.mpf(1)], [mpmath.mpf(1)])  # w^-K
    return two_path(path0, cascade(sections))


def thirdband_transfer(row):
    """A third-band's direct form from its row: the coefficients path after path, `split` each."""
    count, split, coefs = row["count"], row["split"], [mpmath.mpf(v) for v in row["coefficients"]]
    assert len(split) == 3 and sum(split) == count == len(coefs), (count, split, len(coefs))
    paths, at = [], 0
    for n in split:
        paths.append(cascade([allpass1(c) for c in coefs[at:at + n]]))
        at += n
    return three_path(paths)


def near_linear_thirdband_transfer(row):
    """A near-linear third-band's direct form from its row: path 0 the delay w^-K, and paths 1 and
    2 each its sections behind its pad, the sections path 1's and then path 2's."""
    delay, orders, pads = row["delay"], row["order"], row["pad"]
    secs = [mpmath.mpf(v) for v in row["sections"]]
    assert len(orders) == len(pads) == 2 and sum(orders) == row["count"] == len(secs), (orders, pads, len(secs))
    paths, i = [([mpmath.mpf(0)] * delay + [mpmath.mpf(1)], [mpmath.mpf(1)])], 0
    for order, pad in zip(orders, pads):
        sections, left = [], order
        while left > 0:
            if left >= 2:
                sections.append(allpass2(secs[i], secs[i + 1]))
                i, left = i + 2, left - 2
            else:
                sections.append(allpass1(secs[i]))
                i, left = i + 1, left - 1
        num, den = cascade(sections)
        paths.append(([mpmath.mpf(0)] * pad + num, den))
    return three_path(paths)


def run_paths(ba, x, down, by):
    """The direct form at the higher rate around down-sampling by `by`, or zero-stuffing."""
    b = np.array([float(v) for v in ba[0]])
    a = np.array([float(v) for v in ba[1]])
    if down:
        return signal.lfilter(b, a, x)[0::by]
    u = np.zeros(by * len(x))
    u[0::by] = x
    return float(by) * signal.lfilter(b, a, u)


def path_delays(ba, f_pass_hi, down, by):
    """The direct form's group delay at DC and at the passband edge, in output frames."""
    b = np.array([float(v) for v in ba[0]])
    a = np.array([float(v) for v in ba[1]])
    _, gd = signal.group_delay((b, a), w=2.0 * np.pi * np.array([0.0, f_pass_hi]))
    return list(gd / float(by)) if down else list(gd)


def stop_edge(order, p, stop_db):
    with mpmath.workdps(DPS):
        a10 = mpmath.mpf(10) ** (mpmath.mpf(stop_db) / 10) - 1
        r10 = mpmath.mpf(10) ** (mpmath.mpf(RIPPLE_DB) / 10) - 1
        op = mpmath.tan(mpmath.pi * p)
        return mpmath.atan(op * mpmath.cosh(mpmath.acosh(mpmath.sqrt(a10 / r10)) / order)) / mpmath.pi


def xorshift_q15(count, seed):
    s = seed & 0xFFFFFFFF
    out = []
    for _ in range(count):
        s ^= (s << 13) & 0xFFFFFFFF
        s ^= s >> 17
        s ^= (s << 5) & 0xFFFFFFFF
        out.append(int(round((s % 65536 - 32768) * 0.9)))
    return out


# ---- The header ----

def layout(words, per):
    """words in `per` columns, each left-aligned at its widest entry."""
    widths = [max(len(w) for w in words[j::per]) for j in range(per)]
    lines = []
    for i in range(0, len(words), per):
        row = words[i:i + per]
        cells = [w.ljust(widths[j] + 1) for j, w in enumerate(row[:-1])] + [row[-1]]
        lines.append("            " + "".join(cells))
    return lines


def columns(words):
    """clang-format's columns: the most that fit its 120, then of the layouts with that many lines
    the fewest columns, each column left-aligned at its widest entry."""
    most = max(c for c in range(1, len(words) + 1) if max(len(l) for l in layout(words, c)) <= COLUMN_LIMIT)
    rows = -(-len(words) // most)
    per = min(c for c in range(1, most + 1) if -(-len(words) // c) == rows)
    return layout(words, per)


def doubles(name, values, doc):
    return ([f"        /// {doc}", f"        constexpr double {name}[{len(values)}] = {{"]
            + columns([f"{float(v):.16e}," for v in values]) + ["        };"])


def integers(name, values, doc):
    return ([f"        /// {doc}", f"        constexpr std::int16_t {name}[{len(values)}] = {{"]
            + columns([f"{v}," for v in values]) + ["        };"])


def render():
    mpmath.mp.dps = DPS
    k_iir = xorshift_q15(N_DOWN, 0x1D2C3B4A)
    k_guard = xorshift_q15(N_GUARD, 0x2E3D4C5B)
    x = np.array(k_iir, dtype=np.float64) / 32768.0
    xg = np.array(k_guard, dtype=np.float64) / 32768.0
    nonlinear = generated("nonlinear_halfband_design", "Divisor")
    near = generated("near_linear_halfband_design", "Divisor")
    fir = generated("guard_band_fir_design", "Order")
    fir_q15 = generated("guard_band_fir_q15_design", "Order")
    out = [
        "/// @file iir_vectors.h",
        "/// @brief The recursive half-bands and the guard band filter by scipy",
        "/// (tests/test_iir_scipy.cpp, CAT-IIR-HALFBAND-006, CAT-GUARD-BAND-005).",
        "//",
        "// Copyright 2026 Timothy Place",
        "//",
        "// Generated by tools/reference/make_iir_vectors.py, never edited by hand: each half-band",
        "// as one direct form through scipy's lfilter around down-sampling or zero-stuffing, the",
        "// guard band's Chebyshev II scipy's own design through sosfilt and its FIR the committed",
        "// row through lfilter, in double (that script says how, and what it is a port of).",
        "",
        "#ifndef CATENAE_TESTS_SUPPORT_IIR_VECTORS_H",
        "#define CATENAE_TESTS_SUPPORT_IIR_VECTORS_H",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace catenae_test {",
        "",
        "    namespace iir_vectors {",
        "",
        "        /// A half-band's case: its stage, scipy's output and its group delay.",
        "        struct halfband_case {",
        "            int           phase;    ///< 0 nonlinear, 1 near-linear",
        "            int           down;     ///< 1 down by 2, 0 up",
        "            std::size_t   profile;  ///< 0 super_economy to 3 transparent",
        "            std::uint32_t divisor;  ///< the design divisor",
        "            const double* expected; ///< scipy's output",
        "            std::size_t   frames;   ///< its frames",
        "            double        gd_dc;    ///< the group delay at DC, output frames",
        "            double        gd_edge;  ///< at the passband edge",
        "        };",
        "",
        "        /// A guard band filter's case.",
        "        struct guard_case {",
        "            int           form;     ///< 0 the Chebyshev II, 1 the FIR, 2 the FIR's Q15 row",
        "            std::size_t   setting;  ///< 0 to 5, as SETTINGS orders them",
        "            const double* expected; ///< scipy's output",
        "            double        gd_dc;    ///< the Chebyshev II's group delay at DC, frames; else 0",
        "            double        gd_edge;  ///< at the passband edge",
        "        };",
        "",
    ]
    out += integers("input", k_iir, f"The half-bands' input in Q15: {N_DOWN} frames, the first {N_UP} going up.")
    out.append("")
    out += integers("guard_input", k_guard, f"The guard band filter's input in Q15: {N_GUARD} frames.")
    cases = []
    for pi, (name, stop_db, pn, pd) in enumerate(PROFILES):
        p = pn / pd
        for d in DIVISORS:
            nl_ba, nl_order = nonlinear_transfer(stop_db, p, d)
            carried = nonlinear[(stop_db, pn, pd, d)]["order"]
            assert nl_order == carried, f"{name} d{d}: order {nl_order}, iir_tables.h's {carried}"
            nr_ba = near_linear_transfer(near[(stop_db, pn, pd, d)])
            for phase, ba in ((0, nl_ba), (1, nr_ba)):
                for down in (1, 0):
                    y = run_paths(ba, x if down else x[:N_UP], down, 2)
                    tag = f"{'nonlinear' if phase == 0 else 'near_linear'}_{'down' if down else 'up'}_{name}_d{d}"
                    gd = path_delays(ba, p / (2.0 * d), down, 2)
                    out.append("")
                    out += doubles(tag, y, f"{'Down' if down else 'Up'} by 2, "
                                           f"{'nonlinear' if phase == 0 else 'near-linear'}, {name}, divisor {d}.")
                    cases.append(f"{{{phase}, {down}, {pi}, {d}, {tag}, {len(y)}, {gd[0]:.16e}, {gd[1]:.16e}}}")
    guards = []
    for si, (name, stop_db, pn, pd, order) in enumerate(SETTINGS):
        p = pn / pd
        edge = stop_edge(order, mpmath.mpf(pn) / pd, stop_db)
        row = fir[(stop_db, pn, pd, order)]
        assert abs(float(edge) - row["stop_edge"]) < 1e-12, (name, float(edge), row["stop_edge"])
        sos = signal.cheby2(order, stop_db, 2.0 * float(edge), btype="low", output="sos")
        secs, _ = cheby2_mp(order, mpmath.mpf(pn) / pd, stop_db)
        f = np.linspace(0.0, 0.5, 4097)
        _, h = signal.sosfreqz(sos, worN=2.0 * np.pi * f)
        worst = max(abs(abs(hs) - float(sections_mag_mp(secs, mpmath.mpf(float(fi))))) for fi, hs in zip(f, h))
        assert worst < 1e-12, f"{name}: scipy's Chebyshev II and DspTap's differ by {worst}"
        y = signal.sosfilt(sos, xg)
        f_gd = np.array([0.0, p])
        gd = sum(signal.group_delay((sec[:3], sec[3:]), w=2.0 * np.pi * f_gd)[1] for sec in sos)
        out.append("")
        out += doubles(f"chebyshev_{si}", y, f"The Chebyshev II of order {order}: {name}.")
        guards.append(f"{{0, {si}, chebyshev_{si}, {gd[0]:.16e}, {gd[1]:.16e}}}")
        out.append("")
        out += doubles(f"fir_{si}", signal.lfilter(np.array(row["taps"]), [1.0], xg),
                       f"The FIR of {len(row['taps'])} taps: {name}.")
        guards.append(f"{{1, {si}, fir_{si}, 0.0, 0.0}}")
        if (stop_db, pn, pd, order) in fir_q15:
            q = fir_q15[(stop_db, pn, pd, order)]
            assert q["stop_edge"] == row["stop_edge"] and q["taps"] == q["taps"][::-1], name
            out.append("")
            out += doubles(f"fir_q15_{si}", signal.lfilter(np.array(q["taps"]), [1.0], xg),
                           f"The FIR's Q15 row of {len(q['taps'])} taps: {name}.")
            guards.append(f"{{2, {si}, fir_q15_{si}, 0.0, 0.0}}")
    out += ["", f"        /// The {len(cases)} half-band cases.", f"        constexpr halfband_case halfbands[{len(cases)}] = {{"]
    out += [f"            {c}," for c in cases]
    out += ["        };", "", f"        /// The {len(guards)} guard band cases.",
            f"        constexpr guard_case guards[{len(guards)}] = {{"]
    out += [f"            {g}," for g in guards]
    out += ["        };", "", "    } // namespace iir_vectors", "", "} // namespace catenae_test", "",
            "#endif // CATENAE_TESTS_SUPPORT_IIR_VECTORS_H"]
    return "\n".join(out) + "\n"


def render_thirdband():
    mpmath.mp.dps = DPS
    k_iir = xorshift_q15(N_DOWN, 0x1D2C3B4A)
    x = np.array(k_iir, dtype=np.float64) / 32768.0
    rows = generated("nonlinear_thirdband_design", "Divisor")
    near = generated("near_linear_thirdband_design", "Divisor")
    out = [
        "/// @file iir_thirdband_vectors.h",
        "/// @brief The recursive third-bands by scipy (tests/test_iir_thirdband_scipy.cpp,",
        "/// CAT-IIR-THIRDBAND-005).",
        "//",
        "// Copyright 2026 Timothy Place",
        "//",
        "// Generated by tools/reference/make_iir_vectors.py, never edited by hand: each third-band",
        "// as one direct form through scipy's lfilter around down-sampling or zero-stuffing, in",
        "// double (that script says how).",
        "",
        "#ifndef CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_VECTORS_H",
        "#define CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_VECTORS_H",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace catenae_test {",
        "",
        "    namespace iir_thirdband_vectors {",
        "",
        "        /// A third-band's case: its stage, scipy's output and its group delay.",
        "        struct thirdband_case {",
        "            int           phase;    ///< 0 nonlinear, 1 near-linear",
        "            int           down;     ///< 1 down by 3, 0 up",
        "            std::size_t   profile;  ///< 0 super_economy to 3 transparent",
        "            std::uint32_t divisor;  ///< the design divisor",
        "            const double* expected; ///< scipy's output",
        "            std::size_t   frames;   ///< its frames",
        "            double        gd_dc;    ///< the group delay at DC, output frames",
        "            double        gd_edge;  ///< at the passband edge",
        "        };",
        "",
    ]
    out += integers("input", k_iir, f"The third-bands' input in Q15: {N_DOWN} frames, the first {N_UP3} going up.")
    cases = []
    for pi, (name, stop_db, pn, pd) in enumerate(PROFILES):
        for d in DIVISORS:
            row = rows[(stop_db, pn, pd, d)]
            f_pass = pn / (3.0 * pd * d)
            assert abs(row["f_pass"] - f_pass) < 1e-15, f"{name} d{d}: {row['f_pass']}, the key's {f_pass}"
            ba = thirdband_transfer(row)
            for down in (1, 0):
                y = run_paths(ba, x if down else x[:N_UP3], down, 3)
                tag = f"nonlinear_{'down' if down else 'up'}_{name}_d{d}"
                gd = path_delays(ba, f_pass, down, 3)
                out.append("")
                out += doubles(tag, y, f"{'Down' if down else 'Up'} by 3, nonlinear, {name}, divisor {d}.")
                cases.append(f"{{0, {down}, {pi}, {d}, {tag}, {len(y)}, {gd[0]:.16e}, {gd[1]:.16e}}}")
    for pi, (name, stop_db, pn, pd) in enumerate(PROFILES):
        for d in DIVISORS:
            row = near[(stop_db, pn, pd, d)]
            f_pass = pn / (3.0 * pd * d)
            assert abs(row["f_pass"] - f_pass) < 1e-15, f"{name} d{d}: {row['f_pass']}, the key's {f_pass}"
            ba = near_linear_thirdband_transfer(row)
            for down in (1, 0):
                y = run_paths(ba, x if down else x[:N_UP3], down, 3)
                tag = f"near_linear_{'down' if down else 'up'}_{name}_d{d}"
                gd = path_delays(ba, f_pass, down, 3)
                out.append("")
                out += doubles(tag, y, f"{'Down' if down else 'Up'} by 3, near-linear, {name}, divisor {d}.")
                cases.append(f"{{1, {down}, {pi}, {d}, {tag}, {len(y)}, {gd[0]:.16e}, {gd[1]:.16e}}}")
    out += ["", f"        /// The {len(cases)} third-band cases.",
            f"        constexpr thirdband_case thirdbands[{len(cases)}] = {{"]
    out += [f"            {c}," for c in cases]
    out += ["        };", "", "    } // namespace iir_thirdband_vectors", "", "} // namespace catenae_test", "",
            "#endif // CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_VECTORS_H"]
    return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail if a header is not this output")
    args = parser.parse_args()
    status = 0
    for path, text in ((OUT, render()), (OUT_THIRDBAND, render_thirdband())):
        if not args.check:
            path.write_text(text)
        elif not path.is_file() or path.read_text() != text:
            print(f"{path.relative_to(ROOT)} is not make_iir_vectors.py's output", file=sys.stderr)
            status = 1
        else:
            print(f"{path.relative_to(ROOT)} is make_iir_vectors.py's output")
    return status


if __name__ == "__main__":
    sys.exit(main())
