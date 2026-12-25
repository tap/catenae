#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 7: three limits. A dry path beside the bands nulls; peaks rise; DC and a constant input.

    model/run.sh q7_limits

48 kHz. Responses are exact in double; recurrences run a frame at a time in the type named, no
multiply and add fused. The peaks of section B are the tree as scipy's digital filters in double
(common.tree_filter), checked there against the recurrence.
"""

import math
from multiprocessing import Pool

import numpy as np
from scipy import optimize

import common as c
from q2_tree import LAYOUT_WORDS, LAYOUTS, layout

RATE = c.RATE
FRAMES = 24000
PERIODS = sorted({2 * int(round(p / 2.0)) for p in np.exp(np.linspace(math.log(8.0), math.log(4800.0), 240))})
PEAK_BANDS = range(2, 11)


# --- A. A dry path beside the bands -------------------------------------------------------------

def nulls(fam, fc):
    """The frequencies (cycles per sample) where the bands' sum is exactly -1."""
    f = c.log_grid(1.0 / RATE, 0.4999, 200000)
    a = c.allpass_response(fam, c.s_of(f, fc))
    found = []
    for i in np.nonzero((np.sign(a.imag[:-1]) != np.sign(a.imag[1:])) & (a.real[:-1] < 0.0))[0]:
        found.append(optimize.brentq(lambda x: c.allpass_response(fam, c.s_of(np.array([x]), fc))[0].imag,
                                     f[i], f[i + 1], xtol=1e-18, rtol=1e-15))
    return found


def notch(fam, f0, fc):
    """The first frequency either side of the null at f0 where the 50 % mix is back at -3.01 dB."""
    level = lambda x: abs(mixed(fam, [x], fc, 0.5)[0]) - 0.5 ** 0.5        # noqa: E731
    ends = []
    for grid in (f0 * np.exp(-np.linspace(0.0, math.log(64.0), 4000)),
                 f0 * np.exp(np.linspace(0.0, math.log(0.4999 / f0), 4000))):
        above = np.abs(mixed(fam, grid, fc, 0.5)) > 0.5 ** 0.5
        i = int(np.argmax(above))
        ends.append(optimize.brentq(level, grid[i - 1], grid[i]) if above.any() else float("nan"))
    return ends


def mixed(fam, f, fc, wet):
    return (1.0 - wet) + wet * c.allpass_response(fam, c.s_of(np.asarray(f, dtype=float), fc))


def section_dry():
    print("A. A dry path beside the bands. The bands of a crossover sum to an all-pass, not to their input, so")
    print("   out = (1 - wet) in + wet (low + high) has a null wherever that all-pass turns the phase half a turn.")
    print("   A two-way crossover at 1 kHz, wet 50 %: each null's frequency; its depth from the exact response in")
    print("   double; its depth measured on the recurrence in float32 and in double (a tone of peak 0.5 at the")
    print("   null, 12,000 frames to settle and 24,000 measured); the level 1 % above the null; and the width of")
    print("   the notch between its two -3 dB points, octaves. An odd order sums all-pass with either sign of its")
    print("   high side, and the sign chooses the all-pass and so the nulls: both are listed.")
    print()
    fc = 1000.0 / RATE
    rows = []
    found = {}
    cases = [(order, +1) for order in (1, 2, 3, 4, 5, 6, 7, 8, 12, 16)] + [(order, -1) for order in (1, 3, 5, 7)]
    for order, odd_sign in cases:
        fam = c.family(order, odd_sign)
        at = nulls(fam, fc)
        name = str(order) if odd_sign > 0 else f"{order}, high inverted"
        if odd_sign > 0:
            found[order] = at
        if not at:
            at_10k, at_20k = c.db(mixed(fam, [10000.0 / RATE, 20000.0 / RATE], fc, 0.5))
            note = "none: low + high is the input" if not fam["allpass"] else "none below Nyquist: it falls toward one there"
            rows.append([name, note, "", "", "", "", "", f"{at_10k:.2f} dB at 10 kHz, {at_20k:.2f} dB at 20 kHz"])
            continue
        for f0 in at:
            measured = []
            for dtype in (c.F32, c.F64):
                split = c.Split(fam, c.g_of(fc, dtype), 1, dtype)
                half = dtype(0.5)

                def step(x):
                    low, high = split.step(x)
                    return [half * x + half * (low + high)]

                gain, _ = c.tones(step, np.array([f0]), 0.5, 12000, 24000, 1, dtype)
                measured.append(float(c.db(gain[0][0])))
            lo, hi = notch(fam, f0, fc)
            exact = c.db(mixed(fam, [f0], fc, 0.5))[0]
            rows.append([name, f"{f0 * RATE:.3f}", "under -280" if exact < -280.0 else f"{exact:.0f}", f"{measured[0]:.1f}",
                         f"{measured[1]:.1f}", f"{c.db(mixed(fam, [f0 * 1.01], fc, 0.5))[0]:.2f}",
                         f"{math.log2(hi / lo):.3f}", ""])
    print(c.table(rows, ["order", "null, Hz", "exact, dB", "float32, dB", "double, dB", "1 % above, dB",
                         "-3 dB width, octaves", ""]))
    print()
    print("   Other mixes, LR4 at its null: the level is |1 - 2 wet|.")
    fam = c.family(4)
    f0 = found[4][0]
    print("   " + "; ".join(f"wet {int(100 * w)} %: {c.db(mixed(fam, [f0], fc, w))[0]:.2f} dB" for w in (0.1, 0.25, 0.4, 0.45, 0.75)))
    print()
    print("   The dry path taken through the crossover's own compensating all-pass (or taken as the bands' sum)")
    print("   has the bands' phase; then the mix is flat. The recurrence in float32, 36 tones from 20 Hz to 20 kHz,")
    print("   wet 50 %: the worst |out| from 0 dB,")
    nu = c.log_grid(20.0 / RATE, 20000.0 / RATE, 36)
    for order in (4, 8):
        fam = c.family(order)
        split = c.Split(fam, c.g_of(fc, c.F32), nu.size, c.F32)
        dry = c.AllPass(fam, c.g_of(fc, c.F32), nu.size, c.F32)
        half = c.F32(0.5)

        def step(x):
            low, high = split.step(x)
            return [half * dry.step(x) + half * (low + high)]

        gain, _ = c.tones(step, nu, 0.5, 12000, 24000, 1, c.F32)
        print(f"   LR{order}: {np.max(np.abs(c.db(gain[0]))):.5f} dB")
    print()


# --- B. Peaks -----------------------------------------------------------------------------------

def peaks_job(job):
    order, n, name = job
    fam = c.family(order)
    g = [float(c.g_of(x / RATE, c.F64)) for x in layout(name, n)]
    period = np.array(PERIODS)
    frame = np.arange(FRAMES)[:, None]
    x = np.empty((FRAMES, period.size + 2))
    x[:, :period.size] = np.where((frame % period[None, :]) < period[None, :] // 2, 1.0, -1.0)
    x[:, -2] = np.random.default_rng(1).uniform(-1.0, 1.0, FRAMES)
    x[:, -1] = 0.0
    x[0, -1] = 1.0
    got = c.tree_filter(c.tree_shape(0, n), fam, g, x)
    total = sum(got)
    peak = np.max(np.abs(total), axis=0)
    l1 = [float(np.sum(np.abs(band[:, -1]))) for band in got]
    worst = int(np.argmax(peak[:period.size]))
    return job, dict(square=float(peak[worst]), at=RATE / PERIODS[worst], noise=float(peak[-2]), impulse=float(peak[-1]),
                     l1_sum=float(np.sum(np.abs(total[:, -1]))), l1_bands=float(np.sum(l1)), l1_worst=float(np.max(l1)),
                     band_square=float(max(np.max(np.abs(band[:, :period.size])) for band in got)),
                     tail=float(np.sum(np.abs(total[-1000:, -1]))))


def filters_against_recurrence():
    """The largest distance of any band between tree_filter and the recurrence, 3,000 frames of noise."""
    worst = 0.0
    x = np.random.default_rng(2).uniform(-1.0, 1.0, 3000)
    for order in (4, 8):
        fam = c.family(order)
        for name in LAYOUTS:
            g = [float(c.g_of(v / RATE, c.F64)) for v in layout(name, 5)]
            got = c.tree_filter(c.tree_shape(0, 5), fam, g, x)
            tree = c.Tree(c.tree_shape(0, 5), fam, g, 1, c.F64)
            ref = np.array([[band[0] for band in tree.step(np.array([v]))] for v in x]).T
            worst = max(worst, float(max(np.max(np.abs(a - b)) for a, b in zip(got, ref))))
    return worst


def section_peaks(pool):
    print("B. Peaks. The bands at unity sum to an all-pass of the input: the level is the input's and the waveform")
    print(f"   is not, so a full-scale input comes out above full scale. The compensated tree in double, {FRAMES:,} frames.")
    print(f"   'square': the highest |output| for a square of +1 and -1 over {len(PERIODS)} even periods from {PERIODS[0]} to")
    print(f"   {PERIODS[-1]:,} frames (6 kHz to 10 Hz), dB above full scale, and the square that reaches it: a")
    print("   measurement over those squares, not a bound. 'noise': the same for white noise uniform in -1 to 1")
    print("   (numpy's default_rng(1)). 'impulse': the largest sample of the impulse response.")
    print("   'bound': the L1 norm of the sum's impulse response, the most any input within full scale can reach.")
    print("   'bands apart': the sum of the bands' own L1 norms, the bound when each band's gain moves on its own")
    print("   within -1 to 1 (a compressor's makeup aside). 'a band': the largest L1 norm of one band's port, and")
    print("   the highest a band's port went under the squares. The layouts:")
    print(LAYOUT_WORDS)
    print(f"   (The tree here is scipy's digital filters; against the recurrence its bands differ by "
          f"{filters_against_recurrence():.0e} at most,")
    print("   five bands in each layout over 3,000 frames of noise.)")
    print()
    jobs = [(order, n, name) for name in LAYOUTS for order in (4, 8) for n in PEAK_BANDS]
    got = dict(pool.map(peaks_job, jobs, chunksize=1))
    for name in LAYOUTS:
        print(f"   {name}:")
        rows = []
        for order in (4, 8):
            for n in PEAK_BANDS:
                r = got[(order, n, name)]
                rows.append([f"LR{order}", n, f"{c.db(r['square']):+.2f}", f"{r['at']:.0f}", f"{c.db(r['noise']):+.2f}",
                             f"{c.db(r['impulse']):+.2f}", f"{c.db(r['l1_sum']):+.2f}", f"{r['l1_sum']:.2f}",
                             f"{c.db(r['l1_bands']):+.2f}", f"{c.db(r['l1_worst']):+.2f}", f"{c.db(r['band_square']):+.2f}",
                             f"{r['tail']:.0e}"])
        print(c.table(rows, ["family", "bands", "square, dB", "at, Hz", "noise, dB", "impulse, dB", "bound, dB",
                             "bound, full scales", "bands apart, dB", "a band: bound, dB", "under squares, dB",
                             "|h| in the last 1,000 frames"]))
        print()
    print("   The largest of each over the layouts and 2 to 10 bands, and where:")
    rows = []
    for order in (4, 8):
        for key, what in (("square", "a square"), ("noise", "noise"), ("l1_sum", "the bound"), ("l1_bands", "bands apart"),
                          ("l1_worst", "a band's bound")):
            best = max(((got[(order, n, name)][key], n, name) for name in LAYOUTS for n in PEAK_BANDS))
            rows.append([f"LR{order}", what, f"{c.db(best[0]):+.2f}", f"{best[0]:.2f}", best[1], best[2]])
    print(c.table(rows, ["family", "", "dB over full scale", "full scales", "bands", "layout"]))
    print("   The bound grows with the count of bands in every layout: it is no property of the family alone.")
    print()


# --- C. DC and a constant input -----------------------------------------------------------------

def section_dc():
    print("C. DC and a constant input, a two-way crossover. The low band's gain at DC is 1 and the high band's 0:")
    print("   a constant goes to the low band alone, and the sum is the constant. In float32 a section's")
    print("   integrators stop moving once g times what they add is under half a last bit of the state, so the")
    print("   low band can come to rest short of the constant. The recurrence from rest under a constant c for")
    print("   four seconds, then the largest over the last 1,000 frames of |low - c| / c, |high| / c and")
    print("   |low + high - c| / c, dB ('exact' is 0; 'under -600' a value that is still falling to it).")
    print()

    def cell(v):
        return "exact" if v == 0.0 else "under -600" if v < 1e-30 else f"{c.db(v):.1f}"

    corners = np.array([20.0, 100.0, 1000.0])
    levels = np.array([1.0, 0.5, 1e-3])
    corner = np.repeat(corners, levels.size)
    level = np.tile(levels, corners.size)
    rows = []
    for order in (4, 8):
        fam = c.family(order)
        for dtype, name in ((c.F32, "float32"), (c.F64, "double")):
            split = c.Split(fam, c.g_of(corner / RATE, dtype), corner.size, dtype)
            x = level.astype(dtype)
            worst = np.zeros((3, corner.size))
            total = int(4 * RATE)
            for i in range(total):
                low, high = split.step(x)
                if i >= total - 1000:
                    lo, hi = low.astype(float), high.astype(float)
                    worst[0] = np.maximum(worst[0], np.abs(lo - level) / level)
                    worst[1] = np.maximum(worst[1], np.abs(hi) / level)
                    worst[2] = np.maximum(worst[2], np.abs(lo + hi - level) / level)
            for j in range(corner.size):
                rows.append([f"LR{order}", name, f"{corner[j]:g}", f"{level[j]:g}", cell(worst[0, j]), cell(worst[1, j]),
                             cell(worst[2, j])])
    print(c.table(rows, ["family", "type", "corner, Hz", "c", "low short of c, dB", "high, dB", "sum off c, dB"]))
    print()
    print("   A step from 0 to 1 (a constant switched on): the highest each port and the sum go, against 1.")
    rows = []
    for order in (4, 8):
        fam = c.family(order)
        split = c.Split(fam, c.g_of(np.array([100.0, 1000.0]) / RATE, c.F64), 2, c.F64)
        top = np.zeros((3, 2))
        for i in range(24000):
            low, high = split.step(np.ones(2))
            top = np.maximum(top, np.abs(np.stack([low, high, low + high])))
        for j, hz in enumerate((100, 1000)):
            rows.append([f"LR{order}", hz, f"{top[0, j]:.4f}", f"{top[1, j]:.4f}", f"{top[2, j]:.4f}",
                         f"{c.db(top[2, j]):+.2f}"])
    print(c.table(rows, ["family", "corner, Hz", "low", "|high|", "|sum|", "sum, dB"]))
    print()
    print("   A tone under DC in float32: a 1 kHz tone of peak 0.001 through an LR4 at 100 Hz, alone and riding on a")
    print("   constant of 0.5: the sum's gain at the tone, dB, by a fit of a sine, a cosine and a constant over")
    print("   48,000 frames after 48,000 to settle; and the tone's error, the residue of that fit against the tone.")
    fam = c.family(4)
    offsets = np.array([0.0, 0.5])
    for dtype, name in ((c.F32, "float32"), (c.F64, "double")):
        split = c.Split(fam, c.g_of(100.0 / RATE, dtype), 2, dtype)
        n = np.arange(96000)
        w = 2.0 * c.PI * 1000.0 / RATE
        out = np.empty((48000, 2))
        xin = np.empty((48000, 2))
        for i in n:
            x = (offsets + 1e-3 * math.sin(w * i)).astype(dtype)
            low, high = split.step(x)
            if i >= 48000:
                out[i - 48000] = (low + high).astype(float)
                xin[i - 48000] = x.astype(float)
        m = n[48000:]
        basis = np.stack([np.sin(w * m), np.cos(w * m), np.ones(m.size)], axis=1)
        cells = []
        for j in range(2):
            fit_out, res, _, _ = np.linalg.lstsq(basis, out[:, j], rcond=None)
            fit_in, _, _, _ = np.linalg.lstsq(basis, xin[:, j], rcond=None)
            gain = math.hypot(fit_out[0], fit_out[1]) / math.hypot(fit_in[0], fit_in[1])
            residue = math.sqrt(float(np.mean((out[:, j] - basis @ fit_out) ** 2))) / (1e-3 / math.sqrt(2.0))
            cells.append(f"gain {c.db(gain):+.5f} dB, residue {c.db(residue):.1f} dB")
        print(f"   {name}: alone: {cells[0]}; on 0.5: {cells[1]}")
    print()


def main():
    print("Question 7: limits (48 kHz)")
    print()
    section_dry()
    with Pool(4) as pool:
        section_peaks(pool)
    section_dc()


if __name__ == "__main__":
    main()
