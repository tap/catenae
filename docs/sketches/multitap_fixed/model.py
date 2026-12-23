# Copyright 2026 Timothy Place
#
# A model of multitap in q15, q31 and Q4.27: throwaway evidence for the design of its fixed point
# (docs/design/taps.md section 5, H17). It is the stage in exact Python integers, written from that
# section and from the requirements it names (CAT-DELAY-LINE-024, 025, 027, 028 for a tap at rest,
# CAT-FEEDBACK-DELAY-027 and 031 for a tap's glide, taps.md 4.2 to 4.4 for the design, the two orders
# and the hold), beside the float stage's law in double, and it prints each number the section asks.
#
#   python3 docs/sketches/multitap_fixed/model.py MODE, MODE one of
#     scenarios        writes the scenario file's text to stdout (scenarios.txt is this output)
#     scenarios undefined   writes the scenarios whose library step leaves int64, with that step
#                      (undefined.txt is this output): for compose_wrapv and compose_ubsan
#     fuzz [SEED [N]]  writes N drawn scenarios to stdout, for comparing the two programs past the
#                      scenarios written by hand (measure.sh)
#     cases RANGE [RUNS [LAST]]   writes the cases `search` draws for multitap or feedback, for
#                      compose to replay
#     replay FILE library|held    one line a case: what left int64 first, where, the frames held and
#                      the state at the end; compose's replay prints the same lines
#     run FILE         one line a scenario, "<name> <digest>"; with --dump NAME every output value of
#                      that scenario, a frame a line; with --trace NAME a line for each frame and tap,
#                      "frame tap position speed gliding sigma frames fraction": the tap after the frame
#                      and the read the frame took, held to the line (compose's --trace prints the same);
#                      with --states one line a scenario, "<name> <digest>" of those rows
#     coverage [FILE]  what each scenario exercises: sigmas, rescales, holds, saturations, ends
#     orders [FILE]    frame by frame against tap by tap a chunk at a time, and against no ring
#     steps [FILE]     the held step against the library's step, and where the library's leaves int64
#     state            a tap's state and a design in bytes, from the layout
#     designer         the glide's word and sigma by glide length, and the designer's refusals
#     floor-rest       a tap at rest against the same read in double
#     floor-glide      a gliding tap against the float stage's glide in double
#     corner           taps.md 4.4's table in fixed point beside double, across sigmas both ways
#     search [RUNS [LAST [all|multitap|feedback|directed|adversary]]]
#                      seeded random retimes at the multitap's longest time and at feedback_delay's,
#                      chains made by rule that carry the point to its word's end, and an adversary
#
# FILE defaults to scenarios.txt beside this file. The scenario format is README.md's.
#
# Two steps, named wherever one runs. "library" is detail::glide_step_fixed as the library has it: the
# point moves by the speed with no hold, and the error P - T is a plain subtraction. In Python neither
# wraps; where either leaves int64 the model counts it and goes on with the two's complement word,
# which is what the machine does and is undefined in C++. "held" is the same step with the point moved
# and held to its word, [-2^63, 2^63), as the float step's glide_moved holds it, and the error held to
# int64. The step's two other sums, 2 v + a e and the new speed, are counted where they leave int64
# and saturated there; nothing here has made either leave.
#
# Taken from docs/sketches/feedback_delay_fixed/model.py: weights_fixed (the Q1.30 weights), a_integer
# (the glide's word in integers, its Q3.61 constant written out here), speed_shift (sigma) and the
# shape of glide_fixed_scaled's step. Nothing is taken from docs/sketches/delay_line_fixed/model.py but
# the reading of the weights, which is the same arithmetic.

import math
import os
import random
import sys

I64_MIN = -(1 << 63)
I64_MAX = (1 << 63) - 1
M32 = 0xFFFFFFFF
M64 = (1 << 64) - 1
ONE30 = 1 << 30
HALF30 = 1 << 29
END_Q = 1 << 12        # 2^-20 frames in Q32.32
MOST_SPEED = 1 << 61   # what a speed taken to a wider scale is held to
MOST_GLIDE = 1 << 24   # the longest glide_frames a designer accepts
MOST_BYTES = 512       # the most a configuration may be

FORMATS = {
    # name: (the word's bits, the format's one)
    "q15": (16, 1 << 15),
    "q31": (32, 1 << 31),
    "q4_27": (32, 1 << 27),
}
READS = {
    # name: (points, frames before its time, frames after it)
    "truncated": (1, 0, 0),
    "linear": (2, 1, 0),
    "hermite": (4, 2, 1),
}
HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_FILE = os.path.join(HERE, "scenarios.txt")


def wrap64(v):
    """The two's complement int64 word of v: what the machine keeps of a sum that left the word."""
    v &= M64
    return v - (1 << 64) if v > I64_MAX else v


def sat64(v):
    return I64_MIN if v < I64_MIN else I64_MAX if v > I64_MAX else v


def in64(v):
    return I64_MIN <= v <= I64_MAX


# --- The read's weights (CAT-DELAY-LINE-024) ----------------------------------------------------------

def weights_fixed(read, q):
    """The Q1.30 weights of a read at q / 2^32 of a frame, oldest frame first, summing to 2^30."""
    if read == "truncated":
        return [ONE30]
    if read == "linear":
        w0 = (q + 2) >> 2
        return [w0, ONE30 - w0]
    f2 = (q * q + 0x80000000) >> 32
    f3 = (f2 * q + 0x80000000) >> 32
    w = [(f3 - f2 + 4) >> 3, (q + 4 * f2 - 3 * f3 + 4) >> 3, ((1 << 33) - 5 * f2 + 3 * f3 + 4) >> 3,
         (2 * f2 - q - f3 + 4) >> 3]
    most = 0
    for j in (1, 2, 3):
        if abs(w[j]) > abs(w[most]):
            most = j  # the first of equals
    w[most] += ONE30 - (w[0] + w[1] + w[2] + w[3])
    return w


def weights_double(read, f):
    """The float stage's weights at f in double, oldest frame first (line.h's delay_float_weights)."""
    if read == "truncated":
        return [1.0]
    if read == "linear":
        return [f, 1.0 - f]
    f2 = f * f
    f3 = f2 * f
    return [(-0.5 * f2) + (0.5 * f3), (0.5 * f) + (2.0 * f2) - (1.5 * f3), 1.0 - (2.5 * f2) + (1.5 * f3),
            (-0.5 * f) + f2 - (0.5 * f3)]


# --- The glide's word in integers (CAT-FEEDBACK-DELAY-031, feedback_delay.md 8.2.5) -------------------

W_T_Q61 = 15306997708682800365  # the root of (1 + y) e^(-y) = 0.01 in Q3.61, rounded once


def speed_shift(glide):
    """sigma: the speed's fraction is 32 + sigma bits, floor(log2 G) - 4."""
    return glide.bit_length() - 1 - 4


def glide_words(glide):
    """The glide's word a = 1 - exp(-w t / G) as (mantissa, shift, sigma): a = mantissa 2^-shift, the
    mantissa in [2^31, 2^32); zeros for a glide of 0, which jumps."""
    if glide == 0:
        return (0, 0, 0)
    k = 0
    while (glide << k) < 107:  # x / 2^k under 2^-4
        k += 1
    if k >= 3:
        x = W_T_Q61 // (glide << (k - 3))
    else:
        x = (W_T_Q61 << (3 - k)) // glide
    b, term, n = 0, x, 1
    while term:
        b = b + term if n % 2 else b - term
        n += 1
        term = ((term * x) >> 64) // n
    for _ in range(k):
        b = (b * ((1 << 65) - b)) >> 64  # b (2 - b)
    s = 0
    while b < 1 << (63 - s):
        s += 1
    sh = 32 - s
    m = (b + (1 << (sh - 1))) >> sh
    if m == 1 << 32:
        m, s = 1 << 31, s - 1
    return (m, 32 + s, speed_shift(glide))


def speed_at(v, frm, to):
    """A speed of 32 + frm bits of fraction at 32 + to: times 2^(to - frm), toward zero where the scale
    narrows and held to 2^61 in magnitude where it widens (CAT-FEEDBACK-DELAY-027)."""
    mag = -v if v < 0 else v
    if to > frm:
        out = mag << (to - frm)
        if out > MOST_SPEED:
            out = MOST_SPEED
    else:
        out = mag >> (frm - to)
    return -out if v < 0 else out


# --- The design ----------------------------------------------------------------------------------------

def design_bytes(taps):
    """A fixed design in bytes: the spec (a time's two 32-bit words a tap, the longest time and the
    glide's length) and the glide's words, three 32-bit words."""
    return 8 * taps + 8 + 12


MOST_TAPS = max(t for t in range(1, 200) if design_bytes(t) <= MOST_BYTES)


class Design:
    __slots__ = ("times", "longest", "glide_frames", "words")


def make_design(read, times, longest, glide_frames):
    """The designer, in integers alone: the design of a spec, or its refusal's status (taps.md 4.2).
    A time is (whole frames, a fraction counting 2^-32 frames)."""
    before, after = READS[read][1], READS[read][2]
    if len(times) < 1 or len(times) > MOST_TAPS:
        return None, "does not compile: a fixed design holds at most %d taps" % MOST_TAPS
    for whole, q in times:
        if not (0 <= q <= M32 and 0 <= whole <= M32):
            return None, "invalid_argument"
    if glide_frames > MOST_GLIDE or longest > 0x7FFFFFFF - before:
        return None, "out_of_range"
    kept = []
    for whole, q in times:
        if read == "truncated":
            q = 0  # accepted and dropped
        if whole < after or whole > longest or (whole == longest and q > 0):
            return None, "out_of_range"
        kept.append((whole, q))
    d = Design()
    d.times, d.longest, d.glide_frames, d.words = kept, longest, glide_frames, glide_words(glide_frames)
    return d, "ok"


# --- The glide's step (CAT-FEEDBACK-DELAY-027) ---------------------------------------------------------

def new_counts():
    return {"position": 0, "e": 0, "2v+w": 0, "speed": 0, "vbits": 0, "tbits": 0, "vmax": 0, "tmax": 0, "past": 0}


def glide_step(pos, v, goal, m, shift, sigma, held, st, whole=False):
    """One frame of the glide: the point by the speed rounded away from zero to the point's bits, then
    v' = v - a (2 v + a e), each product of a rounded half up; the end, the point on its goal, where e
    was under 2^-20 frames and v under 2^-20 frames a frame. Returns the point, the speed and whether it
    still glides. `st` counts each intermediate that leaves int64 and the widest v and 2 v + a e.
    `whole` carries the error in as many bits as it has, 65, which neither step does: `corner` measures
    what that would be beside the error held."""
    e = pos - goal
    if (e < I64_MIN or e > I64_MAX) and not whole:
        st["e"] += 1
        e = (I64_MIN if e < 0 else I64_MAX) if held else wrap64(e)
    mag = -v if v < 0 else v
    if sigma >= 0:
        size = (mag + (1 << sigma) - 1) >> sigma
    else:
        most = (1 << (63 + sigma)) - 1  # under 2^31 frames a frame
        size = (mag if mag < most else most) << -sigma
    p = pos - size if v < 0 else pos + size
    if p < I64_MIN or p > I64_MAX:
        st["position"] += 1
        p = (I64_MIN if p < 0 else I64_MAX) if held else wrap64(p)
    ended = -END_Q < e < END_Q and mag < (1 << (12 + sigma))
    k = shift - sigma
    w = (m * e + (1 << (k - 1))) >> k  # a e at the speed's scale, one rounding
    t = 2 * v + w
    bits = mag.bit_length()
    if bits > st["vbits"]:
        st["vbits"] = bits
    if mag > st["vmax"]:
        st["vmax"] = mag
    if abs(t) > st["tmax"]:
        st["tmax"] = abs(t)
    bits = t.bit_length()
    if bits > st["tbits"]:
        st["tbits"] = bits
    if t < I64_MIN or t > I64_MAX:
        st["2v+w"] += 1
        t = sat64(t) if held else wrap64(t)
    nv = v - ((m * t + (1 << (shift - 1))) >> shift)
    if nv < I64_MIN or nv > I64_MAX:
        st["speed"] += 1
        nv = sat64(nv) if held else wrap64(nv)
    if nv > MOST_SPEED or nv < -MOST_SPEED:
        st["past"] += 1  # a new speed past 2^61, which a design taken up at a wider sigma would hold
    if ended:
        return goal, 0, 0
    return p, nv, 1


# --- The float stage's glide in double (glide.h's glide_step, glide_design.cpp's words_of<double>) ----

W_T_DOUBLE = 6.638352067993813
TWO32 = 4294967296.0
END_D = 1.0 / 1048576.0


def _square_error(s, hi):
    c = 134217729.0 * s
    sh = c - (c - s)
    sl = s - sh
    return (((sh * sh) - hi) + (2.0 * sh * sl)) + (sl * sl)


def glide_words_double(glide):
    """decay = 1 - 2a and pull = a^2, the pull rounded toward zero until the poles are real."""
    if glide == 0:
        return 0.0, 0.0
    a = -math.expm1(-(W_T_DOUBLE / float(glide)))
    decay = 1.0 - (2.0 * a)
    g = 1.0 - decay
    err = (1.0 - g) - decay
    p = (g * g) * 0.25
    while p > 0.0:
        hi = g * g
        lo = _square_error(g, hi)
        if not (((hi - (4.0 * p)) + (lo + (2.0 * g * err))) < 0.0):
            break
        p = math.nextafter(p, 0.0)
    return decay, p


def glide_step_double(pos, v, goal, decay, pull):
    """One frame of the float stage's glide in double: returns the point, the speed, and whether it
    still glides. The point is Q32.32, moved by the speed rounded away from zero and held to its word."""
    e = float((pos >> 32) - (goal >> 32)) + ((float(pos & M32) - float(goal & M32)) * (1.0 / TWO32))
    down = v < 0.0
    mag = -v if down else v
    if not mag < 2147483648.0:
        mag = 2147483648.0
    k = int(mag)
    s = (mag - float(k)) * TWO32
    u = int(s)
    size = (k << 32) + u + (1 if float(u) < s else 0)
    p = pos - size if down else pos + size
    p = sat64(p)
    nv = (decay * v) - (pull * e)
    if -END_D < e < END_D and -END_D < v < END_D:
        return goal, 0.0, 0
    return p, nv, 1


# --- The stage ------------------------------------------------------------------------------------------

class Tap:
    __slots__ = ("position", "goal", "speed", "m", "shift", "sigma", "gliding", "frames", "q", "weights", "pending")


class Multitap:
    """The fixed-point multitap of one channel. `ring` False reads the whole input with no ring, which
    is what each read is defined over; True is the line of taps.md 4.3, line_frames_for(L + C - 1)
    frames, a time counted back from the frame the stage names."""

    def __init__(self, fmt, read, taps, chunk, longest, step, order, ring=True, short=0):
        assert fmt in FORMATS and read in READS and step in ("library", "held") and order in ("frames", "chunks")
        self.fmt, self.read_name, self.T, self.chunk, self.step, self.order, self.ring = (
            fmt, read, taps, chunk, step, order, ring)
        self.bits = FORMATS[fmt][0]
        self.lo, self.hi = -(1 << (self.bits - 1)), (1 << (self.bits - 1)) - 1
        self.points, self.before, self.after = READS[read]
        self.length = longest + (chunk - 1) + self.before + 1   # line_frames_for<Read>(L + C - 1)
        self.least = self.after                                  # line_least_frames<Read>(0)
        self.top = self.length - self.before - chunk             # line_most_frames<Read>(length, -(C - 1))
        self.length -= short  # a mutation: a line `short` frames under what the stage is bound with
        self.line = [0] * self.length if ring else []
        self.write = 0
        self.frame = 0  # frames written since the reset
        self.rest0 = weights_fixed(read, 0)
        self.held = step == "held"
        self.counts = new_counts()
        self.stats = {"saturated": 0, "held_low": 0, "held_top": 0, "gliding_frames": 0, "ends": [], "jumps": 0,
                      "starts": 0, "narrowed": 0, "widened": 0, "clamped": 0, "equal_past": 0, "sigmas": set(),
                      "untouched_gliding": 0, "gliding_nonzero": 0, "by_sigma": {}, "narrow_live": 0,
                      "wide_live": 0}
        self.trace = None
        self.taps = []

    # the line

    def reset(self, design):
        """Empties the line and brings every tap to rest at the design's time, held to the line."""
        self.line = [0] * self.length if self.ring else []
        self.write = 0
        self.frame = 0
        self.taps = []
        for whole, q in design.times:
            f, fq = self.held_time(whole, q)
            tap = Tap()
            tap.frames, tap.q, tap.weights = f, fq, weights_fixed(self.read_name, fq)
            tap.position = tap.goal = (f << 32) | fq
            tap.speed, tap.gliding = 0, 0
            tap.m, tap.shift, tap.sigma = 0, 0, 0
            tap.pending = None
            self.taps.append(tap)

    def held_time(self, whole, q):
        """A design's time held to the least time and the line's most, where a fraction is dropped."""
        if whole < self.least:
            return self.least, 0
        if whole >= self.top:
            return self.top, 0
        return whole, q

    def push(self, x):
        """Writes one frame and returns where: the frame a read's time is counted back from."""
        if not self.ring:
            self.line.append(x)
            self.frame += 1
            return self.frame - 1
        w = self.write
        self.line[w] = x
        self.write = 0 if w + 1 == self.length else w + 1
        self.frame += 1
        return w

    def step_from(self, w):
        if not self.ring:
            return w + 1
        return 0 if w + 1 == self.length else w + 1

    def read(self, frames, weights, frm):
        """The read at `frames` whole frames by `weights`, its time counted back from frame `frm`: the
        products summed exactly, rounded once half up by 30 bits and saturated; a truncated read a copy."""
        line = self.line
        b = frm - frames - self.before
        points = self.points
        if self.ring:
            n = self.length
            if b < 0:
                b += n
            if points == 1:
                return line[b]
            if b + points <= n:
                if points == 2:
                    acc = weights[0] * line[b] + weights[1] * line[b + 1]
                else:
                    acc = (weights[0] * line[b] + weights[1] * line[b + 1] + weights[2] * line[b + 2]
                           + weights[3] * line[b + 3])
            else:
                acc = 0
                for j in range(points):
                    acc += weights[j] * line[b]
                    b = b + 1 if b + 1 < n else 0
        else:
            if points == 1:
                return line[b] if b >= 0 else 0
            acc = 0
            for j in range(points):
                if b + j >= 0:
                    acc += weights[j] * line[b + j]
        y = (acc + HALF30) >> 30
        if y > self.hi:
            self.stats["saturated"] += 1
            return self.hi
        if y < self.lo:
            self.stats["saturated"] += 1
            return self.lo
        return y

    # a design

    def take_design(self, design):
        """At the top of a call: a tap whose time is new takes the design's time and glide words and
        starts from where it is, its speed taken to the design's scale, or jumps where the design's glide
        is 0; no other tap is touched."""
        stats = self.stats
        for tap, (whole, q) in zip(self.taps, design.times):
            f, fq = self.held_time(whole, q)
            if f == tap.frames and fq == tap.q:
                if tap.gliding:
                    stats["untouched_gliding"] += 1
                continue
            tap.frames, tap.q, tap.weights = f, fq, weights_fixed(self.read_name, fq)
            tap.goal = (f << 32) | fq
            tap.pending = None
            if design.glide_frames == 0:
                tap.position, tap.speed, tap.gliding = tap.goal, 0, 0
                stats["jumps"] += 1
                continue
            m, shift, sigma = design.words
            if sigma != tap.sigma:
                if tap.speed != 0:
                    if sigma < tap.sigma:
                        stats["narrowed"] += 1
                        tap.pending = "narrow_live"
                    else:
                        stats["widened"] += 1
                        tap.pending = "wide_live"
                        if (abs(tap.speed) << (sigma - tap.sigma)) > MOST_SPEED:
                            stats["clamped"] += 1
                tap.speed = speed_at(tap.speed, tap.sigma, sigma)
            elif abs(tap.speed) > MOST_SPEED:
                stats["equal_past"] += 1  # where a rescale at an equal sigma would hold the speed
            tap.m, tap.shift, tap.sigma = m, shift, sigma
            tap.gliding = 1
            stats["starts"] += 1
            stats["sigmas"].add(sigma)

    # a frame

    def glide_frame(self, tap, w):
        """A gliding tap's frame: its read at its point, held to the line, then its step."""
        whole = tap.position >> 32
        if whole < self.least:
            y = self.read(self.least, self.rest0, w)
            self.took = (self.least, 0)
            self.stats["held_low"] += 1
        elif whole >= self.top:
            y = self.read(self.top, self.rest0, w)
            self.took = (self.top, 0)
            self.stats["held_top"] += 1
        else:
            y = self.read(whole, weights_fixed(self.read_name, tap.position & M32), w)
            self.took = (whole, tap.position & M32)
        tap.position, tap.speed, tap.gliding = glide_step(tap.position, tap.speed, tap.goal, tap.m, tap.shift,
                                                           tap.sigma, self.held, self.counts)
        stats = self.stats
        stats["gliding_frames"] += 1
        cell = stats["by_sigma"].setdefault(tap.sigma, [0, 0])
        cell[0] += 1
        if y != 0:
            # a gliding read of input, not of the reset's zeros: what makes a glide's digest say anything
            stats["gliding_nonzero"] += 1
            cell[1] += 1
            if tap.pending is not None:
                stats[tap.pending] += 1  # a speed rescaled in the middle of a glide, and then a read of input
                tap.pending = None
        if not tap.gliding:
            tap.pending = None
        return y

    def note(self, frame, t, tap, took):
        """For --trace: the tap after the frame, and the read the frame took, held to the line."""
        if self.trace is not None:
            self.trace[(frame, t)] = (tap.position, tap.speed, tap.gliding, tap.sigma, took[0], took[1])

    def call(self, design, xs):
        """Takes up `design` and runs the frames of `xs`: T values a frame, tap by tap."""
        self.take_design(design)
        if self.order == "frames":
            return self.run_frames(xs)
        return self.run_chunks(xs)

    def run_frames(self, xs):
        """Frame by frame: each frame is pushed and then read at every tap."""
        out = []
        taps = self.taps
        for i, x in enumerate(xs):
            w = self.push(x)
            for t, tap in enumerate(taps):
                if tap.gliding:
                    out.append(self.glide_frame(tap, w))
                    self.note(self.frame - 1, t, tap, self.took)
                    if not tap.gliding:
                        self.stats["ends"].append((i, len(xs)))
                else:
                    out.append(self.read(tap.frames, tap.weights, w))
                    self.note(self.frame - 1, t, tap, (tap.frames, tap.q))
        return out

    def run_chunks(self, xs):
        """Tap by tap: up to `chunk` frames are pushed, and then each tap reads them all in order."""
        T = self.T
        out = [0] * (len(xs) * T)
        for at in range(0, len(xs), self.chunk):
            n = min(self.chunk, len(xs) - at)
            base = self.frame
            first = self.write if self.ring else self.frame
            for f in range(n):
                self.push(xs[at + f])
            for t, tap in enumerate(self.taps):
                w = first
                for f in range(n):
                    if tap.gliding:
                        out[(at + f) * T + t] = self.glide_frame(tap, w)
                        self.note(base + f, t, tap, self.took)
                        if not tap.gliding:
                            self.stats["ends"].append((at + f, len(xs)))
                    else:
                        out[(at + f) * T + t] = self.read(tap.frames, tap.weights, w)
                        self.note(base + f, t, tap, (tap.frames, tap.q))
                    w = self.step_from(w)
        return out


# --- Scenarios ------------------------------------------------------------------------------------------

def lcg_input(seed, count, fmt):
    """Sample i: state' = state 1664525 + 1013904223 mod 2^32; the int32 it spells in q31 and Q4.27, the
    int16 of its top 16 bits in q15."""
    out = []
    s = seed & M32
    q15 = fmt == "q15"
    for _ in range(count):
        s = (s * 1664525 + 1013904223) & M32
        if q15:
            v = s >> 16
            out.append(v - 65536 if v >= 32768 else v)
        else:
            out.append(s - (1 << 32) if s >= (1 << 31) else s)
    return out


def digest(values):
    """FNV-1a 64 over each value's two's complement int32, four bytes, low first."""
    h = 0xcbf29ce484222325
    for v in values:
        v &= M32
        h = ((h ^ (v & 0xFF)) * 0x100000001b3) & M64
        h = ((h ^ ((v >> 8) & 0xFF)) * 0x100000001b3) & M64
        h = ((h ^ ((v >> 16) & 0xFF)) * 0x100000001b3) & M64
        h = ((h ^ (v >> 24)) * 0x100000001b3) & M64
    return h


def state_digest(trace, frames, taps):
    """FNV-1a 64 over --trace's rows in order: the point and the speed as 8 bytes each, low first, then
    the flag, sigma and the read's frames and fraction as 4 bytes each."""
    h = 0xcbf29ce484222325
    for f in range(frames):
        for t in range(taps):
            position, speed, gliding, sigma, whole, q = trace[(f, t)]
            for v, size in ((position, 8), (speed, 8), (gliding, 4), (sigma, 4), (whole, 4), (q, 4)):
                v &= (1 << (8 * size)) - 1
                for _ in range(size):
                    h = ((h ^ (v & 0xFF)) * 0x100000001b3) & M64
                    v >>= 8
    return h


def parse(path):
    scenarios, cur = [], None
    with open(path) as f:
        for number, line in enumerate(f, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            tok = line.split(" ")
            key = tok[0]
            if key == "scenario":
                cur = {"name": tok[1], "calls": []}
            elif key in ("format", "read", "step", "order"):
                cur[key] = tok[1]
            elif key in ("taps", "chunk", "longest", "input"):
                cur[key] = int(tok[1])
            elif key == "call":
                n, glide = int(tok[1]), int(tok[2])
                rest = [int(t) for t in tok[3:]]
                if len(rest) != 2 * cur["taps"]:
                    raise SystemExit("%s:%d: a call names %d taps, not %d" % (path, number, len(rest) // 2, cur["taps"]))
                cur["calls"].append((n, glide, [(rest[2 * i], rest[2 * i + 1]) for i in range(cur["taps"])]))
            elif key == "end":
                scenarios.append(cur)
                cur = None
            else:
                raise SystemExit("%s:%d: %r is no directive" % (path, number, key))
    return scenarios


def designs_of(sc):
    """Each call's design, made by the designer: its longest time the scenario's, or the call's longest
    time where that is past it (a design whose longest is not the one the state was bound for)."""
    designs = []
    for n, glide, times in sc["calls"]:
        need = max(w + (1 if q and sc["read"] != "truncated" else 0) for w, q in times)
        d, status = make_design(sc["read"], times, max(sc["longest"], need), glide)
        if d is None:
            raise SystemExit("scenario %s: the designer refuses a call: %s" % (sc["name"], status))
        designs.append(d)
    return designs


def run_scenario(sc, step=None, order=None, ring=True, trace=False, short=0):
    """Runs a scenario: the stage made and reset with its first call's design, then each call. Returns
    the output values in order and the stage."""
    designs = designs_of(sc)
    if sc["longest"] > NO_RING_PAST:
        ring = False  # a line too long to hold: the reads over the whole input, the frames before it zero
    stage = Multitap(sc["format"], sc["read"], sc["taps"], sc["chunk"], sc["longest"], step or sc["step"],
                     order or sc["order"], ring, short if ring else 0)
    if trace:
        stage.trace = {}
    stage.reset(designs[0])
    xs = lcg_input(sc["input"], sum(n for n, _, _ in sc["calls"]), sc["format"])
    out, at = [], 0
    for (n, _, _), d in zip(sc["calls"], designs):
        out.extend(stage.call(d, xs[at:at + n]))
        at += n
    return out, stage


NO_RING_PAST = 1 << 22  # a scenario whose longest time is past this is run with no ring (run_scenario)

F1 = 1
FMAX = M32
FHALF = 1 << 31
FA = 0x9E3779B9
FB = 0x243F6A88
FC = 0xB7E15162
FD = 123456789


# Two chains of designs that carry the read point to its word's end on a line of 20,000 frames, each
# (time, glide_frames, frames run): two times over, a glide of 1 frame toward the far end for a frame and
# one of 2047 back until the point turns; then a glide of 1 frame for a frame and glides of 127, 255, ...
# frames, each taken up when the speed has fallen to half, which is where the next scale would hold it
# (CHAIN_RULES, and `search`, which builds them again by that rule and replays them).
RUNAWAY_UP = [(20000, 1, 1), (1, 2047, 308), (20000, 1, 1), (1, 2047, 309), (20000, 1, 1), (1, 127, 7),
              (20000, 255, 11), (1, 511, 20), (20000, 1023, 36), (1, 2047, 66), (20000, 4095, 1)]
RUNAWAY_DOWN = [(1, 1, 1), (20000, 2047, 308), (1, 1, 1), (20000, 2047, 309), (1, 1, 1), (20000, 127, 7),
                (1, 255, 11), (20000, 511, 20), (1, 1023, 36), (20000, 2047, 66), (1, 4095, 1)]


def build_scenarios():
    """The scenario bases: (name, comment, format, read, taps, chunk, longest, seed, calls, steps).
    A call is (n, glide_frames, [(whole, fraction), ...]). T is 1, 2, 4, 8 or 61, the chunk 64 or 7."""
    bases = []
    fmts = ["q31", "q15", "q4_27"]
    reads = ["truncated", "linear", "hermite"]
    seed = [1000]

    def add(name, comment, fmt, read, taps, chunk, longest, calls, steps=("library", "held"), fill=False):
        """`fill` runs the line full at the first design before anything else: longest + before + chunk
        frames at rest, so that every time a later glide reads holds input and not the reset's zeros (a
        glide that reads zeros has a digest that pins its state alone: `coverage` refuses one)."""
        seed[0] += 1
        if fill:
            calls = [(longest + READS[read][1] + chunk, 0, calls[0][2])] + list(calls)
        for n, g, times in calls:
            assert len(times) == taps, name
        bases.append((name, comment, fmt, read, taps, chunk, longest, seed[0], calls, steps))

    def least_of(read):
        return READS[read][2]

    # A: taps at rest, whole and fractional times, the least and the longest; calls of 1, C - 1, C, C + 1
    # frames and of several chunks.
    for fmt in fmts:
        for read in reads:
            L, least = 1200, least_of(read)
            times = [(least, 0), (L, 0), (17, 0), (17, F1), (255, FMAX), (1000, FHALF), (least, FMAX), (L - 1, FA)]
            add("rest_%s_%s" % (fmt, read), "eight taps at rest: fractions 0, 1, 2^32 - 1, the least and the longest",
                fmt, read, 8, 64, L, [(n, 0, times) for n in (1, 63, 64, 65, 200, 7)])

    # B: the same at a chunk of 7.
    for fmt, read in zip(fmts, reads):
        L, least = 300, least_of(read)
        times = [(least, F1), (L, 0), (L - 1, FMAX), (6, FHALF)]
        add("rest7_%s_%s" % (fmt, read), "four taps at rest at a chunk of 7", fmt, read, 4, 7, L,
            [(n, 0, times) for n in (1, 6, 7, 8, 30, 100)])

    # C: several taps gliding at once and crossing, retimed in the middle of a glide to a narrower and a
    # wider sigma, a jump while others glide and a running glide jumped.
    for fmt in fmts:
        for read in reads:
            L, least = 4000, least_of(read)
            a = [(3000, 0), (500, FHALF), (2000, FD), (least, 0)]
            b = [(800, 0x40000000), (3500, 0), a[2], a[3]]            # taps 0 and 1 cross, at 480 (sigma 4)
            c = [b[0], b[1], (2500, FMAX), b[3]]                      # tap 2 at 20 (sigma 0)
            d = [(1200, 0), c[1], c[2], (3999, 7)]                    # tap 0 from sigma 4 to -3, tap 3 at 3
            e = [d[0], (100, FHALF), d[2], d[3]]                      # tap 1 from sigma 4 to 8
            f = [e[0], e[1], (10, 0), e[3]]                           # tap 2 jumps
            g = [f[0], (2222, FB), f[2], f[3]]                        # tap 1, gliding, jumps
            h = [(3000, FC), (3000, 5), g[2], g[3]]                   # taps 0 and 1 at 1000 (sigma 5)
            add("glide_%s_%s" % (fmt, read), "four taps: crossing glides, retimes across sigmas, jumps",
                fmt, read, 4, 64, L,
                [(100, 0, a), (37, 480, b), (700, 480, b), (64, 20, c), (65, 3, d), (63, 4800, e), (1, 0, f),
                 (1, 0, g), (2000, 1000, h)], fill=True)

    # D: one glide length a scenario, for each sigma from -4 to 20; two taps crossing, the line full of
    # input first. A glide past 1,180 frames is run for 6,000 frames and does not end.
    for i, glide in enumerate((1, 2, 5, 9, 16, 31, 32, 100, 200, 500, 1000, 2000, 4000, 8000, 12000, 20000, 48000,
                               100000, 1 << 17, 1 << 18, 1 << 19, 1 << 20, 1 << 21, 1 << 22, 1 << 23, 1 << 24)):
        fmt, read = fmts[i % 3], reads[(i + 1) % 3]
        L, least = 3000, least_of(read)
        a = [(2500, FA), (300, FB)]
        b = [(400, FC), (2900, FD)]
        add("sigma%d_g%d_%s_%s" % (speed_shift(glide), glide, fmt, read),
            "a glide of %d frames, sigma %d: two taps crossing" % (glide, speed_shift(glide)),
            fmt, read, 2, 64 if i % 2 == 0 else 7, L, [(50, 0, a), (min(5 * glide + 100, 6000), glide, b)], fill=True)

    # E: a tap given a new time and a new length in the middle of its own glide (H11), to a narrower
    # sigma and to a wider one, its time growing and shrinking.
    add("h11_narrow_a_q31_hermite", "4800 (sigma 8) then 20 (sigma 0), 500 frames in, the time shrinking",
        "q31", "hermite", 2, 64, 6000,
        [(40, 0, [(5000, 0), (700, FA)]), (500, 4800, [(1000, FB), (700, FA)]), (400, 20, [(3000, FC), (700, FA)])], fill=True)
    add("h11_narrow_b_q15_linear", "4800 (sigma 8) then 1 (sigma -4), 700 frames in, the time growing",
        "q15", "linear", 2, 64, 6000,
        [(40, 0, [(1000, 0), (700, FA)]), (700, 4800, [(5000, FB), (700, FA)]), (100, 1, [(2000, FC), (700, FA)])], fill=True)
    add("h11_narrow_c_q4_27_hermite", "100000 (sigma 12) then 9 (sigma -1), 3000 frames in",
        "q4_27", "hermite", 2, 7, 6000,
        [(40, 0, [(5000, 0), (700, FA)]), (3000, 100000, [(100, FB), (700, FA)]), (200, 9, [(4000, FC), (700, FA)])], fill=True)
    add("h11_narrow_d_q15_truncated", "600 (sigma 5) then 33 (sigma 1), 90 frames in, the time growing",
        "q15", "truncated", 2, 64, 6000,
        [(40, 0, [(300, 0), (700, 0)]), (90, 600, [(5500, 0), (700, 0)]), (500, 33, [(2000, 0), (700, 0)])], fill=True)
    add("h11_wide_a_q31_hermite", "3 (sigma -3) then 480 (sigma 4), 2 frames in: the point passes the line",
        "q31", "hermite", 2, 64, 6000,
        [(40, 0, [(5000, 0), (700, FA)]), (2, 3, [(1000, FB), (700, FA)]), (5000, 480, [(3000, FC), (700, FA)])], fill=True)
    add("h11_wide_b_q15_linear", "20 (sigma 0) then 4800 (sigma 8), 10 frames in, the time growing",
        "q15", "linear", 2, 64, 6000,
        [(40, 0, [(1000, 0), (700, FA)]), (10, 20, [(5000, FB), (700, FA)]), (6000, 4800, [(2000, FC), (700, FA)])], fill=True)
    add("h11_wide_c_q31_linear", "1 (sigma -4) then 2^22 (sigma 18), a frame in: the speed is held to 2^61",
        "q31", "linear", 2, 64, 6000,
        [(40, 0, [(50, 0), (700, FA)]), (1, 1, [(5950, FB), (700, FA)]), (500, 1 << 22, [(3000, FC), (700, FA)])], fill=True)
    add("h11_wide_d_q4_27_truncated", "7 (sigma -2) then 2000 (sigma 6), 3 frames in, at a chunk of 7",
        "q4_27", "truncated", 2, 7, 6000,
        [(40, 0, [(5000, 0), (700, 0)]), (3, 7, [(1000, 0), (700, 0)]), (6000, 2000, [(3000, 0), (700, 0)])], fill=True)

    # E2: the longest glide, 2^24 frames (sigma 20), taken up in the middle of a short glide and left for a
    # short one in the middle of itself: the speed taken across 21 and 18 bits of scale and back.
    add("h11_sigma20_a_q31_hermite", "9 (sigma -1), then 2^24 (sigma 20) 4 frames in, then 100 (sigma 2) 300 frames in",
        "q31", "hermite", 2, 64, 6000,
        [(40, 0, [(5000, 0), (700, FA)]), (4, 9, [(4900, FB), (700, FA)]), (300, 1 << 24, [(3000, FC), (700, FA)]),
         (1500, 100, [(2000, FD), (700, FA)])], fill=True)
    add("h11_sigma20_b_q15_linear", "100 (sigma 2), then 2^24 (sigma 20) 30 frames in, then 3 (sigma -3) 500 frames in",
        "q15", "linear", 2, 7, 6000,
        [(40, 0, [(1000, 0), (700, FA)]), (30, 100, [(1200, FB), (700, FA)]), (500, 1 << 24, [(4000, FC), (700, FA)]),
         (300, 3, [(2000, FD), (700, FA)])], fill=True)
    add("h11_sigma20_c_q4_27_truncated", "2^24 (sigma 20) from rest for 2000 frames, then 2^12 (sigma 8), then 2^24 again",
        "q4_27", "truncated", 2, 64, 6000,
        [(40, 0, [(3000, 0), (700, 0)]), (2000, 1 << 24, [(1000, 0), (700, 0)]), (900, 1 << 12, [(5000, 0), (700, 0)]),
         (2000, 1 << 24, [(2500, 0), (700, 0)])], fill=True)

    # F: taps.md 4.4's corner: the point runs past the line and the tap reads at its least time, or at
    # the line's most, until it returns.
    add("corner_low_q31_hermite", "9000 to 3000 at 480, then 3001 at 4800, 72 frames in (4.4's second row)",
        "q31", "hermite", 1, 64, 9000, [(20, 0, [(9000, 0)]), (72, 480, [(3000, 0)]), (19500, 4800, [(3001, 0)])])
    add("corner_low_q15_linear", "1800 to 600 at 96, then 601 at 960, 15 frames in; a second tap at rest",
        "q15", "linear", 2, 64, 2000,
        [(20, 0, [(1800, 0), (700, FHALF)]), (15, 96, [(600, 0), (700, FHALF)]), (4500, 960, [(601, 0), (700, FHALF)])])
    add("corner_high_q4_27_hermite", "200 to 1400 at 96, then 1399 at 960, 15 frames in: held at the line's most",
        "q4_27", "hermite", 1, 7, 2000, [(20, 0, [(200, 0)]), (15, 96, [(1400, 0)]), (4500, 960, [(1399, 0)])])
    add("corner_high_q31_truncated", "100 to 900 at 50, then 899 at 700, 8 frames in; a second tap gliding",
        "q31", "truncated", 2, 64, 1000,
        [(20, 0, [(100, 0), (10, 0)]), (8, 50, [(900, 0), (10, 0)]), (3500, 700, [(899, 0), (950, 0)])])

    # G: a glide of 0 frames: a tap at rest jumps while others glide, and a running glide jumps.
    for fmt, read in zip(fmts, reads):
        L, least = 2000, least_of(read)
        a = [(1500, FA), (200, FB), (900, 0), (least, FC)]
        b = [(300, FC), (1900, FD), a[2], a[3]]
        c = [b[0], b[1], (1234, FHALF), b[3]]
        d = [(700, F1), c[1], c[2], c[3]]
        e = [d[0], d[1], d[2], (1999, FMAX)]
        add("jump_%s_%s" % (fmt, read), "a jump while two taps glide, then a running glide jumped",
            fmt, read, 4, 64, L, [(10, 0, a), (100, 300, b), (50, 0, c), (64, 0, d), (300, 50, e)], fill=True)

    # H: a glide that ends in the middle of a chunk.
    for fmt, read, chunk in (("q31", "truncated", 7), ("q15", "linear", 64), ("q4_27", "hermite", 7)):
        L, least = 500, least_of(read)
        a = [(400, FA), (100, FB)]
        b = [(40, FC), (100, FB)]
        add("endmid_%s_%s" % (fmt, read), "a glide of 16 frames ends inside a chunk of %d" % chunk,
            fmt, read, 2, chunk, L, [(5, 0, a), (3, 16, b), (7, 16, b), (8, 16, b), (100, 16, b)], fill=True)

    # I: a time past the line the state holds, held to it: at the reset, as a glide's goal and as a jump's.
    for fmt, read in zip(fmts, reads):
        L = 500
        a = [(100, FA), (4000, 0)]         # tap 1 past the line at the reset: held at 500
        b = [(4000, 0), (500, FHALF)]      # tap 0 glides to the line's most; tap 1's is still 500: not new
        c = [(600, 5), (20, 9)]            # tap 0 still at the most: not new; tap 1 jumps
        d = [(450, FB), (20, 9 if read != "truncated" else 77)]  # a truncated fraction alone is no new time
        add("pastline_%s_%s" % (fmt, read), "times past a line bound for 500 frames are read at 500",
            fmt, read, 2, 64, L, [(30, 0, a), (600, 200, b), (40, 0, c), (300, 30, d)], fill=True)

    # J: input at full scale: Hermite's read at a half saturates in q15 and q31, at rest and gliding.
    for fmt in fmts:
        a = [(1, FHALF), (30, FHALF)]
        b = [(10, FHALF), (30, FHALF)]
        add("saturate_%s_hermite" % fmt, "full-scale noise read at a half: the read saturates",
            fmt, "hermite", 2, 64, 64, [(2000, 0, a), (1000, 100, b)])

    # K: calls of no frames, a glide over no distance, and the most taps a design holds.
    add("zero_call_q31_hermite", "designs taken up by calls of 0 frames; a glide over no distance",
        "q31", "hermite", 2, 64, 1000,
        [(20, 0, [(100, FA), (900, 0)]), (0, 100, [(500, FB), (900, 0)]), (0, 100, [(100, FA), (900, 0)]),
         (1, 100, [(100, FA), (900, 0)]), (0, 50, [(100, FA), (300, FC)]), (200, 50, [(100, FA), (300, FC)])],
        fill=True)
    L = 700
    many = [((11 * t) % (L - 1) + 1, (FA * (t + 1)) & M32) for t in range(61)]
    moved = list(many)
    for t in (0, 10, 20, 30, 40):
        moved[t] = (L - 1 - many[t][0], (FB * (t + 3)) & M32)
    add("taps61_q15_linear", "61 taps, the most a design holds: at rest, then five of them gliding",
        "q15", "linear", 61, 64, L, [(65, 0, many), (300, 64, moved)], fill=True)

    # L: the point carried to its word's end by designs every designer accepts, on a line of 20,000 frames
    # (RUNAWAY_UP and RUNAWAY_DOWN, below). The library's step leaves int64 on the last frame of the
    # eleventh retime, so these run the held step alone; a last glide of 64 frames brings the tap back.
    for name, comment, fmt, read, chunk, start, chain, home in (
            ("runaway_up_q31_linear", "the point reaches +2^31 frames and is held there", "q31", "linear", 64, 1,
             RUNAWAY_UP, 10000),
            ("runaway_down_q15_hermite", "the point reaches -2^31 frames: the point and the error are held", "q15",
             "hermite", 7, 20000, RUNAWAY_DOWN, 9000)):
        calls = [(10, 0, [(start, 0)])]
        calls += [(n, glide, [(time, 0)]) for time, glide, n in chain[:-1]]
        calls += [(2500, chain[-1][1], [(chain[-1][0], 0)]), (1500, 64, [(home, 0)])]
        add(name, comment, fmt, read, 1, chunk, 20000, calls, steps=("held",), fill=True)

    # L2: the multitap's own longest time, 2^31 - 1 less the read's frames before. The line is not held
    # (run_scenario reads the whole input, the frames before it zero). Up: a glide of 1 frame across the
    # line for a frame, then one of 2047 frames to a frame under the longest: the point passes the word's
    # end. Down: from 500,000,000 frames a glide of 1 frame toward 0 for a frame, then one of 2047 frames
    # to the longest: the point runs under 0, so the error is past -2^31 frames and the point is not. A
    # second tap rests; a last glide of 64 frames brings the
    # first back inside the frames run, so the output after it depends on where the point was held.
    for name, comment, fmt, read, chunk, calls in (
            ("longest_up_q31_hermite", "the multitap's longest: the point passes +2^31 frames and is held", "q31",
             "hermite", 64, lambda L: [(64, 0, [(1, 0), (40, FA)]), (1, 1, [(L, 0), (40, FA)]),
                                      (9500, 2047, [(L - 1, 0), (40, FA)]), (1500, 64, [(300, FB), (40, FA)])]),
            ("longest_down_q15_linear", "the multitap's longest: the error passes -2^31 frames and is held", "q15",
             "linear", 7, lambda L: [(50, 0, [(500000000, 0), (9, FC)]), (1, 1, [(0, 0), (9, FC)]),
                                     (6000, 2047, [(L, 0), (9, FC)]), (1500, 64, [(200, FD), (9, FC)])]),
            ("longest_rest_q4_27_hermite", "the multitap's longest: a tap at rest there reads the zeros before the input",
             "q4_27", "hermite", 64, lambda L: [(200, 0, [(L, 0), (L - 1, FMAX), (1, 0), (100, FHALF)]),
                                                 (300, 480, [(L, 0), (L - 1, FMAX), (150, FA), (100, FHALF)])])):
        L = (1 << 31) - 1 - READS[read][1]
        add(name, comment, fmt, read, len(calls(L)[0][2]), chunk, L, calls(L),
            steps=("library", "held") if "rest" in name else ("held",))

    # M: the glides of C at a chunk of 7, two taps.
    for fmt, read in zip(fmts, reversed(reads)):
        L, least = 900, least_of(read)
        a = [(800, FA), (least, 0)]
        b = [(50, FB), (850, FC)]
        c = [(400, FD), (850, FC)]
        d = [(400, FD), (10, F1)]
        add("glide7_%s_%s" % (fmt, read), "two taps crossing at a chunk of 7, calls of 6, 7, 8 and more",
            fmt, read, 2, 7, L, [(6, 0, a), (7, 60, b), (8, 60, b), (1, 60, b), (50, 5, c), (300, 600, d)], fill=True)

    # N: a design's glide_frames reaches a tap only with a new time (H10).
    add("h10_keeps_q31_hermite", "a design that changes only glide_frames touches no tap; a gliding tap keeps its words",
        "q31", "hermite", 2, 64, 3000,
        [(30, 0, [(2500, FA), (100, FB)]), (200, 480, [(500, FC), (100, FB)]), (200, 5, [(500, FC), (100, FB)]),
         (300, 5, [(500, FC), (2000, FD)]), (1500, 0, [(500, FC), (2000, FD)])], fill=True)
    add("h10_keeps_q15_linear", "the same in q15 at a chunk of 7, the second glide the longer",
        "q15", "linear", 2, 7, 3000,
        [(30, 0, [(100, FA), (2900, FB)]), (50, 40, [(2500, FC), (2900, FB)]), (50, 9000, [(2500, FC), (2900, FB)]),
         (300, 9000, [(2500, FC), (30, FD)]), (400, 0, [(2500, FC), (30, FD)])], fill=True)
    return bases


def scenario_text():
    lines = ["# Scenarios of the fixed-point multitap: python3 docs/sketches/multitap_fixed/model.py scenarios",
             "# The format is README.md's. Each base runs in both orders and with both steps; a base whose",
             "# library step leaves int64 (the runaway_ and two longest_ ones) runs the held step alone. A base",
             "# whose longest time is past 2^22 frames (the longest_ ones) needs a line no host holds: its reads",
             "# are over the whole input, the frames before it zero, which is what the zeroed line holds.", ""]
    count = 0
    for name, comment, fmt, read, taps, chunk, longest, seed, calls, steps in build_scenarios():
        lines.append("# %s: %s" % (name, comment))
        for step in steps:
            for order in ("frames", "chunks"):
                lines += scenario_lines("%s_%s_%s" % (name, step, order), fmt, read, step, order, taps, chunk,
                                        longest, seed, calls)
                count += 1
        lines.append("")
    lines.append("# %d scenarios of %d bases" % (count, len(build_scenarios())))
    return "\n".join(lines) + "\n"


def undefined_text():
    """The scenarios whose library step leaves int64, with that step: the four bases scenarios.txt runs
    held alone, and the two runaway chains again with a least time of 2 frames and a Hermite read, which
    the library's own feedback_delay accepts at a chunk of 1 (compose feedback). In C++ each is
    undefined; the model goes on with the two's complement word, and so does a build with -fwrapv."""
    lines = ["# python3 docs/sketches/multitap_fixed/model.py scenarios undefined",
             "# Scenarios whose library step leaves int64: undefined in C++. For compose_wrapv, whose digests",
             "# the model's two's complement words are, and for compose_ubsan, which stops at the overflow.", ""]
    bases = [b for b in build_scenarios() if b[9] == ("held",)]
    for name, fmt, start, chain in (("fdrunaway_up_q31_hermite", "q31", 2, RUNAWAY_UP),
                                    ("fdrunaway_down_q4_27_hermite", "q4_27", 20000, RUNAWAY_DOWN)):
        calls = [(20000 + READS["hermite"][1] + 64, 0, [(start, 0)]), (10, 0, [(start, 0)])]  # the line full first
        calls += [(n, glide, [(max(time, 2), 0)]) for time, glide, n in chain[:-1]]
        calls += [(2500, chain[-1][1], [(max(chain[-1][0], 2), 0)]), (1500, 64, [(9000, 0)])]
        bases.append((name, "a runaway chain at times the feedback delay's designer accepts", fmt, "hermite", 1, 64,
                      20000, 2000 + len(bases), calls, ("held",)))
    count = 0
    for name, comment, fmt, read, taps, chunk, longest, seed, calls, _ in bases:
        sc = {"name": name, "format": fmt, "read": read, "step": "library", "order": "frames", "taps": taps,
              "chunk": chunk, "longest": longest, "input": seed, "calls": calls}
        c = run_scenario(sc)[1].counts
        assert c["position"] or c["e"], "%s: the library's step stays inside int64" % name
        lines.append("# %s: %s; the library's step leaves int64 on %d frames (the point) and %d (the error)"
                     % (name, comment, c["position"], c["e"]))
        for order in ("frames", "chunks"):
            lines += scenario_lines("%s_library_%s" % (name, order), fmt, read, "library", order, taps, chunk, longest,
                                    seed, calls)
            count += 1
        lines.append("")
    lines.append("# %d scenarios of %d bases" % (count, len(bases)))
    return "\n".join(lines) + "\n"


def scenario_lines(name, fmt, read, step, order, taps, chunk, longest, seed, calls):
    lines = ["scenario %s" % name, "format %s" % fmt, "read %s" % read, "step %s" % step, "order %s" % order,
             "taps %d" % taps, "chunk %d" % chunk, "longest %d" % longest, "input %d" % seed]
    for n, glide, times in calls:
        lines.append("call %d %d %s" % (n, glide, " ".join("%d %d" % t for t in times)))
    lines.append("end")
    return lines


def fuzz_base(rng, index):
    """One drawn base: any format, read, 1 to 5 taps, a chunk of 1, 2, 3, 7 or 64, a longest time from
    a few frames to the multitap's longest, and 3 to 8 calls, each of 0 to 400 frames (now and then
    3,000), a glide of 0, of 1 to 16, of 17 to 4,096, of up to 2^24 frames or of 2^24, and for each tap the time
    it had or a new one: at either end, beside either end, anywhere, or past the longest time, with a
    fraction of 0, 1, 2^31, 2^32 - 1 or any. Every design is one the designer accepts for some longest
    time; one past the scenario's is held to the line."""
    fmt = rng.choice(["q31", "q15", "q4_27"])
    read = rng.choice(["truncated", "linear", "hermite"])
    before, least = READS[read][1], READS[read][2]
    taps = rng.randrange(1, 6)
    chunk = rng.choice([1, 2, 3, 7, 64])
    most = 0x7FFFFFFF - before
    kind = rng.randrange(10)
    if kind < 3:
        longest = least + 2 + rng.randrange(60)
    elif kind < 6:
        longest = 200 + rng.randrange(3000)
    elif kind < 7:
        longest = 20000
    elif kind < 8:
        longest = 8388607
    else:
        longest = most - rng.randrange(3)

    def a_fraction():
        k = rng.randrange(6)
        return (0, 1, FHALF, FMAX)[k] if k < 4 else rng.randrange(1 << 32)

    def a_time():
        k = rng.randrange(8)
        if k == 0:
            whole = least
        elif k == 1:
            whole = min(longest, least + 1)
        elif k == 2:
            return (longest, 0)
        elif k == 3:
            whole = max(least, longest - 1)
        elif k == 4 and longest + 60 <= most:
            return (longest + rng.randrange(50), a_fraction())  # past the line: held
        else:
            whole = rng.randrange(least, longest + 1)
        return (whole, a_fraction() if whole < longest else 0)

    def a_glide():
        k = rng.randrange(8)
        if k == 0:
            return 0
        if k < 4:
            return 1 + rng.randrange(16)
        if k < 7:
            return 17 + rng.randrange(4080)
        if rng.randrange(4) == 0:
            return MOST_GLIDE  # the longest glide a designer accepts, sigma 20
        return min(MOST_GLIDE, int(2 ** rng.uniform(12, 24.01)))

    def a_count():
        k = rng.randrange(10)
        if k == 0:
            return 0
        if k < 5:
            return rng.choice([1, chunk - 1, chunk, chunk + 1, 2 * chunk + 1])
        if k == 9:
            return 3000
        return 1 + rng.randrange(400)

    times = [a_time() for _ in range(taps)]
    calls = [(a_count(), 0, list(times))]
    for _ in range(2 + rng.randrange(6)):
        times = [t if rng.randrange(3) == 0 else a_time() for t in times]
        calls.append((a_count(), a_glide(), list(times)))
    return ("fuzz%04d_%s_%s" % (index, fmt, read), fmt, read, taps, chunk, longest, 5000 + index, calls)


def mode_fuzz(argv):
    """Writes drawn scenarios in the shared format: each base with the held step in both orders, and with
    the library's step in both orders where the model sees that step stay inside int64."""
    seed = int(argv[0]) if argv else 20261223
    count = int(argv[1]) if len(argv) > 1 else 300
    rng = random.Random(seed)
    lines = ["# python3 docs/sketches/multitap_fixed/model.py fuzz %d %d" % (seed, count),
             "# Drawn scenarios (fuzz_base): a base runs the held step in both orders, and the library's step too",
             "# where the model sees it stay inside int64."]
    left = scenarios = 0
    for index in range(count):
        name, fmt, read, taps, chunk, longest, input_seed, calls = fuzz_base(rng, index)
        sc = {"name": name, "format": fmt, "read": read, "step": "library", "order": "frames", "taps": taps,
              "chunk": chunk, "longest": longest, "input": input_seed, "calls": calls}
        c = run_scenario(sc)[1].counts
        steps = ("held",) if c["position"] or c["e"] or c["2v+w"] or c["speed"] else ("library", "held")
        left += 1 if len(steps) == 1 else 0
        for step in steps:
            for order in ("frames", "chunks"):
                lines += scenario_lines("%s_%s_%s" % (name, step, order), fmt, read, step, order, taps, chunk,
                                        longest, input_seed, calls)
                scenarios += 1
    lines.append("# %d scenarios of %d bases; the library's step leaves int64 in %d bases, which run held alone"
                 % (scenarios, count, left))
    print("\n".join(lines))


def split_name(name):
    """A scenario's base, step and order from its name."""
    base, step, order = name.rsplit("_", 2)
    return base, step, order


# --- The modes over the scenarios -----------------------------------------------------------------------

def mode_run(argv):
    path = argv[0] if argv and not argv[0].startswith("--") else DEFAULT_FILE
    dump = trace = None
    states = "--states" in argv
    for i, a in enumerate(argv):
        if a == "--dump":
            dump = argv[i + 1]
        if a == "--trace":
            trace = argv[i + 1]
    for sc in parse(path):
        if states:
            out, stage = run_scenario(sc, trace=True)
            print("%s %016x" % (sc["name"], state_digest(stage.trace, len(out) // sc["taps"], sc["taps"])))
            continue
        if dump is not None or trace is not None:
            if sc["name"] != (dump or trace):
                continue
            out, stage = run_scenario(sc, trace=trace is not None)
            T = sc["taps"]
            if dump is not None:
                for f in range(len(out) // T):
                    print(" ".join(str(v) for v in out[f * T:(f + 1) * T]))
            else:
                for f in range(len(out) // T):
                    for t in range(T):
                        print("%d %d %d %d %d %d %d %d" % ((f, t) + stage.trace[(f, t)]))
            return
        out, stage = run_scenario(sc)
        c = stage.counts
        if sc["step"] == "library" and (c["position"] or c["e"] or c["2v+w"] or c["speed"]):
            print("model: %s: the library's step left int64 (position %d, error %d): undefined in C++"
                  % (sc["name"], c["position"], c["e"]), file=sys.stderr)
        print("%s %016x" % (sc["name"], digest(out)))


def mode_coverage(argv):
    """What each base exercises. Its exit status is 1 where a base glides and no gliding read is of input
    (every one a read of the reset's zeros): such a base's output digest pins nothing of its glides."""
    path = argv[0] if argv else DEFAULT_FILE
    print("# python3 docs/sketches/multitap_fixed/model.py coverage")
    print("# What each scenario exercises, frame by frame; a base's four runs differ in order and step alone.")
    print("# frames: frames run. glide: tap-frames gliding. live: of those, the ones whose value is not 0, a read")
    print("# of input and not of the reset's zeros. sigmas: of the glides started. n/w/c: speeds taken to a")
    print("# narrower scale, a wider one, and held to 2^61 there. n/w live: of those, the ones followed by a")
    print("# gliding read that is not 0 before the glide ends or the tap is retimed. low/top: tap-frames read")
    print("# held at the least time and at the line's most. sat: reads saturated. ends: glides ended, and of")
    print("# those inside a chunk and not on its last frame. P/e: frames the held step held the point and the")
    print("# error. vbits: the widest speed, in bits. eq: retimes at an equal sigma with a speed past 2^61.")
    print("%-40s %6s %6s %6s %-14s %-8s %-8s %6s %6s %6s %-7s %5s %-9s %5s %2s"
          % ("base (step)", "frames", "glide", "live", "sigmas", "n/w/c", "n/w live", "low", "top", "sat", "ends", "jumps",
             "P/e", "vbits", "eq"))
    seen = {}
    totals = {"sigmas": set()}
    by_read = {}
    dead = []
    narrow = wide = narrow_live = wide_live = 0
    for sc in parse(path):
        base, step, order = split_name(sc["name"])
        if order != "frames":
            continue
        out, stage = run_scenario(sc)
        s, c = stage.stats, stage.counts
        chunk = sc["chunk"]
        inside = sum(1 for i, n in s["ends"] if (i % chunk) != chunk - 1 and i != n - 1)
        frames = sum(n for n, _, _ in sc["calls"])
        totals["sigmas"] |= s["sigmas"]
        print("%-40s %6d %6d %6d %-14s %-8s %-8s %6d %6d %6d %-7s %5d %-9s %5d %2d"
              % ("%s (%s)" % (base, step), frames, s["gliding_frames"], s["gliding_nonzero"],
                 ",".join(str(x) for x in sorted(s["sigmas"])),
                 "%d/%d/%d" % (s["narrowed"], s["widened"], s["clamped"]), "%d/%d" % (s["narrow_live"], s["wide_live"]),
                 s["held_low"], s["held_top"], s["saturated"],
                 "%d/%d" % (len(s["ends"]), inside), s["jumps"], "%d/%d" % (c["position"], c["e"]), c["vbits"],
                 s["equal_past"]))
        if s["gliding_frames"] and not s["gliding_nonzero"]:
            dead.append("%s (%s)" % (base, step))
        if base not in seen:
            cells = by_read.setdefault(sc["read"], {})
            for sigma, (every, live) in s["by_sigma"].items():
                cell = cells.setdefault(sigma, [0, 0])
                cell[0] += every
                cell[1] += live
            narrow, wide = narrow + s["narrowed"], wide + s["widened"]
            narrow_live, wide_live = narrow_live + s["narrow_live"], wide_live + s["wide_live"]
        seen[base] = 1
    print("# %d bases; sigmas started over all of them: %s" % (len(seen), sorted(totals["sigmas"])))
    print("# Speeds taken to another scale in the middle of a glide, a base counted once: %d narrower, %d of them"
          % (narrow, narrow_live))
    print("# followed by a gliding read that is not 0; %d wider, %d of them." % (wide, wide_live))
    print("#")
    print("# Gliding tap-frames by read and sigma, a base counted once: all of them / those whose value is not 0.")
    sigmas = sorted(set(x for cells in by_read.values() for x in cells))
    print("# %-9s %s" % ("sigma", " ".join("%11d" % x for x in sigmas)))
    none = []
    for read in ("truncated", "linear", "hermite"):
        cells = by_read.get(read, {})
        print("# %-9s %s" % (read, " ".join("%11s" % ("%d/%d" % tuple(cells[x])) if x in cells else "%11s" % "-"
                                              for x in sigmas)))
        none += ["%s at sigma %d" % (read, x) for x in sigmas if x in cells and not cells[x][1]]
    print("# A read and sigma with gliding frames and none of input: %s" % (", ".join(none) or "none"))
    if dead:
        print("# FAILED: %d runs glide and read only zeros while they do: %s" % (len(dead), ", ".join(dead)))
        sys.exit(1)
    print("# Every base that glides reads input while it does.")


def first_difference(a, b, taps):
    count = sum(1 for x, y in zip(a, b) if x != y) + abs(len(a) - len(b))
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            return count, "frame %d tap %d: %d against %d" % (i // taps, i % taps, x, y)
    return count, "-"


def mode_orders(argv):
    path = argv[0] if argv else DEFAULT_FILE
    print("# python3 docs/sketches/multitap_fixed/model.py orders")
    print("# Each scenario frame by frame against tap by tap a chunk at a time, on the line of")
    print("# line_frames_for(longest + chunk - 1) frames, and against the same reads over the whole input with")
    print("# no ring: the digests, the values that differ and the first of them.")
    print("%-40s %7s %-16s %-16s %-16s %6s %6s  %s"
          % ("base and step", "values", "frames", "chunks", "no ring", "differ", "ring", "first difference"))
    by = {}
    for sc in parse(path):
        base, step, order = split_name(sc["name"])
        by.setdefault((base, step), {})[order] = sc
    pairs = differing = ring_off = values = short_frames = short_chunks = 0
    for (base, step), both in by.items():
        a, _ = run_scenario(both["frames"])
        b, _ = run_scenario(both["chunks"])
        c, _ = run_scenario(both["frames"], ring=False)
        short_frames += 1 if run_scenario(both["frames"], short=1)[0] != a else 0
        short_chunks += 1 if run_scenario(both["chunks"], short=1)[0] != a else 0
        count, where = first_difference(a, b, both["frames"]["taps"])
        off, where_ring = first_difference(a, c, both["frames"]["taps"])
        pairs += 1
        values += len(a)
        differing += 1 if count else 0
        ring_off += 1 if off else 0
        print("%-40s %7d %016x %016x %016x %6d %6d  %s"
              % (base + "_" + step, len(a), digest(a), digest(b), digest(c), count, off, where if count else where_ring))
    print("# %d pairs, %d values a side: %d pairs differ between the two orders; %d differ from the read with no ring"
          % (pairs, values, differing, ring_off))
    print("# The check bites: on a line one frame shorter, %d of the %d differ a chunk at a time and %d frame by frame"
          % (short_chunks, pairs, short_frames))
    print("# (a chunk at a time the newest frame of a full chunk lies over the oldest a tap at the longest time reads).")
    if differing:
        print("# THE TWO ORDERS DIFFER: taps.md section 11's stop.")
    else:
        print("# The two orders write the same values in every scenario.")


def mode_steps(argv):
    path = argv[0] if argv else DEFAULT_FILE
    print("# python3 docs/sketches/multitap_fixed/model.py steps")
    print("# The held step against the library's, every scenario of the file frame by frame; the longest_ bases")
    print("# are at the multitap's longest time, the others inside feedback_delay's 8,388,607 frames (the runaway")
    print("# ones on a line of 20,000). left: the frames of the library's step on")
    print("# which the point or the error P - T left int64, which is undefined in C++; a base with any runs the")
    print("# held step alone in the file, and its library column here is the model's two's complement word.")
    print("# held P/e: the frames on which the held step held the point and the error.")
    print("%-40s %7s %-16s %-16s %6s %-11s %-9s  %s"
          % ("base", "values", "library", "held", "differ", "left: P/e", "held P/e", "first difference"))
    bases = {}
    for sc in parse(path):
        base, step, order = split_name(sc["name"])
        if order == "frames":
            bases.setdefault(base, {})[step] = sc
    same = different = undefined = inside = 0
    for base, have in bases.items():
        sc = have.get("held") or have["library"]
        lib, lib_stage = run_scenario(sc, step="library")
        held, held_stage = run_scenario(sc, step="held")
        count, where = first_difference(lib, held, sc["taps"])
        lc, hc = lib_stage.counts, held_stage.counts
        left = lc["position"] + lc["e"] + lc["2v+w"] + lc["speed"]
        if left:
            undefined += 1
            inside += 1 if sc["longest"] <= 8388607 else 0
        elif count:
            different += 1
        else:
            same += 1
        print("%-40s %7d %016x %016x %6d %-11s %-9s  %s"
              % (base, len(lib), digest(lib), digest(held), count, "%d/%d" % (lc["position"], lc["e"]),
                 "%d/%d" % (hc["position"], hc["e"]), where))
        assert not (hc["2v+w"] or hc["speed"]), "the held step's 2 v + a e or speed left int64"
    print("# %d bases: %d the same bit for bit; %d differ with the library's step inside int64; %d where the"
          % (len(bases), same, different, undefined))
    print("# library's step leaves int64, %d of them with a longest time inside feedback_delay's 8,388,607 frames." % inside)


# --- A tap's state in bytes ------------------------------------------------------------------------------

def layout(fields):
    """A C struct's size and alignment from its members' (name, size, alignment), in order."""
    at, most = 0, 1
    for _, size, align in fields:
        at = (at + align - 1) // align * align
        at += size
        most = max(most, align)
    return (at + most - 1) // most * most, most


def mode_state(argv):
    print("# python3 docs/sketches/multitap_fixed/model.py state")
    print("# A tap's state from its members, in the float stage's order, by C++'s layout rules where an int64")
    print("# aligns to 8 bytes (x86-64, AArch64, the Cortex-M's AAPCS, Hexagon): the point and its goal, Q32.32;")
    print("# the speed, an int64; the glide's words, the mantissa, the shift and sigma, 32 bits each; whether it")
    print("# glides, 32 bits; and the read it rests at, its frames, its Q0.32 fraction and a Q1.30 weight a point.")
    print("# The three fixed formats hold the same words, so their states are one size.")
    print("%-10s %6s %22s %22s %30s" % ("read", "points", "a fixed tap, bytes", "float's, bytes (4.3)", "eight taps and the line, bytes"))
    floats = {"truncated": 48, "linear": 48, "hermite": 56}
    plain = []  # "= key value" lines, which compose sizes prints from sizeof: agree.py compares the two
    for read, (points, _, _) in READS.items():
        target = layout([("frames", 4, 4), ("fraction", 4, 4), ("weights", 4 * points, 4)])
        tap = layout([("position", 8, 8), ("goal", 8, 8), ("speed", 8, 8), ("words", 12, 4), ("gliding", 4, 4),
                      ("target", target[0], target[1])])
        st64 = layout([("line", 16, 8), ("taps", 8 * tap[0], 8), ("gliding", 4, 4)])
        st32 = layout([("line", 12, 4), ("taps", 8 * tap[0], 8), ("gliding", 4, 4)])
        print("%-10s %6d %22d %22d %30s"
              % (read, points, tap[0], floats[read], "%d (64-bit), %d (32-bit)" % (st64[0], st32[0])))
        plain += ["= tap %s %d" % (read, tap[0]), "= state8 %s %d" % (read, st64[0])]
    print("# double's Hermite tap is 96 bytes. Float's eight Hermite taps and the line are 472 bytes (4.3).")
    print()
    print("# A fixed design: the spec (8 bytes a tap, its frames and its Q0.32 fraction, then the longest time")
    print("# and the glide's length) and the glide's words, 12 bytes.")
    print("%6s %8s %s" % ("taps", "bytes", ""))
    for taps in (8, 16, 61, 62):
        note = "" if design_bytes(taps) <= MOST_BYTES else "past 512: does not compile"
        print("%6d %8d %s" % (taps, design_bytes(taps), note))
        plain.append("= design %d %d" % (taps, design_bytes(taps)))
    print("# The most taps under 512 bytes: %d." % MOST_TAPS)
    print()
    print("# The same numbers a line each, as compose sizes prints them from sizeof (agree.py compares them):")
    print("\n".join(plain))


def mode_designer(argv):
    print("# python3 docs/sketches/multitap_fixed/model.py designer")
    print("# The glide's word a = mantissa 2^-shift and sigma = floor(log2 G) - 4, made in integers.")
    print("%10s %6s %11s %6s %14s %12s" % ("G", "sigma", "mantissa", "shift", "a", "a 2^sigma"))
    for g in (1, 2, 3, 4, 7, 8, 15, 16, 20, 31, 32, 63, 64, 100, 480, 1000, 4800, 20000, 48000, 480000, 1 << 20,
              1 << 22, 1 << 24):
        m, shift, sigma = glide_words(g)
        a = m / 2.0 ** shift
        print("%10d %6d %11d %6d %14.8e %12.6f" % (g, sigma, m, shift, a, a * 2.0 ** sigma))
    print("# sigma is below 0 for G from 1 to 15 (-4 at 1, -3 at 2 and 3, -2 from 4 to 7, -1 from 8 to 15), 0 from")
    print("# 16 to 31, and above 0 from 32 on, to 20 at 2^24. a 2^sigma, which bounds a e over the word, is at")
    worst = max((glide_words(g)[0] / 2.0 ** glide_words(g)[1]) * 2.0 ** speed_shift(g)
                for g in [1 << k for k in range(25)])
    print("# most %.6f, at a power of two (%.6f is 6.638352 / 16)." % (worst, W_T_DOUBLE / 16))
    try:
        import mpmath
        mpmath.mp.dps = 60
        root = mpmath.findroot(lambda y: (1 + y) * mpmath.exp(-y) - mpmath.mpf("0.01"), 6.6)
        print("# The constant: w t in Q3.61 is %d; mpmath's root rounded is %d."
              % (W_T_Q61, int(mpmath.floor(root * 2 ** 61 + mpmath.mpf("0.5")))))
        worst, where = 0, None
        rng = random.Random(7)
        gs = list(range(1, 4097)) + [rng.randrange(4097, 1 << 24) for _ in range(2000)] + [1 << 24]
        for g in gs:
            m, shift, _ = glide_words(g)
            exact = (1 - mpmath.exp(-root / g)) * mpmath.mpf(2) ** shift
            d = abs(m - exact)
            if d > worst:
                worst, where = d, g
        print("# The word against a's value over %d lengths: at most %.3f of the mantissa's last bit, at G = %d."
              % (len(gs), float(worst), where))
    except ImportError:
        print("# (mpmath is not installed: the word is not compared with a's value.)")
    print()
    print("# One step from a speed of 2^61 under an error of the whole word, on the speed's side: by the step's")
    print("# two products the new speed is at most (|1 - 2a| + 4 a^2 2^sigma) 2^61, a the word's exact value.")
    from fractions import Fraction

    def one_step(g):
        m, shift, sigma = glide_words(g)
        a = Fraction(m, 1 << shift)
        return abs(1 - 2 * a) + 4 * a * a * Fraction(2) ** sigma

    print("%10s %6s %26s" % ("G", "sigma", "|1 - 2a| + 4 a^2 2^sigma"))
    for g in range(1, 11):
        print("%10d %6d %26.4f" % (g, speed_shift(g), float(one_step(g))))
    swept = list(range(6, 65537)) + [1 << k for k in range(17, 25)]
    most = max(swept, key=one_step)
    past = [g for g in range(1, 65537) if one_step(g) > 1]
    print("# It is past 1 at %d to %d frames and at no other length from 1 to 65536 or power of two to 2^24; from 6"
          % (past[0], past[-1]))
    print("# frames on the largest is %.8f, at G = %d. For G of 10 or more, where 1 - 2a is positive, it is"
          % (float(one_step(most)), most))
    print("# 1 - 2a (1 - 2 a 2^sigma), under 1 since a 2^sigma is under a half. So where every glide is of 6 frames")
    print("# or more a speed never passes 2^61 (a design taken up holds a widened one there), and with it and an")
    print("# error inside the word 2 v + a e is at most 2^62 + 0.4149 2^63 = 0.9149 of 2^63.")
    print()
    print("# With the point and the error held and the speed not: from which speed 2 v + a e first leaves int64")
    print("# under an error at the word's end on the speed's side (threshold, of 2^61), and the largest new speed")
    print("# one exact step gives from a speed of 2^61 or under with the error anywhere in the word (step, of")
    print("# 2^61; the step's own roundings in). By sigma: the largest step and the least threshold among its")
    print("# lengths (every length to 65,536, and each power of two and the length under it from there).")

    def edges(g):
        m, shift, sigma = glide_words(g)
        k = shift - sigma
        w_most = max(abs((m * e + (1 << (k - 1))) >> k) for e in (I64_MIN, I64_MAX))
        threshold = (I64_MAX - w_most) // 2 + 1
        step = 0
        for v in (MOST_SPEED, -MOST_SPEED):
            for e in (I64_MIN, I64_MAX):
                t = 2 * v + ((m * e + (1 << (k - 1))) >> k)
                assert in64(t)
                step = max(step, abs(v - ((m * t + (1 << (shift - 1))) >> shift)))
        return step, threshold

    print("%10s %6s %10s %10s" % ("G", "sigma", "step", "threshold"))
    for g in (1, 2, 3, 4, 5, 6, 7, 8, 15, 16, 4096, 1 << 24):
        step, threshold = edges(g)
        print("%10d %6d %10.6f %10.6f" % (g, speed_shift(g), step / 2.0 ** 61, threshold / 2.0 ** 61))
    lengths = list(range(1, 65537)) + [x for k in range(17, 25) for x in ((1 << k) - 1, 1 << k)]
    by_sigma = {}
    for g in lengths:
        step, threshold = edges(g)
        cell = by_sigma.setdefault(speed_shift(g), [0, I64_MAX])
        cell[0], cell[1] = max(cell[0], step), min(cell[1], threshold)
    print("%6s %10s %10s" % ("sigma", "step", "threshold"))
    for sigma in sorted(by_sigma):
        step, threshold = by_sigma[sigma]
        print("%6d %10.6f %10.6f%s" % (sigma, step / 2.0 ** 61, threshold / 2.0 ** 61,
                                       "" if step < threshold else "  THE STEP REACHES THE THRESHOLD"))
    print("# One step from 2^61 stays under every threshold of its own sigma; a design of a wider sigma holds the")
    print("# speed to 2^61 and one of a narrower halves it or more, so the step after is inside int64 too. That")
    print("# no later step carries a speed from past 2^61 to a threshold is not shown by this table: for glides")
    print("# of 1 to 5 frames it rests on the argument of held_step.h and on the searches, unless the step holds")
    print("# the speed (compose_bounded, and the patch's `speed` and `both` variants).")
    print()
    print("# What the designer refuses (taps.md 4.2), Hermite's read, a longest time of 1000 frames:")
    cases = [("a glide of 2^24 frames", [(10, 0)], 1000, 1 << 24), ("a glide of 2^24 + 1", [(10, 0)], 1000, (1 << 24) + 1),
             ("a longest time of 2^31 - 3", [(10, 0)], (1 << 31) - 3, 0), ("a longest time of 2^31 - 2", [(10, 0)], (1 << 31) - 2, 0),
             ("a time of 0 frames", [(0, 0)], 1000, 0), ("a time of 1 frame", [(1, 0)], 1000, 0),
             ("a time of 1000 frames", [(1000, 0)], 1000, 0), ("a time of 1000 frames and 2^-32", [(1000, 1)], 1000, 0),
             ("a time of 1001 frames", [(1001, 0)], 1000, 0), ("61 taps", [(10, 0)] * 61, 1000, 0),
             ("62 taps", [(10, 0)] * 62, 1000, 0)]
    for what, times, longest, glide in cases:
        print("%-40s %s" % (what, make_design("hermite", times, longest, glide)[1]))
    print("%-40s %s" % ("truncated, a fraction of 2^31", "ok, kept as %r"
                        % (make_design("truncated", [(10, FHALF)], 1000, 0)[0].times[0],)))


# --- The floor of a tap at rest (CAT-DELAY-LINE-027) ----------------------------------------------------

def noise_input(seed, count, peak):
    """Integers uniform over [-peak, peak], from Python's seeded generator."""
    rng = random.Random(seed)
    return [rng.randint(-peak, peak) for _ in range(count)]


def rest_error(fmt, read, q, xs):
    """The largest difference, in the last bit, between a fixed tap at rest at 6 frames and q / 2^32 and
    the same read in double on the same integers, where the double read is inside the word."""
    bits = FORMATS[fmt][0]
    lo, hi = -(1 << (bits - 1)), (1 << (bits - 1)) - 1
    points, before, _ = READS[read]
    w = weights_fixed(read, q)
    wd = weights_double(read, q / TWO32)
    worst = 0.0
    for n in range(8 + before, len(xs)):
        b = n - 6 - before
        acc = 0
        ref = 0.0
        for j in range(points):
            acc += w[j] * xs[b + j]
            ref += wd[j] * float(xs[b + j])
        if not lo <= ref <= hi:
            continue
        y = (acc + HALF30) >> 30
        y = lo if y < lo else hi if y > hi else y
        d = abs(y - ref)
        if d > worst:
            worst = d
    return worst


def mode_floor_rest(argv):
    print("# python3 docs/sketches/multitap_fixed/model.py floor-rest")
    print("# A tap at rest against the same read in double on the same integer input: the largest error in")
    print("# the last bit where the double read is inside the word. Noise uniform to 0.89 of the format's one,")
    print("# 4000 frames a fraction and seed, three seeds. seven: CAT-DELAY-LINE-027's fractions, 0.013, 0.25,")
    print("# 0.37, 0.5, 0.71, 0.9 and 0.9999. ends: 0, 1, 2^31 and 2^32 - 1 of 2^32. drawn: 200 drawn fractions.")
    print("# The requirement states 0.5001, 6 and 1 of the last bit for q15, q31 and Q4.27 (measured there")
    print("# 0.500, 4.275 and 0.681).")
    seven = [int(f * TWO32) for f in (0.013, 0.25, 0.37, 0.5, 0.71, 0.9, 0.9999)]
    ends = [0, 1, 1 << 31, M32]
    rng = random.Random(11)
    drawn = [rng.randrange(0, 1 << 32) for _ in range(200)]
    stated = {"q15": 0.5001, "q31": 6.0, "q4_27": 1.0}
    print("%-26s %-10s %9s %9s %9s %9s %8s" % ("format", "read", "seven", "ends", "drawn", "largest", "stated"))
    rows = [(fmt, FORMATS[fmt][1], fmt) for fmt in FORMATS]
    rows.append(("q4_27", 1 << 31, "q4_27 to 0.89 of its word"))
    for fmt, one, label in rows:
        peak = int(0.89 * one)
        peak = min(peak, (1 << (FORMATS[fmt][0] - 1)) - 1)
        for read in ("truncated", "linear", "hermite"):
            cols = []
            for qs, frames in ((seven, 4000), (ends, 4000), (drawn, 1000)):
                worst = 0.0
                for q in qs:
                    for seed in (21, 22, 23):
                        worst = max(worst, rest_error(fmt, read, q, noise_input(seed * 1000003 + (q & 0xFFFF), frames, peak)))
                cols.append(worst)
            largest = max(cols)
            note = "%8.4f" % stated[fmt] if label == fmt else "       -"
            flag = "" if label != fmt or largest <= stated[fmt] else "  PAST THE STATED FLOOR"
            print("%-26s %-10s %9.4f %9.4f %9.4f %9.4f %s%s" % (label, read, cols[0], cols[1], cols[2], largest, note, flag))
    print("# A truncated read is a copy: 0. Q4.27 driven to 0.89 of its word, 16 full scales, is q31's floor: the")
    print("# words are as wide.")
    # What no input can pass: the weights' distance from the exact ones, summed, times the input's peak,
    # and the read's one rounding. Exact, in integers: a weight's distance in 2^-97.
    rng = random.Random(12)
    sweep = seven + ends + drawn + [rng.randrange(0, 1 << 32) for _ in range(200000)]
    print("# The bound on any input to 0.89 of full scale, over %d fractions (the columns' and 200,000 drawn, seed 12):" % len(sweep))
    print("# the weights' distances from the exact ones summed, in Q1.30's last bit, times the peak, and the half")
    print("# bit of the read's one rounding.")
    print("%-10s %22s %14s %12s %12s %12s" % ("read", "summed distance, bits", "at q / 2^32", "q15", "q31", "q4_27"))
    for read in ("linear", "hermite"):
        worst, where = 0, 0
        for q in sweep:
            w = weights_fixed(read, q)
            if read == "linear":
                exact = [q << 65, (1 << 97) - (q << 65)]                       # f and 1 - f, times 2^97
            else:
                q2, q3 = q * q << 32, q * q * q
                exact = [q3 - q2, (q << 64) + 4 * q2 - 3 * q3, (1 << 97) - 5 * q2 + 3 * q3, 2 * q2 - (q << 64) - q3]
            distance = sum(abs((a << 67) - b) for a, b in zip(w, exact))
            if distance > worst:
                worst, where = distance, q
        summed = worst / 2.0 ** 67
        print("%-10s %22.4f %14d %12.6f %12.4f %12.4f"
              % (read, summed, where, 0.5 + summed * 0.89 / 32768, 0.5 + summed * 0.89 * 2, 0.5 + summed * 0.89 / 8))
        if read == "hermite":
            # the input that reaches for it in q31: 0.89 of full scale, each frame signed as its weight's distance
            w = weights_fixed(read, where)
            q2, q3 = where * where << 32, where * where * where
            exact = [q3 - q2, (where << 64) + 4 * q2 - 3 * q3, (1 << 97) - 5 * q2 + 3 * q3, 2 * q2 - (where << 64) - q3]
            peak = int(0.89 * (1 << 31))
            xs = [peak if (a << 67) > b else -peak for a, b in zip(w, exact)]
            fixed = (sum(a * b for a, b in zip(w, xs)) + (1 << 29)) >> 30
            wd = weights_double(read, where / TWO32)
            in_double = sum(a * b for a, b in zip(wd, xs))
            most = max(abs((a << 67) - b) for a, b in zip(w, exact)) / 2.0 ** 67
            print("# Hermite in q31 at that fraction, four frames of 0.89 of full scale signed as the distances: the read"
                  " is %d," % fixed)
            print("# double's %.4f, inside the word: %.4f of the last bit apart, past the 6 that CAT-DELAY-LINE-027 states"
                  % (in_double, abs(fixed - in_double)))
            print("# of noise at its seven fractions. The largest one weight's distance there is %.4f bits (within 2)." % most)
    # How near the bound an input comes: at the two fractions whose summed distance is largest, four frames
    # just under the peak, signed as the distances and against them, drawn. Exact: the error times 2^97.
    rng = random.Random(13)
    scored = []
    for q in [where] + [rng.randrange(0, 1 << 32) for _ in range(40000)]:
        scored.append((sum(abs((a << 67) - b) for a, b in zip(weights_fixed("hermite", q), hermite_exact(q))), q))
    scored.sort(reverse=True)
    print("# What an input reaches of it, Hermite: at the 2 fractions of 40,001 whose summed distance is largest,")
    print("# four frames each 0 to 127 under the peak, signed as the distances or against them, 250,000 draws a")
    print("# fraction and sign (seed 13). The largest |fixed - exact read| in the last bit where the exact read is")
    print("# inside the word, the same input against double's weights, and the input.")
    print("%-6s %10s %16s %16s  %s" % ("format", "bound", "against exact", "against double", "at q / 2^32, the four frames"))
    gaps = []
    for fmt in FORMATS:
        bits, one = FORMATS[fmt]
        peak = min(int(0.89 * one), (1 << (bits - 1)) - 1)
        lo, hi = -(1 << (bits - 1)) << 97, ((1 << (bits - 1)) - 1) << 97
        best = (0, None, None)
        draw = rng.randrange
        for _, q in scored[:2]:
            w, exact = weights_fixed("hermite", q), hermite_exact(q)
            for flip in (1, -1):
                s = [flip if (a << 67) > b else -flip for a, b in zip(w, exact)]
                ws = [a * b for a, b in zip(w, s)]
                es = [a * b for a, b in zip(exact, s)]
                for _ in range(250000):
                    x0, x1, x2, x3 = peak - draw(128), peak - draw(128), peak - draw(128), peak - draw(128)
                    ref = es[0] * x0 + es[1] * x1 + es[2] * x2 + es[3] * x3  # the exact read times 2^97
                    d = (((ws[0] * x0 + ws[1] * x1 + ws[2] * x2 + ws[3] * x3 + HALF30) >> 30) << 97) - ref
                    if d < 0:
                        d = -d
                    if d > best[0] and lo <= ref <= hi:
                        best = (d, q, [s[0] * x0, s[1] * x1, s[2] * x2, s[3] * x3])
        d, q, xs = best
        y = (sum(a * b for a, b in zip(weights_fixed("hermite", q), xs)) + HALF30) >> 30
        in_double = sum(a * float(b) for a, b in zip(weights_double("hermite", q / TWO32), xs))
        bound = 0.5 + (scored[0][0] / 2.0 ** 67) * 0.89 * one / (1 << 30)
        print("%-6s %10.6f %16.6f %16.6f  %d, %s" % (fmt, bound, d / 2.0 ** 97, abs(y - in_double), q, xs))
        gaps.append(bound - d / 2.0 ** 97)
    print("# The bound is not passed, and an input comes within %.6f of the last bit of it in each format. So an"
          % max(gaps))
    print("# input reads past what CAT-DELAY-LINE-027 states where its row here is past it: 0.5001 in q15, 6 in")
    print("# q31, 1 in Q4.27. `library rest` reads these inputs through the library's own delay_line in fixed")
    print("# point and in double (agree.py).")
    assert min(gaps) > -1e-9


def hermite_exact(q):
    """Hermite's four weights at q / 2^32, exact, times 2^97, oldest frame first."""
    q2, q3 = q * q << 32, q * q * q
    return [q3 - q2, (q << 64) + 4 * q2 - 3 * q3, (1 << 97) - 5 * q2 + 3 * q3, 2 * q2 - (q << 64) - q3]


def reach_inputs():
    """What floor-rest's search finds, as (format, fraction, the four frames): parsed from its own table."""
    import io
    import contextlib
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        mode_floor_rest([])
    rows = []
    take = False
    for line in buf.getvalue().splitlines():
        if line.startswith("format") and "against exact" in line:
            take = True
            continue
        if take and line and not line.startswith("#"):
            fmt = line.split()[0]
            q, xs = line[line.rindex("  ") + 2:].split(", ", 1)
            rows.append((fmt, int(q), [int(x) for x in xs.strip("[]").split(", ")]))
    return rows


# --- The floor of a gliding tap (CAT-FEEDBACK-DELAY-035) ------------------------------------------------

def glide_pair(start, goal, glide, limit, held=True):
    """A glide from `start` to `goal` frames in fixed point and in double, frame by frame together: the
    frame each is within 1 % of the jump, the frame each ends on, the largest distance between the two
    points in frames, and the fixed point's overshoot past its goal."""
    m, shift, sigma = glide_words(glide)
    decay, pull = glide_words_double(glide)
    P = D = start << 32
    T = goal << 32
    v, vd = 0, 0.0
    fixed_on = double_on = 1
    one_f = one_d = end_f = end_d = None
    jump = abs(T - P)
    worst = over = 0
    st = new_counts()
    sign = 1 if T > P else -1
    for n in range(limit):
        if one_f is None and abs(P - T) * 100 <= jump:
            one_f = n
        if one_d is None and abs(D - T) * 100 <= jump:
            one_d = n
        d = abs(P - D)
        if d > worst:
            worst = d
        o = (P - T) * sign
        if o > over:
            over = o
        if fixed_on:
            P, v, fixed_on = glide_step(P, v, T, m, shift, sigma, held, st)
            if not fixed_on:
                end_f = n
        if double_on:
            D, vd, double_on = glide_step_double(D, vd, T, decay, pull)
            if not double_on:
                end_d = n
        if not fixed_on and not double_on:
            break
    return one_f, one_d, end_f, end_d, worst / TWO32, over / TWO32, st


class DoubleTap:
    """One tap of the float stage in double over integer input, with no ring: its read at rest, and its
    glide by the float stage's step."""

    def __init__(self, read, start, least, top):
        self.read_name, self.least, self.top = read, least, top
        self.points, self.before, _ = READS[read]
        self.position = self.goal = start << 32
        self.speed, self.gliding = 0.0, 0
        self.decay = self.pull = 0.0

    def retime(self, goal, glide):
        self.goal = goal << 32
        self.decay, self.pull = glide_words_double(glide)
        self.gliding = 1

    def read_at(self, xs, n, position):
        whole = position >> 32
        if whole < self.least:
            whole, f = self.least, 0.0
        elif whole >= self.top:
            whole, f = self.top, 0.0
        else:
            f = float(position & M32) * (1.0 / TWO32)
        w = weights_double(self.read_name, f)
        b = n - whole - self.before
        y = 0.0
        for j in range(self.points):
            if b + j >= 0:
                y += w[j] * float(xs[b + j])
        return y

    def frame(self, xs, n):
        y = self.read_at(xs, n, self.position)
        if self.gliding:
            self.position, self.speed, self.gliding = glide_step_double(self.position, self.speed, self.goal,
                                                                         self.decay, self.pull)
        return y


def glide_output_error(fmt, read, start, goal, glide, frames, xs):
    """A gliding fixed tap's output against the double tap's on the same integers: the largest error in
    the last bit against the double tap at its own point, and against the double read at the fixed tap's
    point, each where the double value is inside the word."""
    bits = FORMATS[fmt][0]
    lo, hi = -(1 << (bits - 1)), (1 << (bits - 1)) - 1
    longest = max(start, goal) + 8
    d, _ = make_design(read, [(start, 0)], longest, 0)
    stage = Multitap(fmt, read, 1, 64, longest, "held", "frames", ring=False)
    stage.reset(d)
    ref = DoubleTap(read, start, stage.least, stage.top)
    lead = max(start, goal) + 64  # the input has reached every frame the glide reads
    stage.call(d, xs[:lead])
    for n in range(lead):
        ref.frame(xs, n)
    d2, _ = make_design(read, [(goal, 0)], longest, glide)
    stage.take_design(d2)
    ref.retime(goal, glide)
    own = at_fixed = 0.0
    for n in range(lead, lead + frames):
        tap = stage.taps[0]
        point = tap.position if tap.gliding else tap.goal
        w = stage.push(xs[n])
        y = stage.glide_frame(tap, w) if tap.gliding else stage.read(tap.frames, tap.weights, w)
        same = ref.read_at(xs, n, point)
        r = ref.frame(xs, n)
        if lo <= r <= hi:
            own = max(own, abs(y - r))
        if lo <= same <= hi:
            at_fixed = max(at_fixed, abs(y - same))
    return own, at_fixed


def mode_floor_glide(argv):
    print("# python3 docs/sketches/multitap_fixed/model.py floor-glide")
    print("# A gliding tap against the float stage's glide in double (the model's transcription of glide.h's step")
    print("# and glide_design.cpp's two words in double; `library double` runs the rows through the library's own")
    print("# and agree.py compares them), the held step. 1 %: the frame each is within 1 % of its jump. ends: the")
    print("# step each ends on, counted from 0 as docs/design/feedback_delay.md 8.2.5 counts (the battery that pins")
    print("# CAT-FEEDBACK-DELAY-035 counts from 1, one more). sooner: how much sooner the fixed glide ends, of")
    print("# double's. largest: the largest")
    print("# distance between the two read points, in frames. over: the fixed point's overshoot, frames.")
    print("# CAT-FEEDBACK-DELAY-035 states, for 1 to 4,800 frames over jumps of 100 to 4,800: 1 % on double's")
    print("# frame, the end on double's frame or up to 1 % sooner, no overshoot, the point within 2e-6 frames.")
    rows = GLIDE_ROWS
    print("%8s %5s %-22s %19s %21s %8s %11s %9s %6s"
          % ("glide", "sigma", "jump, frames", "1 %: fixed, double", "ends: fixed, double", "sooner", "largest", "over", "v bits"))
    for glide, a, b in rows:
        one_f, one_d, end_f, end_d, worst, over, st = glide_pair(a, b, glide, 8 * glide + 4000)
        sooner = (end_d - end_f) / end_d * 100 if end_d else 0.0
        print("%8d %5d %-22s %19s %21s %7.2f%% %11.3e %9.2e %6d"
              % (glide, speed_shift(glide), "%d to %d" % (a, b), "%s, %s" % (one_f, one_d), "%s, %s" % (end_f, end_d),
                 sooner, worst, over, st["vbits"]))
        assert not (st["position"] or st["e"] or st["2v+w"] or st["speed"])
    print()
    print("# The read point's distance from double by the jump: the largest distance between the two points over")
    print("# a glide from 1 frame to 1 + the jump, in frames and as a multiple of the jump times 2^-32 (the")
    print("# glide's word is a mantissa of 32 bits, so the two glides' shapes differ by about that much of the")
    print("# jump). CAT-FEEDBACK-DELAY-035's 2e-6 frames is over jumps of 100 to 4,800 frames; the multitap's")
    print("# longest jump is 2^31 - 4 frames.")
    jumps = (100, 4800, 48000, 1000000, 8388606, 100000000, (1 << 31) - 4)
    print("%8s %5s  %s" % ("glide", "sigma", "  ".join("%22s" % ("jump %d" % j) for j in jumps)))
    most_ratio = most_frames = under = 0.0
    past = None
    for glide in (1, 20, 480, 4800, 48000):
        cells = []
        for j in jumps:
            _, _, _, _, worst, over, st = glide_pair(1, 1 + j, glide, 8 * glide + 4000)
            assert not (st["position"] or st["e"] or st["2v+w"] or st["speed"]) and over == 0
            ratio = worst * TWO32 / j
            most_frames = max(most_frames, worst)
            if worst > 2e-6:
                most_ratio = max(most_ratio, ratio)
                if past is None or j < past:
                    past = j
            else:
                under = max(under, worst)
            cells.append("%11.3e, %9.4f" % (worst, ratio))
        print("%8d %5d  %s" % (glide, speed_shift(glide), "  ".join(cells)))
    print("# Each cell: the largest distance in frames, and that distance over the jump times 2^-32. Where the")
    print("# distance is 2e-6 frames or under it is at most %.3e frames, about the glide's end, 2^-20 frames, which"
          % under)
    print("# one glide has reached and the other has not. Where it is past 2e-6 frames it is at most %.4f of the"
          % most_ratio)
    print("# jump times 2^-32: %.4f frames at the longest jump. The shortest jump of these past 2e-6 frames is"
          % most_frames)
    print("# %d frames, at a glide of 1 frame." % past)
    print()
    print("# The output while it glides, against the double tap on the same integer input, in the last bit, where")
    print("# the double value is inside the word. tone: 0.89 of the format's one at 0.01 cycles a frame. noise:")
    print("# uniform to 0.89 of it. own point: the double tap at its own read point, so the two points' distance")
    print("# times the input's slope is in it. fixed's point: the double read at the fixed tap's point, which is")
    print("# the read's own floor at a moving fraction.")
    print("%-6s %-10s %6s %-14s %16s %16s %18s"
          % ("format", "read", "glide", "jump", "tone, own point", "noise, own point", "noise, fixed's point"))
    for fmt in FORMATS:
        one = FORMATS[fmt][1]
        peak = min(int(0.89 * one), (1 << (FORMATS[fmt][0] - 1)) - 1)
        for read in ("truncated", "linear", "hermite"):
            for glide, a, b in ((20, 100, 900), (480, 3000, 2000), (4800, 4800, 9600)):
                frames = min(5 * glide + 200, 20000)
                count = frames + max(a, b) + 64
                tone = [int(round(peak * math.sin(2 * math.pi * 0.01 * n))) for n in range(count)]
                noise = noise_input(31, count, peak)
                t_own, _ = glide_output_error(fmt, read, a, b, glide, frames, tone)
                n_own, n_fixed = glide_output_error(fmt, read, a, b, glide, frames, noise)
                print("%-6s %-10s %6d %-14s %16.3f %16.3f %18.3f"
                      % (fmt, read, glide, "%d to %d" % (a, b), t_own, n_own, n_fixed))
    print("# A truncated read takes one frame, so two points a hair apart either read the same frame or, where")
    print("# one has crossed a whole frame and the other has not, frames one apart: its error is 0 or a whole")
    print("# difference of two samples, and it is the point's, not the read's.")


# --- The corner (taps.md 4.4) ---------------------------------------------------------------------------

def corner_fixed(start, first, g1, frames_in, second, g2, least, held=True, limit=12000000):
    """A tap from `start` to `first` frames at g1, then to `second` at g2 after `frames_in` frames, in
    fixed point: the lowest and highest point reached after the change, the frames its whole frames were
    under `least`, the frames it glided after the change, and the step's counts."""
    P = start << 32
    v, sigma = 0, 0
    m, shift, s1 = glide_words(g1)
    v = speed_at(v, sigma, s1)
    sigma = s1
    T = first << 32
    st = new_counts()
    on = 1
    for _ in range(frames_in):
        if on:
            P, v, on = glide_step(P, v, T, m, shift, sigma, held, st)
    m, shift, s2 = glide_words(g2)
    before = v
    if s2 != sigma:
        v = speed_at(v, sigma, s2)
    clamped = s2 > sigma and (abs(before) << (s2 - sigma)) > MOST_SPEED
    sigma = s2
    T = second << 32
    on = 1
    lowest = highest = P
    under = after = 0
    floor = least << 32
    while on and after < limit:
        if P < floor:
            under += 1
        P, v, on = glide_step(P, v, T, m, shift, sigma, held, st)
        after += 1
        if P < lowest:
            lowest = P
        if P > highest:
            highest = P
    return lowest / TWO32, highest / TWO32, under, after, on, st, clamped, s1, s2


def corner_double(start, first, g1, frames_in, second, g2, least, limit=12000000):
    P = start << 32
    v = 0.0
    decay, pull = glide_words_double(g1)
    T = first << 32
    on = 1
    for _ in range(frames_in):
        if on:
            P, v, on = glide_step_double(P, v, T, decay, pull)
    decay, pull = glide_words_double(g2)
    T = second << 32
    on = 1
    lowest = highest = P
    under = after = 0
    floor = least << 32
    while on and after < limit:
        if P < floor:
            under += 1
        P, v, on = glide_step_double(P, v, T, decay, pull)
        after += 1
        if P < lowest:
            lowest = P
        if P > highest:
            highest = P
    return lowest / TWO32, highest / TWO32, under, after, on


CORNER_ROWS = [
    # start, first, g1, frames in, second, g2
    (9000, 3000, 1000, 142, 3001, 48000),
    (9000, 3000, 480, 72, 3001, 4800),
    (9000, 3000, 4800, 723, 3001, 480000),
    (9000, 3000, 4800, 723, 3001, 5000),
    # the reverse: a wider sigma first, then a narrower
    (9000, 3000, 48000, 7230, 3001, 1000),
    (9000, 3000, 4800, 723, 3001, 480),
    (9000, 3000, 480000, 72300, 3001, 4800),
    (9000, 3000, 5000, 753, 3001, 4800),
    # across the sign of sigma
    (9000, 3000, 3, 1, 3001, 480),
    (9000, 3000, 480, 72, 3001, 3),
    (9000, 3000, 16, 3, 3001, 20000),
    (9000, 3000, 20000, 3000, 3001, 16),
    # upward from 100 frames, a jump of 48,000 at a glide of 1 and a long glide a frame later: taps.md 4.4's
    # case of the point's word (then 48,000 at 2^20), and two beside it
    (100, 48100, 1, 1, 48000, 1 << 20),
    (100, 48100, 1, 1, 1048576, 1 << 20),
    (100, 48100, 1, 1, 100000, 1 << 17),
]

# The 14 rows of floor-glide's first table that a line can hold, and the two across the word.
GLIDE_ROWS = [(1, 900, 100), (2, 100, 900), (5, 900, 100), (9, 100, 900), (16, 2000, 3000), (20, 100, 900),
              (31, 3000, 2000), (32, 100, 900), (100, 2000, 3000), (480, 3000, 2000), (4800, 4800, 2400),
              (4800, 4800, 9600), (48000, 4800, 9600), (1 << 20, 1000, 2000), (1, 1, 2000000000),
              (4800, 2000000000, 1)]


def low_end(start_point, goal, glide, whole, limit):
    """A glide to `goal` frames from a point at `start_point` (Q32.32) and no speed, in fixed point with
    the held step, its error held to int64 or carried `whole`, beside double: the frame each is within
    1 % of the jump and at rest, the largest distance between the two points, the fixed step's first
    speed over double's, and the largest |2 v + a e| of 2^63 with whether it left int64."""
    m, shift, sigma = glide_words(glide)
    decay, pull = glide_words_double(glide)
    T = goal << 32
    P = D = start_point
    v, vd = 0, 0.0
    on_f = on_d = 1
    one_f = one_d = rest_f = rest_d = None
    jump = abs(T - P)
    worst = 0
    first = None
    st = new_counts()
    for n in range(1, limit + 1):
        if on_f:
            P, v, on_f = glide_step(P, v, T, m, shift, sigma, True, st, whole)
            if not on_f:
                rest_f = n
        if on_d:
            D, vd, on_d = glide_step_double(D, vd, T, decay, pull)
            if not on_d:
                rest_d = n
        if n == 1:
            first = (v / 2.0 ** (32 + sigma)) / vd if vd else 0.0
        if one_f is None and abs(P - T) * 100 <= jump:
            one_f = n
        if one_d is None and abs(D - T) * 100 <= jump:
            one_d = n
        worst = max(worst, abs(P - D))
        if not on_f and not on_d:
            break
    return one_f, one_d, rest_f, rest_d, worst / TWO32, first, st


def mode_corner(argv):
    print("# python3 docs/sketches/multitap_fixed/model.py corner")
    print("# taps.md 4.4's corner: a tap gliding from one time to another, then given a third with a new")
    print("# glide_frames some frames in, the held step, beside the float stage's glide in double; Hermite's least")
    print("# time, 1 frame. reaches: the lowest point after the change, or the highest for a row that runs")
    print("# upward. least: the frames the point's whole frames were under 1, read held at the least time. rests:")
    print("# the frames it glides after the change. differ: fixed against double, of double's. held to 2^61: the")
    print("# speed was held where the design was taken up (a speed past 2^(29 - sigma') frames a frame).")
    print("# E27's bound is a glide that ends up to 0.7 % sooner than double's.")
    print("%-24s %-22s %-9s %5s %29s %21s %25s %8s %8s"
          % ("from, to, then", "glide_frames, then", "sigma", "in", "reaches: fixed, double", "least: fixed, double",
             "rests: fixed, double", "differ", ""))
    for start, first, g1, frames_in, second, g2 in CORNER_ROWS:
        lf, hf, uf, af, on_f, st, clamped, s1, s2 = corner_fixed(start, first, g1, frames_in, second, g2, 1)
        ld, hd, ud, ad, on_d = corner_double(start, first, g1, frames_in, second, g2, 1)
        up = first > start
        reach_f, reach_d = (hf, hd) if up else (lf, ld)
        differ = (ad - af) / ad * 100
        notes = []
        if abs(differ) > 0.7:
            notes.append("past 0.7 %")
        if clamped:
            notes.append("held to 2^61")
        if st["position"] or st["e"]:
            notes.append("point held %d, error held %d" % (st["position"], st["e"]))
        if on_f or on_d:
            notes.append("not at rest in the limit")
        print("%-24s %-22s %-9s %5d %29s %21s %25s %+7.2f%% %s"
              % ("%d, %d, %d" % (start, first, second), "%d, then %d" % (g1, g2), "%d to %d" % (s1, s2), frames_in,
                 "%.1f, %.1f" % (reach_f, reach_d), "%d, %d" % (uf, ud), "%d, %d" % (af, ad), differ, "; ".join(notes)))
        assert not (st["2v+w"] or st["speed"])
    print("# The double column is the model's transcription of the library's double designer and step; `library")
    print("# double` (library.cpp) runs the rows through the library's own multitap<double>, and agree.py compares.")
    print("# taps.md 4.4's table is double's (CAT-MULTITAP-016, and docs/sketches/taps/measure.cpp's corner()): for")
    print("# the first four rows -32,605.6, -2,052.8, -74,969.2 and 3,001.0 frames, 36,673, 1,520, 437,093 and 0")
    print("# frames at the least time, and 200,030, 19,348, 1,919,051 and 18,559 frames to rest. Its case of the")
    print("# point's word is the row 100, 48100, 48000: 5,746,115 frames to rest in double, the point held at the")
    print("# word's end. The two rows under it are that case with other third times.")
    print()
    print("# The word's low end. The held step holds the error P - T to int64: a goal is a time and not negative,")
    print("# so the error leaves the word only where the point is more than 2^31 frames under its goal, and there")
    print("# it is taken as 2^31 frames under. The float stage's step in double takes it whole, up to 2^32 frames.")
    print("# From a point at the word's least or beside it and no speed, to 2^31 - 3 frames: the fixed step with")
    print("# its error held, and with it carried whole (65 bits), each beside double. 1 %: the frame each is")
    print("# within 1 % of the jump. first: the fixed step's first speed over double's. apart: the two points'")
    print("# largest distance, in frames and of the jump. sum: the largest |2 v + a e| of 2^63.")
    print("%-22s %8s %-7s %19s %8s %7s %25s %23s %7s %s"
          % ("the point starts at", "glide", "error", "1 %: fixed, double", "later", "first", "rests: fixed, double",
             "apart", "sum", ""))
    top = (1 << 31) - 3
    for label, start_point in (("-2^31 frames", I64_MIN), ("-2^30 frames", -(1 << 62)), ("0 frames", 0)):
        for glide in (64, 4800, 48000):
            for whole in (False, True):
                one_f, one_d, rest_f, rest_d, apart, first, st = low_end(start_point, top, glide, whole, 60 * glide + 4000)
                jump = (top << 32) - start_point
                left = st["2v+w"] + st["speed"] + st["position"]
                print("%-22s %8d %-7s %19s %+7.2f%% %7.4f %25s %13.1f, %6.2f%% %7.4f %s"
                      % (label, glide, "whole" if whole else "held", "%d, %d" % (one_f, one_d),
                         100.0 * (one_f - one_d) / one_d, first, "%s, %s" % (rest_f, rest_d), apart,
                         100.0 * apart * TWO32 / jump, st["tmax"] / 2.0 ** 63,
                         "error held on %d frames" % st["e"] if st["e"] else "" if not left
                         else "LEFT int64: point %d, sum %d, speed %d" % (st["position"], st["2v+w"], st["speed"])))
    print("# With the error held the tap is pulled by half of what double's is from the word's least and by two")
    print("# thirds from -2^30 frames, and returns later; from 0 frames, where the error is inside the word, the")
    print("# two columns are the same. With the error whole 2 v + a e stayed inside int64 in these nine rows: nine")
    print("# rows, not a bound (a 2^sigma is up to 0.4149, and twice the word times that is 0.83 of 2^63 before 2 v).")


# --- The search -------------------------------------------------------------------------------------------

def draw_run(rng, least, longest):
    """One run: a time at rest, then four retimes, each a new time, a glide length and the frames run."""
    def a_time():
        k = rng.randrange(4)
        if k == 0:
            return least + rng.randrange(16)
        if k == 1:
            return longest - rng.randrange(16)
        return rng.randrange(least, longest + 1)

    def a_glide():
        k = rng.randrange(16)
        if k == 0:
            return 0
        if k < 6:
            return 1 + rng.randrange(16)
        if k < 11:
            return int(2 ** rng.uniform(4, 12))
        return min(MOST_GLIDE, int(2 ** rng.uniform(12, 24)))

    return a_time(), [(a_time(), a_glide(), 1 + rng.randrange(2000)) for _ in range(4)]


def run_search_case(start, retimes, held, last):
    """Runs one case on a tap alone. Returns the first intermediate that left int64 (and the retime and
    frame), the counts, the point's extremes, and whether it was still gliding when the frames ran out."""
    P = T = start << 32
    v, sigma, m, shift = 0, 0, 0, 0
    on = 0
    st = new_counts()
    lowest = highest = P
    first = None
    past = 0
    for index, (time, glide, frames) in enumerate(retimes):
        goal = time << 32
        if goal != T:
            T = goal
            if glide == 0:
                P, v, on = T, 0, 0
            else:
                nm, nshift, nsigma = glide_words(glide)
                if nsigma != sigma:
                    v = speed_at(v, sigma, nsigma)
                elif abs(v) > MOST_SPEED:
                    past += 1
                m, shift, sigma, on = nm, nshift, nsigma, 1
        run = last if index == len(retimes) - 1 else frames
        for n in range(run):
            if not on:
                break
            before = (st["position"], st["e"], st["2v+w"], st["speed"])
            P, v, on = glide_step(P, v, T, m, shift, sigma, held, st)
            if P < lowest:
                lowest = P
            if P > highest:
                highest = P
            if first is None:
                now = (st["position"], st["e"], st["2v+w"], st["speed"])
                if now != before:
                    names = [k for k, a, b in zip(("the point", "the error", "2 v + a e", "the speed"), before, now) if a != b]
                    first = (" and ".join(names), index, n)
                    if not held:
                        return first, st, lowest, highest, on, past
    return first, st, lowest, highest, on, past


SEARCH_RANGES = {
    # name: (the block's title, the least time, the longest)
    "multitap": ("the multitap's longest time, 2^31 - 1 less Hermite's 2", 1, (1 << 31) - 3),
    "feedback": ("feedback_delay's longest time, 8,388,607 frames", 1, 8388607),
}


def search_cases(which, runs, last):
    """The cases `search` draws for a range: (start, [(time, glide_frames, frames)]), the last design's
    frames `last`."""
    _, least, longest = SEARCH_RANGES[which]
    rng = random.Random(7)
    cases = []
    for _ in range(runs):
        start, retimes = draw_run(rng, least, longest)
        retimes[-1] = (retimes[-1][0], retimes[-1][1], last)
        cases.append((start, retimes))
    return cases


def mode_cases(argv):
    """Writes the search's cases for compose to replay: `case K START` and then TIME GLIDE FRAMES for
    each design."""
    which = argv[0] if argv else "multitap"
    runs = int(argv[1]) if len(argv) > 1 else 3000
    last = int(argv[2]) if len(argv) > 2 else 20000
    print("# python3 docs/sketches/multitap_fixed/model.py cases %s %d %d" % (which, runs, last))
    print("# The cases of `search` for %s (seed 7): case K START, then TIME GLIDE FRAMES for each design." % which)
    for k, (start, retimes) in enumerate(search_cases(which, runs, last)):
        print("case %d %d %s" % (k, start, " ".join("%d %d %d" % r for r in retimes)))


def read_cases(path):
    cases = []
    with open(path) as f:
        for line in f:
            tok = line.split()
            if not tok or tok[0].startswith("#"):
                continue
            assert tok[0] == "case" and len(tok) % 3 == 0, line
            numbers = [int(t) for t in tok[1:]]
            cases.append((numbers[0], numbers[1], [tuple(numbers[i:i + 3]) for i in range(2, len(numbers), 3)]))
    return cases


def replay_case(start, retimes, held):
    """One case on a tap alone, as compose's replay runs it. Returns what left int64 first (with the
    held step: what was first held), the design (from 1) and the frame of it, the frames the point and
    the error were held, and the point, the speed and the flag at the end. With the library's step the
    case stops before the step that leaves int64, and the state is the one there."""
    P = T = start << 32
    v = sigma = m = shift = on = 0
    st = new_counts()
    first, at_design, at_frame = "none", 0, 0
    for index, (time, glide, frames) in enumerate(retimes):
        goal = time << 32
        if goal != T:
            T = goal
            if glide == 0:
                P, v, on = T, 0, 0
            else:
                nm, nshift, nsigma = glide_words(glide)
                if nsigma != sigma:
                    v = speed_at(v, sigma, nsigma)
                m, shift, sigma, on = nm, nshift, nsigma, 1
        for n in range(frames):
            if not on:
                break
            before = dict(st)
            nP, nv, non = glide_step(P, v, T, m, shift, sigma, held, st)
            what = [name for key, name in (("e", "error"), ("position", "point")) if st[key] != before[key]]
            if held or not what:
                if st["2v+w"] != before["2v+w"]:
                    what.append("sum")
                elif st["speed"] != before["speed"]:
                    what.append("speed")
            if what and first == "none":
                first, at_design, at_frame = "+".join(what), index + 1, n
            if what and not held:
                return first, at_design, at_frame, 0, 0, P, v, 1
            P, v, on = nP, nv, non
    return first, at_design, at_frame, st["position"], st["e"], P, v, on


def mode_replay(argv):
    """`replay FILE library|held`: one line a case, which compose's replay prints too."""
    path, step = argv[0], argv[1]
    assert step in ("library", "held")
    for k, start, retimes in read_cases(path):
        print("%d %s %d %d %d %d %d %d %d" % ((k,) + replay_case(start, retimes, step == "held")))


def describe(start, retimes):
    return "at rest at %d; " % start + "; ".join("to %d at a glide of %d for %d frames" % r for r in retimes)


def search_block(label, least, longest, runs, seed, last):
    print("## %s: times from %d to %d frames" % (label, least, longest))
    for step in ("library", "held"):
        rng = random.Random(seed)
        left = {}
        first_case = None
        lowest, highest = longest << 32, 0
        cut = past = vbits = tbits = vmax = tmax = past61 = 0
        held_point = held_error = sum_left = speed_left = 0
        for k in range(runs):
            start, retimes = draw_run(rng, least, longest)
            first, st, lo, hi, on, eq = run_search_case(start, retimes, step == "held", last)
            lowest, highest = min(lowest, lo), max(highest, hi)
            cut += 1 if on else 0
            past += eq
            vbits, tbits = max(vbits, st["vbits"]), max(tbits, st["tbits"])
            vmax, tmax = max(vmax, st["vmax"]), max(tmax, st["tmax"])
            past61 += st["past"]
            if step == "held":
                held_point += 1 if st["position"] else 0
                held_error += 1 if st["e"] else 0
                sum_left += 1 if st["2v+w"] else 0
                speed_left += 1 if st["speed"] else 0
                if first is not None and first_case is None:
                    first_case = (k, first, start, retimes)
            elif first is not None:
                left[first[0]] = left.get(first[0], 0) + 1
                if first_case is None:
                    first_case = (k, first, start, retimes)
        if step == "library":
            total = sum(left.values())
            print("step library: %d of %d runs leave int64 (%s); each such run stops there, undefined in C++"
                  % (total, runs, ", ".join("%s first in %d" % kv for kv in sorted(left.items())) or "none"))
        else:
            print("step held: the point is held in %d of %d runs and the error in %d; after holding, 2 v + a e leaves"
                  " int64 in %d and the speed in %d" % (held_point, runs, held_error, sum_left, speed_left))
        if first_case is not None:
            k, first, start, retimes = first_case
            print("  the first: run %d, %s, on frame %d after retime %d: %s"
                  % (k, first[0], first[2], first[1] + 1, describe(start, retimes)))
        print("  the point's extremes: %.6g to %.6g frames; the largest |v| %.4f of 2^63 and |2 v + a e| %.4f of 2^63;"
              % (lowest / TWO32, highest / TWO32, vmax / 2.0 ** 63, tmax / 2.0 ** 63))
        print("  %d runs still gliding after the last retime's %d frames; a step's new speed is past 2^61 on %d frames,"
              % (cut, last, past61))
        print("  and %d retimes at an equal sigma come with a speed past 2^61" % past)


def chain_phase(state, time, glide, rule, cap=4000000):
    """Takes up a time and a glide from `state` (the point, the speed, its sigma, the goal) and runs the
    held step until `rule`: "one" frame, the speed fallen to "half" of what it was taken up at, or the
    speed's sign "turn"ed. Returns the state, the frames run and whether the point reached its word's end."""
    P, v, sigma, T = state
    T = time << 32
    m, shift, nsigma = glide_words(glide)
    if nsigma != sigma:
        v = speed_at(v, sigma, nsigma)
    sigma = nsigma
    st = new_counts()
    v0 = abs(v)
    n = 0
    on = 1
    while on and n < cap:
        nP, nv, on = glide_step(P, v, T, m, shift, sigma, True, st)
        n += 1
        stop = (rule == "one" or (rule == "half" and (abs(nv) * 2 <= v0 or v0 == 0))
                or (rule == "turn" and n > 1 and (nv >= 0) != (v >= 0)))
        P, v = nP, nv
        if st["position"] or stop:
            break
    return (P, v, sigma, T), n, bool(st["position"])


def chain_by_rule(least, longest, start_low, cycles, coast, first_sigma, stages):
    """A chain of designs made by rule, with no number chosen by hand: `cycles` times a glide of 1 frame
    toward the far end for a frame and one of `coast` frames back until the point turns; then a glide of 1
    frame for a frame and `stages` glides of 2^(sigma + 5) - 1 frames, sigma from `first_sigma` up, toward
    alternate ends, each taken up when the speed has fallen to half of what the one before left (the
    scale's hold, 2^(29 - sigma) frames a frame, is then just past it), the last run until the point turns.
    The chain ends on the frame the point reaches its word's end. Returns (time, glide_frames, frames)s."""
    a, b = (least, longest) if start_low else (longest, least)
    plan = []
    for c in range(cycles):
        plan += [(b, 1, "one"), (a, coast, "turn")]
    plan.append((b, 1, "one"))
    t = a
    for k in range(stages):
        plan.append((t, (1 << (first_sigma + k + 5)) - 1, "turn" if k == stages - 1 else "half"))
        t = b if t == a else a
    state = (a << 32, 0, 0, a << 32)
    chain = []
    for time, glide, rule in plan:
        state, n, hit = chain_phase(state, time, glide, rule)
        chain.append((time, glide, n))
        if hit:
            return a, chain, True
    return a, chain, False


def replay(start, chain, held, last):
    """Replays a chain on a tap alone, its last retime for `last` frames. Returns what left int64 first
    and on which frame, the counts, the point's extremes, the frames run and whether it still glides."""
    P = T = start << 32
    v = sigma = m = shift = on = 0
    st = new_counts()
    lowest = highest = P
    frames = 0
    first = None
    names = (("position", "the point"), ("e", "the error"), ("2v+w", "2 v + a e"), ("speed", "the speed"))
    for index, (time, glide, n) in enumerate(chain):
        T = time << 32
        nm, nshift, nsigma = glide_words(glide)
        if nsigma != sigma:
            v = speed_at(v, sigma, nsigma)
        m, shift, sigma, on = nm, nshift, nsigma, 1
        for i in range(last if index == len(chain) - 1 else n):
            if not on:
                break
            before = dict(st)
            P, v, on = glide_step(P, v, T, m, shift, sigma, held, st)
            frames += 1
            lowest, highest = min(lowest, P), max(highest, P)
            if first is None:
                moved = [words for key, words in names if st[key] != before[key]]
                if moved:
                    first = (" and ".join(moved), frames, index + 1)
    return first, st, lowest, highest, frames, on


def directed(label, least, longest, start_low, cycles, coast, first_sigma, stages, last):
    start, chain, hit = chain_by_rule(least, longest, start_low, cycles, coast, first_sigma, stages)
    frames = sum(n for _, _, n in chain)
    print("%s: %d designs over %d frames; the point %s its word's end" % (label, len(chain), frames,
                                                                        "reaches" if hit else "does not reach"))
    return given(None, start, chain, last), hit


def given(label, start, chain, last):
    if label is not None:
        print("%s: %d designs" % (label, len(chain)))
    print("  %s" % describe(start, chain))
    for step in ("library", "held"):
        first, st, lowest, highest, ran, on = replay(start, chain, step == "held", last)
        if step == "library":
            print("  step library: %s; then, wrapped as two's complement, the point runs from %.6g to %.6g frames"
                  % ("%s leaves int64 on frame %d, in retime %d (undefined in C++)" % first if first
                     else "nothing leaves int64", lowest / TWO32, highest / TWO32))
        else:
            print("  step held: the point held on %d frames and the error on %d, the first on frame %s; 2 v + a e left"
                  " int64 on %d and the speed on %d; the point from %.6g to %.6g frames; the largest |v| %.4f of 2^63,"
                  " |2 v + a e| %.4f; %s after %d frames"
                  % (st["position"], st["e"], first[1] if first else "none", st["2v+w"], st["speed"], lowest / TWO32,
                     highest / TWO32, st["vmax"] / 2.0 ** 63, st["tmax"] / 2.0 ** 63,
                     "still gliding" if on else "at rest", ran))
    return chain


def adversary(label, least, longest, objective, frames, start=None, start_chain=None):
    """A greedy adversary with the held step: every frame it keeps the design or takes up one of 110 (a
    time at either end, beside either end or in the middle, with one of 22 glide lengths), whichever makes
    `objective` largest on that frame: "speed", |v'|, or "sum", |2 v + a e| on the frame after. Returns
    the largest |v| and |2 v + a e| in bits, the counts and the point's extremes."""
    glides = [1, 2, 3, 4, 5, 7, 8, 11, 15, 16, 23, 31, 32, 63, 127, 255, 1023, 4095, 65535, (1 << 20) - 1,
              (1 << 22) - 1, MOST_GLIDE]
    times = [least, least + 1, longest // 2, longest - 1, longest]
    words = {g: glide_words(g) for g in glides}
    P = T = (least if start is None else start) << 32
    v = sigma = 0
    m, shift = words[16][0], words[16][1]
    st = new_counts()
    rng = random.Random(11) if objective.startswith("random") else None
    every = int(objective.split()[1]) if rng else 0
    if start_chain:
        for time, glide, n in start_chain:
            T = time << 32
            m, shift, nsigma = glide_words(glide)
            if nsigma != sigma:
                v = speed_at(v, sigma, nsigma)
            sigma = nsigma
            for i in range(n):
                P, v, on = glide_step(P, v, T, m, shift, sigma, True, st)
    lowest = highest = P
    most_v = most_t = 0
    scratch = new_counts()
    for frame in range(frames):
        best = None
        options = [(T >> 32, None)] + [(t, g) for t in times if (t << 32) != T for g in glides]
        if rng:  # a storm: a retime drawn at random one frame in `every`
            options = [options[1 + rng.randrange(len(options) - 1)] if rng.randrange(every) == 0 else options[0]]
        for time, glide in options:
            if glide is None:
                cm, cshift, csigma, cv = m, shift, sigma, v
            else:
                cm, cshift, csigma = words[glide]
                cv = speed_at(v, sigma, csigma) if csigma != sigma else v
            goal = time << 32
            nP, nv, on = glide_step(P, v if glide is None else cv, goal, cm, cshift, csigma, True, scratch)
            if not on and not rng:
                continue
            if rng:
                score = 0
            elif objective == "speed":
                score = abs(nv)
            else:
                e = sat64(nP - goal)
                k = cshift - csigma
                score = abs(2 * nv + ((cm * e + (1 << (k - 1))) >> k))
            if best is None or score > best[0]:
                best = (score, time, glide, cm, cshift, csigma, cv)
        if best is None:
            break
        _, time, glide, m, shift, sigma, v = best
        T = time << 32
        P, v, on = glide_step(P, v, T, m, shift, sigma, True, st)
        lowest, highest = min(lowest, P), max(highest, P)
    print("%-30s %-10s %7d %8.4f %10.4f %7d %7d %8d %6d  %.4g to %.4g"
          % (label, objective, frames, st["vmax"] / 2.0 ** 63, st["tmax"] / 2.0 ** 63, st["position"], st["e"],
             st["2v+w"], st["speed"],
             lowest / TWO32, highest / TWO32))
    return st


def beam_adversary(longest, start, chain, depth, width):
    """A beam over the held step's states, a tap alone: from every state kept, the design kept or one of
    80 taken up (5 times, 16 glide lengths), a frame run; of the states that result it keeps the `width`
    with the largest |v| under a glide of 7 frames or fewer (sigma -2 and under, where no simple bound
    holds the speed), half as many of any glide, a quarter with the point furthest out and a quarter drawn.
    Returns the largest |v| and |2 v + a e| under those short glides and under any, as fractions of 2^63,
    and the count of frames on which 2 v + a e or the new speed left int64."""
    glides = [1, 2, 3, 4, 5, 7, 8, 15, 16, 31, 32, 63, 127, 1023, 65535, MOST_GLIDE]
    times = [1, 2, longest // 2, longest - 1, longest]
    words = {g: glide_words(g) for g in glides}
    P = T = start << 32
    v = sigma = 0
    m, shift = words[16][0], words[16][1]
    st = new_counts()
    for time, glide, n in (chain or []):
        T = time << 32
        m, shift, nsigma = glide_words(glide)
        if nsigma != sigma:
            v = speed_at(v, sigma, nsigma)
        sigma = nsigma
        for i in range(n):
            P, v, on = glide_step(P, v, T, m, shift, sigma, True, st)
    states = {(P, v, T, m, shift, sigma)}
    short_v = short_t = any_v = any_t = 0.0
    left = 0
    for d in range(depth):
        found = {}
        for (P, v, T, m, shift, sigma) in states:
            for time, glide in [(T >> 32, None)] + [(t, g) for t in times if (t << 32) != T for g in glides]:
                if glide is None:
                    cm, cshift, csigma, cv = m, shift, sigma, v
                else:
                    cm, cshift, csigma = words[glide]
                    cv = speed_at(v, sigma, csigma) if csigma != sigma else v
                goal = time << 32
                c = new_counts()
                nP, nv, on = glide_step(P, cv, goal, cm, cshift, csigma, True, c)
                left += c["2v+w"] + c["speed"]
                tf, vf = c["tmax"] / 2.0 ** 63, abs(nv) / 2.0 ** 63
                any_t, any_v = max(any_t, tf), max(any_v, vf)
                if csigma <= -2:
                    short_t, short_v = max(short_t, tf), max(short_v, vf)
                if on:
                    found[(nP, nv, goal, cm, cshift, csigma)] = (vf, csigma <= -2, abs(nP))
        items = sorted(found.items())
        keep = sorted((i for i in items if i[1][1]), key=lambda i: -i[1][0])[:width]
        keep += sorted(items, key=lambda i: -i[1][0])[:width // 2]
        keep += sorted(items, key=lambda i: -i[1][2])[:width // 4]
        keep += random.Random(d).sample(items, min(len(items), width // 4))
        states = {i[0] for i in keep}
    return short_v, short_t, any_v, any_t, left


def mode_search(argv):
    runs = int(argv[0]) if argv else 3000
    last = int(argv[1]) if len(argv) > 1 else 20000
    which = argv[2] if len(argv) > 2 else "all"
    print("# python3 docs/sketches/multitap_fixed/model.py search %d %d %s" % (runs, last, which))
    print("# %d seeded runs a block (seed 7), the same runs for both steps: a tap at rest at a time, then four" % runs)
    print("# retimes, each a new time (a quarter within 16 frames of the least, a quarter within 16 of the")
    print("# longest, half anywhere), a glide_frames (1 in 16 is 0, 5 in 16 are 1 to 16, 5 in 16 are 2^4 to 2^12 and")
    print("# 5 in 16 are 2^12 to 2^24, drawn evenly in the logarithm) and 1 to 2000 frames run, the last retime")
    print("# run until the tap rests or for %d frames. Every design is one the designer accepts. A tap alone:" % last)
    print("# no line. Python's integers do not wrap, so each of the step's intermediates is seen where it leaves")
    print("# int64: the point, the error P - T, 2 v + a e and the new speed.")
    for name in ("multitap", "feedback"):
        if which in ("all", name):
            title, least, longest = SEARCH_RANGES[name]
            search_block(title, least, longest, runs, 7, last)
    if which in ("all", "directed"):
        print("## Directed: chains made by a rule (chain_by_rule: a glide of 1 frame toward the far end for a")
        print("## frame and one of 2047 frames back until the point turns, so many times; then a glide of 1 frame")
        print("## for a frame and glides of 2^(sigma + 5) - 1 frames at rising sigma toward alternate ends, each")
        print("## taken up when the speed has halved). Every design is one the designer accepts; a tap alone. The")
        print("## last design is then run for %d frames with each step." % last)
        up = directed("a longest time of 20,000 frames, from the least time", 1, 20000, True, 2, 2047, 2, 6, last)
        down = directed("a longest time of 20,000 frames, from the longest", 1, 20000, False, 2, 2047, 2, 6, last)
        directed("a longest time of 20,000 frames, one kick alone", 1, 20000, True, 0, 2047, 6, 6, last)
        directed("a longest time of 480 frames", 1, 480, True, 3, 2047, 2, 8, last)
        directed("feedback_delay's longest, 8,388,607, one kick alone", 1, 8388607, True, 0, 2047, 6, 4, last)
        given("the multitap's longest, 2^31 - 3: two designs, both toward the far end", 1,
              [((1 << 31) - 3, 1, 1), ((1 << 31) - 4, 2047, 2000)], last)
        given("the multitap's longest, 2^31 - 3: two designs on consecutive frames (compose worst's)", 1073741822,
              [(2147483644, 3, 1), (2147483645, 8, 2000)], last)
        same = up[0] == RUNAWAY_UP and down[0] == RUNAWAY_DOWN
        print("# the scenarios runaway_up and runaway_down are the first two chains: %s" % ("yes" if same else "NO"))
        assert same


    if which in ("all", "adversary"):
        print("## An adversary, the held step, a tap alone. speed, sum: every frame it keeps the design or takes up")
        print("## one of 110 (a time at either end, beside either end or in the middle, with one of 22 glide lengths),")
        print("## whichever makes |v'| (speed) or the next frame's |2 v + a e| (sum) largest. random N: a storm, one")
        print("## of the 110 drawn (seed 11) one frame in N. |v|, sum: the largest |v| and |2 v + a e| reached, as")
        print("## fractions of 2^63. point, error: the frames each was held. left: the frames 2 v + a e and the new")
        print("## speed left int64 after holding.")
        print("%-30s %-10s %7s %8s %10s %7s %7s %8s %6s  %s"
              % ("start, longest", "aims", "frames", "|v|", "sum", "point", "error", "left:sum", "speed", "the point, frames"))
        left = past61 = 0
        for label, longest, start, chain in (("at rest, 20,000", 20000, None, None),
                                             ("at rest, 8,388,607", 8388607, None, None),
                                             ("at rest, 2^31 - 3", (1 << 31) - 3, None, None),
                                             ("after runaway_up, 20,000", 20000, 1, RUNAWAY_UP),
                                             ("after runaway_down, 20,000", 20000, 20000, RUNAWAY_DOWN)):
            for objective, frames in (("speed", 3000), ("sum", 3000), ("random 1", 200000), ("random 4", 200000),
                                      ("random 64", 200000)):
                st = adversary(label, 1, longest, objective, frames, start, chain)
                left += st["2v+w"] + st["speed"]
                past61 += st["past"]
        print("## A beam of 200 states over 60 frames (beam_adversary: 80 designs or none from each state every")
        print("## frame), aimed at the speed under glides of 7 frames or fewer.")
        print("%-30s %22s %22s %6s" % ("start, longest", "glide <= 7: |v|, sum", "any glide: |v|, sum", "left"))
        for label, longest, start, chain in (("at rest, 20,000", 20000, 1, None),
                                             ("at rest, 8,388,607", 8388607, 1, None),
                                             ("at rest, 2^31 - 3", (1 << 31) - 3, 1, None),
                                             ("after runaway_up, 20,000", 20000, 1, RUNAWAY_UP),
                                             ("after runaway_down, 20,000", 20000, 20000, RUNAWAY_DOWN)):
            short_v, short_t, any_v, any_t, n = beam_adversary(longest, start, chain, 60, 200)
            left += n
            print("%-30s %22s %22s %6d" % (label, "%.4f, %.4f" % (short_v, short_t), "%.4f, %.4f" % (any_v, any_t), n))
        print("# 2 v + a e or the new speed left int64 after holding on %d frames in all; under the adversary's 25 rows"
              % left)
        print("# a step's new speed was past 2^61 on %d frames" % past61)
        print("# The largest sum, 0.9149 of 2^63, is a speed held at 2^61 where a design of a wider sigma is taken up,")
        print("# with the error at the word's end on the speed's side: 2 2^61 + a 2^sigma 2^63, a 2^sigma at most")
        print("# 6.638 / 16 = 0.4149. Where every glide is of 6 frames or more |v| <= 2^61 is kept: by the step,")
        print("# since |v'| <= |1 - 2a| |v| + a |w| with |w| <= a 2^sigma 2^63 gives at most 2^61 from 2^61 at every")
        print("# such length (`designer` prints the factor), and by a design taken up, which holds a widened speed")
        print("# there and halves a narrowed one. So there the sum cannot leave int64. For 5 frames or fewer that")
        print("# bound does not close (the factor is past 1), and what holds is this search's evidence.")
        assert left == 0


# --- The model's double beside the library's (library.cpp's double and rest; agree.py) --------------------

def mode_double_rows(argv):
    """One line a row of `corner` and of `floor-glide`'s first table, the model's double alone, as those
    tables print it: what `library double` prints from the library's own multitap<double>, and from the
    library's double designer and step with no stage (a row whose line no host holds has that alone)."""
    for start, first, g1, frames_in, second, g2 in CORNER_ROWS:
        lowest, highest, under, after, _ = corner_double(start, first, g1, frames_in, second, g2, 1)
        print("corner %d %d %d %d %d %d: %.1f %.1f %d %d" % (start, first, g1, frames_in, second, g2, lowest, highest, under, after))
    for glide, a, b in GLIDE_ROWS:
        _, one, _, end, _, _, _ = glide_pair(a, b, glide, 8 * glide + 4000)
        print("glide %d %d %d: %d %d" % (glide, a, b, one, end))


def rest_cases():
    """floor-rest's inputs at the requirement's seven fractions and at 1, 2^31 and 2^32 - 1 of 2^32, the
    three seeds, linear and Hermite in each format; and what its search found."""
    seven = [int(f * TWO32) for f in (0.013, 0.25, 0.37, 0.5, 0.71, 0.9, 0.9999)]
    for fmt in FORMATS:
        bits, one = FORMATS[fmt]
        peak = min(int(0.89 * one), (1 << (bits - 1)) - 1)
        for read in ("linear", "hermite"):
            for q in seven + [1, 1 << 31, M32]:
                for seed in (21, 22, 23):
                    yield fmt, read, q, noise_input(seed * 1000003 + (q & 0xFFFF), 4000, peak)
    for fmt, q, xs in reach_inputs():
        yield fmt, "hermite", q, [0] * 12 + xs + [0] * 12


def mode_rest_cases(argv):
    """Writes the cases to the file named (`format read fraction count x...` a line) for compose's `rest`,
    and prints the model's line for each: the largest |fixed - double| in the last bit where the double
    read is inside the word."""
    with open(argv[0], "w") as f:
        for fmt, read, q, xs in rest_cases():
            f.write("%s %s %d %d %s\n" % (fmt, read, q, len(xs), " ".join(str(x) for x in xs)))
            print("%s %s %d %.6f" % (fmt, read, q, rest_error(fmt, read, q, xs)))


MODES = {
    "double-rows": mode_double_rows, "rest-cases": mode_rest_cases,
    "run": mode_run, "coverage": mode_coverage, "orders": mode_orders, "steps": mode_steps, "state": mode_state,
    "designer": mode_designer, "floor-rest": mode_floor_rest, "floor-glide": mode_floor_glide, "corner": mode_corner,
    "search": mode_search, "fuzz": mode_fuzz, "cases": mode_cases, "replay": mode_replay,
}

if __name__ == "__main__":
    try:
        import signal
        signal.signal(signal.SIGPIPE, signal.SIG_DFL)  # a reader that closes early ends the run quietly
    except (ImportError, AttributeError, ValueError):
        pass
    if len(sys.argv) < 2 or (sys.argv[1] not in MODES and sys.argv[1] != "scenarios"):
        raise SystemExit("usage: model.py scenarios | " + " | ".join(MODES))
    if sys.argv[1] == "scenarios":
        sys.stdout.write(undefined_text() if sys.argv[2:] == ["undefined"] else scenario_text())
    else:
        MODES[sys.argv[1]](sys.argv[2:])
