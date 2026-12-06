# Copyright 2026 Timothy Place
"""E4 and E5 of the third-band exploration (README.md, section 4): a bit-exact model, in Python
integers, of the first-order allpass sections of include/catenae/detail/iir_allpass.h in Q15 and
Q31 with G guard bits (G = 2 is the library's arithmetic today, Q2.29 and Q2.60 joints; G = 3 is
the proposal for the stage by 3, Q3.28 and Q3.59), the two- and three-path machines over it, and
every measurement the two items ask for. Throwaway evidence, not library code.

  python3 fixed_model.py                    # everything below, about two and a half minutes
  python3 fixed_model.py --frames 100000    # longer round-off signals (default 30000 low-rate frames)
  python3 fixed_model.py --library FILE     # only: compare the model at G = 2 with the library,
                                            # FILE written by fixed_model_check.cpp (its banner
                                            # gives the build and run commands)

What it prints, for the sixteen third-band designs of designs.json (at each key the smallest that
meets A + 1 dB) with their coefficients as the library quantises them (Q0.31, `make_coeff1`):

  1. each joint's and each difference node's worst case for a full-scale input, as the L1 norm of
     the impulse response from the path's input to that node;
  2. the adversarial drive: the sign pattern of the worst node's time-reversed impulse response,
     at the rails, through the bit-exact decimator and interpolator at G = 2 and G = 3, with the
     wraps counted where the C++ would wrap (int32 joints in Q15; int64 joints and differences in
     Q31);
  3. round-off: the bit-exact output against a double-precision run of the same quantised
     coefficients, and the joints before the output's rounding against a 128-bit-fraction run
     (double cannot resolve Q31's joints), for full-scale white noise and a -1 dBFS sine at half
     the passband's edge, with the library's half-band at the same key beside it at G = 2;
  4. zero input from the driven states: frames to an all-zero state against the window
     tools/tablegen/iir_numbers.h's method gives (its half-band numbers reproduced first);
  5. full-scale DC of both signs and a small level; and the output's saturation;
  6. E5: the exact mean of three, in the integer form mean3.c compiles, against exact rational
     rounding over more than a million triples in each format.

The signals are shorter than a battery's would be, pure Python being slow: the numbers move in
the first decimal with --frames, not in what they say.
"""
import argparse
import json
import math
import pathlib
import re
import sys
import time

HERE = pathlib.Path(__file__).resolve().parent
TABLES = HERE / "../../../include/catenae/iir_tables.h"

M32, B31 = (1 << 32) - 1, 1 << 31
M64, B63 = (1 << 64) - 1, 1 << 63
WIDE = 128  # the wide reference's fraction bits below a sample's LSB


# ---- The generator fixed_model_check.cpp shares ---------------------------------------------

class Lcg:
    """Knuth's MMIX generator, its high word."""

    def __init__(self, seed):
        self.s = seed

    def next(self):
        self.s = (self.s * 6364136223846793005 + 1442695040888963407) & M64
        return self.s >> 32

    def next64(self):
        hi = self.next()
        return (hi << 32) | self.next()


def signed(u, bits):
    return u - (1 << bits) if u >> (bits - 1) else u


# ---- The arithmetic --------------------------------------------------------------------------

def make_coeff1(a):
    """round_sat<int32_t>(a * 2^31): half away from zero in double, saturated (narrow.h)."""
    v = a * 2147483648.0
    r = v - 0.5 if v < 0.0 else v + 0.5
    if r <= -2147483648.0:
        return -2147483648
    if r >= 2147483647.0:
        return 2147483647
    return int(r)


class Fixed:
    """allpass_arithmetic<int16_t> (sample_bits 16) or <int32_t> (32) with `guard` guard bits.

    Q15: joints int32, the input x 2^(16 - G); the difference and the product in 64 bits, the
    section's output read back by low_word (it wraps at 2^31: 4 full scales at G = 2, 8 at 3).
    Q31: joints int64, the input x 2^(31 - G); the difference modulo 2^64 (wrapping_difference),
    floor(a d / 2^31) exact (mul_q31_floor), the sum modulo 2^64: both wrap at 2^63, 8 full scales
    at G = 2 and 16 at G = 3.
    """

    def __init__(self, sample_bits, guard):
        self.sample_bits = sample_bits
        self.guard = guard
        self.q15 = sample_bits == 16
        self.k = (16 if self.q15 else 31) - guard  # joint = sample << k
        self.full = 1 << (sample_bits - 1)
        self.one = self.full << self.k  # one full scale, in a joint
        self.lo, self.hi = -self.full, self.full - 1
        self.name = f"{'Q15' if self.q15 else 'Q31'} G={guard}"
        self.clear()

    def clear(self):
        self.wraps = 0
        self.first_wrap = None  # (true value, stored value), in full scales
        self.peak_joint = 0
        self.peak_diff = 0

    def input(self, x):
        return x << self.k

    def section(self):
        """y = x1 + floor(a (x - y1) / 2^31), as the C++ computes it."""
        if self.q15:
            def q15(x, x1, y1, a):
                return ((x1 + ((a * (x - y1)) >> 31) + B31) & M32) - B31
            return q15

        def q31(x, x1, y1, a):
            d = ((x - y1 + B63) & M64) - B63
            return ((x1 + ((a * d) >> 31) + B63) & M64) - B63
        return q31

    def checked_section(self):
        """The same bits, recording the largest joint and difference and every wrap."""
        plain = self.section()

        def checked(x, x1, y1, a):
            d = x - y1
            y = plain(x, x1, y1, a)
            if self.q15:
                true = x1 + ((a * d) >> 31)
                wrapped = true != y
            else:
                dw = ((d + B63) & M64) - B63
                true = x1 + ((a * dw) >> 31)
                wrapped = dw != d or true != y
            if wrapped:
                self.wraps += 1
                if self.first_wrap is None:
                    self.first_wrap = ((x1 + ((a * d) >> 31)) / self.one, y / self.one)
            if abs(true) > self.peak_joint:
                self.peak_joint = abs(true)
            if abs(d) > self.peak_diff:
                self.peak_diff = abs(d)
            return y
        return checked

    def saturate(self, r):
        return self.hi if r > self.hi else (self.lo if r < self.lo else r)

    def output(self, y):
        """A joint to a sample, round half up, saturating (iir_ladder<>::output at k = 0)."""
        if self.q15:
            return self.saturate((y + (1 << (self.k - 1))) >> self.k)
        return self.saturate(((y >> (self.k - 1)) + 1) >> 1)

    def mean2(self, a, b):
        """output_mean2, as written for each word."""
        k = self.k
        if self.q15:
            return self.saturate((a + b + (1 << k)) >> (k + 1))
        high = (a >> 1) + (b >> 1)
        low = (a & 1) + (b & 1)
        return self.saturate((high + (1 << (k - 1)) + (low >> 1)) >> k)

    def mean3(self, a, b, c):
        """E5's exact third, step for step as mean3.c's mean3_q15_mul32 and mean3_q31_mul32: the
        sum shifted down with its half added, then the floor of a third as the high word of a
        product by 0x55555556. Every intermediate is asserted to fit the word the C gives it."""
        k = self.k
        if self.q15:
            t = (a + b + c + (3 << (k - 1))) >> k  # the sum in int64; |t| <= 3 2^18 + 1 at k = 13
            u = t + (3 << 19)
            assert 0 <= u < (1 << 31)
            q = (u * 0x55555556) >> 32
            assert q == u // 3
            return self.saturate(q - (1 << 19))
        m = (1 << k) - 1
        low = (a & m) + (b & m) + (c & m) + (3 << (k - 1))
        assert low < (1 << 32)
        t = (a >> k) + (b >> k) + (c >> k) + (low >> k)  # int64: below 2^38 in magnitude
        lim = 3 << 31  # floor(t / 3) >= 2^31 exactly when t >= 3 2^31
        if t >= lim:
            return self.hi
        if t < -lim:
            return self.lo
        big, small = t >> 4, t & 15  # t = 16 big + small: floor(t / 3) = 5 big + floor((big + small) / 3)
        u = big + small + (3 << 27)
        assert 0 <= u < (1 << 31) and -(1 << 31) <= 5 * big - (1 << 27) < (1 << 31)
        q = (u * 0x55555556) >> 32
        assert q == u // 3
        return 5 * big - (1 << 27) + q

    def mean(self, joints):
        return self.mean3(*joints) if len(joints) == 3 else self.mean2(*joints)


def exact_mean(joints, k, lo, hi):
    """saturate(round_half_up(sum / (n 2^k))), in unbounded integers."""
    d = len(joints) << k
    r = (2 * sum(joints) + d) // (2 * d)
    return hi if r > hi else (lo if r < lo else r)


def float_section(x, x1, y1, a):
    return x1 + a * (x - y1)


def wide_section(x, x1, y1, a):
    """The section rounded to nearest at 2^-WIDE of a sample's LSB: the reference for the joints."""
    return x1 + ((a * (x - y1) + (1 << 30)) >> 31)


# ---- The machines ----------------------------------------------------------------------------

class Machine:
    """N paths of first-order sections behind a commutator: iir_halfband's machines, for 2 or 3.

    down: y[k] = mean of A_p(x[N k - p]), the output as input N k arrives, the others latched.
    up:   y[N n + p] = A_p(x[n]).
    Both return the paths' last joints, before the output's rounding.
    """

    def __init__(self, paths, section):
        self.paths = [list(p) for p in paths]
        self.count = len(paths)
        self.section = section
        self.s = [[0] * (len(p) + 1) for p in paths]
        self.latch = [0] * (self.count - 1)
        self.phase = 0

    def path(self, p, x):
        s, sec, i = self.s[p], self.section, 0
        for a in self.paths[p]:
            y = sec(x, s[i], s[i + 1], a)
            s[i] = x
            x = y
            i += 1
        s[i] = x
        return x

    def down(self, xs):
        out, n, latch, path = [], self.count, self.latch, self.path
        for x in xs:
            q = self.phase
            if q == 0:
                out.append(tuple([path(0, x)] + [path(p, latch[p - 1]) for p in range(1, n)]))
            else:
                latch[n - q - 1] = x  # input N k + q is path N - q's at the next output
            self.phase = q + 1 if q + 1 < n else 0
        return out

    def up(self, xs):
        out, n, path = [], self.count, self.path
        for x in xs:
            for p in range(n):
                out.append(path(p, x))
        return out

    def joints(self):
        return [v for s in self.s for v in s]

    def joints_zero(self):
        return not any(v for s in self.s for v in s)

    def all_zero(self):
        return self.joints_zero() and not any(self.latch)


def run_fixed(paths, ar, direction, x, checked=False):
    """x (samples) through the bit-exact machine: (outputs, last joints, the machine)."""
    m = Machine(paths, ar.checked_section() if checked else ar.section())
    k = ar.k
    xs = [v << k for v in x]
    if direction == "down":
        joints = m.down(xs)
        return [ar.mean(j) for j in joints], joints, m
    joints = m.up(xs)
    return [ar.output(j) for j in joints], joints, m


# ---- The designs -----------------------------------------------------------------------------

def response(coefficients, split, f):
    """H(f) of the three-path stage, f in cycles per high-rate sample."""
    z = complex(math.cos(2 * math.pi * f), -math.sin(2 * math.pi * f))  # z^-1
    w = z ** 3
    total, at = 0j, 0
    for p, n in enumerate(split):
        r = z ** p
        for a in coefficients[at:at + n]:
            r *= (a + w) / (1 + a * w)
        at += n
        total += r
    return total / 3


def third_band_designs(points=20001):
    """At each key the smallest design of designs.json whose stopband meets A + 1 dB (measured
    here on a coarse grid; measure_designs.py is the 4,000,001-point measurement)."""
    chosen = {}
    for e in json.loads((HERE / "designs.json").read_text()):
        key = (e["profile"], e["divisor"])
        f_pass = e["pass_num"] / e["pass_den"] / e["divisor"] / 3
        peak = max(abs(response(e["coefficients"], e["split"], 1 / 3 - f_pass + 2 * f_pass * i / (points - 1)))
                   for i in range(points))
        db = 20 * math.log10(peak)
        if db <= -(e["attenuation_db"] + 1) and (key not in chosen
                                                 or len(e["coefficients"]) < len(chosen[key]["coefficients"])):
            paths, at = [], 0
            for n in e["split"]:
                paths.append(e["coefficients"][at:at + n])
                at += n
            chosen[key] = dict(e, paths=paths, stopband_db=db, f_pass=f_pass)
    return chosen


def half_band_designs():
    """The library's nonlinear half-bands, from iir_tables.h: coefficients, f_pass, flush_path."""
    text = TABLES.read_text()
    names = {(70, 1, 3): "super_economy", (70, 3, 8): "economy", (70, 19, 48): "balanced", (120, 5, 12): "transparent"}
    designs = {}
    for m in re.finditer(r"struct nonlinear_halfband_design<(\d+), (\d+), (\d+), (\d+)> \{(.*?)\n\};", text, re.S):
        a_db, num, den, divisor = (int(v) for v in m.groups()[:4])
        body = m.group(5)
        a = [float.fromhex(v) for v in re.findall(r"(0x[0-9a-fp.+-]+),\s*// a\[", body)]
        flush = [int(v) for v in re.search(r"flush_path = \{\{([^}]*)\}\}", body).group(1).split(",")]
        f_pass = float.fromhex(re.search(r"f_pass = (0x[0-9a-fp.+-]+);", body).group(1))
        designs[(names[(a_db, num, den)], divisor)] = dict(paths=[a[0::2], a[1::2]], flush=flush, f_pass=f_pass)
    return designs


def quantised(paths):
    return [[make_coeff1(a) for a in p] for p in paths]


# ---- 1. The worst case of each node ----------------------------------------------------------

def node_responses(qpath, length=4096):
    """The impulse responses, at the path's rate, from a path's input to each joint (0 to n) and
    to each section's difference node x - y1, with the quantised coefficients."""
    h = [1.0] + [0.0] * (length - 1)
    joints, diffs = [h], []
    for q in qpath:
        a = q / 2147483648.0
        y, d = [0.0] * length, [0.0] * length
        x1 = y1 = 0.0
        for i, x in enumerate(h):
            d[i] = x - y1
            y1, x1 = x1 + a * (x - y1), x
            y[i] = y1
        joints.append(y)
        diffs.append(d)
        h = y
    return joints, diffs


def l1(h):
    return math.fsum(abs(v) for v in h)


def norms(qpaths):
    """(largest joint norm, its path, its section), the same for the differences, the paths'
    output norms, and the responses of the worst joint and difference of each path."""
    best_j, best_d, outs, worst = (0.0, 0, 0), (0.0, 0, 0), [], []
    for p, qpath in enumerate(qpaths):
        joints, diffs = node_responses(qpath)
        jn = [l1(h) for h in joints]
        dn = [l1(h) for h in diffs]
        outs.append(jn[-1])
        ji = max(range(len(jn)), key=lambda i: jn[i])
        di = max(range(len(dn)), key=lambda i: dn[i]) if dn else None
        if jn[ji] > best_j[0]:
            best_j = (jn[ji], p, ji)
        if dn and dn[di] > best_d[0]:
            best_d = (dn[di], p, di + 1)
        worst.append(dict(joint=joints[ji], diff=diffs[di] if dn else joints[0], out=joints[-1]))
    return best_j, best_d, outs, worst


# ---- 2. The adversarial drive ----------------------------------------------------------------

def pattern(h, length):
    """The signs of h's first `length` values, time-reversed: the input that sums |h|."""
    return [1 if v >= 0.0 else -1 for v in reversed(h[:length])]


def rails(signs, ar, polarity):
    return [ar.hi if s * polarity > 0 else ar.lo for s in signs]


def drive_length(responses):
    """Path frames after which every response's remaining L1 norm is below 1e-9."""
    need = 16
    for h in responses:
        tail, i = 0.0, len(h)
        while i > 0 and tail + abs(h[i - 1]) < 1e-9:
            i -= 1
            tail += abs(h[i])
        need = max(need, i)
    return need


def down_drive(per_path, ar, polarity):
    """The decimator's input that gives each path its own pattern, all ending at one output."""
    length = drive_length(per_path)
    count = len(per_path)
    x = [0] * (count * (length - 1) + 1)
    for p, h in enumerate(per_path):
        r = rails(pattern(h, length), ar, polarity)
        for m in range(length):
            if count * m - p >= 0:
                x[count * m - p] = r[m]
    return x


def drive(qpaths, ar, worst, which):
    """The worst joint's (or difference's) pattern through both machines, both polarities:
    (peak joint, peak difference, in full scales; wraps; the first wrap; the last machine)."""
    ar.clear()
    last = None
    for polarity in (1, -1):
        _, _, last = run_fixed(qpaths, ar, "down", down_drive([w[which] for w in worst], ar, polarity), checked=True)
        for w in worst:  # the interpolator feeds every path one input: each path's pattern in turn
            x = rails(pattern(w[which], drive_length([w[which]])), ar, polarity)
            run_fixed(qpaths, ar, "up", x, checked=True)
    return ar.peak_joint / ar.one, ar.peak_diff / ar.one, ar.wraps, ar.first_wrap, last


# ---- 3. Round-off ----------------------------------------------------------------------------

def noise(ar, n, seed):
    g = Lcg(seed)
    shift = 32 - ar.sample_bits
    return [signed(g.next() >> shift, ar.sample_bits) for _ in range(n)]


def rail_noise(ar, n, seed):
    g = Lcg(seed)
    return [ar.lo if g.next() >> 31 else ar.hi for _ in range(n)]


def sine(ar, n, f):
    level = 10.0 ** (-1.0 / 20.0) * ar.full
    return [int(math.floor(level * math.sin(2 * math.pi * f * i) + 0.5)) for i in range(n)]


def db(mean_square):
    return 10 * math.log10(mean_square) if mean_square > 0 else float("-inf")


class Reference:
    """One input through the double machine and the wide one, for both guard counts to share."""

    def __init__(self, qpaths, sample_bits, direction, x):
        full = float(1 << (sample_bits - 1))
        fpaths = [[q / 2147483648.0 for q in p] for p in qpaths]
        mf = Machine(fpaths, float_section)
        mw = Machine(qpaths, wide_section)
        xf = [v / full for v in x]
        xw = [v << WIDE for v in x]
        if direction == "down":
            n = len(qpaths)
            self.double = [math.fsum(j) / n for j in mf.down(xf)]
            self.wide = [sum(j) for j in mw.down(xw)]
            self.paths = n
        else:
            self.double = mf.up(xf)
            self.wide = mw.up(xw)
            self.paths = 1


def roundoff(qpaths, ar, direction, x, ref):
    """(output error against double, joint error against the wide run, both rms in dB re full
    scale; the joints' mean error in joint LSBs; wraps; outputs past full scale; rail faults)."""
    ar.clear()
    out, joints, _ = run_fixed(qpaths, ar, direction, x, checked=True)
    full = float(ar.full)
    lsb = 1.0 / full
    e_out = e_joint = bias = 0.0
    counted = past = faults = 0
    scale = 1 << (WIDE - ar.k)
    den_fs = ref.paths * (ar.full << WIDE)  # the wide sum of one full scale
    den_lsb = ref.paths * scale
    for i, y in enumerate(out):
        r = ref.double[i]
        j = joints[i]
        s = sum(j) if direction == "down" else j
        if direction == "down":
            assert y == exact_mean(j, ar.k, ar.lo, ar.hi), "mean3 is not the exact third"
        err = s * scale - ref.wide[i]
        e_joint += (err / den_fs) ** 2
        bias += err / den_lsb
        if r > 1.0 - lsb or r < -1.0:
            past += 1
            if y != (ar.hi if r > 0 else ar.lo) and (r > 1.0 or r < -1.0 - lsb):
                faults += 1  # past full scale and not at the rail
        else:
            if (y == ar.hi and r < 1.0 - 2.5 * lsb) or (y == ar.lo and r > -1.0 + 1.5 * lsb):
                faults += 1  # at the rail and not past full scale
            e_out += (y / full - r) ** 2
            counted += 1
    n = len(out)
    return db(e_out / max(counted, 1)), db(e_joint / n), bias / n, ar.wraps, past, faults


# ---- 4. Zero input ---------------------------------------------------------------------------

def decay_steps(u, q, limit=100000):
    """Zero-input steps of one section to an exactly zero state: u -> floor(q (0 - u) / 2^31).
    (A state inside its word never wraps here, so the Q15 and Q31 steps are this one.)"""
    n = 0
    while u != 0 and n < limit:
        u = (q * -u) >> 31
        n += 1
    return n


def first_order_decay(q, q15):
    """iir_numbers.h's first_order_decay: the longer of the two ends of the headroom, the whole
    int32 word in Q15, +-2^62 in Q31. Neither number depends on where the binary point is."""
    top = 1 << (31 if q15 else 62)
    return max(decay_steps(top - 1, q), decay_steps(-top, q))


def method_window(qpaths, q15):
    """iir_numbers.h's fixed_first_order_frames, for any number of paths: per path 1 plus its
    sections' decays, the longest path."""
    return max(1 + sum(first_order_decay(q, q15) for q in p) for p in qpaths)


def frames_to_zero(machine, direction, limit):
    """Zero input frames until every joint is exactly zero, then until the latch is too."""
    step = machine.down if direction == "down" else machine.up
    n = 0
    while not machine.joints_zero() and n < limit:
        step([0])
        n += 1
    joints = n
    while not machine.all_zero() and n < limit:
        step([0])
        n += 1
    return joints, n


# ---- The whole of E4, design by design -------------------------------------------------------

def measure_roundoff(qpaths, f_edge, count, low_frames, guards, seed):
    """Per format and guard count: (decimator, interpolator) x (noise, sine) round-off rows."""
    rows = {}
    for bits in (16, 32):
        probe = Fixed(bits, 2)
        for direction in ("down", "up"):
            n = low_frames * count if direction == "down" else low_frames
            f = f_edge / 2 if direction == "down" else f_edge / 2 * count
            for label, x in (("noise", noise(probe, n, seed + bits)), ("sine", sine(probe, n, f))):
                ref = Reference(qpaths, bits, direction, x)
                for g in guards:
                    rows[(bits, g, direction, label)] = roundoff(qpaths, Fixed(bits, g), direction, x, ref)
    return rows


def main_e4(args):
    designs = third_band_designs()
    halves = half_band_designs()
    keys = [(p, d) for p in ("super_economy", "economy", "balanced", "transparent") for d in (1, 2, 4, 8)]

    print("== The designs: at each key the smallest of designs.json that meets A + 1 dB ==")
    print("   (stopband on 20,001 points here; measure_designs.py's 4,000,001 is the record)")
    for key in keys:
        e = designs[key]
        print(f"  {key[0]:13s} d={key[1]}  n={len(e['coefficients']):2d}  split={tuple(e['split'])}  "
              f"stopband {e['stopband_db']:8.2f} dB")

    # ---- 1 and 2 ----
    print("\n== 1. Worst case of each node for a full-scale input: L1 norms, in full scales ==")
    print("   (Q15 and Q31 share the Q0.31 coefficients, so one row serves both)")
    print("  key               n   largest joint (path, section)   largest difference (path, section)   paths' outputs")
    measured = {}
    for key in keys:
        q = quantised(designs[key]["paths"])
        bj, bd, outs, worst = norms(q)
        measured[key] = (q, bj, bd, outs, worst)
        print(f"  {key[0]:13s} {key[1]}  {sum(len(p) for p in q):2d}   {bj[0]:.4f} ({bj[1]}, {bj[2]})"
              f"                 {bd[0]:.4f} ({bd[1]}, {bd[2]})"
              f"                      {', '.join(f'{v:.3f}' for v in outs)}")
    top_j = max(measured[k][1][0] for k in keys)
    top_d = max(measured[k][2][0] for k in keys)
    print(f"  largest joint {top_j:.4f} (below 8: {top_j < 8}); largest difference {top_d:.4f} (below 16: {top_d < 16})")
    hj = {k: norms(quantised(halves[k]["paths"])) for k in keys}
    print(f"  the library's half-bands, the same way: largest joint {max(v[0][0] for v in hj.values()):.4f}, "
          f"largest difference {max(v[1][0] for v in hj.values()):.4f}")

    print("\n== 2. The adversarial drive, rails in the worst node's pattern, both machines, both polarities ==")
    print("   peak joint / peak difference in full scales as the bit-exact model computed them, then wraps;")
    print("   Q15 wraps a joint at 4 (G=2) or 8 (G=3); Q31 wraps a joint or a difference at 8 (G=2) or 16 (G=3)")
    print("  key               drive   Q15 G=2              Q15 G=3              Q31 G=2              Q31 G=3")
    driven = {}
    for key in keys:
        q, _, _, _, worst = measured[key]
        for which in ("joint", "diff"):
            cells = []
            for bits in (16, 32):
                for g in (2, 3):
                    ar = Fixed(bits, g)
                    pj, pd, wraps, first, last = drive(q, ar, worst, which)
                    cells.append(f"{pj:6.3f} {pd:6.3f} {wraps:5d}")
                    driven[(key, which, bits, g)] = (pj, pd, wraps, first, last)
            print(f"  {key[0]:13s} {key[1]}  {which:5s}   " + "   ".join(cells))
    for (key, which, bits, g), (pj, pd, wraps, first, _) in driven.items():
        if wraps:
            print(f"  wrapped: {key[0]} d={key[1]}, {which} drive, {'Q15' if bits == 16 else 'Q31'} G={g}: {wraps} wraps; "
                  f"the first a true {first[0]:.3f} stored as {first[1]:.3f}")
    g3 = sum(v[2] for (k, w, b, g), v in driven.items() if g == 3)
    print(f"  wraps at G=3, every design, both formats, both drives: {g3}")
    past4 = [f"{k[0]} d={k[1]}" for k in keys if measured[k][1][0] > 4]
    q31g2 = sum(v[2] for (k, w, b, g), v in driven.items() if g == 2 and b == 32)
    print(f"  designs with a joint's norm past 4: {', '.join(past4) or 'none'}; wraps in Q31 at G=2: {q31g2} (an int64 Q2.60 joint")
    print(f"  wraps at 8, as its difference does, and the largest of each here is {top_j:.3f} and {top_d:.3f})")

    # ---- 3 ----
    n = args.frames
    print(f"\n== 3. Round-off, {n} low-rate frames: rms error in dB re full scale ==")
    print("   out: the output against the double run (outputs past full scale left out);")
    print("   joint: the paths' joints (their sum, decimating) before the output's rounding, against the wide run")
    t0 = time.time()
    third, half = {}, {}
    for i, key in enumerate(keys):
        e = designs[key]
        third[key] = measure_roundoff(measured[key][0], e["f_pass"], 3, n, (2, 3), 0x7000 + 16 * i)
        half[key] = measure_roundoff(quantised(halves[key]["paths"]), halves[key]["f_pass"], 2, n, (2,), 0x9000 + 16 * i)
    for bits in (16, 32):
        fmt = "Q15" if bits == 16 else "Q31"
        for direction in ("down", "up"):
            for label in ("noise", "sine"):
                print(f"  {fmt} {direction} {label}:        third-band G=2        third-band G=3       cost    half-band G=2")
                print("  key                 out     joint  (bias)   out     joint  (bias)   joint   out     joint  (bias)")
                for key in keys:
                    a = third[key][(bits, 2, direction, label)]
                    b = third[key][(bits, 3, direction, label)]
                    h = half[key][(bits, 2, direction, label)]
                    print(f"  {key[0]:13s} {key[1]}  {a[0]:8.2f} {a[1]:8.2f} ({a[2]:+5.2f}) {b[0]:8.2f} {b[1]:8.2f} ({b[2]:+5.2f}) "
                          f"{b[1] - a[1]:+6.2f}  {h[0]:8.2f} {h[1]:8.2f} ({h[2]:+5.2f})")
    wraps = sum(r[3] for t in (third, half) for rows in t.values() for r in rows.values())
    past = sum(r[4] for t in (third, half) for rows in t.values() for r in rows.values())
    faults = sum(r[5] for t in (third, half) for rows in t.values() for r in rows.values())
    costs = [third[k][(b, 3, d, s)][1] - third[k][(b, 2, d, s)][1]
             for k in keys for b in (16, 32) for d in ("down", "up") for s in ("noise", "sine")]
    print(f"  (bias: the joints' mean error, in joint LSBs.) Wraps in these runs: {wraps}.")
    print(f"  The third bit's cost at the joints: {min(costs):+.2f} to {max(costs):+.2f} dB, mean {sum(costs) / len(costs):+.2f} dB")
    for bits in (16, 32):
        o2 = [third[k][(bits, 2, d, s)][0] for k in keys for d in ("down", "up") for s in ("noise", "sine")]
        o3 = [third[k][(bits, 3, d, s)][0] for k in keys for d in ("down", "up") for s in ("noise", "sine")]
        oh = [half[k][(bits, 2, d, s)][0] for k in keys for d in ("down", "up") for s in ("noise", "sine")]
        dd = [b - a for a, b in zip(o2, o3)]
        print(f"  {'Q15' if bits == 16 else 'Q31'} output error: third-band G=2 {min(o2):.2f} to {max(o2):.2f} dB, G=3 {min(o3):.2f} to "
              f"{max(o3):.2f} dB (G=3 less G=2: {min(dd):+.3f} to {max(dd):+.3f} dB); half-band {min(oh):.2f} to {max(oh):.2f} dB")
    print(f"  Outputs past full scale in these runs: {past}; not at the rail, or at the rail and not past: {faults}"
          f"   [{time.time() - t0:.0f} s]")

    # ---- 4 ----
    print("\n== 4. Zero input: frames to an exactly zero state ==")
    bad = 0
    for key in keys:
        flush = halves[key]["flush"]
        q = quantised(halves[key]["paths"])
        mine = (method_window(q, True), method_window(q, False))
        bad += mine != (flush[2], flush[3])
    print(f"  iir_numbers.h's method, rewritten here, against iir_tables.h's flush_path (Q15, Q31) at the 16 half-bands: "
          f"{16 - bad} of 16 the same")
    print("  third-band: the method's path frames p (it does not depend on G: its start is the word, 2^31 or 2^62, 8 full")
    print("  scales at G=3); its window, 3 (p + 1) inputs down and p up; and the longest measured, in input frames, from")
    print("  the states after the adversarial drives and after rail noise (three phases), to zero joints / with the latch")
    print("  key               Q15: p   down: window measured    up: window measured   Q31: p   down: window measured    up: window measured")
    limit_hit = over = 0
    worst_margin = None
    for i, key in enumerate(keys):
        q = measured[key][0]
        cells = []
        for bits in (16, 32):
            p = method_window(q, bits == 16)
            longest = {"down": (0, 0), "up": (0, 0)}
            for g in (2, 3):
                ar = Fixed(bits, g)
                starts = []
                if not any(driven[(key, w, bits, g)][2] for w in ("joint", "diff")):  # a wrapped run is no start
                    for which in ("joint", "diff"):
                        worst = measured[key][4]
                        for polarity in (1, -1):
                            starts.append(("down", run_fixed(q, ar, "down", down_drive([w[which] for w in worst], ar, polarity))[2]))
                            for w in worst:
                                x = rails(pattern(w[which], drive_length([w[which]])), ar, polarity)
                                starts.append(("up", run_fixed(q, ar, "up", x)[2]))
                for extra in range(3):
                    starts.append(("down", run_fixed(q, ar, "down", rail_noise(ar, 3000 + extra, 0xA000 + i))[2]))
                starts.append(("up", run_fixed(q, ar, "up", rail_noise(ar, 1000, 0xB000 + i))[2]))
                for direction, machine in starts:
                    window = 3 * (p + 1) if direction == "down" else p
                    joints, everything = frames_to_zero(machine, direction, 20 * window + 100)
                    limit_hit += not machine.all_zero()
                    over += everything > window
                    if g == 3:
                        longest[direction] = max(longest[direction], (joints, everything))
                        margin = window - everything
                        worst_margin = margin if worst_margin is None else min(worst_margin, margin)
            cells.append(f"{p:5d}   {3 * (p + 1):6d} {longest['down'][0]:5d}/{longest['down'][1]:<5d}     "
                         f"{p:6d} {longest['up'][0]:5d}/{longest['up'][1]:<5d}")
        print(f"  {key[0]:13s} {key[1]}  " + "    ".join(cells))
    print(f"  states that did not reach zero (a limit cycle or a stuck value), G=2 and G=3: {limit_hit}; "
          f"runs longer than the method's window: {over}; least slack at G=3: {worst_margin} frames")
    mono = 0
    g = Lcg(0xC0DE)
    for key in keys:
        for path in measured[key][0]:
            for q in path:
                for q15 in (True, False):
                    bound = first_order_decay(q, q15)
                    bits = 32 if q15 else 63
                    for _ in range(40):
                        mono += decay_steps(signed(g.next64() >> (64 - bits), bits), q) > bound
    print(f"  random states inside the word that outlast the method's two ends (40 a coefficient and format): {mono}")

    # ---- 5 ----
    print("\n== 5. DC at G=3 (the decimator through mean3): the output settles to, and when ==")
    print("  key               Q15 down          Q15 up            Q31 down          Q31 up        (frames to the level, for +FS; "
          "worst |y - level| after, any level)")
    dc_worst = 0
    for key in keys:
        q = measured[key][0]
        cells = []
        for bits in (16, 32):
            ar = Fixed(bits, 3)
            p = method_window(q, bits == 16)
            for direction in ("down", "up"):
                n_in = (3 if direction == "down" else 1) * (p + 200)
                settle_fs = worst = 0
                for level in (ar.hi, ar.lo, 12345):
                    y, _, _ = run_fixed(q, ar, direction, [level] * n_in)
                    last = max((i for i, v in enumerate(y) if v != level), default=-1)
                    half_way = len(y) // 2
                    worst = max(worst, max(abs(v - level) for v in y[half_way:]))
                    if level == ar.hi:
                        settle_fs = last + 1
                    assert y[-1] == level or worst > 0
                dc_worst = max(dc_worst, worst)
                cells.append(f"{settle_fs:5d} / {worst} LSB")
        print(f"  {key[0]:13s} {key[1]}  " + "     ".join(cells))
    print(f"  worst |output - level| over the second half of every run (+FS, -FS, 12345): {dc_worst} LSB")

    print("\n== 5b. Saturation at G=3: the paths' outputs driven past full scale (the output's pattern) ==")
    print("   against clamp(round half up) of the wide run: outputs past full scale, all at the rail; rails elsewhere; other differences")
    tot_past = tot_notrail = tot_else = tot_diff = tot_wraps = 0
    peak_out = 0.0
    for key in keys:
        q, _, _, outs, worst = measured[key]
        for bits in (16, 32):
            ar = Fixed(bits, 3)
            for polarity in (1, -1):
                runs = [("down", down_drive([w["out"] for w in worst], ar, polarity))]
                runs += [("up", rails(pattern(w["out"], drive_length([w["out"]])), ar, polarity)) for w in worst]
                for direction, x in runs:
                    ar.clear()
                    y, joints, _ = run_fixed(q, ar, direction, x, checked=True)
                    tot_wraps += ar.wraps
                    ref = Reference(q, bits, direction, x)
                    den = ref.paths << WIDE
                    for i, v in enumerate(y):
                        r = (2 * ref.wide[i] + den) // (2 * den)  # round half up, unsaturated
                        peak_out = max(peak_out, abs(ref.wide[i] / (den * ar.full)))
                        if r > ar.hi or r < ar.lo:
                            tot_past += 1
                            tot_notrail += v != (ar.hi if r > 0 else ar.lo)
                        else:
                            tot_else += (v in (ar.hi, ar.lo)) and abs(v - r) > 1
                            tot_diff += abs(v - r) > 1
    print(f"  outputs past full scale: {tot_past}, of them not at the rail: {tot_notrail}; at the rail and more than 1 LSB inside: "
          f"{tot_else}; more than 1 LSB from the reference: {tot_diff}; wraps: {tot_wraps}; largest output {peak_out:.3f} full scales")


# ---- 6. E5: the exact third ------------------------------------------------------------------

def main_e5():
    print("\n== 6. E5: mean3 (the form of mean3.c) against exact rational rounding ==")
    for bits in (16, 32):
        ar = Fixed(bits, 3)
        word = 32 if bits == 16 else 64
        k = ar.k
        g = Lcg(0xE5 + bits)
        top, bottom = (1 << (word - 1)) - 1, -(1 << (word - 1))
        triples = []
        edge = [bottom, bottom + 1, -ar.one, -1, 0, 1, ar.one - 1, ar.one, top - 1, top,
                -(1 << k), (1 << k) - 1, 3 << (k - 1), -(3 << (k - 1))]
        triples += [(a, b, c) for a in edge for b in edge for c in edge]
        d = 3 << k
        for n in list(range(-40, 40)) + [ar.hi - 1, ar.hi, ar.hi + 1, ar.lo - 1, ar.lo, ar.lo + 1]:
            tie = (d >> 1) * (2 * n + 1)  # the sum at which the mean is n + 1/2
            for delta in (-1, 0, 1):
                for _ in range(200):
                    a = signed(g.next64() >> (64 - word + 2), word - 2)
                    b = signed(g.next64() >> (64 - word + 2), word - 2)
                    c = tie + delta - a - b
                    if bottom <= c <= top:
                        triples.append((a, b, c))
        ties = len(triples) - len(edge) ** 3
        for i in range(1_100_000):
            kind = i % 4
            if kind == 0:  # whole words
                t = tuple(signed(g.next64() >> (64 - word), word) for _ in range(3))
            elif kind == 1:  # within 8 full scales (Q31), where three guard bits keep a joint
                t = tuple(signed(g.next64() >> (64 - word + 1), word - 1) for _ in range(3))
            elif kind == 2:  # within about 2 full scales: mostly unsaturated
                t = tuple(signed(g.next64() >> (64 - word + 3), word - 3) for _ in range(3))
            else:  # two that nearly cancel and a small one
                a = signed(g.next64() >> (64 - word), word)
                small = signed(g.next64() >> (64 - word + 4), word - 4)
                t = (a, -a - 1 if a != bottom else top, small)
            triples.append(t)
        wrong = sat = 0
        for t in triples:
            want = exact_mean(t, k, ar.lo, ar.hi)
            sat += want in (ar.lo, ar.hi)
            wrong += ar.mean3(*t) != want
        print(f"  {'Q15' if bits == 16 else 'Q31'} (k = {k}): {len(triples)} triples ({len(edge) ** 3} of extremes, {ties} at and beside "
              f"ties, 1100000 random), {sat} saturating: {wrong} differ from exact")
    small = list(range(0, 1 << 20))
    bad33 = sum(((u * 0xAAAAAAAB) >> 33) != u // 3
                for u in small + [(1 << 32) - 1 - i for i in range(1 << 16)] + [Lcg(i).next() for i in range(1 << 16)])
    bad32 = sum(((u * 0x55555556) >> 32) != u // 3
                for u in small + [(1 << 31) - 1 - i for i in range(1 << 16)] + [Lcg(i).next() >> 1 for i in range(1 << 16)])
    print(f"  (u * 0xAAAAAAAB) >> 33 below 2^32 and (u * 0x55555556) >> 32 below 2^31, against u // 3, for 2^20 small, 2^16 "
          f"largest and 2^16 random u each: {bad33} and {bad32} differ (mean3.c's host check runs every u)")


# ---- The library check -----------------------------------------------------------------------

def check_drive(ar, seed):
    """fixed_model_check.cpp's drive: noise, rail noise, rails held."""
    g = Lcg(seed)
    shift = 32 - ar.sample_bits
    x = [signed(g.next() >> shift, ar.sample_bits) for _ in range(2000)]
    x += [ar.lo if g.next() >> 31 else ar.hi for _ in range(2000)]
    while len(x) < 6000:
        r = g.next()
        level = ar.lo if r >> 31 else ar.hi
        x += [level] * (1 + ((r >> 8) & 15))
    return x[:6000]


def main_library(path):
    lines = pathlib.Path(path).read_text().split("\n")
    halves = half_band_designs()
    order = {("down2", "economy", 1): 1, ("up2", "economy", 1): 2, ("down2", "transparent", 1): 3,
             ("up2", "transparent", 1): 4, ("down2", "economy", 2): 5, ("up2", "economy", 2): 6}
    at = compared = differ = 0
    while at < len(lines) and lines[at]:
        head = lines[at].split()
        at += 1
        if head[0] == "stage":
            direction, fmt, profile, divisor = head[1], head[2], head[3], int(head[4])
            outputs, joints = int(head[6]), int(head[8])
            ar = Fixed(16 if fmt == "q15" else 32, 2)
            seed = (0x1500 if fmt == "q15" else 0x3100) + order[(direction, profile, divisor)]
            q = quantised(halves[(profile, divisor)]["paths"])
            y, _, m = run_fixed(q, ar, "down" if direction == "down2" else "up", check_drive(ar, seed))
            mine = y + m.joints()
            theirs = [int(v) for v in lines[at:at + outputs + joints]]
            at += outputs + joints
            bad = sum(a != b for a, b in zip(mine, theirs)) + abs(len(mine) - len(theirs))
            print(f"  {' '.join(head[1:5]):28s} {outputs:5d} outputs, {joints:2d} joints, largest joint "
                  f"{max(abs(v) for v in m.joints()) / ar.one:.3f} at the end: {bad} differ")
            compared += len(theirs)
            differ += bad
        else:  # sections
            fmt, n = head[1], int(head[2])
            ar = Fixed(16 if fmt == "q15" else 32, 2)
            sec = ar.section()
            g = Lcg(0x5EED) if fmt == "q15" else g  # one generator runs through both blocks
            bad = 0
            for i in range(n):
                theirs = [int(v) for v in lines[at + i].split()]
                if fmt == "q15":
                    x, x1, y1 = (signed(g.next(), 32) for _ in range(3))
                    mean = ar.mean2(x, x1)
                else:
                    down = i % 2
                    x, x1, y1 = (signed(g.next64(), 64) >> down for _ in range(3))
                    mean = ar.mean2(x, x1) if down else 0
                a = g.next() >> 1
                bad += [sec(x, x1, y1, a), ar.output(x), mean] != theirs
            at += n
            print(f"  sections {fmt}: {n} random words through allpass1, output and output_mean2: {bad} differ")
            compared += n
            differ += bad
    print(f"  {compared} lines compared with the library at G = 2, {differ} differ")
    return differ


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--frames", type=int, default=30000, help="low-rate frames of each round-off signal")
    parser.add_argument("--library", help="fixed_model_check's output: compare the model at G = 2 and stop")
    args = parser.parse_args()
    if args.library:
        sys.exit(1 if main_library(args.library) else 0)
    t0 = time.time()
    main_e4(args)
    main_e5()
    print(f"\n[{time.time() - t0:.0f} s]")


if __name__ == "__main__":
    main()
