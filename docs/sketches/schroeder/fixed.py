# Copyright 2026 Timothy Place
"""Integer oracle. Python integers are deliberately unbounded."""
from itertools import product


def trial(bits, frac, shift, direct, guard, nearest, sign, stress):
    rail = 1 << (bits - 1)
    scale = 1 << shift
    g = sign * round(0.85 * scale)

    def mul(v):
        value = abs(v * g) + (scale // 2 if nearest else 0)
        return (-1 if v * g < 0 else 1) * (value // scale)

    def clamp(v):
        return max(-rail, min(v, rail - 1))

    def store(v):
        return v if guard else clamp(v)

    # One residue class modulo M. Each line has the same update independently.
    x0 = y0 = w = 0
    ref = 0.0
    clips = largest = error = 0
    for i in range(4096):
        x = 0
        if i < 3072:
            x = (
                (i * 7919 % 65536 - 32768) * (rail // 32768)
                if stress
                else ((i * 7919 % 65536 - 32768) * (1 << frac)) // 131072
            )
        ref = x0 + (g / scale) * (x - ref)
        y = x0 + mul(x - y0) if direct else mul(x) + w
        y0 = store(y)
        w = store(x - mul(y0))
        x0 = x
        largest = max(largest, abs(y), abs(w))
        clips += int(clamp(y) != y)
        error = max(error, abs(ref - clamp(y)))
    if not nearest:
        assert y0 == w == 0
    if not stress:
        assert clips == 0 and error < 16
    return clips, error, largest, bool(y0 or w)


if __name__ == "__main__":
    for args in ((16, 15, 15), (32, 31, 31), (32, 27, 30)):
        for direct, guard in product((False, True), repeat=2):
            cases = [
                trial(*args, direct, guard, n, s, r)
                for n, s, r in product((False, True), (-1, 1), (False, True))
            ]
            print(
                args[1],
                "direct" if direct else "single",
                "guard" if guard else "clamp",
                "max clips",
                max(c[0] for c in cases),
                "quiet error (words)",
                round(max(c[1] for c in cases[::2]), 3),
                "max magnitude",
                max(c[2] for c in cases),
                "residual cases",
                sum(c[3] for c in cases),
            )
