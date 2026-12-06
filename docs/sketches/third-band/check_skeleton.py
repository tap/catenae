# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/third-band): the skeleton's impulse responses against the formula.
#
#   host_check impulse | python3 check_skeleton.py
#
# The decimator's three impulse responses interleave into h, the impulse response of
# H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)]; the interpolator's is 3 h. Each is held
# against h computed here by running the three allpass paths in double.

import json
import sys


def allpass_path(coeffs, x):
    # First-order sections (a + w^-1) / (1 + a w^-1), in cascade.
    for a in coeffs:
        y, x1, y1 = [], 0.0, 0.0
        for v in x:
            o = a * v + x1 - a * y1
            x1, y1 = v, o
            y.append(o)
        x = y
    return x


def reference(design, frames):
    n0, n1, n2 = design["split"]
    c = design["coefficients"]
    paths = [c[:n0], c[n0:n0 + n1], c[n0 + n1:]]
    h = [0.0] * (3 * frames)
    for k in range(3):
        imp = allpass_path(paths[k], [1.0] + [0.0] * (frames - 1))
        for n, v in enumerate(imp):
            if 3 * n + k < len(h):
                h[3 * n + k] = v / 3.0
    return h


def main():
    designs = json.load(open(sys.argv[1] if len(sys.argv) > 1 else "designer_output.json"))
    design = next(d for d in designs if d["profile"] == "economy" and d["divisor"] == 1)
    rows = {}
    for line in sys.stdin:
        words = line.split()
        rows[(words[0], int(words[1]))] = [float(w) for w in words[2:]]
    h = reference(design, 80)
    worst = 0.0
    # An impulse at input m gives y[k] = h[3k - m].
    for m in range(3):
        for k, v in enumerate(rows[("down", m)]):
            i = 3 * k - m
            want = h[i] if 0 <= i < len(h) else 0.0
            worst = max(worst, abs(v - want))
    print("decimator, impulse at each phase: worst difference %.3g" % worst)
    worst = 0.0
    for i, v in enumerate(rows[("up", 0)]):
        worst = max(worst, abs(v - 3.0 * h[i]))
    print("interpolator: worst difference %.3g" % worst)


main()
