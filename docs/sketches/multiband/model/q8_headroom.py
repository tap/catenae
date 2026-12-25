#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Question 8: a first look at fixed point. The headroom every node of a crossover needs.

    model/run.sh q8_headroom

A node's largest value under any input within full scale is the L1 norm of the impulse response
from the input to that node: the sum of its magnitudes, reached by the input of +1 and -1 that
follows the response's signs backward. So the L1 norm, in full scales, is the headroom the node
needs, and log2 of it the bits above the sample's top.

This is double arithmetic, not the fixed-point kernel: it says what a node must hold, not what the
kernel's rounding does. The nodes are those of catenae/detail/svf_kernel.h's frame: v0 (what a
section is handed, its joint), v3 = v0 - ic2, v1, v2, and the two states ic1 and ic2.

The norms depend on where the crossovers are and how close together, not on the family alone:
every figure here is the largest over the layouts run, and none is a bound over every layout.
"""

import math

import numpy as np

import bands
import common as c
from q2_tree import LAYOUT_WORDS, layout

RATE = c.RATE
CORNERS = (5.0, 20.0, 100.0, 1000.0, 4000.0, 10000.0, 20000.0, 23000.0)
FRAMES = 120000                 # what a 5 Hz corner's response still holds after them is printed
ORDER_CORNERS = (20.0, 100.0, 1000.0, 4000.0, 10000.0)
ORDER_FRAMES = 40000
TREE_LAYOUTS = ("octave", "third", "low third", "low sixth", "wide")
TREE_BANDS = (2, 3, 4, 5, 8, 10)
TREE_FRAMES = 40000
NODES = ("v0", "v3", "v1", "v2", "ic1", "ic2")
# catenae/detail/svf_kernel.h: a state saturates at 180/256 of its word and what a section hands
# the next at 64/256, the word holding 256 of the sample's full scales over an int64 (q31, Q4.27)
# and 64 over an int32 (q15). A q15 or q31 sample's full scale is 1; a Q4.27 sample's is 16.
SETTLE = 8000                   # section E: frames of the still filter's response a move is met with
MOVED = 2000                    # and the frames after it
FORMATS = (("q15", 45.0, 16.0, 1.0), ("q31", 180.0, 64.0, 1.0), ("Q4.27, a signal within 1.0", 2880.0, 1024.0, 16.0))


class Tally:
    """The running L1 norm of every node of every section it watches."""

    def __init__(self, sections):
        self.sums = {id(sec): {name: 0.0 for name in NODES} for sec in sections}
        for sec in sections:
            sec.watch = self

    def __call__(self, sec, v0, v3, v1, v2):
        mine = self.sums[id(sec)]
        for name, value in zip(NODES, (v0, v3, v1, v2, sec.ic1, sec.ic2)):
            mine[name] = mine[name] + np.abs(value)

    def of(self, sec):
        return self.sums[id(sec)]


def impulse(step, lanes, frames):
    """Runs an impulse through step(x), a frame of lanes at a time: the L1 norm of each output, and
    of the last output over the last 1,000 frames (what the count of frames leaves out)."""
    sums = None
    tail = 0.0
    for i in range(frames):
        got = step(np.full(lanes, 1.0 if i == 0 else 0.0))
        sums = [np.abs(v) for v in got] if sums is None else [s + np.abs(v) for s, v in zip(sums, got)]
        if i >= frames - 1000:
            tail = tail + np.abs(got[-1])
    return sums, tail


def two_way(fam, corners, frames):
    """Every node's L1 norm for a two-way split at each corner: (rows by section, ports, tail)."""
    g = c.g_of(np.array(corners) / RATE)
    split = c.Split(fam, g, len(corners), c.F64)
    tally = Tally(split.sections())

    def step(x):
        low, high = split.step(x)
        return [low, high, low + high]

    sums, tail = impulse(step, len(corners), frames)
    names = ["shared"] + [f"low {i + 2}" for i in range(len(split.lows))] + [f"high {i + 2}" for i in range(len(split.highs))]
    qs = [sec[1] for sec in fam["path"]]
    qs = qs + qs[1:]
    return [(name, q, tally.of(sec)) for name, q, sec in zip(names, qs, split.sections())], sums, tail


def bits(v):
    return max(0, math.ceil(math.log2(v) - 1e-12))


def section_two_way(worst):
    print("A. A two-way crossover: the L1 norm of every node, in full scales, at corners from 5 Hz to 23 kHz at")
    print(f"   48 kHz, over {FRAMES:,} frames of each impulse response. 'largest' is the largest of the eight and")
    print("   'bits' the whole bits above the sample's top that hold it. 'shared' is the section both sides share;")
    print("   'low 2' the low side's second.")
    print()
    for order in (4, 8):
        fam = c.family(order)
        rows, ports, tail = two_way(fam, CORNERS, FRAMES)
        table = []
        state = joint = 0.0
        for name, q, sums in rows:
            for node in NODES:
                v = sums[node]
                table.append([name, f"{q:.4f}", node] + [f"{x:.3f}" for x in v] + [f"{np.max(v):.3f}", bits(np.max(v))])
                if node in ("ic1", "ic2"):
                    state = max(state, float(np.max(v)))
                if node == "v0":
                    joint = max(joint, float(np.max(v)))
        for name, v in zip(("low port", "high port", "low + high"), ports):
            table.append([name, "", ""] + [f"{x:.3f}" for x in v] + [f"{np.max(v):.3f}", bits(np.max(v))])
        port = max(float(np.max(ports[0])), float(np.max(ports[1])))
        worst[f"LR{order}"]["A, a two-way crossover"] = (state, max(joint, port), port)
        print(f"   LR{order}, its sections in the order Q " + ", ".join(f"{sec[1]:.4f}" for sec in fam["path"]) +
              f" (the sum's |h| over the last 1,000 frames is {np.max(tail):.0e} at most):")
        print(c.table(table, ["section", "Q", "node"] + [f"{hz:g} Hz" for hz in CORNERS] + ["largest", "bits"]))
        print()
    print("   A port's norm is largest where its corner is furthest from the port's own end of the band: the high")
    print("   port's at the lowest corner and the low port's at the highest, each the other's mirror.")
    print()


def section_orders(worst):
    print("B. LR8's sections in each order (two of Q 0.5412 and two of Q 1.3066 a side, the first shared): the")
    print("   largest state, the largest joint and the ports, full scales, the largest over corners of 20 Hz, 100 Hz,")
    print(f"   1 kHz, 4 kHz and 10 kHz, {ORDER_FRAMES:,} frames.")
    print()
    a, b = [sec[1] for sec in c.family(8)["path"][:2]]
    rows = []
    state_all = joint_all = 0.0
    for path in ((a, b, a, b), (a, a, b, b), (a, b, b, a), (b, a, a, b), (b, a, b, a), (b, b, a, a)):
        fam = dict(c.family(8))
        fam["path"] = [("sv", q) for q in path]
        got, ports, _ = two_way(fam, ORDER_CORNERS, ORDER_FRAMES)
        state = max(float(np.max(sums[node])) for _, _, sums in got for node in ("ic1", "ic2"))
        joint = max(float(np.max(sums["v0"])) for _, _, sums in got)
        inner = max(float(np.max(sums[node])) for _, _, sums in got for node in ("v3", "v1", "v2"))
        state_all, joint_all = max(state_all, state), max(joint_all, joint)
        rows.append([", ".join(f"{q:.4f}" for q in path), f"{state:.3f}", f"{joint:.3f}", f"{inner:.3f}",
                     f"{np.max(ports[0]):.3f}", f"{np.max(ports[1]):.3f}", f"{np.max(ports[2]):.3f}"])
    worst["LR8"]["B, the worst order of LR8's sections"] = (state_all, joint_all, None)
    print(c.table(rows, ["order of Q", "largest state", "largest joint", "largest of v3, v1, v2", "low port", "high port",
                         "low + high"]))
    print()


def tree_layout(name, n):
    if name == "low sixth":     # a sixth of an octave apart from 22.4 Hz: closer than any series here asks
        return [bands.edges(bands.exact(3, -17), 3)[1] * bands.G ** (i / 6.0) for i in range(n - 1)]
    return layout(name, n)


def section_tree(worst):
    print("C. The compensated tree by layout:")
    print(LAYOUT_WORDS)
    print("   'low sixth': a sixth of an octave apart from 22.4 Hz up, closer than the question asks, to show the")
    print("   trend. Over every section of the tree (splits and all-passes): the largest state, the largest joint")
    print("   (v0, what a section is handed) and the largest inner node (v3, v1 or v2); the largest band port; and")
    print(f"   the bands' sum. Full scales, over {TREE_FRAMES:,} frames of each impulse response; 'bits' are the port's.")
    print()
    for order in (4, 8):
        fam = c.family(order)
        rows = []
        tails = 0.0
        for n in TREE_BANDS:
            g = [np.array([c.g_of(tree_layout(name, n)[p] / RATE) for name in TREE_LAYOUTS]) for p in range(n - 1)]
            tree = c.Tree(c.tree_shape(0, n), fam, g, len(TREE_LAYOUTS), c.F64)
            tally = Tally(tree.sections())

            def step(x, tree=tree):
                got = tree.step(x)
                return got + [sum(got)]

            sums, tail = impulse(step, len(TREE_LAYOUTS), TREE_FRAMES)
            tails = max(tails, float(np.max(tail)))
            secs = tree.sections()
            for i, name in enumerate(TREE_LAYOUTS):
                state = max(float(tally.of(sec)[node][i]) for sec in secs for node in ("ic1", "ic2"))
                joint = max(float(tally.of(sec)["v0"][i]) for sec in secs)
                inner = max(float(tally.of(sec)[node][i]) for sec in secs for node in ("v3", "v1", "v2"))
                port = max(float(v[i]) for v in sums[:-1])
                total = float(sums[-1][i])
                rows.append([f"LR{order}", n, name, len(secs), f"{state:.2f}", f"{joint:.2f}", f"{inner:.2f}", f"{port:.2f}",
                             bits(port), f"{total:.2f}", bits(total)])
                key = "C, the tree, " + ("a sixth of an octave apart" if name == "low sixth" else "the four layouts asked")
                old = worst[f"LR{order}"].get(key, (0.0, 0.0, 0.0))
                worst[f"LR{order}"][key] = (max(old[0], state), max(old[1], joint, port), max(old[2], port))
        print(c.table(rows, ["family", "bands", "layout", "sections", "largest state", "largest joint", "largest inner node",
                             "largest band port", "bits", "sum", "bits"]))
        print(f"   (the sum's |h| over the last 1,000 frames is {tails:.0e} at most)")
        print()
        ports = {name: max(float(r[7]) for r in rows if r[2] == name) for name in TREE_LAYOUTS}
        print(f"   LR{order}, the largest band port by layout over 2 to 10 bands: "
              + "; ".join(f"{name} {v:.2f} ({bits(v)} bits)" for name, v in ports.items()))
        print()


def across(fam, before, after, ramp, every, frames):
    """The largest any input within full scale makes each node of a tree whose design moves.

    The tree rests at `before` for SETTLE frames and is then sent to `after`, or, where `every` is
    not 0, to `after` and `before` in turn every `every` frames, by a jump or by a ramp of `ramp`
    frames, g linear and every other word derived from it each frame. A lane is an impulse at one
    frame, and at a frame after the move the sum of a node's magnitudes over the lanes is what the
    worst input up to that frame gives it. Before the move the filter is still, so a lane of age a
    holds what one impulse's response holds at age a. Returns the largest state, joint, band's port and
    sum over the frames after the move.
    """
    n = len(before) + 1
    shape = c.tree_shape(0, n)
    one = c.Tree(shape, fam, [np.float64(g) for g in before], 1, c.F64)
    held = []
    for i in range(SETTLE):
        one.step(np.full(1, 1.0 if i == 0 else 0.0))
        held.append([float(w[0]) for sec in one.sections() for w in sec.states()])
    held = np.array(held)[::-1]                              # lane l is the impulse at frame l
    lanes = SETTLE + frames
    tree = c.Tree(shape, fam, [np.float64(g) for g in before], lanes, c.F64)
    sections = tree.sections()
    at = 0
    for sec in sections:
        got = [np.concatenate([held[:, at + j], np.zeros(frames)]) for j in range(len(sec.states()))]
        sec.set_states(got)
        at += len(got)
    most = {"state": 0.0, "joint": 0.0}

    def watch(sec, v0, v3, v1, v2):
        most["state"] = max(most["state"], float(np.sum(np.abs(sec.ic1))), float(np.sum(np.abs(sec.ic2))))
        most["joint"] = max(most["joint"], float(np.sum(np.abs(v0))))

    for sec in sections:
        sec.watch = watch
    # Every section of one crossover shares its g: set by the crossover it belongs to.
    owners = crossovers_of(tree, shape)
    now = np.array(before, dtype=float)
    ends = (np.array(before, dtype=float), np.array(after, dtype=float))
    goal, step, left, side = now, np.zeros_like(now), 0, 0
    port = total = 0.0
    x = np.zeros(lanes)
    for i in range(frames):
        if i == 0 or (every and i % every == 0):
            side = 1 - side
            goal = ends[side]
            left = max(ramp, 1)
            step = (goal - now) / left
        if left:
            left -= 1
            now = goal - step * left
            for p, sec in owners:
                sec.set_g(np.float64(now[p - 1]))
        x[SETTLE + i] = 1.0
        got = tree.step(x)
        x[SETTLE + i] = 0.0
        port = max(port, max(float(np.sum(np.abs(v))) for v in got))
        total = max(total, float(np.sum(np.abs(sum(got)))))
    return most["state"], most["joint"], port, total


def crossovers_of(tree, shape):
    """(crossover, section) for every section of a tree."""
    if shape[0] == "band":
        return []
    _, p, low, high, low_passes, high_passes = shape
    out = [(p, sec) for sec in tree.split.sections()]
    for cp, a in zip(low_passes, tree.low_passes):
        out += [(cp, sec) for sec in a.sections()]
    for cp, a in zip(high_passes, tree.high_passes):
        out += [(cp, sec) for sec in a.sections()]
    return out + crossovers_of(tree.low, low) + crossovers_of(tree.high, high)


def evenly(n, low, high):
    return [c.g_of(low * (high / low) ** (i / (n - 2)) / RATE) for i in range(n - 1)]


def section_moving():
    print("E. A design that moves under the worst input. Sections A to D are of designs at rest. Here a tree at rest is")
    print(f"   sent to another design, and at each of the {MOVED:,} frames after it the worst input within full scale up to")
    print("   that frame is taken: the largest state, joint, band's port and sum, full scales, and beside each what the")
    print("   larger of the two designs reaches at rest. 'usual': 100 to 2000 Hz, evenly in the logarithm, and two")
    print("   octaves above. 'extreme': 30 to 300 Hz, and 2 to 20 kHz. 'up' and 'down' are the direction; 'in turn' the")
    print("   two designs one after the other, every so many frames. A ramp of 0 is a step. A Q4.27 sample's word is 16")
    print("   of a signal within 1.0: a port past 16 saturates on that input.")
    print()
    rows = []
    for order, n, name, low, high in ((4, 4, "usual", (100.0, 2000.0), (400.0, 8000.0)),
                                      (8, 4, "usual", (100.0, 2000.0), (400.0, 8000.0)),
                                      (4, 4, "extreme", (30.0, 300.0), (2000.0, 20000.0)),
                                      (8, 4, "extreme", (30.0, 300.0), (2000.0, 20000.0)),
                                      (4, 10, "extreme", (30.0, 300.0), (2000.0, 20000.0)),
                                      (8, 10, "extreme", (30.0, 300.0), (2000.0, 20000.0))):
        fam = c.family(order)
        a, b = evenly(n, *low), evenly(n, *high)
        still = [0.0] * 4
        for g in (a, b):                    # moved to itself: what the design reaches at rest
            still = [max(x, y) for x, y in zip(still, across(fam, g, g, 0, 0, 1))]
        for what, before, after, every in (("up", a, b, 0), ("down", b, a, 0), ("in turn, 64", a, b, 64),
                                           ("in turn, 480", a, b, 480)):
            for ramp in (0, 64, 480):
                if every and ramp > every:
                    continue
                got = across(fam, before, after, ramp, every, MOVED)
                rows.append([f"LR{order}", n, name, what, ramp]
                            + [f"{x:.2f} ({y:.2f})" for x, y in zip(got, still)] + [f"{16.0 / got[2]:.2f}"])
    print(c.table(rows, ["family", "bands", "designs", "moved", "ramp", "largest state (at rest)", "largest joint (at rest)",
                         "largest band port (at rest)", "sum (at rest)", "Q4.27's 16 / port"]))
    print()


def section_limits(worst):
    print("D. Against the fixed kernel's limits (catenae/detail/svf_kernel.h). A state saturates at 180/256 of its")
    print("   word and what a section hands the next at 64/256; the word holds 256 of the sample's full scales over")
    print("   an int64 (q31 and Q4.27) and 64 over an int32 (q15). So in units of the signal's full scale: a q15 state")
    print("   holds 45 and a joint 16, a q31 state 180 and a joint 64, and a band's port, a q15 or q31 sample, 1. A")
    print("   Q4.27 sample's word is 16 of a signal that stays within 1.0, so for that signal a state holds 2880, a")
    print("   joint 1024 and a port 16. 'largest' is over the rows of the section named; the margin is the limit")
    print("   over it. A port over its limit saturates on the worst input.")
    print()
    rows = []
    for family, found in worst.items():
        for where, (state, joint, port) in found.items():
            for fmt, state_limit, joint_limit, port_limit in FORMATS:
                rows.append([family, where, fmt, f"{state:.2f}", f"{state_limit / state:.1f}", f"{joint:.2f}",
                             f"{joint_limit / joint:.1f}", "-" if port is None else f"{port:.2f}",
                             "-" if port is None else f"{port_limit / port:.2f}"])
    print(c.table(rows, ["family", "largest over", "format", "largest state", "limit / state", "largest joint or port",
                         "limit / joint", "largest port", "limit / port"]))
    print()
    for fmt, state_limit, joint_limit, port_limit in FORMATS:
        asked = [(state_limit / v[0], joint_limit / v[1]) for found in worst.values() for where, v in found.items()
                 if "sixth" not in where]
        print(f"   {fmt}: the least margin over sections A, B and C's four layouts is {min(a for a, _ in asked):.1f} times at a"
              f" state and {min(b for _, b in asked):.1f} times at a joint.")
    print()


def main():
    print("Question 8: fixed point, a first look (48 kHz, double arithmetic)")
    print()
    print("Every figure is the largest over the corners or layouts run. The norms depend on where the crossovers")
    print("are and how close together, so none is a bound over every layout.")
    print()
    worst = {"LR4": {}, "LR8": {}}
    section_two_way(worst)
    section_orders(worst)
    section_tree(worst)
    section_limits(worst)
    section_moving()


if __name__ == "__main__":
    main()
