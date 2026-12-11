#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""A model of the oscillator of docs/design/oscillator.md.

Throwaway evidence, as docs/sketches/config-state/ is: nothing in the library is built from it.
Each section prints the numbers the design document quotes; the document names the section.

    python3 docs/sketches/oscillator/model.py            # every section, under a minute
    python3 docs/sketches/oscillator/model.py alias      # one of: check alias twice shapes bound
                                                         #   fraction fm sync sinesync fixed float sine
    python3 docs/sketches/oscillator/model.py vectors OUT   # the cases host_check.cpp holds the C++ to
    python3 docs/sketches/oscillator/model.py chain PROGRAM # the lines of the chain at twice the rate, run:
                                                            #   PROGRAM is the built twice_chain

It needs numpy and nothing else. Revised by the maintainer's choices on the audit of 2026-12-10;
as_audited/ keeps it as it was audited.
"""

import math
import sys

import numpy as np

FS = 48000.0
N = 1 << 16                  # frames in a measured period: a tone on bin k has the increment k * 2^16
ONE = 1 << 32                # one cycle of the 32-bit phase
HALF = 1 << 31
BAND = 20000.0               # aliases are looked for below this


# --- Shapes: two straight segments over a cycle ---------------------------------------------

def rows(shape, width=0.5):
    """(w, a0, s0, a1, s1): the value is a0 + s0 p on [0, w) and a1 + s1 (p - w) on [w, 1), p in cycles."""
    if shape == "saw":
        return (1.0, -1.0, 2.0, 1.0, 2.0)            # one segment; the second is never reached
    if shape == "pulse":
        return (round(width * ONE) / ONE, 1.0, 0.0, -1.0, 0.0)   # the width a 32-bit phase holds
    if shape == "triangle":
        return (0.5, -1.0, 4.0, 1.0, -4.0)
    if shape == "blend":                              # (1 - width) of a triangle and width of a saw: two segments still
        a = width
        return (0.5, -1.0, 4.0 - 2.0 * a, 1.0 - a, -4.0 + 6.0 * a)
    raise ValueError(shape)


def wave(r, p):
    """The shape at phases p, in cycles."""
    w, a0, s0, a1, s1 = r
    return np.where(p < w, a0 + s0 * p, a1 + s1 * (p - w))


def edge_constants(r):
    """((h0, d0), (h1, d1)): the step and the change of slope a cycle, forwards through 0 and through w."""
    w, a0, s0, a1, s1 = r
    return (a0 - (a1 + s1 * (1.0 - w)), s0 - s1), (a1 - (a0 + s0 * w), s1 - s0)


def steady_edges(r, k, n=N, p0=0.0):
    """The edges of a shape at k cycles in n frames from phase p0: times in frames, steps, changes of slope a frame."""
    w = r[0]
    (h0, d0), (h1, d1) = edge_constants(r)
    f = k / n
    j = np.arange(0, k + 2)
    t0 = (j - p0) / f
    t0 = t0[(t0 >= 0) & (t0 < n)]
    times, steps, slopes = [t0], [np.full(len(t0), h0)], [np.full(len(t0), d0 * f)]
    if w < 1.0:
        t1 = (j - 1 + w - p0) / f
        t1 = t1[(t1 >= 0) & (t1 < n)]
        times.append(t1)
        steps.append(np.full(len(t1), h1))
        slopes.append(np.full(len(t1), d1 * f))
    return np.concatenate(times), np.concatenate(steps), np.concatenate(slopes)


def steady_naive(r, k, n=N, p0=0.0):
    """The shape sampled, its phase exact in integers."""
    u = (np.arange(n, dtype=np.int64) * (k * (ONE // n)) + int(round(p0 * ONE))) % ONE
    return wave(r, u / ONE)


# --- Kernels: a band-limited step's and a band-limited ramp's residual ----------------------

class Poly2:
    """The step and the ramp smoothed by a triangle two frames wide: polynomials on two samples."""
    name, lo, hi, delay, table = "two-point polynomial", 0, 1, 0, 0

    @staticmethod
    def blep(tau):
        a = np.abs(tau)
        res = (1.0 - a) ** 2 / 2.0
        return np.where(a >= 1.0, 0.0, np.where(tau < 0.0, res, -res))

    @staticmethod
    def blamp(tau):
        a = np.abs(tau)
        return np.where(a >= 1.0, 0.0, (1.0 - a) ** 3 / 6.0)


class Poly4:
    """The step and the ramp smoothed by the cubic B-spline: polynomials on four samples."""
    name, lo, hi, delay, table = "four-point B-spline", -1, 2, 1, 0

    @staticmethod
    def blep(tau):
        a = np.abs(tau)
        inner = 0.5 + 2.0 * a / 3.0 - a ** 3 / 3.0 + a ** 4 / 8.0        # s(|tau|), |tau| <= 1
        outer = 1.0 - (2.0 - a) ** 4 / 24.0                               # s(|tau|), 1 <= |tau| <= 2
        s_pos = np.where(a <= 1.0, inner, outer)
        s = np.where(tau >= 0.0, s_pos, 1.0 - s_pos)
        return np.where(a >= 2.0, 0.0, s - (tau >= 0.0))

    @staticmethod
    def blamp(tau):
        a = np.abs(tau)
        inner = 7.0 / 30.0 + a / 2.0 + a * a / 3.0 - a ** 4 / 12.0 + a ** 5 / 40.0   # R(|tau|), |tau| <= 1
        outer = a + (2.0 - a) ** 5 / 120.0
        r_pos = np.where(a <= 1.0, inner, outer)
        return np.where(a >= 2.0, 0.0, r_pos - a)                         # R(tau) - max(tau, 0) is even


class Table:
    """A kernel held as tables of its smoothed step and ramp, `omega` entries a frame, read with linear
    interpolation; the residual is the table's value less the plain step or ramp."""

    def __init__(self, name, step, ramp, start, omega, lo, hi, delay):
        self.name, self.lo, self.hi, self.delay = name, lo, hi, delay
        self._step, self._ramp, self._start, self._omega = step, ramp, start, omega
        self.table = len(step)

    def _read(self, values, tau, plain):
        tau = np.asarray(tau, dtype=np.float64)
        x = (tau - self._start) * self._omega
        i = np.floor(x).astype(np.int64)
        inside = (i >= 0) & (i < len(values) - 1)
        i = np.clip(i, 0, len(values) - 2)
        frac = x - i
        return np.where(inside, values[i] * (1.0 - frac) + values[i + 1] * frac - plain(tau), 0.0)

    def blep(self, tau):
        return self._read(self._step, tau, lambda t: (t >= 0.0).astype(np.float64))

    def blamp(self, tau):
        if self._ramp is None:
            return np.zeros_like(np.asarray(tau, dtype=np.float64))
        return self._read(self._ramp, tau, lambda t: np.maximum(t, 0.0))


def kaiser(x, beta):
    """Kaiser's window on |x| <= 1."""
    return np.i0(beta * np.sqrt(np.clip(1.0 - x * x, 0.0, 1.0))) / np.i0(beta)


def sinc_kernel(crossings, beta, omega, fine=64):
    """A windowed sinc of `crossings` zero crossings a side, its step's and its ramp's residual as tables."""
    grid = omega * fine
    x = np.arange(-crossings * grid, crossings * grid + 1) / grid
    k = np.sinc(x) * kaiser(x / crossings, beta)
    k /= np.sum((k[1:] + k[:-1]) / 2.0) / grid
    step = np.concatenate(([0.0], np.cumsum((k[1:] + k[:-1]) / 2.0) / grid))
    ramp = np.concatenate(([0.0], np.cumsum((step[1:] + step[:-1]) / 2.0) / grid))
    name = "windowed sinc, %d crossings, %d a frame" % (crossings, omega)
    return Table(name, step[::fine], ramp[::fine], -float(crossings), omega, -crossings + 1, crossings, crossings - 1)


def minimum_phase_kernel(crossings, omega):
    """Brandt's minimum-phase step: a Blackman-windowed sinc made minimum phase by its cepstrum, then summed."""
    length = 2 * crossings * omega + 1
    x = (np.arange(length) - crossings * omega) / omega
    h = np.sinc(x) * np.blackman(length)
    size = 1 << 20
    spectrum = np.fft.fft(h, size)
    cepstrum = np.fft.ifft(np.log(np.maximum(np.abs(spectrum), 1e-300))).real
    fold = np.zeros(size)
    fold[0] = cepstrum[0]
    fold[1:size // 2] = 2.0 * cepstrum[1:size // 2]
    fold[size // 2] = cepstrum[size // 2]
    h_min = np.fft.ifft(np.exp(np.fft.fft(fold))).real[:length]
    step = np.cumsum(h_min)
    step /= step[-1]
    name = "minimum-phase step, %d crossings, %d a frame" % (crossings, omega)
    kernel = Table(name, step, None, 0.0, omega, 0, 2 * crossings, 0)
    kernel.mean_delay = float(np.sum(1.0 - step) / omega)
    return kernel


_REFERENCE = []


def reference():
    """The kernel the others are measured against where a line cannot be told from an alias: 32 crossings."""
    if not _REFERENCE:
        _REFERENCE.append(sinc_kernel(32, 12.0, 2048, fine=8))
    return _REFERENCE[0]


def render(naive, times, steps, slopes, kernel):
    """naive, with each edge's step and change of slope band-limited by the kernel; periodic in len(naive)."""
    y = np.array(naive, dtype=np.float64)
    n = len(y)
    base = np.floor(times).astype(np.int64)
    for k in range(kernel.lo, kernel.hi + 1):
        index = base + k
        tau = index - times
        np.add.at(y, index % n, steps * kernel.blep(tau) + slopes * kernel.blamp(tau))
    return y


def render_steady(r, k, kernel, n=N, p0=0.0):
    return render(steady_naive(r, k, n, p0), *steady_edges(r, k, n, p0), kernel)


# --- Measures ------------------------------------------------------------------------------

def db(x):
    return 20.0 * math.log10(max(float(x), 1e-300))


def lines(y, k, fs=FS, band=BAND):
    """Of a signal periodic in len(y) with its lines on multiples of bin k: the largest line that is not one
    of them below `band`, and the largest below bin k, each against the largest line, and the power of all
    such lines against the power of the lines, in dB."""
    n = len(y)
    mag = np.abs(np.fft.rfft(y)) * 2.0 / n
    limit = min(int(band / fs * n), n // 2 - 1)
    index = np.arange(1, limit + 1)
    own = index % k == 0
    top = mag[index[own]].max()
    alias = mag[index[~own]]
    below = mag[1:k].max() if k > 1 else 0.0
    power = np.sum(alias ** 2) / np.sum(mag[index[own]] ** 2)
    return db(alias.max() / top), db(below / top), 10.0 * math.log10(max(power, 1e-300))


def harmonic(y, k, m):
    """The level of the m-th harmonic of bin k."""
    return float(np.abs(np.fft.rfft(y))[m * k] * 2.0 / len(y))


TONES = (151, 601, 2403, 4807, 9613)       # bins of N at 48 kHz: 110.6, 440.2, 1760.0, 3520.8, 7040.8 Hz


def hz(k, fs=FS, n=N):
    return k * fs / n


# --- The kernel as the design words it, a frame at a time -------------------------------------

def wrap32(x):
    """A 32-bit difference as a signed word."""
    x &= ONE - 1
    return x - ONE if x >= HALF else x


def kernel_run(r, incs, u0=0, source=None, bits=None, kink=False, real=np.float64, record=None, toward_zero=True,
               hold=True, on_the_frame=False):
    """The two-point kernel: a 32-bit phase, each edge of a frame corrected on the two samples either side.

    incs: each frame's increment, a signed 32-bit word. source: the sync source's phase at the end of each frame,
    signed words, or None. bits: each fraction floored to that many bits. kink: the change of slope where the
    increment changes is corrected too. real: the type the arithmetic past the phase is done in. record: a
    dict that receives the naive samples and every edge, for the reference to be rendered from. toward_zero:
    how the part of an increment after a restart is rounded; False is the floor, which bound shows is wrong.
    hold: an edge's fraction is held to 1, the frame's start (the audit's finding 1); False is the kernel as
    it was audited, which bound shows is wrong too. on_the_frame: a restart is taken at its frame's end
    and is not corrected, the oscillator's own edges still being the kernel's (sync's second column).
    """
    w, a0, s0, a1, s1 = (real(v) for v in r)
    big_w = int(round(float(r[0]) * ONE))
    (h0, d0), (h1, d1) = ((real(a), real(b)) for a, b in edge_constants(r))
    scale = real(1.0 / ONE)
    half, sixth, one = real(0.5), real(1.0 / 6.0), real(1.0)

    def value(u):
        return a0 + s0 * (real(u) * scale) if u < big_w else a1 + s1 * (real(u - big_w) * scale)

    def slope(u):
        return s0 if u < big_w else s1

    def fraction(num, den):
        d = real(num) / real(den)
        if bits is not None:
            d = real(math.floor(float(d) * (1 << bits)) / (1 << bits))
        return d

    def held(d):
        return one if hold and d > one else d

    count = len(incs)
    out = np.zeros(count, dtype=real)
    naive = np.zeros(count)
    events = []
    u, carry, m_prev, inc_prev = int(u0), real(0.0), 0, int(incs[0])
    for n in range(count):
        inc = int(incs[n])
        y = value(u) + carry
        naive[n] = float(value(u))
        carry = real(0.0)
        f = real(abs(inc)) * scale
        if inc != inc_prev:
            turn = slope(u) * (real(inc - inc_prev) * scale)
            events.append((float(n), 0.0, float(turn)))
            if kink:
                y += turn * sixth
        inc_prev = inc

        dm = None
        if source is not None:
            m = int(source[n])
            step_m = wrap32(m - m_prev)
            if m_prev < 0 <= m and step_m > 0:
                dm = real(0.0) if on_the_frame else fraction(m, step_m)
            m_prev = m

        moves = ((inc, real(0.0), False),)
        if dm is not None:
            if toward_zero:                                        # no edge of the rest falls before the restart
                second = int(math.floor(float(dm) * abs(inc)))
                second = second if inc >= 0 else -second
            else:
                second = int(math.floor(float(dm) * inc))
            moves = ((inc - second, dm, True), (second, real(0.0), False))
        for delta, d_end, then_reset in moves:
            found = []
            if delta > 0:
                end = u + delta
                for pos, h, turn in ((big_w, h1, d1), (ONE, h0, d0), (ONE + big_w, h1, d1)):
                    if big_w < ONE and u < pos <= end or pos == ONE and u < pos <= end:
                        found.append((held(d_end + fraction(end - pos, abs(inc))), h, turn * f))
            elif delta < 0:
                end = u + delta
                for pos, h, turn in ((big_w, h1, d1), (0, h0, d0), (big_w - ONE, h1, d1)):
                    if (big_w < ONE or pos == 0) and end < pos <= u:
                        found.append((held(d_end + fraction(pos - end, abs(inc))), -h, turn * f))
            u = (u + delta) % ONE
            if then_reset:
                signed_f = real(inc) * scale
                if not on_the_frame:
                    found.append((d_end, value(0) - value(u), (slope(0) - slope(u)) * signed_f))
                u = 0
            for d, h, turn in found:
                rest = one - d
                y += h * d * d * half + turn * d * d * d * sixth
                carry += -h * rest * rest * half + turn * rest * rest * rest * sixth
                events.append((float(n + 1) - float(d), float(h), float(turn)))
        out[n] = y
    if record is not None:
        record["naive"] = naive
        record["events"] = np.array(events).reshape(-1, 3)
    return out


def period_of(run):
    """A run over two periods of N frames: the second, with its naive samples and its edges."""
    record = {}
    y = run(record)
    events = record["events"]
    events = events[(events[:, 0] >= N) & (events[:, 0] < 2 * N)]
    return (np.asarray(y[N:], dtype=np.float64), record["naive"][N:],
            events[:, 0] - N, events[:, 1], events[:, 2])


def against_reference(y, naive, times, steps, slopes, kernel_response=None, band=BAND):
    """The power of what is not the reference's signal, below `band`, against the reference's, in dB; the
    reference is the same edges through the 32-crossing kernel, weighted by the two-point kernel's response."""
    ref = render(naive, times, steps, slopes, reference())
    n = len(y)
    limit = int(band / FS * n)
    bins = np.arange(n // 2 + 1)
    weight = np.sinc(bins / n) ** 2 if kernel_response is None else kernel_response(bins / n)
    target = np.fft.rfft(ref) * weight
    error = np.fft.rfft(y) - target
    return 10.0 * math.log10(np.sum(np.abs(error[1:limit]) ** 2) / np.sum(np.abs(target[1:limit]) ** 2))


# --- Sections ------------------------------------------------------------------------------

def check():
    """The frame-at-a-time kernel against the renderer, and the residuals against their definitions."""
    print("check: the kernel a frame at a time against the same edges rendered, steady, the largest difference")
    for shape, width in (("saw", 0.5), ("pulse", 0.5), ("pulse", 0.1), ("triangle", 0.5), ("blend", 0.5)):
        r = rows(shape, width)
        worst, peak = 0.0, 0.0
        for k in (151, 2403, 9613):
            incs = np.full(2 * N, k * (ONE // N), dtype=np.int64)
            y = kernel_run(r, incs)[N:]
            worst = max(worst, float(np.max(np.abs(y - render_steady(r, k, Poly2)))))
            peak = max(peak, float(np.max(np.abs(y))))
        print("  %-9s width %.2f  %.2e  largest sample %.4f" % (shape, width, worst, peak))
    print("  (blend: half a triangle and half a saw, which is two straight segments, a step and a turn at one edge)")
    tau = np.linspace(-2.0, 2.0, 400001)
    for kernel in (Poly2, Poly4):
        step = kernel.blep(tau) + (tau >= 0.0)
        ramp = kernel.blamp(tau) + np.maximum(tau, 0.0)
        monotone = float(np.min(np.diff(step)))
        integral = np.concatenate(([0.0], np.cumsum((step[1:] + step[:-1]) / 2.0) * (tau[1] - tau[0])))
        print("  %-22s step from %.3g to %.3g, its least rise %.1e; ramp against the step's integral %.1e"
              % (kernel.name, step[0], step[-1], monotone, float(np.max(np.abs(integral - ramp)))))


def kernels():
    return (Poly2, Poly4, sinc_kernel(4, 7.0, 64), sinc_kernel(8, 9.0, 64), sinc_kernel(16, 10.0, 64),
            minimum_phase_kernel(8, 64), minimum_phase_kernel(16, 64))


def alias():
    """A saw by each way of band-limiting its step."""
    r = rows("saw")
    print("alias: a saw at 48 kHz; the largest line that is not a harmonic, below 20 kHz, against the fundamental, dB")
    print("  %-44s %7s %6s  " % ("kernel", "delay", "table") + " ".join("%8.0f" % hz(k) for k in TONES))
    naive_row = [lines(steady_naive(r, k), k)[0] for k in TONES]
    print("  %-44s %7s %6s  " % ("none: the shape sampled", "0", "0") + " ".join("%8.1f" % v for v in naive_row))
    made = kernels()
    for kernel in made:
        row = [lines(render_steady(r, k, kernel), k)[0] for k in TONES]
        print("  %-44s %7d %6d  " % (kernel.name, kernel.delay, kernel.table) + " ".join("%8.1f" % v for v in row))
    print("  the same, the largest such line below the fundamental")
    for kernel in made:
        row = [lines(render_steady(r, k, kernel), k)[1] for k in TONES]
        print("  %-44s %14s  " % (kernel.name, "") + " ".join("%8.1f" % v for v in row))
    print("  the same, the power of all such lines below 20 kHz against the harmonics'")
    for kernel in made:
        row = [lines(render_steady(r, k, kernel), k)[2] for k in TONES]
        print("  %-44s %14s  " % (kernel.name, "") + " ".join("%8.1f" % v for v in row))
    print("  a harmonic's level against the ideal saw's 2 / (pi m), dB, at 440 Hz: the harmonic nearest")
    k = 601
    print("  %-44s %8s %8s %8s %8s" % ("", "5 kHz", "10 kHz", "16 kHz", "20 kHz"))
    for kernel in made:
        row = []
        for f in (5000.0, 10000.0, 16000.0, 20000.0):
            m = int(f / hz(k))
            row.append(db(harmonic(render_steady(r, k, kernel), k, m) / (2.0 / (math.pi * m))))
        print("  %-44s " % kernel.name + " ".join("%8.2f" % v for v in row))
    for kernel in made:
        if hasattr(kernel, "mean_delay"):
            print("  %s: its mean delay %.3f frames, so a saw's mean is 2 f times that above zero"
                  % (kernel.name, kernel.mean_delay))
    print("  the droop by the formula, at exactly those frequencies (a Limit is the formula's value at a stated frequency):")
    for label, power, fs in (("two-point, sinc^2, at 48 kHz", 2, FS), ("four-point, sinc^4, at 48 kHz", 4, FS),
                             ("two-point, sinc^2, at 96 kHz", 2, 2 * FS)):
        print("  %-44s " % label + " ".join("%8.2f" % (power * db(np.sinc(f / fs)))
                                             for f in (5000.0, 10000.0, 16000.0, 20000.0)))


def twice():
    """The two-point kernel at twice the rate, what a decimator by 2 would then pass."""
    r = rows("saw")
    print("twice: a saw by the two-point kernel at 96 kHz; lines below 20 kHz that are not harmonics, as alias prints")
    print("  %-30s " % "" + " ".join("%8.0f" % hz(k) for k in TONES))
    for label, n, fs, kernel in (("48 kHz, two-point", N, FS, Poly2), ("96 kHz, two-point", 2 * N, 2 * FS, Poly2),
                                 ("48 kHz, four-point", N, FS, Poly4), ("96 kHz, four-point", 2 * N, 2 * FS, Poly4)):
        rows_out = [lines(render_steady(r, k, kernel, n=n), k, fs=fs) for k in TONES]
        print("  %-30s " % (label + ", largest") + " ".join("%8.1f" % v[0] for v in rows_out))
        print("  %-30s " % (label + ", power") + " ".join("%8.1f" % v[2] for v in rows_out))
    k = 601
    for label, n, kernel in (("48 kHz", N, Poly2), ("96 kHz", 2 * N, Poly2)):
        row = []
        for f in (5000.0, 10000.0, 16000.0, 20000.0):
            m = int(f / hz(k))
            row.append(db(harmonic(render_steady(r, k, kernel, n=n), k, m) / (2.0 / (math.pi * m))))
        print("  two-point at %s, a harmonic against the ideal near 5, 10, 16 and 20 kHz: " % label
              + " ".join("%.2f" % v for v in row))
    worst = -math.inf
    for k in TONES:
        y = render_steady(r, k, Poly2, n=2 * N)
        mag = np.abs(np.fft.rfft(y)) * 2.0 / len(y)
        lo, hi = int(28000.0 / (2 * FS) * 2 * N), int(48000.0 / (2 * FS) * 2 * N)
        worst = max(worst, db(mag[lo:hi].max() / mag[k]))
    print("  the largest line from 28 to 48 kHz, which a decimator's stopband must hold, against the fundamental: %.1f dB"
          % worst)


def shapes():
    """A pulse and a triangle by the two-point and the four-point kernels."""
    print("shapes: lines below 20 kHz that are not harmonics, the largest against the largest harmonic, and their power")
    print("  %-34s " % "" + " ".join("%8.0f" % hz(k) for k in TONES))
    for shape, width in (("pulse", 0.5), ("pulse", 0.25), ("pulse", 0.05), ("triangle", 0.5)):
        r = rows(shape, width)
        cases = [("sampled", None), ("two-point", Poly2), ("four-point", Poly4)]
        for label, kernel in cases:
            got = [lines(steady_naive(r, k) if kernel is None else render_steady(r, k, kernel), k) for k in TONES]
            print("  %-34s " % ("%s %.2f, %s, largest" % (shape, width, label)) + " ".join("%8.1f" % v[0] for v in got))
            print("  %-34s " % ("%s %.2f, %s, power" % (shape, width, label)) + " ".join("%8.1f" % v[2] for v in got))
    r = rows("triangle")
    k = 601
    row = []
    for f in (5000.0, 10000.0, 16000.0):
        m = int(f / hz(k)) | 1
        row.append(db(harmonic(render_steady(r, k, Poly2), k, m) / (8.0 / (math.pi * m) ** 2)))
    print("  a triangle's odd harmonic against the ideal 8 / (pi m)^2 near 5, 10 and 16 kHz, two-point: "
          + " ".join("%.2f" % v for v in row))


def bound():
    """The largest sample of each shape by each kernel, over frequencies and starting phases, and under FM."""
    print("bound: the largest magnitude of a sample, unit amplitude, over 400 frequencies to 0.45 of the rate")
    rng = np.random.default_rng(1)
    made = (Poly2, Poly4, sinc_kernel(8, 9.0, 64), minimum_phase_kernel(8, 64))
    for shape, width in (("saw", 0.5), ("pulse", 0.5), ("pulse", 0.05), ("triangle", 0.5)):
        r = rows(shape, width)
        row = []
        for kernel in made:
            if shape == "triangle" and hasattr(kernel, "mean_delay"):
                row.append(None)                       # Brandt's table is a step's: it has no ramp
                continue
            worst = 0.0
            for _ in range(400):
                k = int(rng.integers(1, int(0.45 * 4096)))
                y = render_steady(r, k, kernel, n=4096, p0=float(rng.random()))
                if hasattr(kernel, "mean_delay"):
                    y = y - np.mean(y) + np.mean(steady_naive(r, k, 4096))
                worst = max(worst, float(np.max(np.abs(y))))
            row.append(worst)
        print("  %-9s width %.2f  " % (shape, width)
              + "  ".join("%s %s" % (m.name.split(",")[0], "none" if v is None else "%.4f" % v)
                          for m, v in zip(made, row)))
    longer = minimum_phase_kernel(16, 64)              # its own draws, so the rows above keep theirs
    rng = np.random.default_rng(2)
    row = []
    for shape, width in (("saw", 0.5), ("pulse", 0.5), ("pulse", 0.05)):
        r = rows(shape, width)
        worst = 0.0
        for _ in range(400):
            k = int(rng.integers(1, int(0.45 * 4096)))
            y = render_steady(r, k, longer, n=4096, p0=float(rng.random()))
            y = y - np.mean(y) + np.mean(steady_naive(r, k, 4096))
            worst = max(worst, float(np.max(np.abs(y))))
        row.append("%s %.2f: %.4f" % (shape, width, worst))
    print("  the minimum-phase step of 16 crossings, its mean put right:  " + "  ".join(row))
    print("  under a moving increment and a sync source, the two-point kernel with the kinks corrected: the largest sample")
    for toward_zero in (True, False):
        worst = 0.0
        for shape, kc, km, dev, source in (("saw", 601, 151, 1803, None), ("pulse", 601, 151, 1803, None),
                                           ("triangle", 2403, 601, 4806, None), ("saw", 1424, 151, 600, 601),
                                           ("triangle", 1424, 151, 600, 601), ("pulse", 9613, 4807, 23000, 2403)):
            incs = fm_increments(kc, km, dev)
            y = kernel_run(rows(shape, 0.5 if shape != "pulse" else 0.1), incs, kink=True, toward_zero=toward_zero,
                           source=None if source is None else source_phase(source))
            worst = max(worst, float(np.max(np.abs(y))))
        print("  six runs, five with deviations of 0.44 to 3.5 kHz and one of 16.8 kHz, three with a sync source, the rest of a"
              " restarted frame's increment rounded %s: 1 %+.1e" % ("toward zero" if toward_zero else "down", worst - 1.0))
    print("  a restarted frame that begins on an edge (the audit's finding 2): the oscillator reaches an edge exactly as a")
    print("  frame begins, running backwards, and is restarted in that frame; 300 designs a cell, a saw, a pulse and a")
    print("  triangle, on either edge; the largest sample with an edge's fraction held to 1, and not held as the kernel")
    print("  was audited; 'turning' reaches the edge forwards under a frequency control and turns back there")
    print("  %-24s %-34s %-34s" % ("words", "a sync source: held, not held", "turning there too: held, not held"))
    rng = np.random.default_rng(5)
    for low, high in ((1, 1), (2, 16), (17, 1000), (1001, 1 << 20), ((1 << 20) + 1, HALF - 1)):
        worst = {(turning, hold): 0.0 for turning in (False, True) for hold in (True, False)}
        for trial in range(300):
            words = int(round(low * math.exp(math.log(high / low) * float(rng.random()))))
            shape = ("saw", "pulse", "triangle")[trial % 3]
            width = 0.5 if shape != "pulse" else int((0.02 + 0.96 * float(rng.random())) * ONE) / ONE
            r = rows(shape, width)
            edge = 0 if shape == "saw" or (trial // 3) % 2 == 0 else int(round(width * ONE))
            ahead = 1 + int(rng.integers(0, 3))
            dm, reach = float(rng.random()), 0.05 + 0.9 * float(rng.random())
            source = np.array([-int((1.0 - 0.999 * dm) * reach * HALF)] * ahead + [int(0.999 * dm * reach * HALF)]
                              + [HALF - 256] * 2, dtype=np.int64)
            for turning in (False, True):
                first = words if turning else -words
                incs = np.array([first] * ahead + [-words] * 3, dtype=np.int64)
                for hold in (True, False):
                    y = kernel_run(r, incs, u0=(edge - first * ahead) % ONE, source=source, kink=True, hold=hold)
                    worst[(turning, hold)] = max(worst[(turning, hold)], float(np.max(np.abs(y))))
        print("  %-24s %-34s %-34s" % ("%d to %d" % (low, high) if high != low else str(low),
                                      "%.6f  %.6f" % (worst[(False, True)], worst[(False, False)]),
                                      "%.6f  %.6f" % (worst[(True, True)], worst[(True, False)])))


def fraction():
    """How many bits of an edge's fraction the two-point kernel needs."""
    print("fraction: a saw by the frame-at-a-time kernel, each edge's fraction floored to b bits: the largest line")
    print("  that is not a harmonic below 20 kHz, the largest below the fundamental, and their power below 20 kHz")
    r = rows("saw")
    print("  %-6s " % "bits" + " ".join("%26.0f" % hz(k) for k in (151, 2403, 9613)))
    for bits in (6, 8, 10, 12, 14, 16, 20, 24, None):
        row = []
        for k in (151, 2403, 9613):
            y = kernel_run(r, np.full(2 * N, k * (ONE // N), dtype=np.int64), bits=bits)[N:]
            row.append("%8.1f %8.1f %8.1f" % lines(y, k))
        print("  %-6s " % ("exact" if bits is None else bits) + " ".join(row))


def fm_increments(k_carrier, k_mod, deviation, turn=0.0):
    """A carrier on bin k_carrier, its frequency moved by a sine on bin k_mod (odd) to +-deviation bins; turn: the
    sine's phase in cycles, a quarter for a cosine."""
    n = np.arange(2 * N)
    incs = k_carrier * (ONE // N) + np.rint(deviation * (ONE // N) * np.sin(2.0 * math.pi * (k_mod * n / N + turn)))
    return incs.astype(np.int64)


def fm():
    """Frequency modulation, through zero too, against the same edges through the reference kernel."""
    print("fm: a shape whose increment a sine moves every frame; what is not the reference's signal below 20 kHz,")
    print("    its power against the signal's, dB; the last column corrects the change of slope where the increment changes")
    print("  %-9s %9s %9s %10s %9s %9s %9s %9s" % ("shape", "carrier", "sine", "deviation", "edges", "largest", "plain", "kinks"))
    cases = (("saw", 601, 7, 60), ("saw", 601, 151, 300), ("saw", 601, 601, 601), ("saw", 601, 151, 1803),
             ("saw", 2403, 601, 4806), ("pulse", 601, 151, 300), ("pulse", 601, 151, 1803),
             ("triangle", 601, 151, 300), ("triangle", 601, 151, 1803), ("triangle", 2403, 601, 4806))
    for shape, kc, km, dev in cases:
        r = rows(shape)
        incs = fm_increments(kc, km, dev)
        plain = period_of(lambda rec: kernel_run(r, incs, record=rec))
        kinks = period_of(lambda rec: kernel_run(r, incs, kink=True, record=rec))
        print("  %-9s %9.1f %9.1f %10.1f %9d %9.4f %9.1f %9.1f"
              % (shape, hz(kc), hz(km), hz(dev), int(np.sum(plain[3] != 0.0) + np.sum((plain[3] == 0) & (plain[2] % 1 != 0))),
                 float(np.max(np.abs(plain[0]))), against_reference(*plain), against_reference(*kinks)))
    r = rows("saw")
    steady = period_of(lambda rec: kernel_run(r, np.full(2 * N, 601 * (ONE // N), dtype=np.int64), record=rec))
    print("  a steady saw at 440 Hz by the same measure: %.1f dB (alias prints its lines' power)" % against_reference(*steady))
    print("  a row depends on the phase of the sine that moves the increment (the audit's note 32): the saw at 440 Hz")
    print("  moved 440 Hz either way at 440 Hz, the third row, the sine turned by eighths of a cycle, kinks corrected:")
    row = []
    for eighth in range(8):
        incs = fm_increments(601, 601, 601, turn=eighth / 8.0)
        row.append(against_reference(*period_of(lambda rec: kernel_run(r, incs, kink=True, record=rec))))
    print("  " + " ".join("%7.1f" % v for v in row))


def source_phase(k_source):
    """A sync source's phase at the end of each frame, signed words, over two periods."""
    n = np.arange(1, 2 * N + 1, dtype=np.int64)
    u = (n * (k_source * (ONE // N))) % ONE
    return np.where(u >= HALF, u - ONE, u)


def sync():
    """Hard sync: the synced oscillator restarts where the sync source's phase passes zero upwards."""
    print("sync: a synced oscillator restarted by a sync source on a bin; lines below 20 kHz that are not the sync source's harmonics,")
    print("      the largest against the largest harmonic, and their power; 'sampled' is the shape sampled with no kernel and")
    print("      restarted on the frame; 'on the frame' has the oscillator's own edges by the kernel and its restart on the frame")
    print("  %-9s %9s %9s %10s %10s %13s %10s %10s %10s" % ("shape", "source", "synced", "sampled", "", "on the frame", "", "kernel", ""))
    cases = (("saw", 601, 1.5), ("saw", 601, 2.37), ("saw", 601, 7.13), ("saw", 2403, 2.37),
             ("pulse", 601, 2.37), ("triangle", 601, 2.37), ("triangle", 2403, 3.3))
    for shape, km, ratio in cases:
        r = rows(shape)
        inc = int(round(km * ratio * (ONE // N)))
        incs = np.full(2 * N, inc, dtype=np.int64)
        source = source_phase(km)
        y = kernel_run(r, incs, source=source)[N:]
        u, coarse = 0, np.zeros(2 * N)
        m_prev = 0
        for n in range(2 * N):
            coarse[n] = float(wave(r, np.array(u / ONE)))
            m = int(source[n])
            u = 0 if (m_prev < 0 <= m) else (u + inc) % ONE
            m_prev = m
        a, b = lines(coarse[N:], km), lines(y, km)
        c = lines(kernel_run(r, incs, source=source, on_the_frame=True)[N:], km)
        print("  %-9s %9.1f %9.1f %10.1f %10.1f %13.1f %10.1f %10.1f %10.1f"
              % (shape, hz(km), hz(km) * ratio, a[0], a[2], c[0], c[2], b[0], b[2]))
    print("  the fraction of the sync source's frame floored to b bits, each shape at 2.37 times a sync source at 440 Hz")
    inc = int(round(601 * 2.37 * (ONE // N)))
    incs = np.full(2 * N, inc, dtype=np.int64)
    print("  %-6s %18s %18s %18s" % ("bits", "saw", "pulse", "triangle"))
    for bits in (6, 8, 10, 12, 16, None):
        row = []
        for shape in ("saw", "pulse", "triangle"):
            got = lines(kernel_run(rows(shape), incs, source=source_phase(601), bits=bits)[N:], 601)
            row.append("%8.1f %8.1f" % (got[0], got[2]))
        print("  %-6s " % ("exact" if bits is None else bits) + "  ".join(row))
    r = rows("saw")
    print("  with the synced oscillator's own increment moved by a sine too (saw, 440 Hz sync source, the synced oscillator near 1043 Hz, 151-bin sine):")
    incs = fm_increments(int(round(601 * 2.37)), 151, 600)
    got = period_of(lambda rec: kernel_run(r, incs, source=source_phase(601), record=rec))
    print("  against the reference, below 20 kHz: %.1f dB; largest sample %.4f"
          % (against_reference(*got), float(np.max(np.abs(got[0])))))


def sine_run(incs, source, start=0, correct="both"):
    """A sine restarted by a sync source. Its restart is a step and a change of slope, each put on the two samples
    either side by the two-point kernel; what is left is a jump in curvature. correct: "frame" restarts on the
    frame; "none" restarts where the sync source wrapped and corrects nothing; "step"; or "both"."""
    two_pi = 2.0 * math.pi

    def value(u):
        return math.sin(two_pi * u / ONE)

    def slope(u):                                                  # a cycle
        return two_pi * math.cos(two_pi * u / ONE)

    count = len(incs)
    out = np.zeros(count)
    u, carry, m_prev = int(start), 0.0, 0
    for n in range(count):
        inc = int(incs[n])
        y = value(u) + carry
        carry = 0.0
        m = int(source[n])
        if m_prev < 0 <= m and wrap32(m - m_prev) > 0:
            if correct == "frame":
                u = int(start)
            else:
                d = m / wrap32(m - m_prev)
                second = int(math.floor(d * abs(inc)))
                second = second if inc >= 0 else -second
                before = (u + inc - second) % ONE
                if correct != "none":
                    h = value(start) - value(before)
                    turn = (slope(start) - slope(before)) * (inc / ONE) if correct == "both" else 0.0
                    rest = 1.0 - d
                    y += h * d * d / 2.0 + turn * d ** 3 / 6.0
                    carry += -h * rest * rest / 2.0 + turn * rest ** 3 / 6.0
                u = (int(start) + second) % ONE
        else:
            u = (u + inc) % ONE
        m_prev = m
        out[n] = y
    return out


def sinesync():
    """A sine as a shape: restarted by a sync source, its step and its slope corrected by the same kernel."""
    print("sinesync: a sine restarted by a sync source on a bin; lines below 20 kHz that are not the sync source's harmonics,")
    print("          the largest against the largest harmonic, and their power: restarted on the frame; where the")
    print("          sync source wrapped, uncorrected; with the step corrected; with the step and the slope")
    print("  %9s %9s %8s  %15s  %15s  %15s  %15s" % ("source", "synced", "start", "on the frame", "uncorrected", "step", "step and slope"))
    worst = 0.0
    for km, ratio, start in ((601, 1.5, 0.0), (601, 2.37, 0.0), (601, 7.13, 0.0), (2403, 2.37, 0.0),
                             (601, 2.37, 0.25), (2403, 3.3, 0.25)):
        inc = int(round(km * ratio * (ONE // N)))
        incs = np.full(2 * N, inc, dtype=np.int64)
        source = source_phase(km)
        row = []
        for correct in ("frame", "none", "step", "both"):
            y = sine_run(incs, source, start=int(start * ONE), correct=correct)[N:]
            got = lines(y, km)
            row.append("%7.1f %7.1f" % (got[0], got[2]))
            if correct == "both":
                worst = max(worst, float(np.max(np.abs(y))))
        print("  %9.1f %9.1f %8.2f  " % (hz(km), hz(km) * ratio, start) + "  ".join(row))
    print("  the largest sample with the step and the slope corrected, these six: %.6f" % worst)
    rng = np.random.default_rng(3)
    worst = 0.0
    for _ in range(40):
        km = int(rng.integers(50, 3000))
        inc = int(round(km * float(rng.uniform(1.01, 9.0)) * (ONE // N)))
        y = sine_run(np.full(N, inc, dtype=np.int64), source_phase(km)[:N], start=int(float(rng.random()) * ONE))
        worst = max(worst, float(np.max(np.abs(y))))
    print("  and over 40 sync sources, ratios and starting phases at random: %.6f" % worst)


def float_profile():
    """The kernel's arithmetic in float against double."""
    print("float: the kernel's arithmetic past the phase in float, against double: the largest difference,")
    print("       and the lines that are not harmonics below 20 kHz as alias prints them")
    for shape in ("saw", "pulse", "triangle"):
        r = rows(shape)
        for k in (151, 2403, 9613):
            incs = np.full(2 * N, k * (ONE // N), dtype=np.int64)
            y32 = kernel_run(r, incs, real=np.float32)[N:].astype(np.float64)
            y64 = kernel_run(r, incs)[N:]
            got = lines(y32, k)
            print("  %-9s %8.1f Hz  difference %.2e  largest %.1f  power %.1f  (double: %.1f, %.1f)"
                  % (shape, hz(k), float(np.max(np.abs(y32 - y64))), got[0], got[2], *lines(y64, k)[0:3:2]))


# --- Fixed point -----------------------------------------------------------------------------

def clz32(x):
    return 32 - int(x).bit_length()


def fraction16(num, den):
    """num / den as 16 bits, by one division of 32 bits by 16: den is brought to its top bit first."""
    shift = clz32(den)
    q = (num << shift) // ((den << shift) >> 16)
    return min(q, 65535)


def kernel_fixed(r, incs, source=None, fraction_bits=16):
    """The two-point kernel in integers: the value Q1.30 in 32 bits, the products 32 by 32.

    fraction_bits: 16, a fraction by one division of 32 bits by 16; or more, by a division of 64 bits, to tell
    what the 16 cost. Returns the unit-amplitude output as Q1.30 words.
    """
    w, a0, s0, a1, s1 = r
    big_w = int(round(w * ONE))
    q30 = 1 << 30
    fb = fraction_bits
    whole = 1 << fb
    a0_q, a1_q = int(round(a0 * q30)), int(round(a1 * q30))
    s0_q, s1_q = int(round(s0 * (1 << 28))), int(round(s1 * (1 << 28)))        # Q3.28
    (h0, d0), (h1, d1) = edge_constants(r)
    half_h = {0: int(round(h0 / 2.0 * q30)), 1: int(round(h1 / 2.0 * q30))}     # half the step, Q1.30
    turn_q = {0: int(round(d0 / 6.0 * (1 << 28))), 1: int(round(d1 / 6.0 * (1 << 28)))}   # a sixth of the turn, Q3.28

    def value(u):
        if u < big_w:
            return a0_q + ((s0_q * u) >> 30)
        return a1_q + ((s1_q * (u - big_w)) >> 30)

    def slope_q(u):
        return s0_q if u < big_w else s1_q

    def fraction(num, den):
        if fb == 16:
            return fraction16(num, den)
        return min((num << fb) // den, whole - 1)

    count = len(incs)
    out = np.zeros(count, dtype=np.int64)
    u, carry, m_prev = 0, 0, 0
    for n in range(count):
        inc = int(incs[n])
        y = value(u) + carry
        carry = 0
        mag = abs(inc)
        dm = None
        if source is not None:
            m = int(source[n])
            step_m = wrap32(m - m_prev)
            if m_prev < 0 <= m and step_m > 0:
                dm = fraction(m, step_m)
            m_prev = m
        moves = ((inc, 0, False),)
        if dm is not None:
            second = (dm * mag) >> fb                              # towards zero, as kernel_run's
            second = second if inc >= 0 else -second
            moves = ((inc - second, dm, True), (second, 0, False))
        for delta, d_end, then_reset in moves:
            found = []
            if delta > 0:
                end = u + delta
                for pos, which in ((big_w, 1), (ONE, 0), (ONE + big_w, 1)):
                    if (big_w < ONE or pos == ONE) and u < pos <= end:
                        d = min(d_end + fraction(end - pos, mag), whole - 1)
                        found.append((d, half_h[which], (turn_q[which] * mag) >> 32))
            elif delta < 0:
                end = u + delta
                for pos, which in ((big_w, 1), (0, 0), (big_w - ONE, 1)):
                    if (big_w < ONE or pos == 0) and end < pos <= u:
                        d = min(d_end + fraction(pos - end, mag), whole - 1)
                        found.append((d, -half_h[which], (turn_q[which] * mag) >> 32))
            u = (u + delta) % ONE
            if then_reset:
                step = (value(0) - value(u)) >> 1                                  # half the step, Q1.30
                turn = (((slope_q(0) - slope_q(u)) * inc) >> 32) // 6               # a sixth of the turn a frame, Q3.28
                found.append((d_end, step, turn))
                u = 0
            for d, half_step, turn in found:
                rest = whole - d
                dd, rr = (d * d) >> (2 * fb - 32), (rest * rest) >> (2 * fb - 32)   # Q0.32
                y += (half_step * dd) >> 32
                carry -= (half_step * rr) >> 32
                y += (turn * ((dd * d) >> fb)) >> 30                                # Q3.28 by Q0.32 to Q1.30
                carry += (turn * ((rr * rest) >> fb)) >> 30
        out[n] = y
    return out


def fixed():
    """The integer kernel against the double one, and its lines in q31 and q15."""
    print("fixed: the integer kernel (Q1.30 values; fractions of 16 bits by one 32-by-16 division, or of 31 bits)")
    print("       against the double kernel: the largest difference in q15 steps and of full scale; then its own")
    print("       lines, the output rounded to q31 and to q15: the largest that is not a harmonic below 20 kHz, the")
    print("       largest below the fundamental, and their power, as fraction prints them; and its largest sample")
    q30 = float(1 << 30)
    for shape in ("saw", "pulse", "triangle"):
        r = rows(shape)
        for k in (151, 2403, 9613):
            incs = np.full(2 * N, k * (ONE // N), dtype=np.int64)
            y64 = kernel_run(r, incs)[N:]
            for fb in (16, 31):
                yq = kernel_fixed(r, incs, fraction_bits=fb)[N:]
                diff = float(np.max(np.abs(yq / q30 - y64)))
                q31 = np.clip(np.rint(yq * 2.0), -2.0 ** 31, 2.0 ** 31 - 1) / 2.0 ** 31
                q15 = np.clip(np.rint(yq / 32768.0), -32768, 32767) / 32768.0
                print("  %-9s %7.1f Hz, %2d bits: %5.2f steps (%.1e)  q31 %6.1f %6.1f %6.1f  q15 %6.1f %6.1f %6.1f  peak %.6f"
                      % ((shape, hz(k), fb, diff * 32768.0, diff) + lines(q31, k) + lines(q15, k)
                         + (float(np.max(np.abs(yq))) / q30,)))
            print("  %-9s %7.1f Hz, the double kernel:%29s %6.1f %6.1f %6.1f" % ((shape, hz(k), "") + lines(y64, k)))
    r = rows("saw")
    inc = int(round(601 * 2.37 * (ONE // N)))
    incs = np.full(2 * N, inc, dtype=np.int64)
    yq = kernel_fixed(r, incs, source=source_phase(601))[N:]
    got = lines(np.rint(yq * 2.0) / 2.0 ** 31, 601)
    ref = lines(kernel_run(r, incs, source=source_phase(601))[N:], 601)
    print("  a synced saw (2.37 times a sync source at 440 Hz), 16 bits: q31 %.1f %.1f %.1f; the double kernel %.1f %.1f %.1f;"
          " peak %.6f" % (got + ref + (float(np.max(np.abs(yq))) / q30,)))
    print("  at increments that are not a multiple of 2^16, where the 32-by-16 division is not exact (the audit's finding 22):")
    print("  the largest difference from the double kernel over 131072 frames, in q15 steps, fractions of 16 bits and of 31")
    for label, inc in (("2403 x 2^16 + 0xFFFF", 2403 * (1 << 16) + 0xFFFF), ("0x8000FFFF >> 4", 0x8000FFFF >> 4),
                       ("440 Hz of 48 kHz", int(round(440.0 / 48000.0 * ONE))), ("7040 Hz of 44.1 kHz", int(round(7040.0 / 44100.0 * ONE)))):
        incs = np.full(2 * N, inc, dtype=np.int64)
        row = []
        for shape in ("saw", "pulse", "triangle"):
            y64 = kernel_run(rows(shape), incs)
            got = [float(np.max(np.abs(kernel_fixed(rows(shape), incs, fraction_bits=fb) / q30 - y64))) * 32768.0 for fb in (16, 31)]
            row.append("%s %.2f and %.2f" % (shape, got[0], got[1]))
        print("  %-22s %s" % (label, "   ".join(row)))
    rng = np.random.default_rng(7)
    worst_low, worst_high = 0.0, 0.0
    for _ in range(200000):
        den = int(rng.integers(1, HALF))
        num = int(rng.integers(0, den))
        err = fraction16(num, den) / 65536.0 - num / den
        worst_low, worst_high = min(worst_low, err), max(worst_high, err)
    print("  the 16-bit fraction against the quotient, 200,000 pairs: from %.2e to %.2e (a step is %.2e)"
          % (worst_low, worst_high, 1.0 / 65536.0))


# --- A sine in integers, for a tone in q15 and q31 ---------------------------------------------

def sine_fit(terms):
    """sin(pi/2 t) on [0, 1] as t times a polynomial in t^2 of `terms` terms: least squares at Chebyshev nodes."""
    nodes = 0.5 - 0.5 * np.cos(math.pi * (np.arange(4000) + 0.5) / 4000)
    basis = np.stack([nodes ** (2 * j + 1) for j in range(terms)], axis=1)
    coefficients, *_ = np.linalg.lstsq(basis, np.sin(math.pi / 2.0 * nodes), rcond=None)
    return coefficients


def sine_fixed(u, coefficients):
    """sin(2 pi u / 2^32) as Q1.30 words: the quadrant folds the phase to t in Q0.31, Horner in t^2 over Q2.30,
    each product rounded."""
    words = [int(round(float(c) * (1 << 30))) for c in coefficients]
    out = []
    for phase in u:
        phase = int(phase)
        quadrant, rest = phase >> 30, phase & ((1 << 30) - 1)
        t = rest << 1 if quadrant % 2 == 0 else (1 << 31) - (rest << 1)           # Q0.31, 2^31 is one
        t2 = (t * t + (1 << 30)) >> 31                                              # Q0.31
        acc = words[-1]
        for word in reversed(words[:-1]):
            acc = word + ((acc * t2 + (1 << 30)) >> 31)                             # Q2.30
        value = (acc * t + (1 << 30)) >> 31                                         # Q2.30 by Q0.31 to Q1.30
        out.append(-value if quadrant >= 2 else value)
    return np.array(out, dtype=np.float64)


def sine():
    """A fixed-point tone: the terms a format needs."""
    print("sine: sin(pi/2 t) as t P(t^2), P of n terms fitted on [0, 1], evaluated in integers (Q2.30 words, Q0.31 t)")
    print("      the largest error over 2^16 phases, of full scale and in the format's steps; then a tone on bin 2403")
    print("      (1760 Hz at 48 kHz), rounded to the format: the largest line that is not the tone, against it, dB")
    rng = np.random.default_rng(3)
    phases = rng.integers(0, ONE, size=1 << 16, dtype=np.int64)
    truth = np.sin(2.0 * math.pi * phases / ONE)
    tone_phases = (np.arange(N, dtype=np.int64) * (2403 * (ONE // N))) % ONE
    print("  %-6s %12s %12s %12s %12s %12s %12s" % ("terms", "fit", "integers", "q15 steps", "q31 steps", "q15 spur", "q31 spur"))
    for terms in (3, 4, 5, 6, 7):
        c = sine_fit(terms)
        t = np.linspace(0.0, 1.0, 200001)
        fit_error = float(np.max(np.abs(sum(c[j] * t ** (2 * j + 1) for j in range(terms)) - np.sin(math.pi / 2.0 * t))))
        got = sine_fixed(phases, c) / float(1 << 30)
        err = float(np.max(np.abs(got - truth)))
        tone = sine_fixed(tone_phases, c)
        spurs = []
        for scale, top in ((32768.0, 32767.0), (2.0 ** 31, 2.0 ** 31 - 1)):
            y = np.clip(np.rint(tone / float(1 << 30) * top), -scale, scale - 1) / scale
            mag = np.abs(np.fft.rfft(y)) * 2.0 / N
            fund = mag[2403]
            mag[2403] = 0.0
            spurs.append(db(mag[1:].max() / fund))
        print("  %-6d %12.2e %12.2e %12.2f %12.1f %12.1f %12.1f"
              % (terms, fit_error, err, err * 32768.0, err * 2.0 ** 31, spurs[0], spurs[1]))
    exact = np.sin(2.0 * math.pi * tone_phases / ONE)
    for scale, top, name in ((32768.0, 32767.0, "q15"), (2.0 ** 31, 2.0 ** 31 - 1, "q31")):
        y = np.clip(np.rint(exact * top), -scale, scale - 1) / scale
        mag = np.abs(np.fft.rfft(y)) * 2.0 / N
        fund = mag[2403]
        mag[2403] = 0.0
        print("  an exact sine rounded to %s, the same tone: %.1f dB" % (name, db(mag[1:].max() / fund)))


# --- Vectors: what host_check.cpp holds the skeleton to -------------------------------------

def vectors(path):
    """Writes the cases host_check.cpp runs the C++ skeleton against: each frame's increment and sync source's
    word, and the sample the model has for it. Every increment and word is a multiple of 256, which a float
    control carries exactly, so the float skeleton's phase is the model's too."""
    import struct
    n = 4096                                           # the frames of a case, and the period of a rendered one
    unit = ONE // n

    def exact(x):
        return (np.rint(np.asarray(x, dtype=np.float64) / 256.0) * 256.0).astype(np.int64)

    def steady(k, frames=n):
        return np.full(frames, k * unit, dtype=np.int64)

    def moving(k_carrier, k_mod, deviation, frames=n):
        j = np.arange(frames)
        return exact(k_carrier * unit + deviation * unit * np.sin(2.0 * math.pi * k_mod * j / n))

    def source_words(k_source, frames=n):
        j = np.arange(1, frames + 1, dtype=np.int64)
        u = (j * (k_source * unit)) % ONE
        return np.where(u >= HALF, u - ONE, u)

    def bits(x):
        return struct.unpack("<Q", struct.pack("<d", float(x)))[0]

    cases = []

    def case(name, kernel, shape, width, control, incs, source, expected, first, tolerance, tolerance_float):
        cases.append((name, kernel, shape, width, control, incs,
                      np.zeros(len(incs), dtype=np.int64) if source is None else source,
                      np.clip(expected, -1.0, 1.0), first, tolerance, tolerance_float))

    def two_point(name, shape, width, control, incs, source=None):
        y = kernel_run(rows(shape, width), incs, source=source, kink=True)
        case(name, 2, shape, width, control, incs, source, y, 0, 0.0, 2e-6)

    # the two-point kernel, bit for bit in double: free, a frequency control (1), a sync source (2), both (3)
    two_point("saw_free", "saw", 0.5, 0, steady(37))
    two_point("saw_free_high", "saw", 0.5, 0, steady(601))
    two_point("saw_free_backwards", "saw", 0.5, 0, steady(-151))
    two_point("pulse_free", "pulse", 0.1, 0, steady(151))
    two_point("pulse_free_fast", "pulse", 0.25, 0, exact(steady(1) * 1843.3))
    two_point("pulse_free_backwards", "pulse", 0.9, 0, exact(steady(1) * -1843.3))
    two_point("triangle_free", "triangle", 0.5, 0, steady(601))
    two_point("saw_fm", "saw", 0.5, 1, moving(37, 9, 111))
    two_point("saw_fm_wide", "saw", 0.5, 1, moving(1250, 37, 740))
    two_point("pulse_fm", "pulse", 0.1, 1, moving(601, 301, 1437))
    two_point("triangle_fm", "triangle", 0.5, 1, moving(151, 37, 300))
    two_point("saw_sync", "saw", 0.5, 2, steady(89), source_words(37))
    two_point("saw_sync_backwards", "saw", 0.5, 2, steady(-89), source_words(37))
    two_point("pulse_sync", "pulse", 0.1, 2, exact(steady(1) * 601.7), source_words(151))
    two_point("triangle_sync", "triangle", 0.5, 2, steady(89), source_words(37))
    two_point("saw_fm_sync", "saw", 0.5, 3, moving(89, 9, 37), source_words(37))
    two_point("pulse_fm_sync", "pulse", 0.1, 3, moving(601, 301, 1437), source_words(151))
    two_point("triangle_fm_sync", "triangle", 0.5, 3, moving(89, 9, 120), source_words(37))

    # a restarted frame that begins on an edge (the audit's finding 2): the oscillator stands on phase 0 under a
    # frequency control of 0, then moves and is restarted in that frame; a float control carries each word exactly
    def on_an_edge(name, shape, width, words, a, b):
        incs = np.array([0] + [words] * 7, dtype=np.int64)
        source = np.array([-a, b] + [HALF - 256] * 6, dtype=np.int64)
        two_point(name, shape, width, 3, incs, source)

    on_an_edge("saw_edge_1", "saw", 0.5, -1, 3 << 28, 1 << 28)
    on_an_edge("saw_edge_3", "saw", 0.5, -3, 0x33333300, 0x4CCCCD00)
    on_an_edge("saw_edge_3_forwards", "saw", 0.5, 3, 0x33333300, 0x4CCCCD00)
    on_an_edge("pulse_edge_16", "pulse", 0.3, -16, 0x0CCCCD00, 0x73333300)
    on_an_edge("triangle_edge_256", "triangle", 0.5, -256, 1 << 29, 3 << 28)
    on_an_edge("saw_edge_196608", "saw", 0.5, -196608, 0x40000100, 0x3FFFFF00)

    # the sine: the same phase and the same restart, the library's series for math.sin
    none = np.zeros(n, dtype=np.int64)
    for name, control, incs, source in (("sine_free", 0, steady(37), None), ("sine_fm", 1, moving(37, 9, 111), None),
                                        ("sine_sync", 2, steady(89), source_words(37)),
                                        ("sine_fm_sync", 3, moving(89, 9, 37), source_words(37))):
        y = sine_run(incs, none if source is None else source)
        case(name, 2, "sine", 0.5, control, incs, source, y, 0, 1e-12, 2e-6)

    # the four-point kernel, a frame late: two periods and a frame, the second period against the renderer
    def four_point(name, shape, width, control, period):
        r = rows(shape, width)
        incs = np.concatenate((period, period))
        record = {}
        kernel_run(r, incs, kink=True, record=record)
        events = record["events"]
        events = events[(events[:, 0] >= n) & (events[:, 0] < 2 * n)]
        y = render(record["naive"][n:], events[:, 0] - n, events[:, 1], events[:, 2], Poly4)
        expected = np.concatenate((np.zeros(n + 1), y))            # output frame n + 1 + j is sample j of the period
        case(name, 4, shape, width, control, np.concatenate((incs, period[:1])), None, expected, n + 1, 1e-9, 2e-5)

    four_point("saw4_free", "saw", 0.5, 0, steady(37))
    four_point("pulse4_free", "pulse", 0.1, 0, steady(601))
    four_point("triangle4_free", "triangle", 0.5, 0, steady(201))
    four_point("saw4_fm", "saw", 0.5, 1, moving(37, 9, 111))
    four_point("triangle4_fm", "triangle", 0.5, 1, moving(151, 37, 300))

    with open(path, "w") as out:
        for name, kernel, shape, width, control, incs, source, expected, first, tolerance, tolerance_float in cases:
            out.write("case %s %d %s %.17g %d %d %d %.3g %.3g\n"
                      % (name, kernel, shape, width, control, len(incs), first, tolerance, tolerance_float))
            for i in range(len(incs)):
                out.write("%d %d %016x\n" % (incs[i], source[i], bits(expected[i]) if i >= first else 0))
    print("vectors: %d cases written to %s" % (len(cases), path))
    return 0


def chain(program):
    """The chain 4.5 names for fewer aliases, run: the C++ skeleton at 96 kHz into the library's down2<float, 2>
    and iir_down2<float, 2> (twice_chain.cpp), a saw on a bin of N output frames; its lines as alias prints them,
    beside the two kernels at 48 kHz and the two-point kernel at 96 kHz through an ideal decimator."""
    import subprocess

    def run(decimator, bins):
        raw = subprocess.run([program, "lines", str(decimator)] + [str(k) for k in bins], check=True,
                             stdout=subprocess.PIPE).stdout
        return np.frombuffer(raw, dtype=np.float32).astype(np.float64).reshape(len(bins), N)

    r = rows("saw")
    print("chain: a saw through emit{oscillator at 96 kHz} | a decimator by 2, the library's own, in float; the largest line")
    print("       below 20 kHz that is not a harmonic, against the fundamental, dB, and the power of all such lines")
    print("  %-44s " % "" + " ".join("%8.0f" % hz(k) for k in TONES))
    base2 = [lines(render_steady(r, k, Poly2), k) for k in TONES]
    base4 = [lines(render_steady(r, k, Poly4), k) for k in TONES]
    ideal = [lines(render_steady(r, k, Poly2, n=2 * N), k, fs=2 * FS) for k in TONES]
    made = [[lines(y, k) for y, k in zip(run(d, TONES), TONES)] for d in (0, 1)]
    for label, row in (("two-point at 48 kHz", base2), ("four-point at 48 kHz", base4),
                       ("two-point at 96 kHz, an ideal decimator", ideal),
                       ("two-point at 96 kHz | down2<float, 2>", made[0]),
                       ("two-point at 96 kHz | iir_down2<float, 2>", made[1])):
        print("  %-44s " % (label + ", largest") + " ".join("%8.1f" % v[0] for v in row))
        print("  %-44s " % (label + ", power") + " ".join("%8.1f" % v[2] for v in row))
    bins = sorted(set(int(round(1000.0 * (10.0 ** (j / 511.0)) / FS * N)) | 1 for j in range(512)))
    print("  over %d saws from %.0f Hz to %.0f Hz, the largest such line of each:" % (len(bins), hz(bins[0]), hz(bins[-1])))
    two = np.array([lines(render_steady(r, k, Poly2), k)[0] for k in bins])
    four = np.array([lines(render_steady(r, k, Poly4), k)[0] for k in bins])
    perfect = np.array([lines(render_steady(r, k, Poly2, n=2 * N), k, fs=2 * FS)[0] for k in bins])
    at = int(np.argmax(perfect))
    print("  %-22s worst %.1f dB, at %.0f Hz: a harmonic the rate of 96 kHz folds to under 20 kHz, which no decimator removes"
          % ("an ideal decimator", perfect[at], hz(bins[at])))
    for d, name in ((0, "down2<float, 2>"), (1, "iir_down2<float, 2>")):
        got = np.array([lines(y, k)[0] for y, k in zip(run(d, bins), bins)])
        at, leak = int(np.argmax(got)), int(np.argmax(got - perfect))
        print("  %-22s worst %.1f dB, at %.0f Hz; above an ideal decimator's by up to %.1f dB, at %.0f Hz (%.1f against %.1f),"
              % (name, got[at], hz(bins[at]), got[leak] - perfect[leak], hz(bins[leak]), got[leak], perfect[leak]))
        print("  %-22s where a harmonic between 28 and 30 kHz is in its transition band; under the two-point kernel at 48 kHz by"
              % "")
        print("  %-22s %.1f to %.1f dB; against the four-point kernel at 48 kHz from %.1f dB above it to %.1f below, above it at"
              % ("", float(np.min(two - got)), float(np.max(two - got)), float(np.max(got - four)), float(np.max(four - got))))
        above = bins_hz = [hz(k) for k, g, f in zip(bins, got, four) if g > f]
        print("  %-22s %d of the %d, from %.0f to %.0f Hz" % ("", len(above), len(bins), min(above), max(above)))
    return 0


SECTIONS = {
    "check": check, "alias": alias, "twice": twice, "shapes": shapes, "bound": bound, "fraction": fraction,
    "fm": fm, "sync": sync, "sinesync": sinesync, "fixed": fixed, "float": float_profile, "sine": sine,
}


def main(argv):
    if argv[1:2] == ["vectors"]:
        if len(argv) != 3:
            print("vectors OUT: the file host_check reads")
            return 1
        return vectors(argv[2])
    if argv[1:2] == ["chain"]:
        if len(argv) != 3:
            print("chain PROGRAM: the built twice_chain")
            return 1
        return chain(argv[2])
    names = argv[1:] or list(SECTIONS)
    for name in names:
        if name not in SECTIONS:
            print("no section %r: one of %s" % (name, " ".join(SECTIONS)))
            return 1
        SECTIONS[name]()
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
