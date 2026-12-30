# Copyright 2026 Timothy Place
#
# The filter bank and the band meter in fixed point, in exact Python integers: throwaway evidence for CQ's ninth
# pull request (docs/design/multiband.md, section 15). Written from docs/design/svf.md 10.2 to 10.4, 10.7 and
# 10.11 and multiband.md sections 8 and 9, and not from the library's source or from bank.h.
#
#   python3 model.py scenarios     the scenarios kernel.cpp runs too, one a line
#   python3 model.py run           each scenario's digests, the lines `kernel run` prints
#
# Python 3 and nothing else. Every draw is seeded.

import cmath
import math
import random
import sys

ROW, PAIR = 26, 30              # g, k and m1 in Q5.26; a1 and a2 in Q1.30


class Format:
    """A sample's bits, its fraction bits, a state's bits and what the state keeps below the sample's last."""

    def __init__(self, bits, fraction, state, below):
        self.bits, self.fraction, self.state, self.below = bits, fraction, state, below
        self.state_limit = 180 << (state - 9)
        self.joint_limit = 64 << (state - 9)
        self.word = (1 << (state - 1)) - 1
        self.most, self.least = (1 << (bits - 1)) - 1, -(1 << (bits - 1))


FORMATS = {
    "q15": Format(16, 15, 32, 10),
    "q31": Format(32, 31, 64, 24),
    "q4_27": Format(32, 27, 64, 24),
}
METER = FORMATS["q4_27"]        # the meter runs Q4.27's kernel, whatever its input


def rnd(v, n):
    """v / 2^n rounded half up."""
    return (v + (1 << (n - 1))) >> n


def sat(v, least, most):
    return most if v > most else (least if v < least else v)


def pair_of(g, k):
    """a1 by a 32-bit quotient and one Newton step, and a2 = g a1 rounded."""
    divisor = (1 << 52) + g * (g + k)
    r = (1 << 50) // (divisor >> 32)
    a1 = (r * ((1 << 83) - divisor * r)) >> 82
    return a1, rnd(g * a1, ROW)


def band(form, words, memory, v0):
    """One frame of one band: its sample. `words` is [(g, m1, a1, a2)], `memory` [[ic1, ic2]]."""
    last = len(words) - 1
    for s, (g, m1, a1, a2) in enumerate(words):
        ic = memory[s]
        v1 = rnd(a1 * ic[0] + a2 * (v0 - ic[1]), PAIR)
        v2 = sat(rnd((ic[1] << ROW) + g * v1, ROW), -form.word, form.word)
        assert abs(v1) <= form.word
        ic[0] = sat(2 * v1 - ic[0], -form.state_limit, form.state_limit)
        ic[1] = sat(2 * v2 - ic[1], -form.state_limit, form.state_limit)
        if s < last:
            v0 = sat(rnd(m1 * v1, ROW), -form.joint_limit, form.joint_limit)
        else:
            return sat(rnd(m1 * v1, ROW + form.below), form.least, form.most)


def direct_of(row):
    """A section as `y = b (x - x2) + c1 y1 - c2 y2` in Q2.30, and the integer nearest 2 cos w; b cut to what an int64
    holds, since these scenarios' scales are any."""
    g, k, m1 = (v / (1 << ROW) for v in row)
    a1 = 1 / (1 + g * (g + k))
    b, c1, c2 = (round(v * (1 << 30)) for v in (m1 * g * a1, 2 * (1 - g * g) * a1, (1 - g * k + g * g) * a1))
    c1 = min(c1, (1 << 31) - 1)
    return min(b, ((1 << 32) - abs(c1) - abs(c2)) // 2), c1, c2, round(2 * (1 - g * g) / (1 + g * g))


def direct_band(words, memory, x, x2):
    """One frame of one band of that form, in Q4.27. `memory` is [[y1, y2, e1, e2]]."""
    for (b, c1, c2, z), at in zip(words, memory):
        total = b * (x - x2) + c1 * at[0] - c2 * at[1] + z * at[2] - at[3]
        assert -(1 << 63) <= total < 1 << 63
        x, x2 = sat(total >> 30, METER.least, METER.most), at[1]
        at[:] = x, at[0], total % (1 << 30), at[2]
    return x


def derived(row):
    g, k, m1 = row
    return (g, m1) + pair_of(g, k)


def toward_zero(n, d):
    return n // d if n >= 0 else -((-n) // d)


class Moving:
    """The moving form over one list of rows: every word of every section by one count of frames."""

    def __init__(self, rows):
        self.goal = [list(r) for r in rows]
        self.step = [[0, 0, 0] for _ in rows]
        self.left = 0

    def now(self):
        return [[g - ((s * self.left) >> 30) for g, s in zip(goal, step)] for goal, step in zip(self.goal, self.step)]

    def set(self, rows, length):
        if [list(r) for r in rows] == self.goal:
            return
        now = self.now()
        self.goal = [list(r) for r in rows]
        self.step = [[0 if length == 0 else toward_zero((g - n) << 30, length) for g, n in zip(goal, was)]
                     for goal, was in zip(self.goal, now)]
        self.left = length

    def frame(self):
        """The words of the next frame."""
        if self.left > 0:
            self.left -= 1
        return [derived(r) for r in self.now()]


# ---------------------------------------------------------------------------------------------------
# The scenarios

def inputs(form, kind, seed, count, frames):
    """The input's samples, by the generator kernel.cpp has too."""
    out, x, period = [], seed, seed % 97 + 2
    for i in range(count):
        x = (x * 1664525 + 1013904223) & 0xffffffff
        full = (x >> (32 - form.bits)) - (1 << (form.bits - 1))
        f = i * frames // count
        if kind == "noise":
            out.append(full)
        elif kind == "within":
            out.append(full >> 4)
        elif kind == "square":
            out.append(form.most if (f // period) % 2 == 0 else form.least)
        elif kind == "stops":
            out.append(full if 2 * f < frames else 0)
        elif kind == "rings":
            # A square wave at the first section's corner, the seed its step of a 32-bit phase.
            out.append(form.most if (seed * f) >> 31 & 1 else form.least)
        else:
            out.append((x >> 29) - 4)
    return out


KINDS = ("noise", "within", "square", "stops", "quiet", "rings")


def designed(centre, q, count):
    """A band's sections by its centre, in double: d on each section of a pair."""
    g, w = math.tan(math.pi * centre), 1 / q
    out = [(g, w)] if count % 2 else []
    for i in range(count // 2):
        half = math.sin((2 * (count // 2 - 1 - i) + 1) * math.pi / (2 * count))
        a = w * complex(-half, math.sqrt(1 - half * half))
        s = cmath.sqrt(a * a - 4)
        root = (a + (-s if a.real * s.real + a.imag * s.imag < 0 else s)) / 2
        r, k = abs(root), -2 * root.real / abs(root)
        out += [(g / r, k), (g * r, k)]
    return [[round(min(max(x, lo), hi) * (1 << ROW)) for x, lo, hi in ((c, 3.2e-4, 31.8), (k, 0.01, 16), (w, 0.01, 31.9))]
            for c, k in out]


def scenarios():
    draw = random.Random(20261230)
    out = []
    for i in range(432):
        name = ("q15", "q31", "q4_27")[i % 3]
        sections = 1 + (i // 3) % 4
        bands, channels = ((1, 1), (2, 2), (3, 1))[(i // 12) % 3]
        frames = draw.choice((600, 1200, 2400))
        length = draw.choice((0, 1, 2, 7, 64, 480, 700))
        spacing = draw.choice((1, 5, 64, 300, 500))
        a = draw.choice((2715000000, 1 << 31, 715768, 89478, 4096, draw.randrange(4096, 2715000000)))
        designs = []
        for _ in range(2):
            rows = []
            for _ in range(bands):
                if draw.random() < 0.6:
                    rows += designed(math.exp(draw.uniform(math.log(1.1e-4), math.log(0.489))),
                                     math.exp(draw.uniform(math.log(1 / 16), math.log(100))), sections)
                else:
                    rows += [[round(math.exp(draw.uniform(math.log(lo), math.log(hi))))
                              for lo, hi in ((21083, 2140000000), (671089, 1 << 30), (1000, 2147483647))]
                             for _ in range(sections)]
            designs.append(rows)
        kind, seed = KINDS[(i // 36) % 6], draw.randrange(1 << 32)
        if kind == "rings":
            corner = draw.uniform(0.05, 0.47)
            seed, spacing, frames = round(corner * (1 << 32)), 1200, 2400
            designs[0][0][:2] = [round(math.tan(math.pi * corner) * (1 << ROW)), 671089]
        out.append((i, name, sections, bands, channels, frames, length, spacing, a, kind, seed, designs))
    return out


def fold(digest, value):
    return ((digest ^ (value & 0xffffffffffffffff)) * 1099511628211) & 0xffffffffffffffff


def run(scenario):
    i, name, sections, bands, channels, frames, length, spacing, a, kind, seed, designs = scenario
    form = FORMATS[name]
    x = inputs(form, kind, seed, frames * channels, frames)
    moving = Moving(designs[0])
    memory = [[[0, 0] for _ in range(sections)] for _ in range(bands * channels)]
    heard = [[[0, 0] for _ in range(sections)] for _ in range(bands * channels)]
    levels = [0] * (bands * channels)
    up = METER.below + METER.fraction - form.fraction
    outs = meters = 14695981039346656037
    static = [derived(r) for r in designs[0]]
    straight = [direct_of(r) for r in designs[0]]
    kept = [[[0] * 4 for _ in range(sections)] for _ in range(bands * channels)]
    past = [[0, 0] for _ in range(channels)]
    others = outs
    for f in range(frames):
        if f and f % spacing == 0:
            rows = designs[(f // spacing) % 2]
            moving.set(rows, length)
            static = [derived(r) for r in rows]
            straight = [direct_of(r) for r in rows]
        words = moving.frame()
        for b in range(bands):
            for c in range(channels):
                at = b * channels + c
                v = x[f * channels + c]
                outs = fold(outs, band(form, words[b * sections:(b + 1) * sections], memory[at], v << form.below))
                y = band(METER, static[b * sections:(b + 1) * sections], heard[at], v << up)
                levels[at] += (y * y - (levels[at] >> 32)) * a      # units of 2^-86
                taken = v << 12 if form.bits == 16 else v
                others = fold(others, direct_band(straight[b * sections:(b + 1) * sections], kept[at], taken, past[c][1]))
        for c in range(channels):
            v = x[f * channels + c]
            past[c] = [v << 12 if form.bits == 16 else v, past[c][0]]
        if (f + 1) % 480 == 0:
            for m in levels:
                meters = fold(meters, m >> 32)
    for band_memory in memory:
        for ic in band_memory:
            outs = fold(fold(outs, ic[0]), ic[1])
    for m in levels:
        meters = fold(fold(meters, m >> 32), m & 0xffffffff)
    for band_memory in kept:
        for at in band_memory:
            for value in at:
                others = fold(others, value)
    return "%d %s %016x %016x %016x" % (i, name, outs, meters, others)


def lines():
    for s in scenarios():
        head = " ".join(str(x) for x in s[:11])
        yield head + " " + " ".join(str(w) for rows in s[11] for r in rows for w in r + list(direct_of(r)))


if __name__ == "__main__":
    for line in lines() if sys.argv[1:] == ["scenarios"] else map(run, scenarios()):
        print(line, flush=True)
