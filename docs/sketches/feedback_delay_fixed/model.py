# Copyright 2026 Timothy Place
#
# A model of feedback_delay in q15, q31 and Q4.27 against double: throwaway evidence for the design of
# its fixed point (docs/design/feedback_delay.md section 8.2). It runs the stage in exact integers
# under each choice the design weighs, beside the same stage in double at the same design, and
# prints each number the design quotes.
#
#   python3 docs/sketches/feedback_delay_fixed/model.py MODE, MODE one of
#     rest             the floors at rest, three roundings of the repeats
#     residue          what stays after the input stops, the same three
#     loop             both, with the read rounded half up or toward zero (section 8.2.3's table)
#     search           random settings run until at rest, the repeats truncated (8.2.3)
#     search_saved     the same, the repeats saved
#     search_zero_saved  the same, the repeats saved and the read truncated
#     dc               the DC blocker alone (8.2.4)
#     glide            the glide on a 96-bit speed against double (8.2.5)
#     glide_w          the glide on P and v / a, measured and set aside
#     glide_scaled     the glide on one int64 speed scaled by the design (8.2.5's table)
#     designer         the glide's word made in integers against mpmath (8.2.5)
#     mix              the mix's gain in integers (8.2.6)
#     repeats          the tail's count of repeats in integers (8.2.8)
#
# The modes glide, designer and repeats need mpmath, the notebooks' environment's
# (notebooks/requirements.txt).
#
# The read is delay_line's in fixed point: Q1.30 weights from the fraction in Q0.32, the products
# summed exactly and rounded once, half up, and saturated. The loop is the DC blocker as one
# section of the fixed biquad kernel (detail/iir_fixed.h): Q2.30 coefficients, the joints q15's
# Q2.29 or q31's and Q4.27's Q2.60, the section truncated toward zero and the output rounded half up
# and saturated. The feedback and the mix are Q1.30. The feedback's product is rounded half up
# ("half"), toward zero ("zero"), or floored with its remainder carried into the next frame's
# ("saved", error feedback), added to the input and saturated to the word: the line holds the
# sample's format. The output is c(x) times the input and c(1 - x) times the read, summed exactly,
# rounded once half up and saturated.

import math
import sys

import numpy as np

FORMATS = {
    # name: (one, the word's bits, the joint's guard shift)
    "q15": (1 << 15, 16, 14),
    "q31": (1 << 31, 32, 29),
    "q4_27": (1 << 27, 32, 29),
}
TAPS = {"truncated": 1, "linear": 2, "hermite": 4}
SPAN = {"truncated": 0, "linear": 1, "hermite": 2}
ONE30 = 1 << 30


def sat(v, bits):
    lo, hi = -(1 << (bits - 1)), (1 << (bits - 1)) - 1
    return lo if v < lo else hi if v > hi else v


def round_shift(v, s):
    """v / 2^s rounded half up."""
    return (v + (1 << (s - 1))) >> s


def trunc_shift(v, s):
    """v / 2^s rounded toward zero."""
    return v >> s if v >= 0 else -((-v) >> s)


def q130(x):
    """x in Q1.30, rounded half up."""
    return math.floor(x * ONE30 + 0.5)


# --- The read ---------------------------------------------------------------------------------------

def weights_fixed(read, q):
    """delay_line's fixed weights at q / 2^32, oldest frame first, Q1.30, summing to 2^30."""
    if read == "truncated":
        return [ONE30]
    if read == "linear":
        w0 = (q + 2) >> 2
        return [w0, ONE30 - w0]
    one = 1 << 32
    f1 = q
    f2 = (q * q + (one >> 1)) >> 32
    f3 = (f2 * q + (one >> 1)) >> 32
    two = [-f2 + f3, f1 + 4 * f2 - 3 * f3, 2 * one - 5 * f2 + 3 * f3, -f1 + 2 * f2 - f3]
    w = [(t + 4) >> 3 for t in two]
    most = max(range(4), key=lambda j: (abs(w[j]), -j))
    w[most] += ONE30 - sum(w)
    return w


def weights_double(read, f):
    if read == "truncated":
        return [1.0]
    if read == "linear":
        return [f, 1.0 - f]
    f2, f3 = f * f, f * f * f
    return [-0.5 * f2 + 0.5 * f3, 0.5 * f + 2 * f2 - 1.5 * f3, 1 - 2.5 * f2 + 1.5 * f3, -0.5 * f + f2 - 0.5 * f3]


# --- The DC blocker -------------------------------------------------------------------------------

R = 0.999
B0 = q130((1 + R) / 2)  # Q2.30, b1 = -b0
A1 = q130(-R)           # Q2.30, the denominator 1 + a1 z^-1


class DcFixed:
    """One section of the fixed biquad kernel: v the input's joint, y the output's."""

    def __init__(self, fmt):
        _, self.bits, self.g = FORMATS[fmt]
        self.v1 = 0
        self.y1 = 0

    def run(self, x):
        v = x << self.g
        y = trunc_shift(B0 * v - B0 * self.v1 - A1 * self.y1, 30)
        self.v1, self.y1 = v, y
        return sat(round_shift(y, self.g), self.bits)


class DcDouble:
    def __init__(self):
        self.x1 = 0.0
        self.y1 = 0.0

    def run(self, x):
        y = (1 + R) / 2 * (x - self.x1) + R * self.y1
        self.x1, self.y1 = x, y
        return y


# --- The stage at rest ----------------------------------------------------------------------------

class Fixed:
    def __init__(self, fmt, read, frames, q, fb, dry, wet, fb_round="zero", chunk=32, read_round="half"):
        self.one, self.bits, _ = FORMATS[fmt]
        self.read_round = read_round
        self.read, self.span, self.chunk = read, SPAN[read], chunk
        self.length = frames + self.span + 1 + chunk
        self.line = [0] * self.length
        self.write = 0
        self.frames = frames
        self.w = weights_fixed(read, q)
        self.fb, self.dry, self.wet, self.fb_round = fb, dry, wet, fb_round
        self.dc = DcFixed(fmt)
        self.saved = 0  # "saved": the product's remainder, in 2^-30 of the word's last bit

    def read_one(self, w):
        back = self.frames + self.span
        b = (w - back) % self.length
        acc = sum(self.w[j] * self.line[(b + j) % self.length] for j in range(len(self.w)))
        return sat(round_shift(acc, 30) if self.read_round == "half" else trunc_shift(acc, 30), self.bits)

    def process(self, xs):
        out = []
        for start in range(0, len(xs), self.chunk):
            block = xs[start:start + self.chunk]
            reads = [self.read_one((self.write + k) % self.length) for k in range(len(block))]
            shaped = [self.dc.run(r) for r in reads]
            for k, x in enumerate(block):
                p = self.fb * shaped[k]
                if self.fb_round == "saved":
                    p += self.saved
                    self.saved = p & (ONE30 - 1)
                    p >>= 30
                else:
                    p = trunc_shift(p, 30) if self.fb_round == "zero" else round_shift(p, 30)
                self.line[self.write] = sat(x + p, self.bits)
                out.append(sat(round_shift(self.dry * x + self.wet * reads[k], 30), self.bits))
                self.write = (self.write + 1) % self.length
        return out


class Double:
    def __init__(self, read, frames, f, fb, dry, wet, chunk=32):
        self.read, self.span, self.chunk = read, SPAN[read], chunk
        self.length = frames + self.span + 1 + chunk
        self.line = [0.0] * self.length
        self.write = 0
        self.frames = frames
        self.w = weights_double(read, f)
        self.fb, self.dry, self.wet = fb, dry, wet
        self.dc = DcDouble()

    def read_one(self, w):
        back = self.frames + self.span
        b = (w - back) % self.length
        return sum(self.w[j] * self.line[(b + j) % self.length] for j in range(len(self.w)))

    def process(self, xs):
        out = []
        for start in range(0, len(xs), self.chunk):
            block = xs[start:start + self.chunk]
            reads = [self.read_one((self.write + k) % self.length) for k in range(len(block))]
            shaped = [self.dc.run(r) for r in reads]
            for k, x in enumerate(block):
                self.line[self.write] = x + self.fb * shaped[k]
                out.append(self.dry * x + self.wet * reads[k])
                self.write = (self.write + 1) % self.length
        return out


def cosine_gain(x):
    return math.cos(math.pi * x / 2)


def noise(n, level_db, seed, one):
    rng = np.random.default_rng(seed)
    peak = 10 ** (level_db / 20)
    return [int(v) for v in np.round(rng.uniform(-peak, peak, n) * one)]


def compare(fmt, read, fb_value, level_db, frames=331, fraction=0.37, mix=0.5, n=24000, seed=1,
            fb_round="zero", read_round="half"):
    one, bits, _ = FORMATS[fmt]
    q = int(fraction * 2 ** 32)
    fb = q130(fb_value)
    dry, wet = q130(cosine_gain(mix)), q130(cosine_gain(1 - mix))
    xs = noise(n, level_db, seed, one)
    fixed = Fixed(fmt, read, frames, q, fb, dry, wet, fb_round, read_round=read_round).process(xs)
    ref = Double(read, frames, q / 2 ** 32, fb / ONE30, dry / ONE30, wet / ONE30).process([x / one for x in xs])
    err = np.array(fixed, dtype=float) / one - np.array(ref)
    clipped = sum(1 for v in fixed if v in (-(1 << (bits - 1)), (1 << (bits - 1)) - 1))
    rms = math.sqrt(float(np.mean(err ** 2)))
    return float(np.max(np.abs(err))) * one, 20 * math.log10(rms) if rms > 0 else -math.inf, clipped


def word_floor(fmt):
    one, _, _ = FORMATS[fmt]
    return 20 * math.log10(1 / one / math.sqrt(12))


def rest():
    print("At rest: noise, 331 frames and 0.37, mix 0.5, the DC blocker in the loop; error against double")
    print(f"{'format':6} {'read':8} {'feedback':>8} {'level':>6} {'round':>5}  {'largest, LSB':>12} {'rms dB':>8} {'clipped':>7}")
    for fmt in FORMATS:
        for read in ("linear", "hermite"):
            for fb in (0.5, 0.9, -0.9, 0.99):
                level = -30 if fb == 0.99 else -12
                for rnd in ("zero", "half", "saved"):
                    most, rms, clipped = compare(fmt, read, fb, level, fb_round=rnd)
                    print(f"{fmt:6} {read:8} {fb:8} {level:6} {rnd:>5}  {most:12.3f} {rms:8.1f} {clipped:7d}")
        print(f"{fmt:6} the word's own rounding: {word_floor(fmt):.1f} dB")


# --- What stays after the input stops -------------------------------------------------------------

def residue_of(fmt, read, fb_value, fb_round, frames=97, fraction=0.37, mix=1.0, burst=3000, quiet=400000,
               seed=3, read_round="half"):
    one, bits, _ = FORMATS[fmt]
    q = int(fraction * 2 ** 32)
    st = Fixed(fmt, read, frames, q, q130(fb_value), q130(cosine_gain(mix)), q130(cosine_gain(1 - mix)), fb_round,
               read_round=read_round)
    st.process(noise(burst, -6, seed, one))
    out = st.process([0] * quiet)
    last = max((i for i, v in enumerate(out) if v != 0), default=-1)
    tail = out[-20000:]
    return last + 1, max(abs(v) for v in tail), sum(1 for v in tail if v != 0)


def residue():
    print("After 3000 frames of noise at -6 dBFS, 400,000 frames of silence; time 97 frames and 0.37, mix 1")
    print(f"{'format':6} {'read':8} {'feedback':>8} {'round':>5}  {'last nonzero':>12} {'largest in the last 20,000':>26} {'nonzero there':>13}")
    for fmt in FORMATS:
        for read in ("linear", "hermite"):
            for fb in (0.5, 0.9, -0.9, 0.99):
                for rnd in ("zero", "half", "saved"):
                    last, most, count = residue_of(fmt, read, fb, rnd)
                    print(f"{fmt:6} {read:8} {fb:8} {rnd:>5}  {last:12d} {most:26d} {count:13d}")


def dc_alone():
    print("The DC blocker alone, one section of the fixed kernel, after a step to full scale and back to 0")
    for fmt in FORMATS:
        one, bits, _ = FORMATS[fmt]
        dc = DcFixed(fmt)
        ref = DcDouble()
        xs = [(1 << (bits - 1)) - 1] * 2000 + [0] * 40000
        out = [dc.run(x) for x in xs]
        want = [ref.run(x / one) for x in xs]
        err = np.array(out, dtype=float) / one - np.array(want)
        last = max((i for i, v in enumerate(out) if v != 0), default=-1)
        rms = math.sqrt(float(np.mean(err ** 2)))
        print(f"  {fmt:6} largest {float(np.max(np.abs(err))) * one:7.3f} LSB, rms {20 * math.log10(rms):7.1f} dB,"
              f" last nonzero frame {last}, the double tail 13,809 after the step's end at 2000")


# --- The glide ------------------------------------------------------------------------------------
#
# The read point P and the goal T are Q32.32, as in float and double. In integers the glide holds one
# word, a = m 2^-(32 + s), m a 32-bit mantissa in [2^31, 2^32), and the speed v in Q32.64, frames a
# frame to 2^-64: v' = v - a (2 v + a e), e = P - T, which is (1 - 2a) v - a^2 e with its double pole
# exact. Each product of a is rounded once, half up ("half"), or toward zero ("zero"). P steps by v
# rounded away from zero to Q32.32, as float's does. A glide ends where |e| and |v| are under 2^-20
# frames. The double stage's glide is the library's: decay 1 - 2a and pull a^2 from exp in double.

# w t, the root of (1 + y) e^(-y) = 0.01, to 30 digits: the float designer's 6.638352067993813 and the
# integer designer's Q3.61 constant are both this, rounded once. The design's text names it 6.6384.
W_T = "6.63835206799381226937123940502"
K_GLIDE = float(W_T)
END32 = 1 << 12       # 2^-20 frames in Q32.32
END64 = 1 << 44       # 2^-20 frames in Q32.64
FASTEST64 = 1 << 95   # 2^31 frames a frame in Q32.64


def a_exact(glide):
    """a = 1 - exp(-w t / G), exactly enough: mpmath at 60 digits."""
    import mpmath
    mpmath.mp.dps = 60
    return 1 - mpmath.exp(-mpmath.mpf(W_T) / glide)


def a_word(glide):
    """a as a 32-bit mantissa m in [2^31, 2^32) and a shift s: a ~ m 2^-(32 + s), rounded half up."""
    import mpmath
    a = a_exact(glide)
    s = 0
    while a * 2 ** (32 + s) < 2 ** 31:
        s += 1
    m = int(mpmath.floor(a * 2 ** (32 + s) + mpmath.mpf("0.5")))
    if m == 1 << 32:
        m, s = 1 << 31, s - 1
    return m, s


def mul_a(m, s, x, rnd):
    t = m * x
    k = 32 + s
    return round_shift(t, k) if rnd == "half" else trunc_shift(t, k)


def glide_fixed(start, goal, glide, frames, rnd="half"):
    m, s = a_word(glide)
    P, T, v = start, goal, 0
    path, ended = [], None
    for n in range(frames):
        path.append(P)
        if ended is not None:
            continue
        e = P - T
        mag = min(abs(v), FASTEST64)
        size = -(-mag >> 32)
        P += -size if v < 0 else size
        ended_now = -END32 < e < END32 and -END64 < v < END64
        w = mul_a(m, s, e << 32, rnd)
        v -= mul_a(m, s, 2 * v + w, rnd)
        if ended_now:
            P, v, ended = T, 0, n
    return path, ended


def glide_double(start, goal, glide, frames):
    a = 1 - math.exp(-K_GLIDE / glide)
    decay = 1 - 2 * a
    pull = min(a * a, (1 - decay) ** 2 / 4)
    P, T, v = start, goal, 0.0
    path, ended = [], None
    for n in range(frames):
        path.append(P)
        if ended is not None:
            continue
        e = (P - T) / 2 ** 32
        mag = min(abs(v), 2.0 ** 31)
        size = math.ceil(mag * 2 ** 32)
        P += -size if v < 0 else size
        ended_now = abs(e) < 2 ** -20 and abs(v) < 2 ** -20
        v = decay * v - pull * e
        if ended_now:
            P, v, ended = T, 0.0, n
    return path, ended


def within(path, start, goal, share=0.01):
    jump = abs(goal - start)
    return next((n for n, p in enumerate(path) if abs(p - goal) <= share * jump), None)


def glide():
    print("The glide in integers against double: a's word, the frame within 1 %, the end, the largest")
    print("difference of the read point in frames, and the overshoot past the goal in frames")
    q = 1 << 32
    cases = [(1, 900, 100), (5, 900, 100), (20, 100, 900), (100, 2000, 3000), (480, 3000, 2000),
             (4800, 4800, 2400), (4800, 4800, 9600), (48000, 4800, 9600), (1 << 20, 1000, 2000)]
    print(f"{'glide':>8} {'jump':>11} {'m':>10} {'s':>3} {'rnd':>4} {'1% fixed':>9} {'1% dbl':>9} {'end fixed':>9}"
          f" {'end dbl':>9} {'largest diff':>13} {'overshoot':>10}")
    for g, a, b in cases:
        frames = 6 * g + 400
        dpath, dend = glide_double(a * q, b * q, g, frames)
        m, s = a_word(g)
        for rnd in ("half", "zero"):
            fpath, fend = glide_fixed(a * q, b * q, g, frames, rnd)
            diff = max(abs(x - y) for x, y in zip(fpath, dpath)) / q
            over = max(((p - b * q) * (1 if b > a else -1) for p in fpath), default=0) / q
            print(f"{g:8d} {a:5d}>{b:5d} {m:10d} {s:3d} {rnd:>4} {str(within(fpath, a * q, b * q)):>9}"
                  f" {str(within(dpath, a * q, b * q)):>9} {str(fend):>9} {str(dend):>9} {diff:13.3e} {max(over, 0):10.3e}")


def glide_fixed_w(start, goal, glide, frames, rnd="half"):
    """The glide on two 64-bit words: P, and w = v / a, the speed over a, both Q32.32. P' = P + a w, its
    step rounded away from zero; w' = w - a (2 w + e). Each product of a is the 32-bit mantissa times a
    64-bit word, 96 bits wide, rounded once by 32 + s bits."""
    m, s = a_word(glide)
    P, T, w = start, goal, 0
    path, ended = [], None
    for n in range(frames):
        path.append(P)
        if ended is not None:
            continue
        e = P - T
        t = m * w  # the step, Q32.(64 + s)
        k = 32 + s
        mag = abs(t)
        size = -(-mag >> k)
        P += -size if t < 0 else size
        v_small = mag < (1 << (k - 20))  # |a w| < 2^-20 frames, exactly
        ended_now = -END32 < e < END32 and v_small
        w -= mul_a(m, s, 2 * w + e, rnd)
        if ended_now:
            P, w, ended = T, 0, n
    return path, ended, w


def glide_w():
    print("The glide on P and w = v / a, against double: as glide's table")
    q = 1 << 32
    cases = [(1, 900, 100), (5, 900, 100), (20, 100, 900), (100, 2000, 3000), (480, 3000, 2000),
             (4800, 4800, 2400), (4800, 4800, 9600), (48000, 4800, 9600), (1 << 20, 1000, 2000),
             (100, 1, 4000000000), (4800, 4000000000, 1)]
    print(f"{'glide':>8} {'jump':>21} {'1% fixed':>9} {'1% dbl':>9} {'end fixed':>9} {'end dbl':>9} {'largest diff':>13}"
          f" {'overshoot':>10} {'largest |w|':>12}")
    for g, a, b in cases:
        frames = 6 * g + 400
        dpath, dend = glide_double(a * q, b * q, g, frames)
        fpath, fend, _ = glide_fixed_w(a * q, b * q, g, frames)
        diff = max(abs(x - y) for x, y in zip(fpath, dpath)) / q
        over = max(((p - b * q) * (1 if b > a else -1) for p in fpath), default=0) / q
        # the largest |w| over the glide, again
        m, s = a_word(g)
        print(f"{g:8d} {a:10d}>{b:10d} {str(within(fpath, a * q, b * q)):>9} {str(within(dpath, a * q, b * q)):>9}"
              f" {str(fend):>9} {str(dend):>9} {diff:13.3e} {max(over, 0):10.3e}")


def speed_shift(glide):
    """sigma: the speed's fraction is 32 + sigma bits, as many as keep 2.45 2^32 / G frames a frame and more in an
    int64 with a bit to spare: floor(log2 G) - 4, from -4 at a glide of 1 frame."""
    return glide.bit_length() - 1 - 4


def glide_fixed_scaled(start, goal, glide, frames, rnd="half"):
    """The glide with v in one int64, Q32.(32 + sigma), sigma by speed_shift: v' = v - a (2 v + a e)."""
    m, s = a_word(glide)
    sg = speed_shift(glide)
    most = (1 << 63) - 1
    P, T, v = start, goal, 0
    path, ended, widest = [], None, 0
    for n in range(frames):
        path.append(P)
        if ended is not None:
            continue
        e = P - T
        mag = abs(v)
        fastest = 1 << (63 + sg) if sg < 0 else FASTEST64 >> (32 - sg)
        size = -(-min(mag, fastest) >> sg) if sg >= 0 else min(mag, fastest) << -sg
        P += -size if v < 0 else size
        ended_now = -END32 < e < END32 and (mag < (1 << (12 + sg)) if 12 + sg >= 0 else mag == 0)
        w = mul_a(m, s, e << sg if sg >= 0 else e >> -sg, rnd) if sg >= 0 else mul_a(m, s + (-sg), e, rnd)
        v -= mul_a(m, s, 2 * v + w, rnd)
        assert -most <= v <= most, (glide, v)
        widest = max(widest, abs(v).bit_length())
        if ended_now:
            P, v, ended = T, 0, n
    return path, ended, widest


def glide_scaled():
    print("The glide with v in one int64 scaled by the design, against double: as glide's table, and the bits v used")
    q = 1 << 32
    cases = [(1, 900, 100), (5, 900, 100), (20, 100, 900), (100, 2000, 3000), (480, 3000, 2000),
             (4800, 4800, 2400), (4800, 4800, 9600), (48000, 4800, 9600), (1 << 20, 1000, 2000),
             (1, 1, 4000000000), (16, 1, 4000000000), (100, 1, 4000000000), (4800, 4000000000, 1)]
    print(f"{'glide':>8} {'sigma':>5} {'jump':>21} {'1% fixed':>9} {'1% dbl':>9} {'end fixed':>9} {'end dbl':>9}"
          f" {'largest diff':>13} {'overshoot':>10} {'v bits':>6}")
    for g, a, b in cases:
        frames = 6 * g + 400
        dpath, dend = glide_double(a * q, b * q, g, frames)
        fpath, fend, widest = glide_fixed_scaled(a * q, b * q, g, frames)
        diff = max(abs(x - y) for x, y in zip(fpath, dpath)) / q
        over = max(((p - b * q) * (1 if b > a else -1) for p in fpath), default=0) / q
        print(f"{g:8d} {speed_shift(g):5d} {a:10d}>{b:10d} {str(within(fpath, a * q, b * q)):>9}"
              f" {str(within(dpath, a * q, b * q)):>9} {str(fend):>9} {str(dend):>9} {diff:13.3e} {max(over, 0):10.3e} {widest:6d}")


# --- The glide's word made in integers ---------------------------------------------------------------
#
# a = 1 - exp(-x), x = w t / G, made with no floating point: x' = x / 2^k, k the fewest halvings
# that put x' under 2^-4, as Q0.64 by one division of a 64-bit constant (w t in Q3.61, so x' is
# that over G 2^(k - 3)); b = 1 - exp(-x') by its series x' - x'^2/2 + x'^3/6 - ..., each product
# the high word of 64 by 64 bits, until a term is 0; then k times b = b (2 - b), which is
# 1 - (1 - b)^2, so b becomes 1 - exp(-x) with no cancellation. Rounded to m and s as a_word's.

def c_q61():
    import mpmath
    mpmath.mp.dps = 60
    return int(mpmath.floor(mpmath.mpf(W_T) * 2 ** 61 + mpmath.mpf("0.5")))


def mulhi(a, b):
    return (a * b) >> 64


def a_integer(glide):
    c = c_q61()
    k = 0
    while c * 16 >= glide * (1 << k) * (1 << 61):  # x / 2^k >= 2^-4
        k += 1
    # x' in Q0.64: c 2^3 / (G 2^k), the shift folded into the divisor where k >= 3.
    if k >= 3:
        x = c // (glide << (k - 3))
    else:
        x = (c << (3 - k)) // glide
    assert x < 1 << 60
    b, term, n = 0, x, 1
    while term:
        b = b + term if n % 2 else b - term
        n += 1
        term = mulhi(term, x) // n
    for _ in range(k):
        b = mulhi(b, (1 << 65) - b) if b else 0  # b (2 - b), 2 - b in Q1.64 held as 2^65 - b
    # b in Q0.64; m in [2^31, 2^32), a = m 2^-(32 + s)
    s = 0
    while b < 1 << (63 - s):
        s += 1
    sh = 32 - s
    m = (b + (1 << (sh - 1))) >> sh
    if m == 1 << 32:
        m, s = 1 << 31, s - 1
    return m, s


def designer():
    print("The glide's word in integers against a_word's, rounded from mpmath: G, the two words, the")
    print("difference of the mantissas at the same shift, and the largest over the Gs tried")
    import random
    rng = random.Random(7)
    gs = list(range(1, 4097)) + [rng.randrange(4097, 1 << 24) for _ in range(4000)] + [1 << 24, (1 << 24) - 1]
    worst, where = 0, None
    for g in gs:
        mi, si = a_integer(g)
        mw, sw = a_word(g)
        d = (mi << (40 - si)) - (mw << (40 - sw)) if si <= 40 and sw <= 40 else 0
        d = abs(d) >> (40 - max(si, sw))
        if d > worst:
            worst, where = d, (g, mi, si, mw, sw)
    print(f"{len(gs)} glides, the largest difference {worst} of the mantissa's last bit, at {where}")


# --- The mix's gain in integers ------------------------------------------------------------------------
#
# c(x) = (1 - u)(1 + u r(u)), u = x^2, as in float and double. Here x and c are Q1.30 and r's rows Q0.31,
# fitted in numpy by least squares weighted by u (1 - u) (a model: the library's rows would come from the
# mpmath generator, Lawson's minimax as float's do). u = x^2 rounded to Q1.30, Horner in Q0.31 in an int64,
# each product rounded half up, then c rounded once. Printed: the largest |c - cos(pi x / 2)| and the
# largest |c(x)^2 + c(1 - x)^2 - 1| over every 2^-14 of x, each in Q1.30's last bit.


def mix_rows(n):
    import numpy as np
    xs = np.linspace(0.0, 1.0, 20001)[1:-1]
    u = xs * xs
    r = (np.cos(np.pi * xs / 2) / (1 - u) - 1) / u
    w = u * (1 - u)
    V = np.vander(u, n, increasing=True)
    coef, *_ = np.linalg.lstsq(V * w[:, None], r * w, rcond=None)
    return [int(round(c * 2 ** 31)) for c in coef]


def mix_gain(x, rows):
    u = round_shift(x * x, 30)
    acc = rows[-1]
    for r in reversed(rows[:-1]):
        acc = r + round_shift(acc * u, 30)
    t = (1 << 30) + round_shift(u * acc, 31)
    return round_shift(((1 << 30) - u) * t, 30)


def mix():
    print(f"{'rows':>4} {'largest |c - cos|':>18} {'largest power error':>20} {'c(0)':>12} {'c(1)':>4}")
    one = 1 << 30
    for n in (3, 4, 5, 6):
        rows = mix_rows(n)
        worst_c = worst_p = 0.0
        for i in range(0, one + 1, 1 << 16):
            c = mix_gain(i, rows)
            d = mix_gain(one - i, rows)
            worst_c = max(worst_c, abs(c - math.cos(math.pi * i / one / 2) * one))
            worst_p = max(worst_p, abs((c * c + d * d) / one - one))
        print(f"{n:4d} {worst_c:18.3f} {worst_p:20.3f} {mix_gain(0, rows):12d} {mix_gain(one, rows):4d}")


# --- The loop's two roundings together ---------------------------------------------------------------
#
# The read rounded half up (delay_line's) or toward zero, and the feedback's product toward zero or with
# its remainder carried ("saved"): the floor at rest against double, and what stays after the input stops.

def loop():
    print(f"{'format':6} {'read':8} {'feedback':>8} {'read rnd':>8} {'fb rnd':>6}  {'rest rms dB':>11} {'largest LSB':>11}"
          f"  {'last nonzero':>12} {'largest after':>13}")
    for fmt in FORMATS:
        for read in ("linear", "hermite"):
            for fb in (0.5, 0.9, -0.9, 0.99):
                level = -30 if fb == 0.99 else -12
                for rr, fr in (("half", "zero"), ("half", "saved"), ("zero", "zero"), ("zero", "saved")):
                    most, rms, _ = compare(fmt, read, fb, level, fb_round=fr, read_round=rr)
                    last, after, _ = residue_of(fmt, read, fb, fr, read_round=rr)
                    print(f"{fmt:6} {read:8} {fb:8} {rr:>8} {fr:>6}  {rms:11.1f} {most:11.3f}  {last:12d} {after:13d}")


# --- The tail's count of repeats in integers --------------------------------------------------------
#
# n = ceil(log(1e-6 (1 - f)) / log f), f = |F| 2^-30 the feedback, the count float and double make with
# their logarithms. Here with no floating point and as a bound: the numerator log2(1e6) + log2(1 / d),
# d = 1 - f = (2^30 - |F|) 2^-30, rounded up, and the denominator log2(1 / f) rounded down, each in
# Q8.48 in 64-bit words. log2 of a word normalised to [1, 2) bit by bit, a square a bit (Knuth, TAOCP
# vol. 1, 1.2.2, exercise 25), each square truncated; where f is within 2^-4 of 1, log2(1/f) is
# -ln(1 - d) / ln 2 by its series d + d^2/2 + d^3/3 + ..., which keeps its relative precision; the
# quotient of the two as 32-bit mantissas, rounded up.

FRAC = 48


def log2_floor_fraction(m, bits):
    """log2 of m 2^-bits in [1, 2) as Q0.FRAC, rounded down: the bit-by-bit method, squares truncated."""
    r, y = 0, m
    for i in range(FRAC):
        y = (y * y) >> bits
        if y >= 2 << bits:
            y >>= 1
            r |= 1 << (FRAC - 1 - i)
    return r


def log2_int(n, up):
    """log2 of a positive integer n as Q8.FRAC, rounded down, or up where `up` (one more than the floor)."""
    e = n.bit_length() - 1
    m = n << (62 - e)  # [2^62, 2^63)
    lo = log2_floor_fraction(m, 62)
    v = (e << FRAC) + lo
    return v + 1 if up else v


def ln2_q64():
    import mpmath
    mpmath.mp.dps = 50
    return int(mpmath.floor(mpmath.log(2) * 2 ** 64))


def repeats_integer(F):
    f = abs(F)
    if f == 0:
        return 0
    d = (1 << 30) - f
    # log2(1e6) + 30 - log2(2^30 - |F|), rounded up: log2(1e6) up, log2(d) down.
    log2_million_up = log2_int(10 ** 6, True)
    num = log2_million_up + (30 << FRAC) - log2_int(d, False)
    if d <= 1 << 26:
        # -log2(1 - x), x = d 2^-30 <= 2^-4: (x + x^2/2 + x^3/3 + ...) / ln 2, each term truncated, so the
        # sum is low; then divided by ln 2 rounded up, so the quotient is low too.
        x = d << (64 - 30)  # Q0.64
        total, power, k = 0, x, 1
        while power:
            total += power // k
            k += 1
            power = (power * x) >> 64
        den_m, den_e = mantissa_down(total, -64)
        ln2_m, ln2_e = mantissa_up(ln2_q64(), -64)
        # den / ln2 as a 32-bit mantissa rounded down: (den_m 2^31) / ln2_m in [2^30, 2^32)
        den_m, den_e = mantissa_down((den_m << 31) // ln2_m, den_e - ln2_e - 31)
    else:
        den_m, den_e = mantissa_down((30 << FRAC) - log2_int(f, True), -FRAC)
    num_m, num_e = mantissa_up(num, -FRAC)
    q = -(-(num_m << 31) // den_m)  # rounded up, in [2^30, 2^33)
    sh = num_e - den_e - 31
    return q << sh if sh >= 0 else -(-q >> -sh)


def mantissa_down(v, e):
    """v 2^e as m 2^e' with m in [2^31, 2^32), rounded down."""
    n = v.bit_length() - 32
    return (v >> n, e + n) if n >= 0 else (v << -n, e + n)


def mantissa_up(v, e):
    """v 2^e as m 2^e' with m in [2^31, 2^32] (2^32 where it carries), rounded up."""
    n = v.bit_length() - 32
    if n <= 0:
        return v << -n, e + n
    return -(-v >> n), e + n


def repeats():
    import mpmath
    import random
    mpmath.mp.dps = 50
    rng = random.Random(11)
    Fs = sorted(set([1, 2, 3, 1 << 29, (1 << 30) - 1, (1 << 30) - 2, (1 << 30) - (1 << 26), (1 << 30) - (1 << 26) - 1]
                    + [rng.randrange(1, 1 << 30) for _ in range(3000)]
                    + [(1 << 30) - rng.randrange(1, 1 << 27) for _ in range(3000)]))
    over = {}
    under = 0
    for F in Fs:
        f = mpmath.mpf(F) / 2 ** 30
        exact = int(mpmath.ceil(mpmath.log(mpmath.mpf("1e-6") * (1 - f)) / mpmath.log(f)))
        got = repeats_integer(F)
        if got < exact:
            under += 1
        over[got - exact] = over.get(got - exact, 0) + 1
    print(f"{len(Fs)} feedbacks: below the exact count {under}; the count less the exact, and how often: {sorted(over.items())}")


# --- A search for a loop that does not come to rest --------------------------------------------------
#
# Random settings: format, read, time 1 to 400 frames and its fraction, feedback within (-1, 1), 0.5 to
# 1 - 2^-5 in size, a mix, a burst of 500 frames of noise at a random level; then silence, a call of 1024
# frames at a time, until the line and the DC blocker's state are all zero or 2,000,000 frames have passed.
# The stage's tail_frames() is (time + 1 + 13,809)(repeats + 1) + span, the DC blocker's tail in it.
# Printed: how many came to rest, the latest any did as a share of its tail_frames(), and those that did not.

DC_TAIL = 13809


def at_rest(st):
    return not any(st.line) and st.dc.v1 == 0 and st.dc.y1 == 0


def search(seed=5, count=150, read_round="half", fb_round="zero"):
    import random
    rng = random.Random(seed)
    latest, restless = 0.0, []
    for i in range(count):
        fmt = rng.choice(list(FORMATS))
        one, bits, _ = FORMATS[fmt]
        read = rng.choice(("truncated", "linear", "hermite"))
        frames = rng.randrange(1, 401)
        q = rng.randrange(0, 1 << 32) if read != "truncated" else 0
        size = 1 - 2 ** rng.uniform(-5, -1)
        fb = q130(size if rng.random() < 0.5 else -size)
        f = abs(fb) / ONE30
        repeats = math.ceil(math.log(1e-6 * (1 - f)) / math.log(f))
        tail = (frames + 1 + DC_TAIL) * (repeats + 1) + SPAN[read]
        mix = rng.random()
        st = Fixed(fmt, read, frames, q, fb, q130(cosine_gain(mix)), q130(cosine_gain(1 - mix)), fb_round,
                   read_round=read_round)
        st.process(noise(500, rng.uniform(-40, -3), rng.randrange(1 << 30), one))
        n = 0
        while not at_rest(st) and n < 2000000:
            st.process([0] * 1024)
            n += 1024
        if at_rest(st):
            latest = max(latest, n / tail)
        else:
            restless.append((fmt, read, frames, q, fb, max(abs(v) for v in st.line), st.dc.y1))
    print(f"{count} settings, read {read_round}, feedback {fb_round}: {count - len(restless)} at rest within 2,000,000"
          f" frames, the latest at {latest:.3f} of its tail_frames(); not at rest:")
    for r in restless:
        print("  ", r)

if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "rest"
    {"rest": rest, "residue": residue, "dc": dc_alone, "glide": glide, "designer": designer, "mix": mix, "loop": loop, "repeats": repeats, "search": search, "glide_w": glide_w, "glide_scaled": glide_scaled,
     "search_saved": lambda: search(fb_round="saved"),
     "search_zero_saved": lambda: search(read_round="zero", fb_round="saved")}[what]()
