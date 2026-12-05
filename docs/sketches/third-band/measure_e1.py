# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/third-band, E1 to E3): what designer.cpp's sixteen designs are.
#
#   python3 measure_e1.py            # about a minute
#
# Per key it prints, over the stopband 1/3 +- f_pass on 2,000,001 points:
#   the stopband of the designer's coefficients, and of the audit's (designs.json), in dB
#   the designer's peak evaluated again at 60 digits (mpmath), in dB: double's evaluation checked
#   the stopband with each coefficient rounded to float32, and to Q0.31
#   the largest pole radius in z, cbrt(largest coefficient)
#   the float32 flush window in path frames, by the table generator's rule
#   (iir_numbers.h, floating_flush_frames: largest finite to smallest normal through the largest
#   coefficient, plus a frame a section of the longest path)
#   the practical tail: frames of the higher rate after which the impulse response, run in
#   float32, stays 120 dB below its peak

import json
import sys

import numpy as np

POINTS = 2_000_001
PROFILES = {"super_economy": (70, 1, 3), "economy": (70, 3, 8), "balanced": (70, 19, 48), "transparent": (120, 5, 12)}


def response(coeffs, split, f):
    # H = 1/3 sum_k z^-k A_k(z^3), f in cycles a frame of the higher rate.
    z1 = np.exp(-2j * np.pi * f)
    w1 = z1 ** 3
    total = np.zeros_like(z1)
    at = 0
    for k, n in enumerate(split):
        path = z1 ** k
        for a in coeffs[at:at + n]:
            path = path * (a + w1) / (1.0 + a * w1)
        at += n
        total = total + path
    return total / 3.0


def stopband(coeffs, split, f_pass, points=POINTS):
    f = np.linspace(1.0 / 3.0 - f_pass, 1.0 / 3.0 + f_pass, points)
    return f, np.abs(response(np.asarray(coeffs, dtype=float), split, f))


def db(x):
    return 20.0 * np.log10(max(x, 1e-300))


def at_digits(coeffs, split, f):
    import mpmath as mp

    mp.mp.dps = 60
    z1 = mp.expjpi(-2 * mp.mpf(float(f)))
    w1 = z1 ** 3
    total = mp.mpc(0)
    at = 0
    for k, count in enumerate(split):
        path = z1 ** k
        for c in coeffs[at:at + count]:
            c = mp.mpf(c)
            path = path * (c + w1) / (1 + c * w1)
        at += count
        total += path
    return float(abs(total / 3))


def practical_tail(coeffs, split, frames=6000):
    # The impulse response in float32, path by path, and the last frame within 120 dB of its peak.
    h = np.zeros(3 * frames, dtype=np.float32)
    at = 0
    for k, n in enumerate(split):
        x = np.zeros(frames, dtype=np.float32)
        x[0] = np.float32(1.0)
        for a in coeffs[at:at + n]:
            a = np.float32(a)
            y = np.zeros(frames, dtype=np.float32)
            x1 = np.float32(0.0)
            y1 = np.float32(0.0)
            for i in range(frames):
                y1 = np.float32(a * (x[i] - y1) + x1)  # the library's one-multiplier form
                x1 = x[i]
                y[i] = y1
            x = y
        at += n
        h[k::3] = x / np.float32(3.0)
    floor = np.abs(h).max() * 1e-6
    above = np.where(np.abs(h) > floor)[0]
    return int(above[-1]) + 1


def main():
    mine = json.load(open("designer_output.json"))
    theirs = {(d["profile"], d["divisor"], tuple(d["split"])): d for d in json.load(open("designs.json"))}
    worst_radius = 0.0
    for d in mine:
        a_db, num, den = PROFILES[d["profile"]]
        f_pass = num / den / d["divisor"] / 3.0
        split = d["split"]
        c = d["coefficients"]
        f, m = stopband(c, split, f_pass)
        own = db(m.max())
        other = theirs.get((d["profile"], d["divisor"], tuple(split)))
        other_db = db(stopband(other["coefficients"], split, f_pass)[1].max()) if other else float("nan")
        as_float = [float(np.float32(x)) for x in c]
        as_q31 = [round(x * 2.0 ** 31) / 2.0 ** 31 for x in c]
        f32 = db(stopband(as_float, split, f_pass)[1].max())
        q31 = db(stopband(as_q31, split, f_pass)[1].max())
        radius = max(c) ** (1.0 / 3.0)
        worst_radius = max(worst_radius, radius)
        exact = db(at_digits(c, split, f[int(np.argmax(m))]))
        span = np.log(float(np.finfo(np.float32).max)) - np.log(float(np.finfo(np.float32).tiny))
        window = int(np.ceil(span / -np.log(max(c)))) + max(split)
        print("%-13s d=%d n=%2d  designer %8.2f (at 60 digits %8.2f)  audit's %8.2f  float32 %8.2f  Q0.31 %8.2f  need %4d"
              "  radius %.4f  float window %5d path frames  practical tail %4d frames" % (
                  d["profile"], d["divisor"], len(c), own, exact, other_db, f32, q31, -(a_db + 1), radius, window,
                  practical_tail(c, split)), flush=True)
    print("largest pole radius %.4f" % worst_radius)


main()
