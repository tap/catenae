#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 1: the family of crossover orders 1 to 16.

    model/run.sh q1_family

Odd orders are a Butterworth pair, even orders Linkwitz-Riley (Linkwitz 1976: a Butterworth of half
the order, twice). Everything here is the sections' own responses in double, at 48 kHz unless a
line says otherwise; scipy's Butterworth designs are the witness in section A.
"""

import math

import numpy as np
from scipy import signal

import common as c

RATE = c.RATE
GRID = c.log_grid(1.0 / RATE, 0.4999, 20000)


def sections_text(sections):
    if not sections:
        return "none"
    return " ".join("1p" if sec[0] == "op" else f"{sec[1]:.4f}" for sec in sections)


def counts_text(pair):
    return f"{pair[0]} + {pair[1]}"


def witness(order, fc):
    """The largest distance between this model's low and high sides and scipy's, over the grid."""
    fam = c.family(order)
    low, high = c.split_response(fam, c.s_of(GRID, fc))
    half = order if order % 2 else order // 2
    power = 1 if order % 2 else 2
    worst = 0.0
    for kind, mine in (("lowpass", low), ("highpass", high * fam["sign"])):
        sos = signal.butter(half, 2.0 * fc, kind, output="sos")
        _, h = signal.sosfreqz(sos, worN=2.0 * c.PI * GRID)
        worst = max(worst, float(np.max(np.abs(h ** power - mine))))
    return worst


def section_a():
    print("A. The family. A split is the low side's sections twice less the first, which one section gives both")
    print("   sides of. Counts are second-order sections + one-poles. 'sign' multiplies the high side.")
    print("   'sum' is the worst |low + sign * high| from 0 dB over 20,000 frequencies, 1 Hz to Nyquist, at a 1 kHz")
    print("   crossover; 'scipy' the largest distance of either side from scipy.signal.butter's, same grid.")
    print()
    rows = []
    for order in range(1, 17):
        fam = c.family(order)
        low, high = c.split_response(fam, c.s_of(GRID, 1000.0 / RATE))
        total = low + high
        both = c.count(fam["path"])
        rows.append([order, "Butterworth" if order % 2 else f"LR (B{order // 2} twice)", f"{fam['sign']:+d}",
                     sections_text(fam["path"]), counts_text(both), counts_text(c.split_count(fam)),
                     f"{np.max(np.abs(c.db(total))):.1e}", f"{witness(order, 1000.0 / RATE):.1e}"])
    print(c.table(rows, ["order", "kind", "sign", "a side's sections: Q, or 1p", "a side", "a split", "sum, dB", "scipy"]))
    print()


def section_b():
    print("B. The sum, which is the all-pass that compensates a branch for the crossover, and its group delay.")
    print("   'other sign' is the all-pass an odd order sums to with its high side inverted: both signs are")
    print("   all-pass at an odd order, and only one at an even order (the other sign's null is in section D).")
    print("   Group delay is the peak over frequency, in ms at 48 kHz, for a 100 Hz and a 1 kHz crossover,")
    print("   and the delay at DC; 'frames' the 100 Hz peak in frames.")
    print()
    rows = []
    for order in range(1, 17):
        fam = c.family(order)
        other = sections_text(c.family(order, -1)["allpass"]) if order % 2 else "-"
        cells = [order, sections_text(fam["allpass"]), counts_text(c.count(fam["allpass"])), other]
        for hertz in (100.0, 1000.0):
            tau = c.group_delay_frames(fam, GRID, hertz / RATE)
            cells += [f"{1000.0 * np.max(tau) / RATE:.3f}", f"{1000.0 * tau[0] / RATE:.3f}"]
        cells.append(f"{np.max(c.group_delay_frames(fam, GRID, 100.0 / RATE)):.1f}")
        if order % 2:
            tau = c.group_delay_frames(c.family(order, -1), GRID, 100.0 / RATE)
            cells.append(f"{1000.0 * np.max(tau) / RATE:.3f}")
        else:
            cells.append("-")
        rows.append(cells)
    print(c.table(rows, ["order", "all-pass sections: Q, or 1p", "count", "other sign",
                         "100 Hz peak", "at DC", "1 kHz peak", "at DC", "frames", "other sign's 100 Hz peak"]))
    print()
    print("   The closed form against scipy.signal.group_delay of the same all-pass's sections as digital filters,")
    print("   LR4 and LR8 at 100 Hz, the largest difference in frames over 200 frequencies from 20 Hz to 2 kHz:")
    for order in (4, 8):
        fam = c.family(order)
        fc = 100.0 / RATE
        f = c.log_grid(20.0 / RATE, 2000.0 / RATE, 200)
        g = math.tan(c.PI * fc)
        gd = np.zeros_like(f)
        for sec in fam["allpass"]:
            # s = (z - 1) / (g (z + 1)) into (s^2 - k s + 1) / (s^2 + k s + 1)
            k = 1.0 / sec[1]
            num = np.array([1.0 - k * g + g * g, 2.0 * (g * g - 1.0), 1.0 + k * g + g * g])
            gd += signal.group_delay((num, num[::-1]), w=2.0 * c.PI * f)[1]
        print(f"     LR{order}: {np.max(np.abs(gd - c.group_delay_frames(fam, f, fc))):.2e}")
    print()
    print("   The peak at other rates, LR4 and LR8, ms (the crossover in Hz the same):")
    rows = []
    for rate in (44100.0, 48000.0, 96000.0):
        grid = c.log_grid(1.0 / rate, 0.4999, 20000)
        cells = [f"{rate:.0f}"]
        for order in (4, 8):
            for hertz in (100.0, 1000.0):
                tau = c.group_delay_frames(c.family(order), grid, hertz / rate)
                cells.append(f"{1000.0 * np.max(tau) / rate:.4f}")
        rows.append(cells)
    print(c.table(rows, ["rate", "LR4 100 Hz", "LR4 1 kHz", "LR8 100 Hz", "LR8 1 kHz"]))
    print()


def section_c():
    print("C. Which orders need a one-pole, and what stands in for one.")
    need_split = [n for n in range(1, 17) if c.split_count(c.family(n))[1]]
    need_pass = [n for n in range(1, 17) if c.count(c.family(n)["allpass"])[1]]
    neither = [n for n in range(1, 17) if n not in need_split and n not in need_pass]
    print(f"   a one-pole in the split:                       {need_split}")
    print(f"   a one-pole in the compensating all-pass only:  {need_pass}")
    print(f"   second-order sections alone:                   {neither}")
    print("   (Orders 2, 6, 10 and 14 split with second-order sections alone: the half order's real pole comes")
    print("    twice, and (s + 1)^2 is one section of Q 1/2. Their all-pass keeps one real pole.)")
    s = c.s_of(GRID, 1000.0 / RATE)
    d = s * s + 2.0 * s + 1.0
    low, band, high = 1.0 / d, s / d, s * s / d
    print("   One section of Q 1/2 as a one-pole, the largest distance over the grid:")
    print(f"     low + band  against 1 / (1 + s):        {np.max(np.abs(low + band - 1.0 / (1.0 + s))):.1e}")
    print(f"     band + high against s / (1 + s):        {np.max(np.abs(band + high - s / (1.0 + s))):.1e}")
    print(f"     low - high  against (1 - s) / (1 + s):  {np.max(np.abs(low - high - (1.0 - s) / (1.0 + s))):.1e}")
    print("   The same as recurrences in float32, a tone a lane, 60 tones from 20 Hz to 20 kHz, corner 1 kHz:")
    for dtype in (c.F64, c.F32):
        nu = c.log_grid(20.0 / RATE, 20000.0 / RATE, 60)
        g = c.g_of(1000.0 / RATE, dtype)
        sv = c.Svf(g, dtype(2.0), nu.size, dtype)
        op = c.OnePole(g, nu.size, dtype)

        def step(x):
            v1, v2 = sv.step(x)
            high_sv = (x + sv.mk * v1) - v2
            return [v2 - high_sv, op.allpass(x)]

        gain, _ = c.tones(step, nu, 0.9, 6000, 6000, 2, dtype)
        want = (1.0 - c.s_of(nu, 1000.0 / RATE)) / (1.0 + c.s_of(nu, 1000.0 / RATE))
        print(f"     {np.dtype(dtype).name}: low - high of the section within {np.max(np.abs(gain[0] - want)):.1e} of the first-order"
              f" all-pass; the one-pole's own within {np.max(np.abs(gain[1] - want)):.1e}")
    print()


def section_d():
    print("D. Unequal band gains: the low side at 0 dB, the high side at +12 dB (and the other way round).")
    print("   'outside' is how far the sum's magnitude leaves the range of the two gains, dB, worst over the grid;")
    print("   'at fc' its magnitude at the crossover, dB; 'phase' the largest turn of the sum's phase from the")
    print("   equal-gains sum's, degrees. A first-order shelf of 12 dB turns asin((r - 1) / (r + 1)) =")
    r = 10.0 ** (12.0 / 20.0)
    print(f"   {math.degrees(math.asin((r - 1.0) / (r + 1.0))):.3f} degrees. 'wrong sign' is low - sign * high: all-pass too, or a null (its size at fc).")
    print()
    rows = []
    s = c.s_of(GRID, 1000.0 / RATE)
    at = c.s_of(np.array([1000.0 / RATE]), 1000.0 / RATE)
    for order in range(1, 17):
        fam = c.family(order)
        low, high = c.split_response(fam, s)
        low0, high0 = c.split_response(fam, at)
        cells = [order]
        for gl, gh in ((1.0, r), (r, 1.0)):
            total = gl * low + gh * high
            level = c.db(total)
            outside = max(float(np.max(level)) - 12.0, -float(np.min(level)), 0.0)
            turn = np.degrees(np.angle(total / (low + high)))
            cells += [f"{outside:.1e}", f"{c.db(gl * low0 + gh * high0)[0]:.3f}", f"{np.max(np.abs(turn)):.3f}"]
        wrong = c.db(low - high)
        cells.append("all-pass" if np.max(np.abs(wrong)) < 1e-9 else f"a null at fc ({abs((low0 - high0)[0]):.0e})")
        rows.append(cells)
    print(c.table(rows, ["order", "high +12: outside", "at fc", "phase", "low +12: outside", "at fc", "phase", "wrong sign"]))
    print()
    print("   At an even order the two sides are in phase everywhere, so the sum is gl |low| + gh |high| and its")
    print("   phase is the all-pass's whatever the gains. At an odd order they are a quarter turn apart, so the")
    print("   sum's power is gl^2 |low|^2 + gh^2 |high|^2. The largest departure from each rule, over the grid:")
    worst_even = worst_odd = 0.0
    for order in range(1, 17):
        low, high = c.split_response(c.family(order), s)
        total = low + r * high
        if order % 2:
            worst_odd = max(worst_odd, float(np.max(np.abs(np.abs(total) ** 2 - (np.abs(low) ** 2 + r * r * np.abs(high) ** 2)))))
        else:
            worst_even = max(worst_even, float(np.max(np.abs(np.abs(total) - (np.abs(low) + r * np.abs(high))))))
    print(f"     even orders, |sum| - (|low| + r |high|):            {worst_even:.1e}")
    print(f"     odd orders, |sum|^2 - (|low|^2 + r^2 |high|^2):     {worst_odd:.1e}")
    print()


def main():
    print("Question 1: the family of orders 1 to 16 (numpy", np.__version__ + ", double)")
    print()
    section_a()
    section_b()
    section_c()
    section_d()


if __name__ == "__main__":
    main()
