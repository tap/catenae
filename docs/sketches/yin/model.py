# Copyright 2026 Timothy Place
"""A YIN written from the papers alone, in double and with no thought for cost: nothing here was
written from yin_sketch.h, which measure.py's section `agree` compares with it.

de Cheveigne and Kawahara, "YIN, a fundamental frequency estimator for speech and music", J.
Acoust. Soc. Am. 111(4), 1917-1930, 2002: equation 6 (the difference function), 8 (its cumulative
mean normalized form), step 4 (the smallest lag that gives a minimum deeper than the threshold) and
step 5 (each minimum's depth by a parabola through d'; the period from the minimum of d itself). Its
window here ends at the newest frame. Where no minimum passes, step 4's fallback, the global minimum,
is not taken: the period is 0.

Boersma, "Accurate short-term analysis of the fundamental frequency and the harmonics-to-noise ratio
of a sampled sound", Proc. Institute of Phonetic Sciences 17, 97-110, 1993: equation 22, a sin x / x
in the lag domain over N lags a side under a Hanning taper that reaches zero one lag past them.
"""
import numpy as np


def difference(x, end, window, lags):
    """Equation 6 at every lag from 0 to `lags`, over the `window` frames that end before `end`;
    frames before the first are silence."""
    past = np.concatenate([np.zeros(window + lags), x])
    n = np.arange(end - window, end) + window + lags
    return np.array([np.sum((past[n] - past[n - k]) ** 2) for k in range(lags + 1)])


def normalized(d):
    """Equation 8."""
    out = np.ones_like(d)
    total = np.cumsum(d[1:])
    k = np.arange(1, len(d))
    with np.errstate(invalid="ignore", divide="ignore"):
        out[1:] = np.where(total > 0, d[1:] * k / total, 1.0)
    return out


def parabola(a, b, c):
    """The vertex of the parabola through (-1, a), (0, b), (1, c): its place and its value."""
    bend = a - 2 * b + c
    if bend <= 0:
        return 0.0, b
    place = np.clip((a - c) / (2 * bend), -0.5, 0.5)
    return place, b - (a - c) * place / 4


def boersma(d, lag, side=8, divided=True):
    """Equation 22 at `lag`, a lag below 0 read as its mirror; `divided`, over its weights' sum,
    which the paper does not do: the sum is within 1.7e-4 of 1."""
    left = int(np.floor(lag))
    phi = lag - left
    n = np.arange(side)

    def weights(u0):
        u = u0 + n
        return np.sinc(u) * (0.5 + 0.5 * np.cos(np.pi * u / (u0 + side)))

    w = np.concatenate([weights(phi), weights(1 - phi)])
    k = np.concatenate([left - n, left + 1 + n])
    value = np.dot(w, d[np.abs(k)])
    return value / np.sum(w) if divided else value


def least_near(read, b):
    """Where `read` is least within a lag of b: a grid of 1/64, then golden section."""
    grid = b + np.arange(-63, 64) / 64
    c = grid[np.argmin([read(t) for t in grid])]
    lo, hi, g = c - 1 / 64, c + 1 / 64, (np.sqrt(5) - 1) / 2
    for _ in range(40):
        p, q = hi - g * (hi - lo), lo + g * (hi - lo)
        if read(p) < read(q):
            hi = q
        else:
            lo = p
    return (lo + hi) / 2


def estimate(d, shortest, longest, threshold=0.1, place="sinc", depth="parabola", side=8, divided=True):
    """Steps 3 to 5 over a difference function `d`: (period, aperiodicity). `place` is how the period
    is read, `sinc` or the paper's `parabola` on d; `depth` how a dip's depth is, the paper's
    `parabola` on d', the `whole` lag's d', or `sinc`: d where the sinc puts its minimum, over the
    mean it is normalized by there."""
    d = np.asarray(d, float)
    dn = normalized(d)
    least = 1.0
    for j in range(max(shortest, 2), longest + 1):
        if not (dn[j] <= dn[j - 1] and dn[j] < dn[j + 1] and dn[j] < 1):
            continue
        b = j
        while b < longest and d[b + 1] < d[b]:
            b += 1
        if depth == "parabola":
            y = parabola(dn[j - 1], dn[j], dn[j + 1])[1]
        elif depth == "whole":
            y = dn[j]
        else:
            t = least_near(lambda u: boersma(d, u, side, divided), b)
            y = boersma(d, t, side, divided) * b / np.sum(d[1:b + 1])
        y = max(y, 0.0)
        if y < threshold:
            if place == "parabola":
                return b + parabola(d[b - 1], d[b], d[b + 1])[0], y
            return least_near(lambda u: boersma(d, u, side, divided), b), y
        least = min(least, y)
    return 0.0, least
