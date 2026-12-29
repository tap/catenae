#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 2: the compensated tree for 2 to 10 bands.

    model/run.sh q2_tree

After D'Appolito 1987: where a split's two sides are split again, each side passes the all-pass of
every crossover on the other side, so every band has passed every crossover (as a filter or as its
all-pass), the bands are in phase and their plain sum is the product of the crossovers' all-passes.
"""

import math
from multiprocessing import Pool

import numpy as np

import bands
import common as c

RATE = c.RATE
BANDS = range(2, 11)
ORDERS = (1, 2, 3, 4, 8)
LAYOUTS = ("octave", "third", "low third", "wide")
TONES = c.log_grid(20.0, 20000.0, 36)
SETTLE, MEASURE = 20000, 12000


def layout(name, n):
    """The n - 1 crossovers of a layout, Hz."""
    if name == "octave":        # the n lowest IEC octave centres from 31.6 Hz, crossovers between them
        return bands.crossovers([bands.exact(1, k) for k in range(-5, -5 + n)])
    if name == "third":         # a third of an octave apart, about 1 kHz
        return [1000.0 * bands.G ** ((i - (n - 2) / 2.0) / 3.0) for i in range(n - 1)]
    if name == "low third":     # a third of an octave apart from 22.4 Hz: the lowest third-octave bands' edges
        return [bands.edges(bands.exact(3, -17 + i), 3)[1] for i in range(n - 1)]
    if n == 2:                  # as far apart as 40 Hz to 12 kHz allows
        return [math.sqrt(40.0 * 12000.0)]
    return bands.log_even(n - 1, 40.0, 12000.0)[0]


LAYOUT_WORDS = ("   'octave': crossovers between the lowest IEC octave centres from 31.6 Hz; 'third': a third of an\n"
                "   octave apart about 1 kHz; 'low third': a third of an octave apart from 22.4 Hz up, the lowest\n"
                "   third-octave bands' edges; 'wide': evenly in the logarithm from 40 Hz to 12 kHz.")


def name_of(order, sign=+1):
    if order % 2 == 0:
        return f"LR{order}"
    return f"order {order}" + ("" if sign > 0 or order == 1 else ", high inverted")


def cheapest(n, fam, weigh):
    """The least cost over every binary tree of n bands, by the recurrence a tree's cost obeys."""
    split = weigh(c.split_count(fam))
    one_pass = weigh(c.count(fam["allpass"]))
    best = {1: 0}
    for m in range(2, n + 1):
        best[m] = split + one_pass * (m - 2) + min(best[a] + best[m - a] for a in range(1, m))
    return best[n]


def section_shape():
    print("A. The shape. Bands are numbered from the lowest, crossover x1 is between bands 0 and 1.")
    print("   Each split takes the middle crossover of the bands it holds, the smaller half below.")
    print()
    for n in BANDS:
        print(f"   {n} bands:")
        for line in c.describe(c.tree_shape(0, n)):
            print("     " + line)
    print()


def section_counts():
    print("B. Sections a channel: second-order + one-pole. 'tree' is section A's; 'chain' splits off the lowest")
    print("   band each time, each low side through the all-passes of every crossover above it; 'bare' is the")
    print("   chain with no all-pass. 'least' is the fewest sections of any tree of two-way splits that")
    print("   compensates in its branches (every shape, by the cost's recurrence), then the same in states.")
    print()
    families = [(1, +1), (2, +1), (3, +1), (3, -1), (4, +1), (8, +1)]
    for order, sign in families:
        fam = c.family(order, sign)
        rows = []
        for n in BANDS:
            cells = [n]
            totals = {}
            for kind in ("balanced", "chain", "bare"):
                sv, op = c.tree_count(c.tree_shape(0, n, kind), fam)
                totals[kind] = (sv, op)
                cells.append(f"{sv} + {op}")
            least = cheapest(n, fam, lambda p: p[0] + p[1])
            least_states = cheapest(n, fam, lambda p: 2 * p[0] + p[1])
            tree = totals["balanced"]
            cells += [least, "yes" if least == sum(tree) else "no", least_states,
                      "yes" if least_states == 2 * tree[0] + tree[1] else "no"]
            rows.append(cells)
        print(f"   {name_of(order, sign)}: a split {c.split_count(fam)[0]} + {c.split_count(fam)[1]}, "
              f"an all-pass {c.count(fam['allpass'])[0]} + {c.count(fam['allpass'])[1]}")
        print(c.table(rows, ["bands", "tree", "chain", "bare", "least", "tree is least", "least states", "tree is least"]))
        print()


def section_exact():
    print("C. The sum of the bands from the sections' responses, double: the worst |sum| from 0 dB over 4,000")
    print("   frequencies from 5 Hz to Nyquist and the four layouts:")
    print(LAYOUT_WORDS)
    print("   'phase' is the widest angle between any band above -60 dB and the sum, degrees, at the even orders,")
    print("   whose bands are in phase (an odd order's are a quarter turn apart at each crossover).")
    print()
    f = c.log_grid(5.0 / RATE, 0.4999, 4000)
    rows = []
    bare = []
    for order in ORDERS:
        fam = c.family(order)
        for n in BANDS:
            cells = [name_of(order), n]
            for kind in ("balanced", "chain"):
                worst = 0.0
                angle = 0.0
                for name in LAYOUTS:
                    xs = [x / RATE for x in layout(name, n)]
                    got = c.tree_response(c.tree_shape(0, n, kind), fam, f, xs)
                    total = sum(got)
                    worst = max(worst, float(np.max(np.abs(c.db(total)))))
                    for band in got:
                        on = np.abs(band) > 1e-3
                        turn = np.degrees(np.angle(band[on] / total[on]))
                        angle = max(angle, float(np.max(np.abs(turn))))
                cells += [f"{worst:.1e}", f"{angle:.1e}" if order % 2 == 0 else "-"]
            rows.append(cells)
            cells = [name_of(order), n]
            for kind in ("bare balanced", "bare"):
                for name in LAYOUTS:
                    xs = [x / RATE for x in layout(name, n)]
                    level = c.db(sum(c.tree_response(c.tree_shape(0, n, kind), fam, f, xs)))
                    cells.append(f"{min(np.min(level), 0.0):.2f} / +{max(np.max(level), 0.0):.2f}")
            bare.append(cells)
    print(c.table(rows, ["order", "bands", "tree sum, dB", "phase", "chain sum, dB", "phase"]))
    print()
    print("   Without the all-passes: the deepest and the highest point of the sum, dB, for the balanced tree with")
    print("   none ('tree') and the chain with none ('chain'), by layout. Two bands have no all-pass to leave out.")
    print()
    print(c.table(bare, ["order", "bands"] + [f"tree: {name}" for name in LAYOUTS] + [f"chain: {name}" for name in LAYOUTS]))
    print()


def run(job):
    """One tree as recurrences in one type: a lane a tone and a layout; the worst |sum| from 0 dB."""
    order, n, dtype_name = job
    dtype = {"float64": c.F64, "float32": c.F32}[dtype_name]
    fam = c.family(order)
    nu = np.tile(TONES / RATE, len(LAYOUTS))
    xs = np.array([[x / RATE for x in layout(name, n)] for name in LAYOUTS])       # [layout, crossover]
    g = [np.repeat(c.g_of(xs[:, p], dtype), TONES.size) for p in range(n - 1)]
    tree = c.Tree(c.tree_shape(0, n), fam, g, nu.size, dtype)

    def step(x):
        got = tree.step(x)
        total = got[0]
        for band in got[1:]:
            total = total + band
        return [total]

    gain, _ = c.tones(step, nu, 0.5, SETTLE, MEASURE, 1, dtype)
    level = np.abs(c.db(gain[0])).reshape(len(LAYOUTS), TONES.size)
    return job, [float(np.max(level[i])) for i in range(len(LAYOUTS))]


def section_recurrences():
    print("D. The same trees as recurrences, a frame at a time, in double and in float32 (g = tan(pi fc) and each")
    print("   k made in the type, every operation in it, no multiply and add fused). A lane is a tone of peak 0.5:")
    print(f"   36 tones from 20 Hz to 20 kHz in each layout, {SETTLE} frames to settle and {MEASURE} measured by a")
    print("   least-squares fit; the worst |sum| from 0 dB over the tones, dB, by layout.")
    print()
    jobs = [(order, n, t) for order in ORDERS for n in BANDS for t in ("float64", "float32")]
    with Pool(4) as pool:
        got = dict(pool.map(run, sorted(jobs, key=lambda j: -j[1] * j[0]), chunksize=1))
    rows = []
    for order in ORDERS:
        for n in BANDS:
            d, s = got[(order, n, "float64")], got[(order, n, "float32")]
            rows.append([name_of(order), n] + [f"{v:.1e}" for v in d] + [f"{v:.1e}" for v in s])
    print(c.table(rows, ["order", "bands"] + [f"double: {name}" for name in LAYOUTS] + [f"float32: {name}" for name in LAYOUTS]))
    print()
    print("   The worst over 2 to 10 bands, dB, in float32 by layout and over the four, and in double over the four:")
    rows = []
    for order in ORDERS:
        by_layout = [max(got[(order, n, "float32")][i] for n in BANDS) for i in range(len(LAYOUTS))]
        worst_d = max(max(got[(order, n, "float64")]) for n in BANDS)
        rows.append([name_of(order)] + [f"{v:.5f}" for v in by_layout] + [f"{max(by_layout):.5f}", f"{worst_d:.1e}"])
    print(c.table(rows, ["order"] + [f"float32: {name}" for name in LAYOUTS] + ["float32: the four", "double: the four"]))
    print()


def settled(order, n, name, settle):
    """The worst |sum| from 0 dB over the tones for the tree as scipy's filters in double."""
    fam = c.family(order)
    g = [float(c.g_of(x / RATE, c.F64)) for x in layout(name, n)]
    frame = np.arange(settle + MEASURE, dtype=float)[:, None]
    phase = 2.0 * c.PI * np.mod(frame * (TONES / RATE)[None, :], 1.0)
    total = sum(c.tree_filter(c.tree_shape(0, n), fam, g, 0.5 * np.sin(phase)))
    worst = 0.0
    for lane in range(TONES.size):
        basis = np.stack([np.sin(phase[settle:, lane]), np.cos(phase[settle:, lane])], axis=1)
        fit = np.linalg.lstsq(basis, total[settle:, lane], rcond=None)[0]
        worst = max(worst, abs(float(c.db(math.hypot(fit[0], fit[1]) / 0.5))))
    return worst


def section_settled():
    print("   LR8's double figures at the 'low third' layout are what 20,000 frames leave of the start, not the")
    print("   arithmetic: the same trees as scipy's digital filters in double (common.tree_filter), the worst |sum|")
    print("   from 0 dB over the same tones, by the frames given to settle. (The floor they come to is those")
    print("   filters' own, a direct form's in double at 22 Hz, and not the sections'.)")
    rows = []
    for order in (4, 8):
        for n in (5, 10):
            rows.append([name_of(order), n] + [f"{settled(order, n, 'low third', frames):.1e}"
                                               for frames in (SETTLE, 3 * SETTLE, 6 * SETTLE)])
    print(c.table(rows, ["order", "bands", f"{SETTLE:,} frames", f"{3 * SETTLE:,}", f"{6 * SETTLE:,}"]))
    print()


def main():
    print("Question 2: the compensated tree, 2 to 10 bands (48 kHz)")
    print()
    section_shape()
    section_counts()
    section_exact()
    section_recurrences()
    section_settled()


if __name__ == "__main__":
    main()
