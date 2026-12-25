#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 9: a band of the filter bank that ramps to a new design, beside one that steps.

    model/run.sh q9_bank_motion

A band of 1, 2 or 3 sections at 48 kHz, in double. A step replaces the words under the sections'
memory. A ramp of R frames moves each section's g, k and m1 linearly, computed from the goal: with r
frames left a word is its goal less (goal - from) / R times r, and a1 and a2 follow from g and k
every frame. The band is at rest under the old design first.

A tone is complex, exp(j w n), so the magnitude of the output over the tone is the level a real tone
of any phase can reach, and its change from a frame to the next is the discontinuity.
"""

import math

import numpy as np

import bank
import bands
import common as c

RATE = c.RATE
LENGTHS = (0, 64, 480, 4800)                   # 0 is the step
THIRD = 2.0 ** (-1.0 / 6.0), 2.0 ** (1.0 / 6.0)
ORDERS = (1, 2, 3)                             # sections a band
PRE, POST = 40000, 24000
NEAR = 0.01                                    # settled: the output within this of the new design's, the tone 1
SPREAD = 49
HELD = 0.49                                    # the upper edge the bank holds a band to, of the rate


def third(hz):
    """The third-octave band about hz, by its edges."""
    return bank.from_edges(hz * THIRD[0] / RATE, hz * THIRD[1] / RATE)


def of_q(hz, q):
    """The band about hz of that Q, by its centre."""
    return bank.from_q(hz / RATE, q)


def edges_of(hz, q):
    """The edges the band about hz of that Q asks, Hz: their geometric mean hz, their distance hz / q."""
    h = 1.0 / (2.0 * q)
    root = math.sqrt(1.0 + h * h)
    return hz * (root - h), hz * (root + h)


def by_edges(hz, q):
    """The band about hz of that Q as the bank reads it by its edges, the upper one held."""
    low, high = edges_of(hz, q)
    return bank.from_edges(low / RATE, min(high / RATE, HELD))


def is_held(hz, q):
    """Whether that band's upper edge is held."""
    return edges_of(hz, q)[1] > HELD * RATE


MOVES = (
    ("1 kHz a third up", 1000.0, 1000.0 * 2.0 ** (1.0 / 3.0), third(1000.0), third(1000.0 * 2.0 ** (1.0 / 3.0))),
    ("1 kHz an octave up", 1000.0, 2000.0, third(1000.0), third(2000.0)),
    ("1 kHz to 8 kHz", 1000.0, 8000.0, third(1000.0), third(8000.0)),
    ("8 kHz to 1 kHz", 8000.0, 1000.0, third(8000.0), third(1000.0)),
    ("100 Hz a third up", 100.0, 100.0 * 2.0 ** (1.0 / 3.0), third(100.0), third(100.0 * 2.0 ** (1.0 / 3.0))),
    ("Q 20 to 5 at 1 kHz", 1000.0, 1000.0, of_q(1000.0, 20.0), of_q(1000.0, 5.0)),
    ("Q 5 to 20 at 1 kHz", 1000.0, 1000.0, of_q(1000.0, 5.0), of_q(1000.0, 20.0)),
)


# Pairs of bands of one Q by their edges, as bank/motion.cpp moves them on the stage: (centres, Q). The last's
# upper edges are not held, one of them 27 Hz under where it would be.
EDGE_MOVES = (((7986.0, 23218.0), 0.353), ((17455.0, 23193.0), 1.417), ((12480.0, 18992.0), 0.658),
              ((17329.0, 15172.0), 1.618))


def tones(old, new):
    """Both centres, and tones evenly in ratio from an octave and a half under the lower to as far over the higher."""
    low, high = min(old, new) / 2.0 ** 1.5, min(max(old, new) * 2.0 ** 1.5, 0.49 * RATE)
    spread = [low * (high / low) ** (i / (SPREAD - 1)) for i in range(SPREAD)]
    return np.array([old, new] + spread)


def moved(n):
    """Every move of a band of n sections at every length: the rows of section A."""
    scenarios = [(move, length) for move in MOVES for length in LENGTHS]
    count, per = len(scenarios), SPREAD + 2
    lanes = count * per
    hertz = np.array([tones(move[1], move[2]) for move, _ in scenarios])
    w = 2.0 * c.PI * hertz.reshape(lanes) / RATE
    old = bank.stacked([bank.sections(*move[3], n) for move, _ in scenarios])
    new = bank.stacked([bank.sections(*move[4], n) for move, _ in scenarios])
    ramp = np.array([length for _, length in scenarios], dtype=float)

    def spread(secs):
        return [tuple(np.repeat(word, per) for word in sec) for sec in secs]

    band = bank.Band(spread(old), lanes, c.C128)
    for i in range(-PRE, 0):
        y = band.step(np.exp(1j * w * i))
    last = y * np.exp(1j * w)
    rest = [np.array([[bank.response(bank.sections(*move[side], n), np.array([f / RATE]))[0] for f in hertz[i]]
                      for i, (move, _) in enumerate(scenarios)]).reshape(lanes) for side in (3, 4)]
    louder = np.maximum(np.abs(rest[0]), np.abs(rest[1]))
    jump, peak = np.zeros(lanes), np.zeros(lanes)
    settled = np.zeros(lanes, dtype=int)
    for i in range(max(LENGTHS) + POST):
        if i < max(LENGTHS):
            left = np.maximum(ramp - 1.0 - i, 0.0) / np.maximum(ramp, 1.0)
            band.set(spread([tuple(b - (b - a) * left for a, b in zip(*pair)) for pair in zip(old, new)]))
        env = band.step(np.exp(1j * w * i)) * np.exp(-1j * w * i)
        jump = np.maximum(jump, np.abs(env - last))
        peak = np.maximum(peak, np.abs(env))
        settled[np.abs(env - rest[1]) > NEAR] = i + 1
        last = env
    over = np.where(louder >= 0.1, peak / louder, 0.0)
    rows = []
    for i, (move, length) in enumerate(scenarios):
        lane = slice(i * per, (i + 1) * per)
        top, most = int(np.argmax(peak[lane])), int(np.argmax(over[lane]))
        rows.append([move[0], 2 * n, length, f"{c.db(np.max(jump[lane])):.2f}", f"{c.db(peak[lane][top]):+.2f}",
                     f"{hertz[i, top]:.0f}", f"{c.db(over[lane][most]):+.2f}", f"{hertz[i, most]:.0f}",
                     int(np.max(settled[lane]))])
    return rows


def between(old, new, n, steps=100):
    """The most a band's gain is under words part way between two designs, dB, how far, and where, Hz."""
    a, b = bank.sections(*old, n), bank.sections(*new, n)
    f = c.log_grid(20.0 / RATE, 0.4999, 4000)
    best = (0.0, 0.0, 0.0)
    for i in range(steps + 1):
        t = i / steps
        gain = np.abs(bank.response([tuple(x + (y - x) * t for x, y in zip(*pair)) for pair in zip(a, b)], f))
        at = int(np.argmax(gain))
        if gain[at] > best[0]:
            best = (float(gain[at]), t, float(f[at]) * RATE)
    return c.db(best[0]), best[1], best[2]


def section_between():
    rows = []
    for move in MOVES:
        cells = [move[0]]
        for n in ORDERS + (4,):
            top, t, hertz = between(move[3], move[4], n)
            cells += [f"{top:+.2f}", f"{t:.2f}", f"{hertz:.0f}"]
        rows.append(cells)
    print(c.table(rows, ["move"] + [h for n in ORDERS + (4,) for h in (f"order {2 * n}", "part", "Hz")]))
    print()
    rng = np.random.default_rng(1)
    rows = []
    for n in ORDERS + (4,):
        for kind in ("one Q, two centres", "one centre, two Qs", "both"):
            worst = (-1.0, "")
            above = 0
            for _ in range(200):
                hz = 20.0 * 1000.0 ** rng.random(2)
                q = 0.35 * (20.0 / 0.35) ** rng.random(2)
                if kind == "one Q, two centres":
                    q[1] = q[0]
                if kind == "one centre, two Qs":
                    hz[1] = hz[0]
                top, t, hertz = between(of_q(hz[0], q[0]), of_q(hz[1], q[1]), n, 40)
                above += top > 0.1
                if top > worst[0]:
                    worst = (top, f"{hz[0]:.0f} Hz Q {q[0]:.2f} to {hz[1]:.0f} Hz Q {q[1]:.2f}, {t:.2f} of the way, "
                                  f"at {hertz:.0f} Hz")
            rows.append([2 * n, kind, f"{worst[0]:+.2f}", f"{above}", worst[1] if worst[0] > 0.005 else ""])
    print(c.table(rows, ["order", "drawn with", "worst, dB", "over +0.1 dB, of 200", "the worst"]))
    print()
    section_between_by_edges()


def section_between_by_edges():
    print("   By their edges two bands of one Q have not one d, since the tangent stretches the higher one's edges the")
    print(f"   more, and one whose upper edge is held at {HELD} of the rate has a d of its own. Pairs of one Q, 0.35 to 20,")
    print("   their centres drawn as above and no higher than that edge: 200 an order where neither edge is held, 200 more")
    print("   whose first band's upper edge is within 3 % of there, and 200 where one is held or both.")
    print()
    rng = np.random.default_rng(4)
    rows = []
    for n in ORDERS + (4,):
        for kind in ("neither held", "neither, one near", "one held or both"):
            worst = (-1.0, "")
            above = 0
            drawn = 0
            while drawn < 200:
                hz = 20.0 * (HELD * RATE / 20.0) ** rng.random(2)
                q = 0.35 * (20.0 / 0.35) ** rng.random()
                if kind == "neither, one near":
                    hz[0] = (0.97 + 0.03 * rng.random()) * HELD * RATE * hz[0] / edges_of(hz[0], q)[1]
                if (is_held(hz[0], q) or is_held(hz[1], q)) != (kind == "one held or both"):
                    continue
                drawn += 1
                old, new = by_edges(hz[0], q), by_edges(hz[1], q)
                top, t, hertz = between(old, new, n, 40)
                above += top > 0.1
                if top > worst[0]:
                    worst = (top, f"Q {q:.2f}, {hz[0]:.0f} Hz (d {old[1]:.3f}) to {hz[1]:.0f} Hz (d {new[1]:.3f}), "
                                  f"{t:.2f} of the way, at {hertz:.0f} Hz")
            rows.append([2 * n, kind, f"{worst[0]:+.2f}", f"{above}", worst[1] if worst[0] > 0.005 else ""])
    print(c.table(rows, ["order", "one Q by its edges", "worst, dB", "over +0.1 dB, of 200", "the worst"]))
    print()
    rows = []
    for hz, q in EDGE_MOVES:
        old, new = by_edges(hz[0], q), by_edges(hz[1], q)
        held = " and ".join("yes" if is_held(at, q) else "no" for at in hz)
        cells = [f"Q {q:g}, {hz[0]:.0f} to {hz[1]:.0f} Hz", held, f"{old[1]:.3f} to {new[1]:.3f}"]
        for n in ORDERS + (4,):
            top, _, hertz = between(old, new, n)
            cells += [f"{top:+.2f}", f"{hertz:.0f}"]
        rows.append(cells)
    print(c.table(rows, ["one Q, by their edges", "held", "d"] + [h for n in ORDERS + (4,) for h in (f"order {2 * n}", "Hz")]))
    print()
    print("   An analyzer's two lists at 44.1 kHz, each with its last band held: the most over every move between that band")
    print("   and another of its list.")
    print()
    rows = []
    for b, first, last in ((3, -17, 13), (1, -5, 4)):
        # A frequency is a fraction of the rate, so the list at 44.1 kHz is that of centres as much higher at RATE.
        listed = [bands.exact(b, i) * RATE / 44100.0 for i in range(first, last + 1)]
        q = 1.0 / (2.0 * math.sinh(math.log(bands.exact(b, 1) / bands.exact(b, 0)) / 2.0))
        cells = [f"{len(listed)} {bands.SERIES[b]} bands, Q {q:.4f}", sum(is_held(hz, q) for hz in listed)]
        for n in ORDERS + (4,):
            cells.append(f"{max(between(by_edges(hz, q), by_edges(listed[-1], q), n, 40)[0] for hz in listed[:-1]):+.2f}")
        rows.append(cells)
    print(c.table(rows, ["list", "held"] + [f"order {2 * n}" for n in ORDERS + (4,)]))
    print()


def section_stability():
    """The energy of the first section's memory with no input under words new every frame, and what a cascade does."""
    rng = np.random.default_rng(2)
    lanes = 64
    rows = []
    for n in ORDERS:
        def drawn():
            pairs = [of_q(20.0 * 1000.0 ** u, 0.35 * (20.0 / 0.35) ** v) for u, v in rng.random((lanes, 2))]
            return bank.stacked([bank.sections(*pair, n) for pair in pairs])
        pool = [drawn() for _ in range(64)]
        band = bank.Band(pool[0], lanes, c.F64)
        for i in range(2000):
            band.set(pool[rng.integers(64)])
            band.step(rng.uniform(-1.0, 1.0, lanes))
        energy = band.secs[0].ic1 ** 2 + band.secs[0].ic2 ** 2
        began = np.abs(np.array(band.states())).max()
        growth, most = 0.0, 0.0
        for i in range(20000):
            band.set(pool[rng.integers(64)])
            most = max(most, float(np.max(np.abs(band.step(np.zeros(lanes))))))
            now = band.secs[0].ic1 ** 2 + band.secs[0].ic2 ** 2
            ratio = np.where(energy > 1e-200, now / np.maximum(energy, 1e-200), 0.0)
            growth = max(growth, float(np.max(ratio)) - 1.0)
            energy = now
        left = np.abs(np.array(band.states())).max()
        rows.append([2 * n, f"{growth:.1e}", f"{began:.2f}", f"{most:.2f}", f"{left:.1e}"])
    print(c.table(rows, ["order", "the first section's energy: largest growth a frame",
                         "largest state when the input stops", "largest output after",
                         "largest state 20,000 frames on"]))
    print()


def main():
    print("Question 9: a band of the filter bank that moves (48 kHz, double)")
    print()
    print("A. One band ramped to a new design under a tone, over 51 tones a move: the two centres and 49 spread from")
    print("   an octave and a half under the lower to as far over the higher. The moved bands are third-octave bands")
    print("   by their edges, the Q's by their centre. 'length' is the ramp's frames, 0 a step. 'jump' is the largest")
    print("   change of the output's envelope from a frame to the next, dB of the tone; 'peak' the most the envelope")
    print("   reaches, dB of the tone, which is 0 at a centre at rest, and the tone it is at; 'over' the most it")
    print("   stands over the louder of the tone's two levels at rest, for tones either design passes at -20 dB or")
    print(f"   more; 'settled' the frames from the new design until the envelope is last further than {NEAR} of the")
    print("   tone from the new design's own, over every tone.")
    print()
    rows = [row for n in ORDERS for row in moved(n)]
    print(c.table(rows, ["move", "order", "length", "jump", "peak", "Hz", "over", "Hz", "settled"]))
    print()
    print("B. Words part way between two designs: the most the band of those words, at rest, passes, dB, over 101")
    print("   parts of the way and 4,000 frequencies; how far along, and where. A design is 0 dB at most. At order 2")
    print("   m1 is k and moves with it, so every part of the way is a band of its own; at any order it is where the")
    print("   two designs' d is one, each section's g then the same share of g0. Then pairs of bands drawn from 20 Hz to 20 kHz")
    print("   and Q 0.35 to 20, 200 of each kind.")
    print()
    section_between()
    print("C. No input, and new words every frame, drawn as in B. With a1 and a2 the row's own, a frame changes a")
    print("   section's ic1^2 + ic2^2 by 4 g (v0 v1 - k v1^2): with v0 = 0 it cannot grow, whatever g and k are.")
    print("   A cascade's later sections are fed by the ones before, so theirs may rise, and then falls.")
    print()
    section_stability()


if __name__ == "__main__":
    main()
