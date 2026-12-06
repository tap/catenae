# Copyright 2026 Timothy Place
"""Measures the designs of designs.json, which the audit's signal-processing reviewer made by
dealing ascending coefficients to the paths in turn (path 0, 1, 2, 0, ...) before Lawson's
iteration. Nothing here designs: each row is measured from its coefficients alone.

  python3 measure_designs.py

For each: the stopband's peak on 4,000,001 points of 1/3 +- f_pass, |H| at the higher rate's
Nyquist, and the largest L1 norm of any joint's impulse response, which bounds what a
full-scale input can drive that joint to (two guard bits hold 4). Last, the same norm for the
library's own two-path half-bands, read from include/catenae/iir_tables.h.
"""
import json
import pathlib
import re

import numpy as np

import third_band as tb

HERE = pathlib.Path(__file__).resolve().parent


def joint_l1(paths):
    """The largest L1 norm at any section's output, each path a list of coefficients."""
    worst = 0.0
    for coeffs in paths:
        sig = np.zeros(400000)
        sig[0] = 1.0
        for c in coeffs:
            y = np.empty_like(sig)
            x1 = y1 = 0.0
            for i, x in enumerate(sig):  # y = x1 + c (x - y1)
                y1, x1 = x1 + c * (x - y1), x
                y[i] = y1
            sig = y
            worst = max(worst, float(np.abs(sig).sum()))
    return worst


def main():
    print("profile        d  n  split      stopband   A+1 met  |H(1/2)|  worst joint")
    for e in json.loads((HERE / "designs.json").read_text()):
        split, x = tuple(e["split"]), np.array(e["coefficients"])
        f_pass = e["pass_num"] / e["pass_den"] / e["divisor"] / 3
        fine = np.linspace(1 / 3 - f_pass, 1 / 3 + f_pass, 4_000_001)
        db = 20 * np.log10(np.abs(tb.response(x, split, fine)).max())
        nyquist = abs(tb.response(x, split, np.array([0.5]))[0])
        paths, at = [], 0
        for n in split:
            paths.append(list(x[at:at + n]))
            at += n
        print(f"{e['profile']:13s} {e['divisor']:2d} {len(x):2d}  {str(split):9s} {db:8.2f} dB  "
              f"{'yes' if db <= -(e['attenuation_db'] + 1) else 'no ':3s}      {nyquist:.4f}    {joint_l1(paths):.3f}",
              flush=True)

    text = (HERE / "../../../include/catenae/iir_tables.h").read_text()
    print("\nthe library's two-path half-bands (nonlinear), worst joint:")
    for m in re.finditer(r"/// (\w+) at design divisor (\d+): order \d+, \d+ allpass coefficients\.(.*?)\}\};", text, re.S):
        a = [float.fromhex(v) for v in re.findall(r"(0x[0-9a-fp.+-]+),\s*// a\[", m.group(3))]
        print(f"  {m.group(1):13s} {m.group(2)}: {len(a)} coefficients, {joint_l1([a[0::2], a[1::2]]):.3f}", flush=True)


if __name__ == "__main__":
    main()
