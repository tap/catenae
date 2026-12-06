# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/third-band, E7): near_linear_designs.json's third-bands measured again
# by code written apart from near_linear.py.
#
#   python3 check_near_linear.py
#
# H = 1/3 [z^-3K + z^-1 w^-q1 A1(w) + z^-2 w^-q2 A2(w)], w = z^3. Per design: the stopband over
# 1/3 +- f_pass on 1,000,001 points, the largest |group delay - 3K| over the passband in frames
# of the higher rate (the delay by a centred phase difference), and |H| at 1/2 and 1/6; each
# beside the file's own figure.

import json

import numpy as np


def allpass(sections, order, w1):
    out = np.ones_like(w1)
    i = 0
    for _ in range(order // 2):
        c1, c2 = sections[i], sections[i + 1]
        out = out * (c2 + c1 * w1 + w1 * w1) / (1.0 + c1 * w1 + c2 * w1 * w1)
        i += 2
    if order % 2:
        c = sections[i]
        out = out * (c + w1) / (1.0 + c * w1)
    return out


def response(d, f):
    z1 = np.exp(-2j * np.pi * f)
    w1 = z1 ** 3
    total = z1 ** (3 * d["delay"])
    for k in (1, 2):
        total = total + z1 ** k * w1 ** d["pads"][k - 1] * allpass(d["sections"][k - 1], d["orders"][k - 1], w1)
    return total / 3.0


def main():
    worst = [0.0, 0.0]
    for key in ("third_band", "third_band_deviation_matched"):
        print(key)
        for d in json.load(open("near_linear_designs.json"))[key]:
            fp = d["f_pass"]
            f = np.linspace(1.0 / 3.0 - fp, 1.0 / 3.0 + fp, 1_000_001)
            stop = 20.0 * np.log10(np.abs(response(d, f)).max())
            g = np.linspace(0.0, fp, 20001)
            h = 1e-7
            phase = np.angle(response(d, g + h) / response(d, g - h))
            delay = -phase / (2.0 * np.pi * 2.0 * h)
            dev = np.abs(delay - 3 * d["delay"]).max()
            m = d["measured"]
            edge = abs(response(d, np.array([0.5]))[0])
            sixth = abs(response(d, np.array([1.0 / 6.0]))[0])
            worst[0] = max(worst[0], abs(stop - m["stopband_db"]))
            worst[1] = max(worst[1], abs(dev / m["delay_deviation"] - 1.0))
            print("  %-13s d=%d  N %2d,%2d  K %2d  stopband %9.3f (file %9.3f)  deviation %.4e (file %.4e)  |H(1/2)| %.4f  |H(1/6)| %.4f" % (
                d["profile"], d["divisor"], d["orders"][0], d["orders"][1], d["delay"], stop, m["stopband_db"], dev,
                m["delay_deviation"], edge, sixth))
    print("largest difference from the file: stopband %.4f dB, deviation %.2e of itself" % tuple(worst))


main()
