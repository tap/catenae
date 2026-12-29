# Copyright 2026 Timothy Place
#
# A model of the crossover in Q4.27 in exact integers: throwaway evidence for the crossover's fixed
# point (docs/design/multiband.md section 11). It runs the tree of section 5.3 on the fixed
# state-variable kernel of docs/design/svf.md sections 10.2 to 10.4 and 10.7, written from those
# texts and not from the library's source, beside the same tree in integers of 160 fraction bits.
#
#   python3 model.py MODE, MODE one of
#     scenarios        the scenarios kernel.cpp runs too, one a line, on standard output
#     run              each scenario's digests, the lines `kernel run` prints (agree.sh compares)
#     words            what a corner's words are worth: `g` in Q5.26 against its tangent, the damping of
#                      each pair, and the closest corners whose words differ
#     exact            the error of the bands and of the sum against 160 fraction bits, at rest and in
#                      a ramp, over corners from the lowest to the highest
#     reciprocal       a ramp's `a1` against the exact quotient, over random ramps
#     corners          the words of the corners cost.cpp counts, for CMakeLists.txt
#
# Python 3 and nothing else. Every draw is seeded. peaks.py imports this file.

import math
import random
import struct
import sys

# ---------------------------------------------------------------------------------------------------
# The formats (svf.md 10.2)

ROW = 26        # g, k and the mixes: Q5.26 in int32
PAIR = 30       # a1 and a2: Q1.30 in int32
BELOW = 24      # what a state holds below the sample's last bit
SAMPLE = 27     # Q4.27
STATE = SAMPLE + BELOW          # 1.0 of a signal is 2^51 in a state
FULL = 1 << 55                  # the format's full scale, 16.0, in a state
STATE_LIMIT = 180 * FULL        # the two states saturate here
JOINT_LIMIT = 64 * FULL         # and what a section hands on here
WORD = (1 << 63) - 1
INT32 = (1 << 31) - 1
MOST_RAMP = 1 << 24

ORDERS = (4, 8, 12, 16)


def rnd(v, n):
    """v / 2^n rounded half up."""
    return (v + (1 << (n - 1))) >> n


def sat(v, limit):
    return limit if v > limit else (-limit if v < -limit else v)


def sat32(v):
    return INT32 if v > INT32 else (-INT32 - 1 if v < -INT32 - 1 else v)


def f32(x):
    return struct.unpack("f", struct.pack("f", x))[0]


# ---------------------------------------------------------------------------------------------------
# High precision: integers of F fraction bits

F = 160
ONE = 1 << F


def hp_mul(a, b):
    return (a * b) >> F


def _atan_inverse(n):
    total = term = (ONE << 16) // n
    i, sign = 3, -1
    while term:
        term //= n * n
        total += sign * (term // i)
        i, sign = i + 2, -sign
    return total


PI = (16 * _atan_inverse(5) - 4 * _atan_inverse(239)) >> 16


def hp_sincos(x):
    """sine and cosine of x in [0, pi/2], in F fraction bits, by Taylor's series."""
    s = term = x
    n = 1
    x2 = hp_mul(x, x)
    while term:
        term = -hp_mul(term, x2) // ((n + 1) * (n + 2))
        s += term
        n += 2
    c = term = ONE
    n = 0
    while term:
        term = -hp_mul(term, x2) // ((n + 1) * (n + 2))
        c += term
        n += 2
    return s, c


def hp_tan(frequency):
    """tan(pi f) of a corner f in cycles per sample, a float's exact value."""
    top, bottom = float(frequency).as_integer_ratio()
    s, c = hp_sincos(PI * top // bottom)
    return (s << F) // c


def hp_ks(order):
    """1/Q of each pair of the Butterworth of half the order, the sharpest last."""
    half = order // 2
    out = []
    for i in range(half // 2):
        j = half // 2 - 1 - i
        out.append(2 * hp_sincos(PI * (2 * j + 1) // (2 * half))[0])
    return out


# ---------------------------------------------------------------------------------------------------
# The words

def nearest(x_num, x_den):
    """The integer nearest a positive ratio, a tie to the even one."""
    q, r = divmod(x_num, x_den)
    if 2 * r > x_den or (2 * r == x_den and q & 1):
        q += 1
    return q


def ks_of(order):
    """The k words: constants of the order, so rounded once from their exact values."""
    return [nearest(k << ROW, ONE) for k in hp_ks(order)]


def g_word(frequency):
    """A corner's word as a designer in float makes it: the tangent as a float, then Q5.26."""
    g = f32(hp_tan(f32(frequency)) / ONE)
    top, bottom = g.as_integer_ratio()
    return nearest(top << ROW, bottom)


def divisor(g, k):
    return (1 << (2 * ROW)) + g * (g + k)


def newton(r, d):
    return (r * ((1 << 83) - d * r)) >> 82


def reciprocal(d):
    return newton((1 << 50) // (d >> 32), d)


def a2_of(g, a1):
    return rnd(g * a1, ROW)


def derived(g, k):
    a1 = reciprocal(divisor(g, k))
    return a1, a2_of(g, a1)


def split_words(g, ks):
    return [(g, k) + derived(g, k) for k in ks]


def damping(g, k, a1, a2):
    """1 - a1 - g a2, exactly in 56 fraction bits, and k a2, what the row asks of it."""
    return ((1 << PAIR) - a1) * (1 << ROW) - g * a2, k * a2


# ---------------------------------------------------------------------------------------------------
# The tree (multiband.md 5.3)

def middle(lo, hi):
    return lo + (hi - lo - 1) // 2


def sections(order, lo, hi):
    if lo == hi:
        return 0
    pairs = order // 4
    mid = middle(lo, hi)
    return 2 * (2 * pairs) - 1 + pairs * (hi - lo - 1) + sections(order, lo, mid) + sections(order, mid + 1, hi)


def plan(bands, order):
    """The sections in the order they run: (kind, crossover, pair, memory, from, to, to_high), a value
    a number, 0 the input; and the value each band is."""
    pairs = order // 4
    side = 2 * pairs
    ops = []
    outs = [None] * bands
    count = [1]

    def value():
        count[0] += 1
        return count[0] - 1

    def passes(first, last, at, x):
        for s in range(first, last):
            for i in range(pairs):
                y = value()
                ops.append(("pass", s, i, at, x, y, None))
                x, at = y, at + 1
        return x

    def node(lo, hi, at, x):
        if lo == hi:
            outs[lo] = x
            return
        mid = middle(lo, hi)
        lows = at + 1
        highs = lows + side - 1
        above = highs + side - 1
        below = above + pairs * (hi - mid - 1)
        left = below + pairs * (mid - lo)
        right = left + sections(order, lo, mid)
        low, high = value(), value()
        ops.append(("split", mid, 0, at, x, low, high))
        for kind, first in (("low", lows), ("high", highs)):
            v = low if kind == "low" else high
            for j in range(1, side):
                y = value()
                ops.append((kind, mid, j % pairs, first + j - 1, v, y, None))
                v = y
            if kind == "low":
                low = passes(mid + 1, hi, above, v)
            else:
                high = passes(lo, mid, below, v)
        node(lo, mid, left, low)
        node(mid + 1, hi, right, high)

    node(0, bands - 1, 0, 0)
    return ops, outs, count[0]


# ---------------------------------------------------------------------------------------------------
# A frame

def advance(g, a1, a2, ic, at, v0):
    """svf.md 10.3's frame to its two nodes; `ic` holds 2 values a section."""
    ic1, ic2 = ic[2 * at], ic[2 * at + 1]
    v3 = v0 - ic2
    v1 = rnd(a1 * ic1 + a2 * v3, PAIR)
    v2 = sat(rnd((ic2 << ROW) + g * v1, ROW), WORD)
    ic[2 * at] = sat(2 * v1 - ic1, STATE_LIMIT)
    ic[2 * at + 1] = sat(2 * v2 - ic2, STATE_LIMIT)
    return v1, v2


class Peaks:
    """The largest magnitude met of each kind of node, in a state's units."""

    def __init__(self):
        self.state = self.joint = self.inner = 0
        self.saturated = 0


def fixed_frame(ops, outs, count, words, ic, x, peaks=None):
    """One frame of one channel: the sample x to each band's sample."""
    v = [0] * count
    v[0] = x << BELOW
    for kind, s, i, at, src, dst, dst_high in ops:
        g, k, a1, a2 = words[s][i]
        v0 = v[src]
        v1, v2 = advance(g, a1, a2, ic, at, v0)
        if kind == "low":
            made = v[dst] = sat(v2, JOINT_LIMIT)
            raw = v2
        elif kind == "pass":
            raw = rnd((v0 << ROW) - 2 * k * v1, ROW)
            v[dst] = sat(raw, JOINT_LIMIT)
        else:
            raw = rnd(((v0 - v2) << ROW) - k * v1, ROW)
            v[dst if kind == "high" else dst_high] = sat(raw, JOINT_LIMIT)
            if kind == "split":
                v[dst] = sat(v2, JOINT_LIMIT)
                raw = max(abs(raw), abs(v2))
        if peaks is not None:
            peaks.joint = max(peaks.joint, abs(raw))
            peaks.inner = max(peaks.inner, abs(v1), abs(v2), abs(v0) + 0)
            peaks.state = max(peaks.state, abs(ic[2 * at]), abs(ic[2 * at + 1]))
            peaks.saturated += abs(raw) > JOINT_LIMIT or max(abs(ic[2 * at]), abs(ic[2 * at + 1])) == STATE_LIMIT
    return [sat32(rnd(v[o], BELOW)) for o in outs]


def band_sum(bands):
    return sat32(sum(bands))


def hp_frame(ops, outs, count, words, ic, x):
    """The same frame in F fraction bits, unlimited."""
    v = [0] * count
    v[0] = x
    for kind, s, i, at, src, dst, dst_high in ops:
        g, k, a1, a2 = words[s][i]
        v0 = v[src]
        ic1, ic2 = ic[2 * at], ic[2 * at + 1]
        v1 = (a1 * ic1 + a2 * (v0 - ic2)) >> F
        v2 = ic2 + ((g * v1) >> F)
        ic[2 * at] = 2 * v1 - ic1
        ic[2 * at + 1] = 2 * v2 - ic2
        if kind == "low":
            v[dst] = v2
        elif kind == "pass":
            v[dst] = v0 - ((2 * k * v1) >> F)
        else:
            v[dst if kind == "high" else dst_high] = v0 - ((k * v1) >> F) - v2
            if kind == "split":
                v[dst] = v2
    return [v[o] for o in outs]


def hp_words(words):
    """The fixed words themselves in F fraction bits."""
    return [[(g << (F - ROW), k << (F - ROW), a1 << (F - PAIR), a2 << (F - PAIR)) for g, k, a1, a2 in s] for s in words]


def hp_split(g, ks):
    """The words of an exact g."""
    out = []
    for k in ks:
        a1 = (ONE * ONE) // (ONE + hp_mul(g, g + k))
        out.append((g, k, a1, hp_mul(g, a1)))
    return out


# ---------------------------------------------------------------------------------------------------
# The ramp (svf.md 10.7, multiband.md 5.4)

def toward_zero(n, d):
    return n // d if n >= 0 else -((-n) // d)


class Stage:
    """The moving form, one channel: set_design() between calls, run() a call."""

    def __init__(self, bands, order, gs, ramp=0):
        self.ops, self.outs, self.count = plan(bands, order)
        self.ks = ks_of(order)
        self.design, self.ramp = list(gs), ramp
        self.goal = list(gs)
        self.step = [0] * (bands - 1)
        self.remaining = 0
        self.words = [split_words(g, self.ks) for g in gs]
        self.seed = [[(a1, divisor(g, k)) for g, k, a1, _ in s] for s in self.words]
        self.ic = [0] * (2 * sections(order, 0, bands - 1))
        self.quotients = self.frames = 0
        self.peaks = None
        self.resting = True

    def set_design(self, gs, ramp):
        self.design, self.ramp = list(gs), ramp

    def g_at(self, s, remaining):
        return self.goal[s] - ((self.step[s] * remaining) >> 30)

    def _start(self):
        ramp = min(self.ramp, MOST_RAMP)
        now = [self.g_at(s, self.remaining) for s in range(len(self.goal))]
        self.goal = list(self.design)
        self.remaining = ramp
        self.step = [toward_zero((to - at) << 30, ramp) if ramp else 0 for at, to in zip(now, self.goal)]
        for s, g in enumerate(now):
            # The frame before's a1 is what the last frame ran; its divisor is that of its words.
            self.seed[s] = [(self.words[s][i][2], divisor(g, k)) for i, k in enumerate(self.ks)]

    def _ramp_words(self):
        for s in range(len(self.goal)):
            g = self.g_at(s, self.remaining)
            row = []
            for i, k in enumerate(self.ks):
                d = divisor(g, k)
                a1, before = self.seed[s][i]
                if abs(d - before) <= before >> 8:
                    a1 = newton(newton(a1, d), d)
                else:
                    a1 = reciprocal(d)
                    self.quotients += 1
                self.seed[s][i] = (a1, d)
                row.append((g, k, a1, a2_of(g, a1)))
            self.words[s] = row

    def run(self, xs):
        if xs and self.goal != self.design:
            self._start()
            self.resting = False
        out = []
        for x in xs:
            if self.remaining > 1:
                self.remaining -= 1
                self._ramp_words()
                self.frames += 1
            elif not self.resting:
                # The ramp's last frame, or a jump's first, runs the design's own words.
                self.remaining = 0
                self.words = [split_words(g, self.ks) for g in self.goal]
                self.resting = True
            out.append(fixed_frame(self.ops, self.outs, self.count, self.words, self.ic, x, self.peaks))
        return out


# ---------------------------------------------------------------------------------------------------
# Scenarios

def noise(seed):
    """The scenarios' generator: x <- x 1664525 + 1013904223 modulo 2^32, read as an int32."""
    while True:
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        yield seed - (1 << 32) if seed >> 31 else seed


def scenario_input(kind, shift, seed, frames):
    draw = noise(seed)
    out = []
    for n in range(frames):
        x = next(draw)
        if kind == "square":
            x = INT32 if (n // 24) % 2 == 0 else -INT32 - 1
        elif kind == "alternate":
            x = INT32 if n % 2 == 0 else -INT32 - 1
        elif kind == "silence":
            x = x if n < frames // 4 else 0
        out.append(x >> shift)
    return out


def layouts(bands):
    """Corners of several layouts, in cycles per sample."""
    n = bands - 1

    def spread(low, high):
        return [low * (high / low) ** (i / max(1, n - 1)) for i in range(n)]

    return {
        "wide": spread(100 / 48000, 10000 / 48000),
        "low": spread(1.0e-4, 1.0e-4 * 1.3 ** max(1, n - 1)),
        "all": spread(1.0e-4, 0.49),
        "top": [0.49 - 2.0e-4 * (n - 1 - i) for i in range(n)],
        "crowd": [0.49 - 1.0e-6 * (n - 1 - i) for i in range(n)],
    }


def scenarios():
    """name, bands, order, input kind, shift, seed, then calls of (frames, ramp, g words)."""
    draw = random.Random(1)
    out = []
    for order in ORDERS:
        for bands in range(2, 17):
            if order > 8 and bands not in (2, 3, 5, 10, 16):
                continue
            made = {name: [g_word(f) for f in corners] for name, corners in layouts(bands).items()}
            frames = 240 if bands > 6 else 480
            for name, to in (("wide", "low"), ("top", "wide"), ("low", "all"), ("all", "top")):
                for ramp in (0, 1, 100, 4096):
                    kind = draw.choice(("noise", "noise", "square", "silence"))
                    shift = draw.choice((0, 4, 9))
                    calls = [(frames, 0, made[name]), (37, ramp, made[to]), (frames, ramp, made[to]),
                             (61, ramp, made[name]), (frames, 64, made["wide"])]
                    out.append((f"lr{order}_{bands}_{name}_{to}_{ramp}", bands, order, kind, shift,
                                draw.randrange(1 << 32), calls))
            # An input that fills Q4.27, at the Nyquist frequency, from the corners that hold it best: past the
            # limits of the joints and, from 4 bands, of the states.
            for to in ("low", "all"):
                calls = [(200, 0, made["crowd"]), (37, 0, made[to]), (200, 0, made["crowd"]), (100, 64, made[to])]
                out.append((f"lr{order}_{bands}_crowd_{to}_full", bands, order, "alternate", 0, 0, calls))
    return out


def print_scenarios():
    for name, bands, order, kind, shift, seed, calls in scenarios():
        text = " ".join(f"{n} {ramp} {' '.join(str(g) for g in gs)}" for n, ramp, gs in calls)
        print(name, bands, order, kind, shift, seed, len(calls), text)


def fold(digest, value):
    return ((digest ^ (value & 0xFFFFFFFFFFFFFFFF)) * 1099511628211) & 0xFFFFFFFFFFFFFFFF


def run_scenarios():
    for name, bands, order, kind, shift, seed, calls in scenarios():
        stage = Stage(bands, order, calls[0][2])
        xs = scenario_input(kind, shift, seed, sum(n for n, _, _ in calls))
        out = sums = state = 14695981039346656037
        at = 0
        for n, ramp, gs in calls:
            stage.set_design(gs, ramp)
            for frame in stage.run(xs[at:at + n]):
                for y in frame:
                    out = fold(out, y)
                sums = fold(sums, band_sum(frame))
            at += n
        for v in stage.ic:
            state = fold(state, v)
        print(f"{name} out {out:016x} sum {sums:016x} state {state:016x}")


# ---------------------------------------------------------------------------------------------------
# What the words are worth

def words_mode():
    print("A corner's word, Q5.26, as a designer in float makes it, against the exact tangent of the float corner")
    print("   corner (cycles)      g word   error of g, parts      cents")
    for f in (1.0e-4, 2.0e-4, 5.0e-4, 1.0e-3, 0.01, 0.1, 0.25, 0.4, 0.49):
        g = g_word(f)
        exact = hp_tan(f32(f)) / ONE
        rel = g / (1 << ROW) / exact - 1.0
        print(f"   {f:15.5g} {g:11d} {rel:19.3e} {1200 * math.log2(1 + rel):10.2e}")
    print()
    print("The words' damping, 1 - a1 - g a2, over k a2, which is what the row asks (the designer refuses past an eighth)")
    print("   order  pair      1/Q       1e-4      1e-3      0.01       0.1      0.25      0.49")
    for order in ORDERS:
        for i, k in enumerate(ks_of(order)):
            cells = []
            for f in (1.0e-4, 1.0e-3, 0.01, 0.1, 0.25, 0.49):
                g = g_word(f)
                half, asked = damping(g, k, *derived(g, k))
                cells.append(half / asked - 1.0)
            print(f"   LR{order:<4d} {i:4d} {k / (1 << ROW):8.5f} " + " ".join(f"{c:9.1e}" for c in cells))
    worst = {}
    draw = random.Random(2)
    for order in ORDERS:
        ks = ks_of(order)
        for _ in range(20000):
            g = g_word(1.0e-4 * 4900.0 ** draw.random())
            for k in ks:
                half, asked = damping(g, k, *derived(g, k))
                worst[order] = max(worst.get(order, 0.0), abs(half / asked - 1.0))
    print("   the worst over 20,000 corners drawn log-evenly: " + ", ".join(f"LR{o} {w:.1e}" for o, w in worst.items()))
    print()
    print("The closest two corners whose words differ, and how close two float corners may stand")
    print("   corner      one word is, parts   one float step of the corner is, parts   the coarser")
    for f in (1.0e-4, 1.0e-3, 0.01, 0.1, 0.4, 0.49):
        a = f32(f)
        bits = struct.unpack("I", struct.pack("f", a))[0]
        b = struct.unpack("f", struct.pack("I", bits + 1))[0]
        word, step = 1.0 / g_word(f), b / a - 1.0
        print(f"   {f:7.4g} {word:20.2e} {step:35.2e}          {'the word' if word > step else 'the float'}")


# ---------------------------------------------------------------------------------------------------
# The error against 160 fraction bits

def decibels(x):
    return 20.0 * math.log10(x) if x > 0 else float("-inf")


def compare(stage, moves, xs, settle):
    """The largest and rms error over frames from `settle`, in Q4.27's last bit, of the bands and of the
    sum, against the words the stage ran and against the exact corners' own. `moves` holds
    (frame, g words, exact g, ramp)."""
    ks = hp_ks(4 * len(stage.ks))
    bands = len(stage.outs)
    own_ic, ideal_ic = [0] * len(stage.ic), [0] * len(stage.ic)
    lsb = 1 << (F - SAMPLE)
    stats = {}
    exact_goal, exact_step, left = None, None, 0
    pending = dict((at, rest) for at, *rest in moves)
    for n, x in enumerate(xs):
        if n in pending:
            gs, exact, ramp = pending[n]
            now = [g + st * left for g, st in zip(exact_goal, exact_step)] if exact_goal else exact
            if exact_goal:
                stage.set_design(gs, ramp)
            exact_goal, left = exact, ramp if exact_goal else 0
            exact_step = [(a - g) // ramp if ramp else 0 for a, g in zip(now, exact)]
        out = stage.run([x])[0]
        left = max(0, left - 1)
        own = hp_frame(stage.ops, stage.outs, stage.count, hp_words(stage.words), own_ic, x << (F - SAMPLE))
        exact_words = [hp_split(g + st * left, ks) for g, st in zip(exact_goal, exact_step)]
        ideal = hp_frame(stage.ops, stage.outs, stage.count, exact_words, ideal_ic, x << (F - SAMPLE))
        if n < settle:
            continue
        for against, y in (("own", own), ("ideal", ideal)):
            errors = [abs((o << (F - SAMPLE)) - v) / lsb for o, v in zip(out, y)]
            whole = abs((band_sum(out) << (F - SAMPLE)) - sum(y)) / lsb
            for what, e in ((against + " band", max(errors)), (against + " sum", whole)):
                most, squares, count = stats.get(what, (0.0, 0.0, 0))
                stats[what] = (max(most, e), squares + e * e, count + 1)
    return {k: (m, math.sqrt(s / c)) for k, (m, s, c) in stats.items()}


def exact_mode():
    print("The stage against the same tree in integers of 160 fraction bits, noise of peak 1.0, 1,500 frames, in Q4.27's")
    print("last bit: 'own' over the words the stage runs, 'ideal' over the exact tangents of the same float corners")
    print("   'band' is the worst band at each frame. largest (rms)")
    print("   order bands  layout  how                 own band          own sum        ideal band         ideal sum")
    draw = noise(3)
    xs = [next(draw) >> 4 for _ in range(1500)]
    for order in ORDERS:
        for bands in ((2, 4, 10) if order <= 8 else (2, 4)):
            sets = layouts(bands)
            for name in ("low", "wide", "all"):
                corners = sets[name]
                gs, exact = [g_word(f) for f in corners], [hp_tan(f32(f)) for f in corners]
                up = [min(0.489 - 1.0e-3 * (bands - i), f * 2.0) for i, f in enumerate(corners)]
                gs2, exact2 = [g_word(f) for f in up], [hp_tan(f32(f)) for f in up]
                for how, moves in (("at rest", [(0, gs, exact, 0)]),
                                   ("ramping 1,000", [(0, gs, exact, 0), (400, gs2, exact2, 1000)])):
                    r = compare(Stage(bands, order, gs), moves, xs, 400)
                    cells = " ".join(f"{r[w][0]:9.3g} ({r[w][1]:7.2g})" for w in ("own band", "own sum", "ideal band", "ideal sum"))
                    print(f"   LR{order:<3d} {bands:5d} {name:>7s}  {how:14s} {cells}", flush=True)


def corners_mode():
    for hertz in ([1000.0], [100.0, 8000.0], [100.0, 894.4271909999159, 8000.0],
                  [100.0, 430.8869380063767, 1856.635533445111, 8000.0]):
        n = len(hertz) + 1
        for name, up in (("g", 1.0), ("up", 1.2599210498948732)):
            print(f"set(_{name}_{n} {','.join(str(g_word(f * up / 48000.0)) for f in hertz)})")


def reciprocal_mode():
    draw = random.Random(4)
    print("A ramp's a1 against the exact quotient, in Q1.30's last bit, random ramps of 1 to 16,384 frames between corners")
    print("   drawn log-evenly from 1e-4 to 0.49, 60 ramps an order, up to 1,500 frames of each")
    for order in ORDERS:
        ks = ks_of(order)
        worst, most, frames, quotients, alone, bits = 0.0, 0.0, 0, 0, 0.0, 0
        for _ in range(60):
            a, b = (g_word(1.0e-4 * 4900.0 ** draw.random()) for _ in range(2))
            ramp = max(2, round(2.0 ** draw.uniform(0.0, 14.0)))
            step = toward_zero((b - a) << 30, ramp)
            seeds = [(reciprocal(divisor(a, k)), divisor(a, k)) for k in ks]
            for left in range(ramp - 1, max(0, ramp - 1501), -1):
                g = b - ((step * left) >> 30)
                for i, k in enumerate(ks):
                    d = divisor(g, k)
                    a1, before = seeds[i]
                    if abs(d - before) <= before >> 8:
                        a1 = newton(newton(a1, d), d)
                    else:
                        a1, quotients = reciprocal(d), quotients + 1
                    seeds[i] = (a1, d)
                    error = ((1 << 114) // d - (a1 << 32)) / (1 << 32)
                    worst, most = max(worst, error), min(most, error)
                    frames += 1
                    other = reciprocal(d)
                    alone = max(alone, ((1 << 114) // d - (other << 32)) / (1 << 32))
                    bits += other != a1
        print(f"   LR{order:<3d} {frames:7d} words, {quotients:6d} by the quotient: below the exact by {most:.3f} to {worst:.3f};"
              f" the quotient alone by up to {alone:.3f}, another word in {bits}")


MODES = {"scenarios": print_scenarios, "run": run_scenarios, "words": words_mode, "exact": exact_mode,
         "reciprocal": reciprocal_mode, "corners": corners_mode}

if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.argv[1] not in MODES:
        sys.exit("usage: python3 model.py " + "|".join(MODES))
    MODES[sys.argv[1]]()
