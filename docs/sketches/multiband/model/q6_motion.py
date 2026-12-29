#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 6: a crossover that moves, by a step and by a ramp; and a bank's band stepped in Q.

    model/run.sh q6_motion

A two-way crossover at LR4 and LR8, its sum low + high, in double at 48 kHz. A step replaces the
design under the memory: from one frame to the next every section reads the new g, its two states
as they were. A ramp moves g linearly, frame r of R reading g_old + (g_new - g_old) r / R, a1 and
a2 derived from it every frame, every section of the crossover reading the same g.

A tone is complex, exp(j w n), so the output over the tone is the envelope: its magnitude is the
level a real tone of any phase can reach, and its change from one frame to the next is the
discontinuity. Noise is white and of unit variance: the output's variance comes exactly from the
states' covariance, carried through each frame's own matrices (common.transition).
"""

import math

import numpy as np
from scipy import linalg

import bank
import common as c

RATE = c.RATE
CORNERS = (100.0, 1000.0, 4000.0)
MOVES = (("6 % up", 1.06), ("octave up", 2.0), ("octave down", 0.5))
POLICIES = (0, 48, 480, 4800)                  # 0 is the step
SPREAD = np.exp(np.linspace(-3.0, 3.0, 49) * math.log(2.0))   # 49 tones, three octaves either side
PRE, POST = 12000, 16000
WITHIN = 0.1


def policy_name(r):
    return "step" if r == 0 else f"ramp {r}"


def g_at(n, g_old, g_new, ramp):
    """Every scenario's g at frame n after the change (n = 0 the first frame that differs)."""
    done = np.where(ramp > 0, np.minimum((n + 1.0) / np.maximum(ramp, 1), 1.0), 1.0)
    return g_old + (g_new - g_old) * done


def settle(level):
    """Frames after the change until `level` (dB about its new rest, [frames, lanes]) stays within WITHIN."""
    out = np.abs(level) > WITHIN
    last = np.where(out.any(axis=0), out.shape[0] - np.argmax(out[::-1], axis=0), 0)
    return last


def crossover(order):
    fam = c.family(order)
    scenarios = [(hz, name, ratio, r) for hz in CORNERS for name, ratio in MOVES for r in POLICIES]
    count = len(scenarios)
    old = np.array([s[0] for s in scenarios])
    new = np.array([s[0] * s[2] for s in scenarios])
    ramp = np.array([s[3] for s in scenarios], dtype=float)
    g_old, g_new = np.tan(c.PI * old / RATE), np.tan(c.PI * new / RATE)
    # Tones: lane 0 the old corner, lane 1 the new, then 49 about their geometric mean.
    tone = np.concatenate([old[:, None], new[:, None], np.sqrt(old * new)[:, None] * SPREAD[None, :]], axis=1) / RATE
    per = tone.shape[1]
    lanes = count * per
    w = 2.0 * c.PI * tone.reshape(lanes)
    split = c.Split(fam, np.repeat(g_old, per), lanes, c.C128)
    probe = c.Split(fam, g_old[:, None], (count, len(c.Split(fam, 1.0, 1, c.F64).states()) + 1), c.F64)
    for n in range(-PRE, 0):
        low, high = split.step(np.exp(1j * w * n))
    last = (low + high) * np.exp(-1j * w * -1)
    at_rest = float(np.max(np.abs(c.db(last))))
    a, b, cc, d = c.transition(probe, lambda x: sum(probe.step(x)), count)
    p = np.stack([linalg.solve_discrete_lyapunov(a[i], np.outer(b[i], b[i])) for i in range(count)])
    frames = int(np.max(ramp)) + POST
    env = np.empty((frames, lanes), dtype=complex)
    jump = np.empty((frames, lanes))
    power = np.empty((frames, count))
    for n in range(frames):
        g = g_at(n, g_old, g_new, ramp)
        split.set_g(np.repeat(g, per))
        low, high = split.step(np.exp(1j * w * n))
        env[n] = (low + high) * np.exp(-1j * w * n)
        jump[n] = np.abs(env[n] - last)
        last = env[n]
        probe.set_g(g[:, None])
        a, b, cc, d = c.transition(probe, lambda x: sum(probe.step(x)), count)
        power[n], p = c.covariance_step(p, a, b, cc, d)
    level = c.db(env)
    noise = 10.0 * np.log10(power)
    took = settle(level).reshape(count, per)
    level = level.reshape(frames, count, per)
    step = c.db(np.max(jump, axis=0)).reshape(count, per)
    high_, low_ = np.max(level, axis=0), np.min(level, axis=0)
    noise_took = settle(noise)
    rows = []
    for i, (hz, name, _, r) in enumerate(scenarios):
        cells = [f"{hz:g}", name, policy_name(r)]
        for lane in (0, 1):
            cells += [f"{step[i, lane]:.1f}", f"{high_[i, lane]:+.2f}", f"{low_[i, lane]:+.2f}", int(took[i, lane])]
        rest = slice(2, per)
        top, bottom = 2 + int(np.argmax(high_[i, rest])), 2 + int(np.argmin(low_[i, rest]))
        cells += [f"{np.max(step[i, rest]):.1f}", f"{high_[i, top]:+.2f}", f"{tone[i, top] * RATE:.0f}",
                  f"{low_[i, bottom]:+.2f}", f"{tone[i, bottom] * RATE:.0f}", int(np.max(took[i, rest]))]
        cells += [f"{np.max(noise[:, i]):+.3f}", f"{np.min(noise[:, i]):+.3f}", int(noise_took[i])]
        rows.append(cells)
    return rows, at_rest, float(np.max(np.abs(noise[-1])))


def section_crossover():
    head = ["corner, Hz", "move", "how", "old corner: step", "max", "min", "frames", "new corner: step", "max", "min",
            "frames", "49 tones: step", "max", "at, Hz", "min", "at, Hz", "frames", "noise: max", "min", "frames"]
    for order in (4, 8):
        rows, at_rest, at_end = crossover(order)
        print(f"   LR{order} (before the change every tone's sum is within {at_rest:.0e} dB of 0; "
              f"{POST} frames after the move ends the noise is within {at_end:.0e} dB):")
        print(c.table(rows, head))
        print()


def band_q():
    """One band of the bank stepped between Q 20 and Q 5, by section count."""
    rows = []
    for n in (1, 2, 3):
        scenarios = [(hz, q0, q1) for hz in CORNERS for q0, q1 in ((20.0, 5.0), (5.0, 20.0))]
        count = len(scenarios)
        before = [bank.sections(*bank.from_q(hz / RATE, q0), n) for hz, q0, _ in scenarios]
        after = [bank.sections(*bank.from_q(hz / RATE, q1), n) for hz, _, q1 in scenarios]
        # Tones: the centre, then the new band's two edges.
        tone = np.array([[hz / RATE, *bank.edges_of(*bank.from_q(hz / RATE, q1))] for hz, _, q1 in scenarios])
        per = tone.shape[1]
        lanes = count * per
        w = 2.0 * c.PI * tone.reshape(lanes)

        def spread(designs, shape):
            return [tuple(np.repeat(word, per) if shape is None else word[:, None] for word in sec)
                    for sec in bank.stacked(designs)]

        band = bank.Band(spread(before, None), lanes, c.C128)
        probe = bank.Band(spread(before, 1), (count, 2 * n + 1), c.F64)
        pre, post = 40000, 40000
        for i in range(-pre, 0):
            y = band.step(np.exp(1j * w * i))
        last = y * np.exp(-1j * w * -1)
        a, b, cc, d = c.transition(probe, probe.step, count)
        p = np.stack([linalg.solve_discrete_lyapunov(a[i], np.outer(b[i], b[i])) for i in range(count)])
        band.set(spread(after, None))
        probe.set(spread(after, 1))
        a, b, cc, d = c.transition(probe, probe.step, count)
        rest = np.stack([linalg.solve_discrete_lyapunov(a[i], np.outer(b[i], b[i])) for i in range(count)])
        rest_power = np.einsum("si,sij,sj->s", cc, rest, cc) + d * d
        want = np.array([[abs(bank.response(after[i], np.array([f]))[0]) for f in tone[i]] for i in range(count)])
        env = np.empty((post, lanes), dtype=complex)
        jump = np.empty((post, lanes))
        power = np.empty((post, count))
        for i in range(post):
            y = band.step(np.exp(1j * w * i))
            env[i] = y * np.exp(-1j * w * i)
            jump[i] = np.abs(env[i] - last)
            last = env[i]
            power[i], p = c.covariance_step(p, a, b, cc, d)
        level = (c.db(env) - c.db(want.reshape(lanes))[None, :])
        took = settle(level).reshape(count, per)
        level = level.reshape(post, count, per)
        step = c.db(np.max(jump, axis=0)).reshape(count, per)
        noise = 10.0 * np.log10(power / rest_power[None, :])
        noise_took = settle(noise)
        for i, (hz, q0, q1) in enumerate(scenarios):
            cells = [2 * n, f"{hz:g}", f"{q0:g} to {q1:g}", f"{step[i, 0]:.1f}", f"{np.max(level[:, i, 0]):+.2f}",
                     f"{np.min(level[:, i, 0]):+.2f}", int(took[i, 0]),
                     f"{np.max(level[:, i, 1:]):+.2f}", f"{np.min(level[:, i, 1:]):+.2f}", int(np.max(took[i, 1:])),
                     f"{np.max(noise[:, i]):+.2f}", f"{np.min(noise[:, i]):+.2f}", int(noise_took[i])]
            rows.append(cells)
    print(c.table(rows, ["order", "centre, Hz", "Q", "tone at centre: step", "max", "min", "frames",
                         "tones at the new edges: max", "min", "frames", "noise: max", "min", "frames"]))
    print()


def band_gain():
    """One section stepped in Q, its mix at the output and at the input, by tone."""
    centre = 1000.0
    pairs = ((20.0, 5.0), (5.0, 20.0), (200.0, 20.0), (200.0, 0.5), (100.0, 1.0))
    places = (1.0, 1.025, 0.9, 1.1, 0.5, 2.0)
    scenarios = [(q0, q1) for q0, q1 in pairs]
    count, per = len(scenarios), len(places)
    lanes = count * per
    before = [bank.sections(*bank.from_q(centre / RATE, q0), 1) for q0, _ in scenarios]
    after = [bank.sections(*bank.from_q(centre / RATE, q1), 1) for _, q1 in scenarios]
    tone = np.array([[centre * place / RATE for place in places] for _ in scenarios])
    w = 2.0 * c.PI * tone.reshape(lanes)

    def spread(designs):
        return [tuple(np.repeat(word, per) for word in sec) for sec in bank.stacked(designs)]

    want = np.array([[abs(bank.response(after[i], np.array([f]))[0]) for f in tone[i]] for i in range(count)])
    pre, post = 120000, 60000        # a Q of 200 at 1 kHz falls by e every 3,056 frames
    got = {}
    for at_input in (False, True):
        band = bank.Band(spread(before), lanes, c.C128, at_input)
        for i in range(-pre, 0):
            band.step(np.exp(1j * w * i))
        band.set(spread(after))
        env = np.empty((post, lanes), dtype=complex)
        for i in range(post):
            env[i] = band.step(np.exp(1j * w * i)) * np.exp(-1j * w * i)
        level = c.db(env) - c.db(want.reshape(lanes))[None, :]
        got[at_input] = (np.max(level, axis=0).reshape(count, per), np.min(level, axis=0).reshape(count, per),
                         settle(level).reshape(count, per))
    rows = []
    for i, (q0, q1) in enumerate(scenarios):
        for j, place in enumerate(places):
            cells = [f"{q0:g} to {q1:g}", f"{20.0 * math.log10(q0 / q1):+.2f}", f"{centre * place:g}"]
            for at_input in (False, True):
                high, low, took = got[at_input]
                cells += [f"{high[i, j]:+.2f}", f"{low[i, j]:+.2f}", int(took[i, j])]
            rows.append(cells)
    print(c.table(rows, ["Q", "20 log10(Q old / Q new), dB", "tone, Hz", "mix at the output: max", "min", "frames",
                         "mix at the input: max", "min", "frames"]))
    print()


def main():
    print("Question 6: motion (48 kHz, double)")
    print()
    print("A. A two-way crossover moved, its sum. 'step' is the largest change of the tone's envelope from one frame")
    print("   to the next, dB against the tone (the discontinuity); 'max' and 'min' the highest and lowest the")
    print("   envelope's level goes from the change on, dB against the tone (the sum is 0 dB at rest, before and")
    print(f"   after); 'frames' how many frames after the change began the level is last more than {WITHIN} dB from 0.")
    print("   Tones: at the old corner, at the new one, and the worst of 49 tones spread three octaves either side")
    print("   of the two corners' geometric mean, with the tone at which the highest and the lowest level fall.")
    print("   Noise: white; the output's power against the input's, each frame.")
    print("   'how': 'step' replaces the design under the memory; 'ramp R' moves g linearly over R frames.")
    print()
    section_crossover()
    print("B. One band of the bank, a Butterworth band-pass from a centre and a Q on one, two or three sections,")
    print("   its design stepped from Q 20 to Q 5 and from Q 5 to Q 20 under its memory (a vocoder's Q, live).")
    print("   Levels are against the new design's own gain at the tone, and the noise's against the new design's")
    print("   own output power; 'frames' as above.")
    print()
    band_q()
    print("C. Why the centre jumps, and where the gain stands. One section at 1 kHz stepped in Q under its memory.")
    print("   Its band output at the centre is the input times Q, and the mix d = 1 / Q brings it back to 0 dB; the")
    print("   state holds the old Q's level, so with the mix at the section's output (the kernel's place for a mix) a")
    print("   tone at the centre starts 20 log10(Q old / Q new) from its new level. With the gain at the section's")
    print("   input instead the state already holds the level and a tone at the centre does not move; a tone off")
    print("   the centre, whose gain is not the same in the two designs, moves either way. Levels against the new")
    print("   design's own gain at the tone; 'frames' as above. The band is at rest under the old design first.")
    print()
    band_gain()


if __name__ == "__main__":
    main()
