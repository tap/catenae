#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway evidence for P1 (docs/design/svf.md section 15): section 10's q15 column with its two
states in an int32, at H = 4 to 8 bits above full scale, against the 64-bit kernel that is built.

The model is model.py's `Fixed` with the word 2^31 in place of 2^63; what it measures is what model.py
measured for the 64-bit kernel, by model.py's own code, so the two columns compare like for like:

  python3 q15_32.py accepted          the accepted set's tables of 10.5, each limit at 180/256 and 64/256 of 2^H
  python3 q15_32.py residue           10.6's residue bound over its 114 designs, by stall_numbers()
  python3 q15_32.py error             10.3's error: tones through its seven designs, against the double model
  python3 q15_32.py check FILE        the C++ kernel (sketch_battery vectors FILE) against this one, bit for bit
"""

import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import model  # noqa: E402  (docs/sketches/svf/model.py)
from model import F64, ROUNDED, Fixed, design, peak_db, rnd, rows_of, run, stall_numbers, stored, sums_grid  # noqa: E402

HEADROOMS = (4, 5, 6, 7, 8)


class Fixed32(Fixed):
    """The 64-bit kernel's structure in an int32 state: H bits above q15's full scale, 16 - H below its
    last bit; the state's limit 180 2^23 and the joint's 2^29 in the word, the same fractions of it
    as 180 and 64 of 256 full scales are of the 64-bit word. `widest` is the largest magnitude any
    of the int64 sums reached, which must stay below 2^63."""

    STATE_WORD = 180 << 23
    JOINT_WORD = 1 << 29

    def __init__(self, above):
        super().__init__(16, 15, above)
        self.frac = 31 - above
        self.up = self.frac - 15
        self.full = 1 << (31 - above)
        self.word = 1 << 31
        self.widest = 0
        self.clamped = 0

    def frame(self, w, ic, v0):
        gq, kq, m0, m1, m2, a1, a2 = w
        v3 = v0 - ic[1]
        s1 = a1 * ic[0] + a2 * v3
        v1 = rnd(s1, 30)
        p = gq * v1
        self.overflowed |= abs(v3) >= self.word or abs(v1) >= self.word
        v2 = self.sat(ic[1] + rnd(p, 26), self.word - 1)
        self.clamped += abs(2 * v1 - ic[0]) > self.STATE_WORD or abs(2 * v2 - ic[1]) > self.STATE_WORD
        ic[0] = self.sat(2 * v1 - ic[0], self.STATE_WORD)
        ic[1] = self.sat(2 * v2 - ic[1], self.STATE_WORD)
        self.widest = max(self.widest, abs(s1), abs(p), abs(m0 * v0) + abs(m1 * v1) + abs(m2 * v2))
        return m0 * v0 + m1 * v1 + m2 * v2

    def run_words(self, ws, x, ic=None):
        ic = ic if ic is not None else [[0, 0] for _ in ws]
        y = []
        for s in x:
            v0 = int(s) << self.up
            for i, w in enumerate(ws):
                acc = self.frame(w, ic[i], v0)
                if i < len(ws) - 1:
                    v0 = self.sat(rnd(acc, 26), self.JOINT_WORD)
            y.append(max(-32768, min(32767, rnd(acc, 26 + self.up))))
        return y

    def run(self, rows, x, ic=None, trace=None):
        return self.run_words([self.words(r) for r in rows], x, ic)


def full_words(row):
    """A row of five integer words with its a1 and a2, as the library derives them."""
    gq, kq, m0, m1, m2 = row
    a1, _ = Fixed.reciprocal(gq, kq)
    return gq, kq, m0, m1, m2, a1, rnd(gq * a1, 26)


def limits(above):
    """A state's limit and a joint's, in full scales, at H bits of headroom."""
    return 180.0 * 2.0 ** above / 256.0, 64.0 * 2.0 ** above / 256.0


def accepted():
    scale = 1.0 + 2.0 ** -10
    qs = (0.5, 0.7071, 1.0, 2.0, 4.0, 6.0, 8.0, 10.0, 15.0, 20.0, 25.0, 30.0, 40.0, 50.0, 60.0, 70.0, 80.0, 90.0, 100.0)
    fs = (0.01, 0.1, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.48, 0.49)
    print("== accepted: make()'s count (10.5) with the limits at 180/256 and 64/256 of 2^H full scales")
    print("   H  state  joint")
    for h in HEADROOMS:
        s, j = limits(h)
        print(f"   {h}  {s:6.2f}  {j:5.1f}")
    grid = [design("lowpass", f, 1, q) for f in fs for q in qs]
    state, _ = sums_grid(grid)
    state = state.reshape(len(fs), len(qs)) * scale
    print(f"  one section, any response but a bell or a shelf: the largest Q of {len(qs)} from 0.5 to 100 accepted, by corner (0: none)")
    print("   H  " + "".join(f"{f:>7g}" for f in fs))
    for h in HEADROOMS:
        s, _ = limits(h)
        print(f"   {h}  " + "".join(f"{max([q for q, v in zip(qs, row) if v <= s], default=0):>7g}" for row in state))
    print("  +24 dB, the largest Q accepted at 0.01, 0.1, 0.25 and 0.4 (0: none)")
    shelf_fs = (0.01, 0.1, 0.25, 0.4)
    shelf = {}
    for response in ("bell", "low_shelf", "high_shelf"):
        grid = [design(response, f, 1, q, gain_db=24.0) for f in shelf_fs for q in qs if response != "bell" or q <= 25.0]
        count = len(qs) if response != "bell" else len([q for q in qs if q <= 25.0])
        st, _ = sums_grid(grid)
        shelf[response] = (st.reshape(len(shelf_fs), count) * scale, qs[:count])
    for h in HEADROOMS:
        s, _ = limits(h)
        cells = []
        for response in ("bell", "low_shelf", "high_shelf"):
            st, q_list = shelf[response]
            cells.append(f"{response} " + " ".join(f"{max([q for q, v in zip(q_list, row) if v <= s], default=0):g}" for row in st))
        print(f"   H {h}: " + ";  ".join(cells))
    res = (0.0, 0.5, 0.7, 0.8, 0.85, 0.9, 0.92, 0.94, 0.95, 0.96, 0.97, 0.98, 1.0)
    print(f"  two and four sections: the largest resonance of {len(res)} from 0 to 1 accepted at 0.01, 0.1, 0.25 and 0.4 (-1: none)")
    sums = {}
    for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
        for sections in (2, 4):
            grid = [design(response, f, sections, resonance=r) for f in shelf_fs for r in res]
            st, jt = sums_grid(grid)
            sums[response, sections] = (st.reshape(len(shelf_fs), len(res)) * scale, jt.reshape(len(shelf_fs), len(res)) * scale)
    for h in HEADROOMS:
        s, j = limits(h)
        print(f"   H {h}")
        for response in ("lowpass", "highpass", "bandpass", "notch", "allpass", "peak"):
            cells = []
            for sections in (2, 4):
                st, jt = sums[response, sections]
                ok = (st <= s) & (jt <= j)
                cells.append(" ".join(f"{max([r for r, good in zip(res, row) if good], default=-1):g}" for row in ok))
            print(f"     {response:9s} two: {cells[0]:24s} four: {cells[1]}")


def residue():
    print("== residue: 10.6's bound on the output at rest, by stall_numbers() with the roundings' adds, over its 114 designs")
    designs = [(resp, f, 1, q, 0.0, 0.0) for resp in ("lowpass", "highpass", "bandpass", "peak")
               for f in (1e-4, 1e-3, 0.01, 0.1, 0.4) for q in (0.5, 0.7071, 5.0, 30.0, 100.0)] + \
              [(resp, f, 4, 1.0, r, 0.0) for resp in ("lowpass", "allpass") for f in (1e-4, 0.01, 0.3) for r in (0.0, 0.9)] + \
              [("low_shelf", f, 1, 0.7071, 0.0, 24.0) for f in (1e-4, 0.01)]
    bounds = []
    for response, f, sections, q, r, db in designs:
        rows = rows_of(response, f, sections, q, resonance=r, gain_db=db)
        _, _, out = stall_numbers(Fixed(16, 15).model(rows), F64, ROUNDED)
        bounds.append((response, f, sections, q, out))
    print("  the bound is in a state's last bit; a residue is 0 where it is under half the sample's last bit, 2^(15 - H)")
    for above, name in [(h, f"H {h}, {16 - h} bits below") for h in HEADROOMS] + [(-24, "64-bit, 40 bits below")]:
        up = 16 - above if above > 0 else 40
        zero = sum(b[4] < 2.0 ** (up - 1) for b in bounds)
        by_corner = []
        for f in (1e-4, 1e-3, 0.01, 0.1, 0.4):
            here = [b[4] / 2.0 ** up for b in bounds if b[1] == f]
            by_corner.append(f"{f:g}: {sum(v < 0.5 for v in here)}/{len(here)}, at most {max(here):.3g}")
        print(f"  {name}: 0 in {zero} of {len(bounds)}; by corner (0 of all, the largest bound in the sample's last bit): " + "; ".join(by_corner))


def error():
    print("== error: 10.3's seven tones, against the double model of the words and against the ideal design, dBFS rms")
    f0 = 1e-4
    cases = [("lowpass", f0, 0.7071, 0.37 * f0), ("lowpass", f0, 50.0, f0), ("bandpass", f0, 50.0, f0), ("lowpass", 0.01, 8.0, 0.01),
             ("highpass", 0.1, 0.7071, 0.4), ("lowpass", 0.4, 0.7071, 0.31830988), ("high_shelf", 0.01, 0.7071, 0.0237)]
    kernels = [(f"H {h}", Fixed32(h)) for h in HEADROOMS] + [("64-bit", Fixed(16, 15))]
    for name, fx in kernels:
        full = 1 << 15
        floor_words, floor_ideal, cells = [], [], []
        for response, f, q, tone in cases:
            rows = rows_of(response, f, 1, q, gain_db=(12.0 if response == "high_shelf" else 0.0))
            n = int(min(max(60.0 * q / f, 4000.0), 120000.0))
            level = 0.5 / max(1.0, 10.0 ** (peak_db(stored(rows)) / 20.0))
            x = [int(round(level * full * math.sin(2.0 * math.pi * tone * i))) for i in range(n)]
            y = np.array(fx.run(rows, x), dtype=np.float64)[n // 2:] / full
            xr = np.array(x, dtype=np.float64) / full
            e_words = 20 * math.log10(float(np.sqrt(np.mean((y - run(fx.model(rows), xr)[n // 2:]) ** 2))) + 1e-300)
            e_ideal = 20 * math.log10(float(np.sqrt(np.mean((y - run(stored(rows), xr)[n // 2:]) ** 2))) + 1e-300)
            floor_words.append(e_words)
            floor_ideal.append(e_ideal)
            cells.append(f"{response} {f:g} Q {q:g}: {e_words:.1f}")
        print(f"  {name}: against its words {max(floor_words):.1f} to {min(floor_words):.1f}; against the ideal design "
              f"{max(floor_ideal):.1f} to {min(floor_ideal):.1f}")
        print("     " + "; ".join(cells))
    print(f"  rounding to 16 bits alone is {20 * math.log10(2.0 ** -15 / math.sqrt(12.0)):.1f}")


def check(path):
    with open(path) as f:
        cases = json.load(f)
    worst, runs = 0, 0
    widest, clamped, saturated_runs = 0, 0, 0
    for case in cases:
        fx = Fixed32(case["H"])
        y = fx.run_words([full_words(r) for r in case["rows"]], case["x"])
        worst = max(worst, sum(a != b for a, b in zip(y, case["y"])))
        widest = max(widest, fx.widest)
        clamped += fx.clamped
        saturated_runs += fx.clamped > 0
        runs += 1
        if fx.overflowed:
            print(f"  a node left the word: H {case['H']}, rows {case['rows']}")
    print(f"== check: {runs} runs of {len(cases[0]['x'])} frames (noise, a square, zero), the C++ kernel against this one: "
          f"{worst} frames differ in the worst run; {saturated_runs} runs saturated a state, on {clamped} frames in all; "
          f"the widest int64 sum {widest / 2.0 ** 63:.4f} of 2^63")


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what == "check":
        check(sys.argv[2])
    else:
        for name, fn in (("accepted", accepted), ("residue", residue), ("error", error)):
            if what in (name, "all"):
                fn()
