# Copyright 2026 Timothy Place
"""A band of the filter bank: a Butterworth band-pass on state-variable sections.

A band of order 2n is n sections, each read at its band output v1 and scaled by a mix m1. Its design
is two numbers whatever n is, both taken through the tangent so that the band's edges fall where
they are asked (the bilinear map's prewarping):

    g0 = sqrt(tan(pi f1) tan(pi f2))        the centre
    d  = (tan(pi f2) - tan(pi f1)) / g0     the width, 1 / Q of the whole band

from the edges f1 and f2 in cycles per sample, or g0 = tan(pi fc) and d = 1 / Q from a centre and
a Q. The sections follow from the low-pass prototype's poles p (Butterworth, on the unit circle) by
the low-pass to band-pass map: the roots of s^2 - p d g0 s + g0^2. A root r is a section of
g = |r|, k = -2 Re(r) / |r|, m1 = d g0 / g. With one section the band is the cookbook's band-pass
of 0 dB peak: g = g0, k = d, m1 = d.
"""

import math

import numpy as np

import common as c

PI = math.pi


def from_edges(f1, f2):
    """(g0, d) of the band with edges f1 < f2, cycles per sample; None where f2 reaches Nyquist."""
    if not 0.0 < f1 < f2 < 0.5:
        return None
    t1, t2 = math.tan(PI * f1), math.tan(PI * f2)
    g0 = math.sqrt(t1 * t2)
    return g0, (t2 - t1) / g0


def from_q(fc, q):
    """(g0, d) of the band centred on fc with that Q."""
    return math.tan(PI * fc), 1.0 / q


def edges_of(g0, d):
    """The two edges a (g0, d) band has, cycles per sample."""
    half = d / 2.0
    root = math.sqrt(1.0 + half * half)
    return math.atan(g0 * (root - half)) / PI, math.atan(g0 * (root + half)) / PI


def sections(g0, d, n):
    """The n sections (g, k, m1) of the band, the widest (lowest Q) first, a pair's lower corner first: the order of
    the prototype's poles, as the bank's designer has it, so that two designs' sections of one index are one pole's.
    A sort by the damping would take a pair's two, equal but for their rounding, in either order."""
    out = []
    for p in sorted(c.butterworth_poles(n), key=lambda pole: pole.real):
        if p.imag < -1e-12:
            continue
        b = p * d * g0
        roots = [(b + np.sqrt(b * b - 4.0 * g0 * g0 + 0j)) / 2.0]
        if p.imag > 1e-12:
            roots.append((b - np.sqrt(b * b - 4.0 * g0 * g0 + 0j)) / 2.0)
        elif abs(roots[0].imag) < 1e-12:      # a real pole of a band wider than Q 1/2: one section still
            out.append((g0, d, d))
            continue
        for r in sorted(roots, key=abs):
            g = abs(r)
            out.append((g, -2.0 * r.real / g, d * g0 / g))
    return out


def response(secs, f):
    """The band's response at f, cycles per sample."""
    w = 1j * np.tan(PI * np.asarray(f, dtype=float))
    h = np.ones(np.shape(f), dtype=complex)
    for g, k, m1 in secs:
        s = w / g
        h = h * m1 * s / (s * s + k * s + 1.0)
    return h


def analogue(f, f1, f2, n):
    """The analogue Butterworth band-pass of the same edges, with no warping: |H| at f."""
    f = np.asarray(f, dtype=float)
    x = (f * f - f1 * f2) / (f * (f2 - f1))
    return 1.0 / np.sqrt(1.0 + x ** (2 * n))


def stacked(designs):
    """A list of bands' sections, one band a lane, as one list of sections whose words are arrays."""
    return [tuple(np.array([band[i][j] for band in designs]) for j in range(3)) for i in range(len(designs[0]))]


class Band:
    """The band as recurrences over lanes; each of g, k and m1 a number or an array a lane.

    A section's mix m1 scales its band output, as the kernel's mix does; with `at_input` it scales
    what the section is handed instead, the same response at rest and other states.
    """

    def __init__(self, secs, lanes, dtype, at_input=False):
        t = c.real_type(dtype)
        self.secs = [c.Svf(np.asarray(g, dtype=t), np.asarray(k, dtype=t), lanes, dtype) for g, k, _ in secs]
        self.m1 = [np.asarray(m1, dtype=t) for _, _, m1 in secs]
        self.at_input = at_input

    def step(self, x):
        for sec, m1 in zip(self.secs, self.m1):
            x = sec.band(m1 * x) if self.at_input else m1 * sec.band(x)
        return x

    def sections(self):
        return self.secs

    def set(self, secs):
        """A new design under the states: every section's g, k and m1 replaced."""
        t = self.secs[0].t
        for sec, (g, k, _) in zip(self.secs, secs):
            sec.g = np.asarray(g, dtype=t)
            sec.set_k(k)
        self.m1 = [np.asarray(m1, dtype=t) for _, _, m1 in secs]

    def states(self):
        return [w for sec in self.secs for w in sec.states()]

    def set_states(self, values):
        for i, sec in enumerate(self.secs):
            sec.set_states(values[2 * i:2 * i + 2])
