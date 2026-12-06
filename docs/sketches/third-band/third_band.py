# Copyright 2026 Timothy Place
"""Feasibility probe: a three-path recursive third-band,
H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)], each Ak a cascade of first-order
allpass sections (a + w^-1) / (1 + a w^-1) in w = z^3 (Renfors and Saramaki 1987, Part I).
Minimax over the bands that alias onto the passband, 1/3 +- f_pass of the higher rate,
by Lawson's reweighted least squares from several starts.

  python3 third_band.py
"""
import itertools
import sys
import numpy as np
from scipy.optimize import least_squares

PATHS = 3


def response(coeffs, split, f):
    """H at f (cycles per high-rate sample); coeffs is the paths' sections end to end."""
    w1 = np.exp(-2j * np.pi * PATHS * f)  # w^-1
    z1 = np.exp(-2j * np.pi * f)
    h = np.zeros_like(f, dtype=complex)
    at = 0
    for k, n in enumerate(split):
        a = np.ones_like(h)
        for c in coeffs[at:at + n]:
            a *= (c + w1) / (1.0 + c * w1)
        at += n
        h += z1 ** k * a
    return h / PATHS


def design(split, f_pass, starts=12, seed=1):
    lo, hi = 1.0 / 3.0 - f_pass, 1.0 / 3.0 + f_pass
    # Dense toward both edges, where the ripples crowd.
    u = 0.5 * (1.0 - np.cos(np.linspace(0.0, np.pi, 801)))
    f = lo + (hi - lo) * u
    rng = np.random.default_rng(seed)
    best = (np.inf, None)
    n = sum(split)
    for _ in range(starts):
        x = np.sort(rng.uniform(0.02, 0.95, n))
        wts = np.ones_like(f)
        peak = np.inf
        for _ in range(60):
            def res(c):
                h = response(c, split, f) * wts
                return np.concatenate([h.real, h.imag])
            sol = least_squares(res, x, bounds=(-0.999, 0.999), xtol=1e-15, ftol=1e-15, gtol=1e-15)
            x = sol.x
            mag = np.abs(response(x, split, f))
            new_peak = mag.max()
            wts = wts * (mag / new_peak + 1e-3)
            wts /= wts.max()
            if abs(new_peak - peak) < 1e-4 * new_peak:
                peak = new_peak
                break
            peak = new_peak
        if peak < best[0]:
            best = (peak, x.copy())
    return best


def report(name, stop_db, p_num, p_den, divisor, totals):
    f_pass = p_num / p_den / divisor / PATHS
    print(f"{name}, divisor {divisor}: A = {stop_db} dB, passband to {f_pass:.5f} of the higher rate")
    for total in totals:
        rows = []
        for split in itertools.product(range(total + 1), repeat=PATHS):
            if sum(split) != total or max(split) - min(split) > 1:
                continue
            peak, x = design(split, f_pass)
            rows.append((20 * np.log10(peak), split, x))
        rows.sort(key=lambda r: r[0])
        db, split, x = rows[0]
        fine = np.linspace(0.0, 0.5, 20001)
        h = np.abs(response(x, split, fine))
        ripple = 20 * np.log10(h[fine <= f_pass].max() / h[fine <= f_pass].min())
        gap = fine > 1.0 / 3.0 + f_pass
        print(f"  {total:2d} multiplies, split {split}: stopband {db:8.2f} dB, passband ripple {ripple:.2e} dB, "
              f"|H| at 1/2: {20 * np.log10(h[-1]):6.2f} dB, largest past the upper band {20 * np.log10(h[gap].max()):6.2f} dB")
        print("     a =", np.array2string(x, precision=6, separator=", "))
        if db <= -(stop_db + 1.0):
            break
    sys.stdout.flush()


if __name__ == "__main__":
    report("economy", 70, 3, 8, 1, range(3, 13))
    report("economy", 70, 3, 8, 2, range(2, 9))
    report("transparent", 120, 5, 12, 1, range(8, 22))
