# Copyright 2026 Timothy Place
"""The transparent profile's third-band alone, a narrower search than third_band.py's.

  python3 third_band_transparent.py
"""
import numpy as np
import third_band as tb

f_pass = 5.0 / 12.0 / 3.0
for split in [(4, 4, 4), (5, 4, 4), (5, 5, 4), (5, 5, 5), (6, 5, 5), (6, 6, 5)]:
    peak, x = tb.design(split, f_pass, starts=3, seed=7)
    fine = np.linspace(0.0, 0.5, 20001)
    h = np.abs(tb.response(x, split, fine))
    print(f"{sum(split):2d} multiplies, split {split}: stopband {20 * np.log10(peak):8.2f} dB, "
          f"|H| at 1/2 {20 * np.log10(h[-1]):6.2f} dB, largest pole (in z^3) {np.abs(x).max():.5f}", flush=True)
    if 20 * np.log10(peak) <= -121.0:
        break
