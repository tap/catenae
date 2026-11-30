#!/usr/bin/env python3
# Copyright 2026 Timothy Place and the catenae contributors
"""Writes tests/support/rational_vectors.h: the reference independent of both libraries that
C7 checks rational's stages against (PLAN.md section 10, C7; CAT-RESAMPLE-006).

A port of SampleRateTap's scipy leg (rational/tools/reference/make_reference_vectors.py at
4496888, NOTICE.md), the single stages of its M3 battery: for each of the sixteen ratios at
economy and the pair by 2 at transparent, every one at design divisor 1, and its eight chains at
economy, each stage at its design divisor, the expected output is
scipy.signal.upfirdn(h, x, up=L, down=M) in float64 over the stage's rows, cast to float32. The
design is written here from the published math, not read from either library: the Kaiser-windowed
sinc of cutoff pi / B, its beta for A + 4 dB (Kaiser's formula), the centre exactly 1, every B-th
tap from it exactly 0, every branch at DC gain 1; then the stage's gain rule: going up the
design, a decimator's h / M, a mixed ratio going down each of its L phases at unity. The pins are
profile.h's; that m is SampleRateTap's is what the fingerprints check, not this.

The input is SampleRateTap's: 480 mono frames of xorshift32 from 0x7A3D9E15, each
(s mod 65536 - 32768) / 65536 as float32 times 0.9. A stage from rest is zero-primed and causal,
so its output is upfirdn's from sample 0, transient included, up to the streaming prefix: the
outputs whose newest input has arrived.

    python3 tools/reference/make_rational_vectors.py            # writes the header
    python3 tools/reference/make_rational_vectors.py --check    # fails if it is not this output

with numpy and scipy at notebooks/requirements.txt's pins.
"""
import argparse
import pathlib
import sys

import numpy as np
from scipy import signal

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "tests" / "support" / "rational_vectors.h"

# Every design takes Kaiser's beta for A + 4 dB (SampleRateTap's k_design_beta_offset_db).
BETA_OFFSET_DB = 4.0
ATTEN = {"economy": 70.0, "transparent": 120.0}
# profile.h's pins at design divisor 1 (detail/rational_pins.h): m by band.
PINS = {"economy": 10, "transparent": 25}

CASES = [  # name, L, M, profile
    ("up2", 2, 1, "economy"), ("down2", 1, 2, "economy"),
    ("up3", 3, 1, "economy"), ("down3", 1, 3, "economy"),
    ("up4", 4, 1, "economy"), ("down4", 1, 4, "economy"),
    ("up6", 6, 1, "economy"), ("down6", 1, 6, "economy"),
    ("up8", 8, 1, "economy"), ("down8", 1, 8, "economy"),
    ("ratio3over2", 3, 2, "economy"), ("ratio2over3", 2, 3, "economy"),
    ("ratio4over3", 4, 3, "economy"), ("ratio3over4", 3, 4, "economy"),
    ("ratio8over3", 8, 3, "economy"), ("ratio3over8", 3, 8, "economy"),
    ("up2_transparent", 2, 1, "transparent"), ("down2_transparent", 1, 2, "transparent"),
]

# economy's pins at the design divisors the chains run (detail/rational_pins.h): m by band.
ECONOMY_AT = {1: {2: 10, 3: 10, 4: 10, 6: 10, 8: 10}, 2: {2: 5, 3: 4, 4: 4, 6: 5, 8: 5},
              3: {2: 4, 3: 4, 4: 4, 6: 5, 8: 5}, 12: {2: 4, 3: 3, 4: 3, 6: 3, 8: 3}}

# SampleRateTap's chain legs: the stages' upfirdn in sequence at economy, each stage at its design
# divisor and its output cut to its streaming prefix before the next, which is what a chain feeds
# forward, so the leg is independent of the chain's bookkeeping. The up chains run on the first 96
# input frames.
CHAINS = [  # name, input frames, [(L, M, design divisor), ...]
    ("up2_up2", 96, [(2, 1, 1), (2, 1, 2)]),
    ("down3_down2", 480, [(1, 3, 2), (1, 2, 1)]),
    ("ratio3over4_down2", 480, [(3, 4, 2), (1, 2, 1)]),
    ("up2_ratio4over3", 96, [(2, 1, 1), (4, 3, 2)]),
    ("up3_up4_up4", 96, [(3, 1, 1), (4, 1, 3), (4, 1, 12)]),
    ("down4_down4_down3", 480, [(1, 4, 12), (1, 4, 3), (1, 3, 1)]),
    ("down4_down2", 480, [(1, 4, 2), (1, 2, 1)]),
    ("up2_up4", 96, [(2, 1, 1), (4, 1, 2)]),
]

N_IN = 480  # every M of the vocabulary divides it: whole superblocks
PER_LINE = 6


def kaiser_beta(atten_db):
    if atten_db > 50.0:
        return 0.1102 * (atten_db - 8.7)
    if atten_db > 21.0:
        return 0.5842 * (atten_db - 21.0) ** 0.4 + 0.07886 * (atten_db - 21.0)
    return 0.0


def design_nyquist(band, m, beta):
    n = 2 * m * band - 1
    c = (n - 1) // 2
    i = np.arange(n)
    u = (i - c) / c
    w = np.i0(beta * np.sqrt(np.maximum(0.0, 1.0 - u * u))) / np.i0(beta)
    h = np.sinc((i - c) / band) / band * w
    h[c] = 1.0
    h[(i != c) & ((i - c) % band == 0)] = 0.0
    for j in range(band):
        if j == c % band:
            continue
        sel = (i % band) == j
        h[sel] /= h[sel].sum()
    return h


def stage_rows(L, M, m, beta):
    h = design_nyquist(max(L, M), m, beta)
    if L == 1:
        return h / M
    if M > L:
        for p in range(L):
            h[p::L] /= h[p::L].sum()
    return h


def xorshift_f32(count, seed):
    s = seed
    out = np.empty(count, np.float32)
    for i in range(count):
        s ^= (s << 13) & 0xFFFFFFFF
        s ^= s >> 17
        s ^= (s << 5) & 0xFFFFFFFF
        out[i] = np.float32((s % 65536 - 32768) / 65536.0) * np.float32(0.9)
    return out


def streaming(n_in, L, M):
    n = 0
    while (n * M) // L < n_in:
        n += 1
    return n


def array(name, values, doc):
    lines = [f"        /// {doc}", f"        constexpr float {name}[{len(values)}] = {{"]
    # clang-format's columns: the fewest lines, then the fewest columns that make them, each column
    # left-aligned at its widest entry.
    words = [f"{float(v):.8e}f," for v in values]
    rows = -(-len(words) // PER_LINE)
    per = min(c for c in range(1, PER_LINE + 1) if -(-len(words) // c) == rows)
    widths = [max(len(w) for w in words[j::per]) for j in range(per)]
    for i in range(0, len(words), per):
        row = words[i:i + per]
        cells = [w.ljust(widths[j] + 1) for j, w in enumerate(row[:-1])] + [row[-1]]
        lines.append("            " + "".join(cells))
    lines.append("        };")
    return lines


def render():
    x = xorshift_f32(N_IN, 0x7A3D9E15)
    out = [
        "/// @file rational_vectors.h",
        "/// @brief rational's single stages by scipy (tests/test_rational_scipy.cpp, CAT-RESAMPLE-006).",
        "// Copyright 2026 Timothy Place and the catenae contributors",
        "//",
        "// Generated by tools/reference/make_rational_vectors.py, never edited by hand: scipy's",
        "// upfirdn in float64 over each stage's rows, designed in numpy from the published math, cast",
        "// to float32 (that script says how, and what it is a port of).",
        "#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_VECTORS_H",
        "#define CATENAE_TESTS_SUPPORT_RATIONAL_VECTORS_H",
        "",
        "namespace catenae_test {",
        "    namespace rational_vectors {",
        "",
    ]
    out += array("input", x, f"The input: {N_IN} mono frames of xorshift32 noise at 0.9 of full scale.")
    for name, L, M, prof in CASES:
        h = stage_rows(L, M, PINS[prof], kaiser_beta(ATTEN[prof] + BETA_OFFSET_DB))
        y = signal.upfirdn(h, x.astype(np.float64), up=L, down=M)[: streaming(N_IN, L, M)]
        out.append("")
        out += array(name, y.astype(np.float32), f"{L}/{M} at {prof}, design divisor 1.")
    for name, n_in, stages in CHAINS:
        y = x[:n_in].astype(np.float64)
        for L, M, d in stages:
            h = stage_rows(L, M, ECONOMY_AT[d][max(L, M)], kaiser_beta(ATTEN["economy"] + BETA_OFFSET_DB))
            y = signal.upfirdn(h, y, up=L, down=M)[: streaming(len(y), L, M)]
        out.append("")
        out += array(f"chain_{name}", y.astype(np.float32),
                     f"{name} at economy over the first {n_in} input frames.")
    out += [
        "",
        "    } // namespace rational_vectors",
        "} // namespace catenae_test",
        "",
        "#endif // CATENAE_TESTS_SUPPORT_RATIONAL_VECTORS_H",
    ]
    return "\n".join(out) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true", help="fail if the header is not this output")
    args = parser.parse_args()
    text = render()
    if args.check:
        if OUT.read_text() != text:
            print(f"{OUT.relative_to(ROOT)} is not make_rational_vectors.py's output", file=sys.stderr)
            return 1
        print(f"{OUT.relative_to(ROOT)} is make_rational_vectors.py's output")
        return 0
    OUT.write_text(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
