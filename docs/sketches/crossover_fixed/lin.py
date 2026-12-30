# Copyright 2026 Timothy Place
#
# The tree of model.py as matrices, over the words the kernel runs, for peaks.py: throwaway
# (docs/sketches/crossover_fixed). Needs numpy.

import numpy as np

import model


class Shape:
    def __init__(self, bands, order):
        self.bands, self.order = bands, order
        self.ops, self.outs, self.count = model.plan(bands, order)
        self.ks = model.ks_of(order)
        self.size = 2 * model.sections(order, 0, bands - 1)


def system(shape, gs):
    """One frame at the words of `gs`: the matrices of the new memory, of every joint, and of the bands with
    their sum last, each over the memory before and, in the last column, the input. In double, the words exact."""
    size = shape.size
    basis = np.eye(size + 1)
    v = [None] * shape.count
    v[0] = basis[size]
    new = np.empty((size, size + 1))
    joints = []
    words = [model.split_words(g, shape.ks) for g in gs]
    for kind, s, i, at, src, dst, dst_high in shape.ops:
        g, k, a1, a2 = words[s][i]
        g, k, a1, a2 = g / 2.0**26, k / 2.0**26, a1 / 2.0**30, a2 / 2.0**30
        v0 = v[src]
        ic1, ic2 = basis[2 * at], basis[2 * at + 1]
        v1 = a1 * ic1 + a2 * (v0 - ic2)
        v2 = ic2 + g * v1
        new[2 * at] = 2.0 * v1 - ic1
        new[2 * at + 1] = 2.0 * v2 - ic2
        if kind == "low":
            v[dst] = v2
        elif kind == "pass":
            v[dst] = v0 - 2.0 * k * v1
        else:
            v[dst if kind == "high" else dst_high] = v0 - k * v1 - v2
            if kind == "split":
                v[dst] = v2
                joints.append(v[dst_high])
        joints.append(v[dst])
    bands = np.array([v[o] for o in shape.outs])
    return new, np.array(joints), np.vstack([bands, bands.sum(axis=0)])


def memory(shape, gs, left=1.0e-9, most=400000):
    """What an impulse leaves in the memory, by its age, a column an age, until it is `left` of its largest."""
    new, _, _ = system(shape, gs)
    a, x = new[:, :-1], new[:, -1].copy()
    columns, largest = [], 0.0
    while len(columns) < most:
        columns.append(x)
        now = np.abs(x).max()
        largest = max(largest, now)
        if now < left * largest:
            break
        x = a @ x
    return np.array(columns).T


KINDS = ("state", "joint", "band", "sum")


class Best:
    """The most each kind of node was met at: its peak under any input of peak 1, the frame after the move,
    and the weights of every input before it, the held ones by age and then the ones after the move."""

    def __init__(self):
        self.peak = dict.fromkeys(KINDS, 0.0)
        self.frame = dict.fromkeys(KINDS, 0)
        self.weights = dict.fromkeys(KINDS)

    def take(self, kind, frame, weights, now=None):
        totals = np.abs(weights).sum(axis=1)
        if now is not None:
            totals = totals + np.abs(now)
        row = int(totals.argmax())
        if totals[row] > self.peak[kind]:
            self.peak[kind] = float(totals[row])
            self.frame[kind] = frame
            self.weights[kind] = weights[row].copy() if now is None else np.append(weights[row], now[row])

    def look(self, frame, z, system_, inputs=True):
        """Every node of the frame that reads the memory `z`; the memory after it."""
        new, joints, bands = system_
        after = new[:, :-1] @ z
        for kind, weights, now in (("state", after, new[:, -1]), ("joint", joints[:, :-1] @ z, joints[:, -1]),
                                   ("band", bands[:-1, :-1] @ z, bands[:-1, -1]),
                                   ("sum", bands[-1:, :-1] @ z, bands[-1:, -1])):
            self.take(kind, frame, weights, now if inputs else None)
        return after


def later(n):
    """The frames looked at after the first ones, a ninth apart."""
    out = []
    while n < 60000:
        n += max(1, n // 9)
        out.append(n)
    return out


def ramp_gs(before, after, ramp):
    """Each ramping frame's g words and then the goal's, by the kernel's law."""
    if ramp <= 1:
        return [after]
    step = [model.toward_zero((b - a) << 30, ramp) for a, b in zip(before, after)]
    return [[b - ((st * left) >> 30) for b, st in zip(after, step)] for left in range(ramp - 1, 0, -1)] + [after]


def run_through(shape, z, designs, best, at=0):
    """The frames of `designs`, a g list each, every input counted; the memory after them."""
    known = {}
    for n, gs in enumerate(designs):
        key = tuple(gs)
        if key not in known:
            known = dict(list(known.items())[-3:])
            known[key] = system(shape, gs)
        after = best.look(at + n, z, known[key])
        z = np.column_stack([after, known[key][0][:, -1]])
    return z


def move(shape, before, after, ramp=0, held=None, first=16, long=True):
    """The most each kind of node reaches from a rest under any input at `before`, as `after` is set: every frame
    of the ramp and `first` after it, every input counted; then, to 60,000 frames, a frame in ten or so, with the
    inputs that came before those (`long`), a node past its first frames having no more of its own than a rest's."""
    held = memory(shape, before) if held is None else held
    best = Best()
    along = ramp_gs(before, after, ramp)
    z = run_through(shape, held, along + [after] * first, best)
    if long:
        rest = system(shape, after)
        a = rest[0][:, :-1]
        done, powers = len(along) + first, {}
        at = done
        for n in later(first):
            by = len(along) + n - at
            power = np.linalg.matrix_power(a, by) if by not in powers else powers[by]
            z, at = power @ z, len(along) + n
            if np.abs(z).max() < 1.0e-6:
                break
            best.look(at, z, rest, inputs=False)
    return best, held.shape[1]


def turn_gs(designs, held, ramp):
    """Each frame's g words, without end, as `designs` are set by turns from a rest at the first, each held its frames, by
    the kernel's law."""
    goal, step, left, turn = list(designs[0]), [0] * len(designs[0]), 0, 0
    while True:
        now = [b - ((st * left) >> 30) for b, st in zip(goal, step)]
        turn = (turn + 1) % len(designs)
        goal = list(designs[turn])
        step = [model.toward_zero((b - a) << 30, ramp) if ramp else 0 for a, b in zip(now, goal)]
        left = ramp
        for _ in range(held[turn]):
            left = left - 1 if left > 1 else 0
            yield [b - ((st * left) >> 30) for b, st in zip(goal, step)]


def by_turns(shape, designs, held, ramp):
    """The most each kind of node reaches under any input as the designs are set by turns from a rest at the first:
    whole cycles of 64 frames or more until two in a row past the 256th frame change none of it by 0.1 %, or 8,192
    frames; and whether they settled. The 4,096 inputs before the first turn are counted, as climb.cpp counts them, and one
    that has left the memory less than 1e-7 of the largest is let go."""
    z, gs, best = memory(shape, designs[0], 1.0e-6, 4096), turn_gs(designs, held, ramp), Best()
    block = (64 + sum(held) - 1) // sum(held) * sum(held)
    was, still, frames = dict.fromkeys(KINDS, 0.0), 0, 0
    while still < 2 and frames < 8192:
        now = Best()
        z = run_through(shape, z, [next(gs) for _ in range(block)], now, frames)
        left = np.abs(z).max(axis=0)
        z = z[:, left > 1.0e-7 * left.max()]
        frames += block
        same = all(abs(now.peak[k] - was[k]) < 0.001 * was[k] for k in KINDS)
        for k in KINDS:
            if now.peak[k] > best.peak[k]:
                best.peak[k], best.frame[k] = now.peak[k], now.frame[k]
        was, still = now.peak, still + 1 if same and frames >= 256 else 0
    return best, still == 2


def turns_radius(shape, designs, held):
    """The largest eigenvalue's magnitude of what a cycle does to the memory with no input: under 1, what turns reach
    settles. Each section alone loses ic1^2 + ic2^2 at any design, so it is under 1 for any of them."""
    through = np.eye(shape.size)
    for gs, frames in list(zip(designs, held))[1:] + [(designs[0], held[0])]:
        through = np.linalg.matrix_power(system(shape, gs)[0][:, :-1], frames) @ through
    return float(np.abs(np.linalg.eigvals(through)).max())


def signs(weights, ages, frames):
    """The input of peak 1 that makes a row its total, the oldest sample first, silence after what it weighs."""
    out = np.where(weights < 0.0, -1, 1)
    return [int(x) for x in np.concatenate([out[:ages][::-1], out[ages:], np.zeros(max(0, ages + frames - len(out)), int)])]
