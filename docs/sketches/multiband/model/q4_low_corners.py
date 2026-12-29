#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 4: low corners in float32, on state-variable sections and on direct-form biquads.

    model/run.sh q4_low_corners

Both are recurrences a frame at a time in np.float32. The state-variable side is common.Split and
bank.Band, g = tan(pi f) made in float32. The biquad side is catenae's transposed direct form II
with the cookbook's rows made in double and rounded once to float32, as `biquad` holds them.
"""

from multiprocessing import Pool

import numpy as np

import bands
import bank
import common as c

CROSSOVERS = (20.0, 31.5, 50.0, 100.0)
RATES = (48000.0, 96000.0)
SCAN = np.exp(np.linspace(np.log(0.98), np.log(1.02), 11))        # the corner itself and ten about it
LEVELS = (0.9, 0.9e-3)
Q = 0.5 ** 0.5


def crossover_job(job):
    """A two-way LR4 at every corner of the scan: the worst |low + high| from 0 dB, by corner."""
    kind, rate = job
    rel = c.log_grid(0.25, 4.0, 17)                                # tones from a quarter of the corner to four times
    corner = np.repeat(np.array(CROSSOVERS)[:, None] * SCAN[None, :], rel.size * len(LEVELS))
    tone = np.tile(np.repeat(rel, len(LEVELS)), len(CROSSOVERS) * SCAN.size) * corner
    amp = np.tile(np.array(LEVELS), corner.size // len(LEVELS))
    fc = corner / rate
    lanes = fc.size
    if kind == "svf":
        split = c.Split(c.family(4), c.g_of(fc, c.F32), lanes, c.F32)

        def step(x):
            low, high = split.step(x)
            return [low + high]
    else:
        lows = [c.Biquad(c.cookbook("lowpass", fc, Q), lanes, c.F32) for _ in range(2)]
        highs = [c.Biquad(c.cookbook("highpass", fc, Q), lanes, c.F32) for _ in range(2)]

        def step(x):
            return [lows[1].step(lows[0].step(x)) + highs[1].step(highs[0].step(x))]

    settle = int(0.5 * rate)
    gain, _ = c.tones(step, tone / rate, amp, settle, settle, 1, c.F32)
    level = np.abs(c.db(gain[0])).reshape(len(CROSSOVERS), SCAN.size, rel.size * len(LEVELS))
    return job, np.max(level, axis=2)                               # [corner, scan]


def band_job(job):
    """The third-octave bands at 20 and 25 Hz, order 6: the worst distance of the gain from the
    design's own, dB, over nine tones from edge to edge, by centre."""
    kind, rate = job
    centres = [bands.exact(3, n) for n in (-17, -16)]
    rel = np.exp(np.linspace(-1.0, 1.0, 9) * np.log(bands.G) / 6.0)   # edge to edge
    centre = np.repeat(np.array(centres)[:, None] * SCAN[None, :], rel.size * len(LEVELS))
    tone = np.tile(np.repeat(rel, len(LEVELS)), len(centres) * SCAN.size) * centre
    amp = np.tile(np.array(LEVELS), centre.size // len(LEVELS))
    lanes = centre.size
    designs = []
    for hz in centre:
        low, high = bands.edges(hz, 3)
        designs.append(bank.sections(*bank.from_edges(low / rate, high / rate), 3))
    want = np.array([bank.response(d, np.array([f / rate]))[0] for d, f in zip(designs, tone)])
    secs = bank.stacked(designs)
    if kind == "svf":
        band = bank.Band(secs, lanes, c.F32)
        step = lambda x: [band.step(x)]                              # noqa: E731
    else:
        # A section's band-pass is the cookbook's band-pass of 0 dB peak at f = atan(g) / pi, Q = 1 / k,
        # times m1 / k; the three factors are one float32 gain at the end.
        rows = [c.Biquad(c.cookbook("bandpass_peak", np.arctan(g) / np.pi, 1.0 / k), lanes, c.F32) for g, k, _ in secs]
        scale = np.prod([m1 / k for _, k, m1 in secs], axis=0).astype(c.F32)

        def step(x):
            for row in rows:
                x = row.step(x)
            return [scale * x]

    settle = int(3.0 * rate)
    gain, _ = c.tones(step, tone / rate, amp, settle, int(1.0 * rate), 1, c.F32)
    off = np.abs(c.db(gain[0]) - c.db(want)).reshape(len(centres), SCAN.size, rel.size * len(LEVELS))
    return job, np.max(off, axis=2)


def main():
    jobs = [(kind, rate) for kind in ("svf", "biquad") for rate in RATES]
    with Pool(4) as pool:
        got = dict(pool.map(crossover_job, jobs, chunksize=1))
        got_band = dict(pool.map(band_job, jobs, chunksize=1))
    mid = SCAN.size // 2
    print("Question 4: low corners in float32")
    print()
    print("A. A two-way LR4, low + high, which is all-pass: the worst |sum| from 0 dB, dB. Tones of peak 0.9 and")
    print("   0.0009 at 17 frequencies from a quarter of the corner to four times it; half a second to settle and")
    print("   half a second measured. 'at' is the corner itself; 'worst of 11' and 'median' are over that corner and")
    print("   ten others within 2 % of it, since a rounded coefficient's luck moves with the corner.")
    print()
    rows = []
    for rate in RATES:
        for i, hz in enumerate(CROSSOVERS):
            s, b = got[("svf", rate)][i], got[("biquad", rate)][i]
            rows.append([f"{rate:.0f}", f"{hz:g}", f"{s[mid]:.5f}", f"{np.max(s):.5f}", f"{np.median(s):.5f}",
                         f"{b[mid]:.4f}", f"{np.max(b):.4f}", f"{np.median(b):.4f}", f"{np.max(b) / np.max(s):.0f}"])
    print(c.table(rows, ["rate", "corner, Hz", "sections: at", "worst of 11", "median",
                         "biquads: at", "worst of 11", "median", "worst against worst"]))
    print()
    print("B. A third-octave Butterworth band-pass of order 6 at the 20 Hz and 25 Hz centres (19.953 and 25.119 Hz):")
    print("   the worst distance of the gain from the design's own response, dB, over nine tones from the lower edge")
    print("   to the upper, the same two levels, three seconds to settle and one measured; the centre itself, and")
    print("   the worst and the median of that centre and ten within 2 % of it.")
    print()
    rows = []
    for rate in RATES:
        for i, label in enumerate(("20", "25")):
            s, b = got_band[("svf", rate)][i], got_band[("biquad", rate)][i]
            rows.append([f"{rate:.0f}", label, f"{s[mid]:.5f}", f"{np.max(s):.5f}", f"{np.median(s):.5f}",
                         f"{b[mid]:.4f}", f"{np.max(b):.4f}", f"{np.median(b):.4f}", f"{np.max(b) / np.max(s):.0f}"])
    print(c.table(rows, ["rate", "centre, Hz", "sections: at", "worst of 11", "median",
                         "biquads: at", "worst of 11", "median", "worst against worst"]))
    print()
    print("   Why: a direct form holds a low corner in 1 + a1 + a2, a difference of numbers near 2 and 1 that float32")
    print("   rounds to a part in 2^24. At 20 Hz and 48 kHz that sum is")
    row = c.cookbook("lowpass", 20.0 / 48000.0, Q)
    exact = 1.0 + row[3] + row[4]
    held = 1.0 + float(np.float32(row[3])) + float(np.float32(row[4]))
    print(f"   {exact:.6e} in double and {held:.6e} from the rounded row, {100.0 * (held / exact - 1.0):+.2f} %, "
          f"{c.db(exact / held):+.3f} dB of a section's gain at DC.")
    print("   A state-variable section holds the corner in g itself, to a part in 2^24 of g.")


if __name__ == "__main__":
    main()
