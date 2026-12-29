# Copyright 2026 Timothy Place
"""What the multiband model's scripts share. Throwaway evidence: nothing in the library is built from it.

The sections are written twice, once as a response and once as a recurrence, so that each checks the other:

  responses    in the variable s = j tan(pi f) / g, g = tan(pi fc), which is what the trapezoidal
               sections below realise exactly (Zavalishin; Simper). f and fc are cycles per
               sample.
  recurrences  one frame at a time over "lanes", a numpy array a state, every word and operation
               in the array's type: float64 the golden model, float32 the float profile (numpy
               fuses no multiply and add), complex128 where a complex tone finds an envelope.

  Svf      catenae/detail/svf_kernel.h's svf_frame and svf_derived (Simper's trapezoidal
           state-variable section): low, band and high from one section.
  OnePole  a trapezoidal one-pole (Zavalishin). catenae has none today.
  Biquad   catenae/detail/biquad_kernel.h's transposed direct form II, its row the cookbook's as
           src/biquad_design.cpp writes it in double, rounded once to the lanes' type.

The family of orders (family(), Split, AllPass) and the compensated tree (Tree) are built from them.
tree_filter() is the tree a third time, as scipy's digital filters over a whole signal, for the
long double runs where only the response matters.
"""

import math

import numpy as np

F32, F64, C128 = np.float32, np.float64, np.complex128
PI = math.pi
RATE = 48000.0


def db(x):
    """20 log10 |x|, a zero reading -6000."""
    return 20.0 * np.log10(np.maximum(np.abs(x), 1e-300))


def real_type(dtype):
    """The type a lane's coefficients are in: the lanes' own, or float64 under complex lanes."""
    return F64 if dtype == C128 else dtype


def g_of(fc, dtype=F64):
    """g = tan(pi fc), by its reciprocal above a quarter of the rate, in the design's type
    (src/svf_design.cpp). numpy's float32 tangent may differ from a C library's in the last place."""
    t = real_type(dtype)
    fc = np.asarray(fc, dtype=t)
    low = np.tan(t(PI) * np.minimum(fc, t(0.25)))
    high = t(1) / np.tan(t(PI) * (t(0.5) - np.maximum(fc, t(0.25))))
    return np.where(fc <= t(0.25), low, high).astype(t)


def s_of(f, fc):
    """The sections' variable at f for a corner fc, both cycles per sample."""
    return 1j * np.tan(PI * np.asarray(f, dtype=float)) / np.tan(PI * np.asarray(fc, dtype=float))


# --- The family of orders ----------------------------------------------------------------------

def butterworth_qs(m):
    """The Qs of a Butterworth polynomial of order m, lowest first, and whether it has a real pole."""
    qs = sorted(1.0 / (2.0 * math.sin((2 * i - 1) * PI / (2 * m))) for i in range(1, m // 2 + 1))
    return qs, m % 2 == 1


def butterworth_poles(m):
    """The m poles of a Butterworth polynomial, on the unit circle's left half."""
    return np.array([np.exp(1j * PI * (2 * i + m - 1) / (2 * m)) for i in range(1, m + 1)])


def family(order, odd_sign=+1):
    """One crossover of the family. A section is ("sv", Q) or ("op",).

    path     the sections of the low side in order; the high side's are the same sections' high
             outputs. The first is shared: one section gives both sides.
    sign     what the high side is multiplied by so that low + sign * high is all-pass.
    allpass  the sections of that sum, which is what compensates a branch for this crossover.

    Odd: a Butterworth pair of that order, either sign summing all-pass (odd_sign chooses).
    Even: Linkwitz-Riley, a Butterworth of half the order twice; where that half is odd its two
    real poles are one section of Q 1/2.
    """
    if order % 2 == 1:
        qs, _ = butterworth_qs(order)
        path = [("op",)] + [("sv", q) for q in qs]
        sign = odd_sign
    else:
        half = order // 2
        qs, real = butterworth_qs(half)
        path = ([("sv", 0.5)] if real else []) + [("sv", q) for q in qs] * 2
        sign = +1 if half % 2 == 0 else -1
    # low + sign * high = (1 + sign s^order) / D(s). The numerator's roots in the left half plane
    # cancel poles of D; each in the right half plane is an all-pass zero whose pole is its mirror.
    roots = np.roots([sign] + [0] * (order - 1) + [1])
    allpass = []
    for r in roots:
        if r.real > 1e-9 and abs(r.imag) < 1e-9:
            allpass.append(("op",))
        elif r.real > 1e-9 and r.imag > 0:
            allpass.append(("sv", 1.0 / (2.0 * r.real / abs(r))))
    allpass.sort(key=lambda sec: (len(sec), sec[-1] if len(sec) > 1 else 0))
    return {"order": order, "path": path, "sign": sign, "allpass": allpass}


def count(sections):
    """(second-order sections, one-pole sections) of a list."""
    return (sum(1 for sec in sections if sec[0] == "sv"), sum(1 for sec in sections if sec[0] == "op"))


def split_count(fam):
    """What one two-way split costs: the path twice, less the shared first section."""
    sv, op = count(fam["path"])
    first = fam["path"][0][0]
    return (2 * sv - (first == "sv"), 2 * op - (first == "op"))


def split_response(fam, s):
    """(low, sign * high) of one crossover at s."""
    low = np.ones_like(s)
    high = np.ones_like(s)
    for sec in fam["path"]:
        if sec[0] == "op":
            low = low / (1.0 + s)
            high = high * s / (1.0 + s)
        else:
            d = s * s + s / sec[1] + 1.0
            low = low / d
            high = high * s * s / d
    return low, fam["sign"] * high


def allpass_response(fam, s):
    """The crossover's all-pass at s, section by section."""
    a = np.ones_like(s)
    for sec in fam["allpass"]:
        if sec[0] == "op":
            a = a * (1.0 - s) / (1.0 + s)
        else:
            k = 1.0 / sec[1]
            a = a * (s * s - k * s + 1.0) / (s * s + k * s + 1.0)
    return a


def group_delay_frames(fam, f, fc):
    """The all-pass's group delay in frames at f, from its sections' closed forms."""
    f = np.asarray(f, dtype=float)
    g = math.tan(PI * fc)
    w = np.tan(PI * f) / g                               # the sections' frequency
    dw = (1.0 + np.tan(PI * f) ** 2) / (2.0 * g)         # its derivative by radians per frame
    tau = np.zeros_like(f)
    for sec in fam["allpass"]:
        if sec[0] == "op":
            tau += 2.0 / (1.0 + w * w)
        else:
            k = 1.0 / sec[1]
            tau += 2.0 * k * (1.0 + w * w) / ((1.0 - w * w) ** 2 + (k * w) ** 2)
    return tau * dw


# --- The sections as recurrences ---------------------------------------------------------------

class Svf:
    """One state-variable section over lanes. g and k are numbers or arrays a lane.

    `watch`, where set, is called every frame with the section and its nodes v0, v3, v1 and v2.
    """

    def __init__(self, g, k, lanes, dtype):
        self.t = real_type(dtype)
        self.k = np.asarray(k, dtype=self.t)
        self.mk = -self.k
        self.m2k = -(self.t(2) * self.k)
        self.two = self.t(2)
        self.ic1 = np.zeros(lanes, dtype)
        self.ic2 = np.zeros(lanes, dtype)
        self.watch = None
        self.set_g(g)

    def set_g(self, g):
        one = self.t(1)
        self.g = np.asarray(g, dtype=self.t)
        self.a1 = (one / (one + self.g * (self.g + self.k))).astype(self.t)
        self.a2 = (self.g * self.a1).astype(self.t)

    def set_k(self, k):
        self.k = np.asarray(k, dtype=self.t)
        self.mk = -self.k
        self.m2k = -(self.two * self.k)
        self.set_g(self.g)

    def step(self, v0):
        v3 = v0 - self.ic2
        v1 = self.a1 * self.ic1 + self.a2 * v3
        v2 = self.ic2 + self.g * v1
        self.ic1 = self.two * v1 - self.ic1
        self.ic2 = self.two * v2 - self.ic2
        if self.watch is not None:
            self.watch(self, v0, v3, v1, v2)
        return v1, v2

    # The outputs as m0 v0 + m1 v1 + m2 v2 evaluates them, a mix of 1 or -1 costing no rounding.
    def low_high(self, v0):
        v1, v2 = self.step(v0)
        return v2, (v0 + self.mk * v1) - v2

    def low(self, v0):
        return self.step(v0)[1]

    def high(self, v0):
        v1, v2 = self.step(v0)
        return (v0 + self.mk * v1) - v2

    def allpass(self, v0):
        v1, _ = self.step(v0)
        return v0 + self.m2k * v1

    def band(self, v0):
        return self.step(v0)[0]

    def states(self):
        return [self.ic1, self.ic2]

    def set_states(self, values):
        self.ic1, self.ic2 = values


class OnePole:
    """A trapezoidal one-pole over lanes: low, and high as the input less it."""

    def __init__(self, g, lanes, dtype):
        self.t = real_type(dtype)
        self.s = np.zeros(lanes, dtype)
        self.set_g(g)

    def set_g(self, g):
        self.g = np.asarray(g, dtype=self.t)
        self.gain = (self.g / (self.t(1) + self.g)).astype(self.t)

    def low(self, x):
        v = (x - self.s) * self.gain
        y = v + self.s
        self.s = y + v
        return y

    def low_high(self, x):
        y = self.low(x)
        return y, x - y

    def high(self, x):
        return x - self.low(x)

    def allpass(self, x):
        y = self.low(x)
        return (y + y) - x

    def states(self):
        return [self.s]

    def set_states(self, values):
        (self.s,) = values


def make_section(sec, g, lanes, dtype):
    if sec[0] == "op":
        return OnePole(g, lanes, dtype)
    return Svf(g, real_type(dtype)(1.0 / sec[1]), lanes, dtype)


class Split:
    """One crossover as recurrences: step(x) gives (low, sign * high). Its first section is shared."""

    def __init__(self, fam, g, lanes, dtype):
        self.sign = fam["sign"]
        self.first = make_section(fam["path"][0], g, lanes, dtype)
        self.lows = [make_section(sec, g, lanes, dtype) for sec in fam["path"][1:]]
        self.highs = [make_section(sec, g, lanes, dtype) for sec in fam["path"][1:]]

    def sections(self):
        return [self.first] + self.lows + self.highs

    def set_g(self, g):
        for sec in self.sections():
            sec.set_g(g)

    def step(self, x):
        low, high = self.first.low_high(x)
        for sec in self.lows:
            low = sec.low(low)
        for sec in self.highs:
            high = sec.high(high)
        return low, (high if self.sign > 0 else -high)

    def states(self):
        return [w for sec in self.sections() for w in sec.states()]

    def set_states(self, values):
        i = 0
        for sec in self.sections():
            n = len(sec.states())
            sec.set_states(values[i:i + n])
            i += n


class AllPass:
    """A crossover's all-pass as recurrences."""

    def __init__(self, fam, g, lanes, dtype):
        self.secs = [make_section(sec, g, lanes, dtype) for sec in fam["allpass"]]

    def sections(self):
        return self.secs

    def set_g(self, g):
        for sec in self.secs:
            sec.set_g(g)

    def step(self, x):
        for sec in self.secs:
            x = sec.allpass(x)
        return x


class Biquad:
    """One transposed direct form II section over lanes; row = b0, b1, b2, a1, a2 in double."""

    def __init__(self, row, lanes, dtype):
        self.c = [np.asarray(x, dtype=dtype) for x in row]
        self.z1 = np.zeros(lanes, dtype)
        self.z2 = np.zeros(lanes, dtype)

    def step(self, v):
        c = self.c
        y = c[0] * v + self.z1
        self.z1 = c[1] * v - c[3] * y + self.z2
        self.z2 = c[2] * v - c[4] * y
        return y


def cookbook(response, f, q):
    """The cookbook's row in double as src/biquad_design.cpp's cookbook_section() writes it."""
    f = np.asarray(f, dtype=float)
    q = np.asarray(q, dtype=float)
    w0 = 2.0 * PI * f
    cs = np.cos(w0)
    alpha = np.sin(w0) / (2.0 * q)
    omc = 2.0 * np.sin(PI * f) ** 2
    opc = 2.0 * np.cos(PI * f) ** 2
    a0 = 1.0 + alpha
    b = {"lowpass": (omc / 2.0, omc, omc / 2.0),
         "highpass": (opc / 2.0, -opc, opc / 2.0),
         "bandpass_peak": (alpha, 0.0 * alpha, -alpha),
         "allpass": (1.0 - alpha, -2.0 * cs, 1.0 + alpha)}[response]
    return [b[0] / a0, b[1] / a0, b[2] / a0, -2.0 * cs / a0, (1.0 - alpha) / a0]


# --- The compensated tree ----------------------------------------------------------------------

def tree_shape(lo, hi, kind="balanced"):
    """Bands lo to hi - 1; crossover p stands between bands p - 1 and p.

    A node is ("band", b) or ("split", p, low, high, low_passes, high_passes): the split at p, its
    low side then through the all-passes of the crossovers in low_passes (the high subtree's) and
    its high side through those in high_passes (the low subtree's), after D'Appolito. "balanced"
    splits at the middle, the smaller half below; "chain" at the lowest crossover each time;
    "bare" is the chain with no all-pass and "bare balanced" the balanced tree with none.
    """
    if hi - lo == 1:
        return ("band", lo)
    p = lo + (hi - lo) // 2 if kind in ("balanced", "bare balanced") else lo + 1
    compensate = not kind.startswith("bare")
    low_passes = list(range(p + 1, hi)) if compensate else []
    high_passes = list(range(lo + 1, p)) if compensate else []
    return ("split", p, tree_shape(lo, p, kind), tree_shape(p, hi, kind), low_passes, high_passes)


def tree_count(shape, fam):
    """(second-order, one-pole) sections of a tree, a channel."""
    if shape[0] == "band":
        return (0, 0)
    _, _, low, high, low_passes, high_passes = shape
    sv, op = split_count(fam)
    asv, aop = count(fam["allpass"])
    n = len(low_passes) + len(high_passes)
    lsv, lop = tree_count(low, fam)
    hsv, hop = tree_count(high, fam)
    return (sv + n * asv + lsv + hsv, op + n * aop + lop + hop)


def tree_response(shape, fam, f, crossovers, x=None):
    """Every band's response at f: a list by band. crossovers[p - 1] is crossover p's corner."""
    if x is None:
        x = np.ones(np.shape(f), dtype=complex)
    if shape[0] == "band":
        return [x]
    _, p, low, high, low_passes, high_passes = shape
    lo, hi = split_response(fam, s_of(f, crossovers[p - 1]))
    lo = lo * x
    hi = hi * x
    for c in low_passes:
        lo = lo * allpass_response(fam, s_of(f, crossovers[c - 1]))
    for c in high_passes:
        hi = hi * allpass_response(fam, s_of(f, crossovers[c - 1]))
    return tree_response(low, fam, f, crossovers, lo) + tree_response(high, fam, f, crossovers, hi)


class Tree:
    """A tree as recurrences: step(x) gives the bands. g[p - 1] is crossover p's, a number or lanes."""

    def __init__(self, shape, fam, g, lanes, dtype):
        self.band = shape[0] == "band"
        if self.band:
            return
        _, p, low, high, low_passes, high_passes = shape
        self.split = Split(fam, g[p - 1], lanes, dtype)
        self.low_passes = [AllPass(fam, g[c - 1], lanes, dtype) for c in low_passes]
        self.high_passes = [AllPass(fam, g[c - 1], lanes, dtype) for c in high_passes]
        self.low = Tree(low, fam, g, lanes, dtype)
        self.high = Tree(high, fam, g, lanes, dtype)

    def step(self, x):
        if self.band:
            return [x]
        lo, hi = self.split.step(x)
        for a in self.low_passes:
            lo = a.step(lo)
        for a in self.high_passes:
            hi = a.step(hi)
        return self.low.step(lo) + self.high.step(hi)

    def sections(self):
        if self.band:
            return []
        own = self.split.sections() + [s for a in self.low_passes + self.high_passes for s in a.sections()]
        return own + self.low.sections() + self.high.sections()


# --- The same sections as digital filters, for long signals in double ---------------------------

def section_filter(sec, g, out):
    """(b, a) of one section's `out` ("low", "high" or "allpass") as a digital filter: the section's
    response in s with s = (1 - z^-1) / (g (1 + z^-1)), which is what the recurrences realise."""
    if sec[0] == "op":
        a = np.array([1.0 + g, g - 1.0])
        b = {"low": np.array([g, g]), "high": np.array([1.0, -1.0]), "allpass": np.array([g - 1.0, g + 1.0])}[out]
        return b, a
    k = 1.0 / sec[1]
    a = np.array([1.0 + k * g + g * g, 2.0 * g * g - 2.0, 1.0 - k * g + g * g])
    b = {"low": np.array([g * g, 2.0 * g * g, g * g]), "high": np.array([1.0, -2.0, 1.0]),
         "allpass": np.array([1.0 - k * g + g * g, 2.0 * g * g - 2.0, 1.0 + k * g + g * g])}[out]
    return b, a


def tree_filter(shape, fam, g, x):
    """The tree's bands for a whole signal x ([frames] or [frames, lanes]) by scipy.signal.lfilter
    in double: the same transfer functions as Tree, not the same roundings."""
    from scipy import signal

    def run(sections, out, v, gp):
        for sec in sections:
            v = signal.lfilter(*section_filter(sec, gp, out), v, axis=0)
        return v

    if shape[0] == "band":
        return [x]
    _, p, low, high, low_passes, high_passes = shape
    lo = run(fam["path"], "low", x, g[p - 1])
    hi = fam["sign"] * run(fam["path"], "high", x, g[p - 1])
    for cp in low_passes:
        lo = run(fam["allpass"], "allpass", lo, g[cp - 1])
    for cp in high_passes:
        hi = run(fam["allpass"], "allpass", hi, g[cp - 1])
    return tree_filter(low, fam, g, lo) + tree_filter(high, fam, g, hi)


def describe(shape, names=None, depth=0):
    """The tree in lines, a split a line."""
    if shape[0] == "band":
        return []
    _, p, low, high, low_passes, high_passes = shape

    def side(node):
        if node[0] == "band":
            return f"band {node[1]}"
        return f"bands {bands_of(node)[0]} to {bands_of(node)[-1]}"

    def passes(cs):
        return (" through the all-pass of x" + ", x".join(str(c) for c in cs)) if cs else ""

    lines = ["  " * depth + f"split at x{p}: low side{passes(low_passes)} -> {side(low)}; "
             f"high side{passes(high_passes)} -> {side(high)}"]
    return lines + describe(low, names, depth + 1) + describe(high, names, depth + 1)


def bands_of(shape):
    if shape[0] == "band":
        return [shape[1]]
    return bands_of(shape[2]) + bands_of(shape[3])


# --- Measuring a recurrence with tones ---------------------------------------------------------

def tones(step, nu, amp, settle, measure, outs, dtype, chunk=1024):
    """Each lane's gain at its own tone, by a least-squares fit of a sine and a cosine in double.

    step(x) takes a frame of lanes and returns `outs` arrays. nu is cycles per sample a lane, amp
    the tone's peak. The input is fitted as the outputs are, so a gain is a quotient of two fits.
    Returns (gain[outs, lanes] complex, residue[outs, lanes]): the residue is the RMS of what the
    fit leaves, against the tone's peak.
    """
    nu = np.asarray(nu, dtype=float)
    amp = np.broadcast_to(np.asarray(amp, dtype=float), nu.shape)
    lanes = nu.size
    ys = np.zeros((outs + 1, lanes))
    yc = np.zeros((outs + 1, lanes))
    yy = np.zeros((outs + 1, lanes))
    ss = np.zeros(lanes)
    cc = np.zeros(lanes)
    sc = np.zeros(lanes)
    total = settle + measure
    n = 0
    while n < total:
        m = min(chunk, total - n)
        idx = np.arange(n, n + m, dtype=float)[:, None]
        phase = 2.0 * PI * np.mod(nu[None, :] * idx, 1.0)
        s = np.sin(phase)
        c = np.cos(phase)
        x = (amp[None, :] * s).astype(dtype)
        buf = np.empty((outs + 1, m, lanes), dtype)
        buf[0] = x
        for i in range(m):
            got = step(x[i])
            for j in range(outs):
                buf[j + 1, i] = got[j]
        first = max(0, settle - n)
        if first < m:
            y = buf[:, first:, :].astype(float)
            ys += np.einsum("jil,il->jl", y, s[first:])
            yc += np.einsum("jil,il->jl", y, c[first:])
            yy += np.einsum("jil,jil->jl", y, y)
            ss += np.sum(s[first:] ** 2, axis=0)
            cc += np.sum(c[first:] ** 2, axis=0)
            sc += np.sum(s[first:] * c[first:], axis=0)
        n += m
    det = ss * cc - sc * sc
    a = (ys * cc - yc * sc) / det
    b = (yc * ss - ys * sc) / det
    left = np.maximum(yy - (a * ys + b * yc), 0.0)
    fit = a + 1j * b
    return fit[1:] / fit[0], np.sqrt(left[1:] / measure) / np.abs(fit[0])


# --- A recurrence as a matrix, for what white noise does in a filter that moves ----------------

def transition(obj, step, scenarios):
    """One frame of a linear recurrence as matrices, for each of `scenarios` at once.

    obj has states() and set_states() and was made with lanes of shape (scenarios, K + 1), K its
    count of states; step(x) is its frame with one output. Returns (A, B, C, D) with
    state' = A state + B x and y = C state + D x, each stacked by scenario: K lanes carry one
    state at 1 each and the last the input at 1.
    """
    k = len(obj.states())
    basis = []
    for i in range(k):
        e = np.zeros((scenarios, k + 1))
        e[:, i] = 1.0
        basis.append(e)
    obj.set_states(basis)
    x = np.zeros((scenarios, k + 1))
    x[:, k] = 1.0
    y = step(x)
    new = np.stack(obj.states(), axis=1)
    return new[:, :, :k], new[:, :, k], y[:, :k], y[:, k]


def covariance_step(p, a, b, cc, d):
    """A frame of unit white noise: the output's variance from the states' covariance p, and the next p."""
    variance = np.einsum("si,sij,sj->s", cc, p, cc) + d * d
    return variance, a @ p @ a.transpose(0, 2, 1) + b[:, :, None] * b[:, None, :]


def log_grid(lo, hi, n):
    """n frequencies from lo to hi, evenly in the logarithm."""
    return np.exp(np.linspace(math.log(lo), math.log(hi), n))


def table(rows, header, formats=None):
    """A plain table: columns padded, right-aligned but the first."""
    cells = [header] + [[(formats[i].format(v) if formats and formats[i] else str(v)) for i, v in enumerate(r)]
                        for r in rows]
    widths = [max(len(r[i]) for r in cells) for i in range(len(header))]
    lines = []
    for n, r in enumerate(cells):
        lines.append("  ".join(c.ljust(widths[i]) if i == 0 else c.rjust(widths[i]) for i, c in enumerate(r)).rstrip())
        if n == 0:
            lines.append("  ".join("-" * w for w in widths))
    return "\n".join(lines)
