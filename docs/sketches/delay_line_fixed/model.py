# Copyright 2026 Timothy Place
#
# A model of delay_line in q15, q31 and Q4.27 against double: throwaway evidence for the design of
# its fixed point (docs/design/caller_storage.md section 5). It measures the reads at rest and the
# two-read fade under each choice the design weighs, in exact integers, and prints each number the
# design quotes.
#
#   python3 docs/sketches/delay_line_fixed/model.py
#
# Weights: "int" makes them from the fraction in Q0.32 by integer arithmetic; "float" in float32
# from a float fraction, as a design made in float would. Both are then quantized to the format's
# coefficients (Q1.14 or Q1.30) preserving their sum, 1.0 exactly. Reads: sample_traits' FIR
# ladder (Q15 exact in Q29, Q31 products pre-shifted 16 bits to Q45), one rounding half up, then
# saturation. Fade: "two" rounds each read to the format and then a + g (b - a) once more; "one"
# fades the reads' accumulators and rounds once.

import numpy as np

FORMATS = {
    # name: (sample fraction bits, coefficient fraction bits, pre-shift, word bits)
    "q15": (15, 14, 0, 16),
    "q31": (31, 30, 16, 32),
    "q4_27": (27, 30, 16, 32),
    "q15_fine": (15, 30, 0, 16),  # q15 with Q1.30 weights, summed exactly as Q45
    "q31_exact": (31, 30, 0, 32),  # q31 with Q1.30 weights, summed exactly as Q61
    "q4_27_exact": (27, 30, 0, 32),  # Q4.27 likewise, Q57
}
TAPS = {"linear": 2, "hermite": 4}


def weights_exact(read, f):
    """The read's weights at f, oldest frame first, as floats of the precision f carries."""
    if read == "linear":
        return [f, 1 - f]
    f2, f3 = f * f, f * f * f
    return [-0.5 * f2 + 0.5 * f3, 0.5 * f + 2 * f2 - 1.5 * f3, 1 - 2.5 * f2 + 1.5 * f3, -0.5 * f + f2 - 0.5 * f3]


def weights_int(read, q, cbits):
    """The weights at q / 2^32 in Q1.cbits, each rounded half up from its exact rational value."""
    one = 1 << 32
    # weights times 2^96 exactly: f = q / 2^32
    q2, q3 = q * q, q * q * q
    if read == "linear":
        exact = [q * one * one, (one - q) * one * one]
    else:
        exact = [
            (-q2 * one + q3) // 2 if (-q2 * one + q3) % 2 == 0 else (-q2 * one + q3) / 2,
            None, None, None,
        ]
        num = [
            -q2 * one + q3,                                  # 2 w0
            q * one * one + 4 * q2 * one - 3 * q3,           # 2 w1
            2 * one ** 3 - 5 * q2 * one + 3 * q3,            # 2 w2
            -q * one * one + 2 * q2 * one - q3,              # 2 w3
        ]
        return quantize_sum([(n, 97) for n in num], cbits)
    return quantize_sum([(e, 96) for e in exact], cbits)


def quantize_sum(rationals, cbits):
    """Each n / 2^d rounded half up to Q1.cbits, the largest one adjusted so the sum is 1.0."""
    w = []
    for n, d in rationals:
        n = int(n)
        s = d - cbits
        w.append((n + (1 << (s - 1))) >> s)
    target = 1 << cbits
    i = max(range(len(w)), key=lambda k: abs(w[k]))
    w[i] += target - sum(w)
    return w


def weights_cpp(read, q):
    """The weights at q / 2^32 in Q1.30 as the stage's designer makes them, in 64-bit integers."""
    if read == "linear":
        w0 = (q + 2) >> 2
        return [w0, (1 << 30) - w0]
    f1 = q
    f2 = (q * q + (1 << 31)) >> 32
    f3 = (f2 * q + (1 << 31)) >> 32
    two = [-f2 + f3, f1 + 4 * f2 - 3 * f3, (2 << 32) - 5 * f2 + 3 * f3, -f1 + 2 * f2 - f3]
    w = [(n + 4) >> 3 for n in two]
    i = max(range(4), key=lambda k: abs(w[k]))
    w[i] += (1 << 30) - sum(w)
    return w


def weights_float(read, f32, cbits):
    """The weights in float32 from a float fraction, then quantized preserving the sum."""
    f = np.float32(f32)
    if read == "linear":
        ws = [f, np.float32(1) - f]
    else:
        f2 = np.float32(f * f)
        f3 = np.float32(f2 * f)
        h = np.float32(0.5)
        ws = [
            np.float32(np.float32(-h * f2) + np.float32(h * f3)),
            np.float32(np.float32(np.float32(h * f) + np.float32(2 * f2)) - np.float32(np.float32(1.5) * f3)),
            np.float32(np.float32(np.float32(1) - np.float32(np.float32(2.5) * f2)) + np.float32(np.float32(1.5) * f3)),
            np.float32(np.float32(np.float32(-h * f) + f2) - np.float32(h * f3)),
        ]
    from fractions import Fraction
    rat = []
    for x in ws:
        fr = Fraction(float(x))
        rat.append((fr.numerator * (1 << 64) // fr.denominator, 64))
    return quantize_sum(rat, cbits)


def sat(v, bits):
    lo, hi = -(1 << (bits - 1)), (1 << (bits - 1)) - 1
    return np.clip(v, lo, hi)


def read_acc(x, w, fmt):
    """The accumulator of the read whose oldest frame is x[0] (x an array of rows)."""
    sbits, cbits, pre, word = FORMATS[fmt]
    acc = np.zeros(x.shape[1], dtype=object)
    for j, wj in enumerate(w):
        p = x[j].astype(object) * wj
        acc = acc + (p >> pre if pre else p)
    return acc


def finalize(acc, fmt):
    sbits, cbits, pre, word = FORMATS[fmt]
    shift = cbits - pre  # Q(s + c - pre) to Q(s)
    return sat((acc + (1 << (shift - 1))) >> shift, word)


def run(fmt, read, weights, level_db, frames=4096, seeds=64, fade=None):
    """Errors in units of the format's last bit, against double, over random fractions."""
    sbits, cbits, pre, word = FORMATS[fmt]
    unit = float(1 << sbits)
    rng = np.random.default_rng(7)
    taps = TAPS[read]
    errs, clipped = [], 0
    amp = 10 ** (level_db / 20)
    for s in range(seeds):
        q = int(rng.integers(0, 1 << 32))
        f32 = np.float32(q / 2 ** 32)
        if f32 >= 1:
            f32 = np.float32(np.nextafter(np.float32(1), np.float32(0)))
        xr = rng.uniform(-amp, amp, frames + taps)
        x = np.round(xr * unit).astype(np.int64)
        x = sat(x, word)
        rows = np.array([x[j:j + frames] for j in range(taps)])
        if weights == "cpp":
            w = weights_cpp(read, q)
            fd = q / 2 ** 32
        elif weights == "int":
            w = weights_int(read, q, cbits)
            fd = q / 2 ** 32
        else:
            w = weights_float(read, f32, cbits)
            fd = float(f32)
        wd = weights_exact(read, fd)
        ref = sum(rows[j].astype(float) * wd[j] for j in range(taps))
        if fade is None:
            y = finalize(read_acc(rows, w, fmt), fmt).astype(float)
        else:
            # a fade from the read at the fraction to the truncated read of the same frames, at frame k
            L, k, mode = fade[:3]
            gain = fade[3] if len(fade) > 3 else "exact"
            g = k * ((1 << 32) // L) if gain == "step" else (k << 32) // L
            gd = k / L
            b_rows = rows[taps - 2:taps - 1] if read == "hermite" else rows[taps - 1:taps]
            yb_ref = b_rows[0].astype(float)
            ref = ref + gd * (yb_ref - ref)
            if mode == "two":
                ya = finalize(read_acc(rows, w, fmt), fmt).astype(object)
                yb = b_rows[0].astype(object)
                d = (yb - ya) * g
                y = (ya + ((d + (1 << 31)) >> 32)).astype(float)
            else:
                acc = read_acc(rows, w, fmt)
                shift = cbits - pre
                accb = b_rows[0].astype(object) << shift
                d = (accb - acc) * g
                y = finalize(acc + (d >> 32), fmt).astype(float)  # the product floored, as the stage does
        lo, hi = -(1 << (word - 1)), (1 << (word - 1)) - 1
        inside = (ref >= lo) & (ref <= hi)
        clipped += int(np.sum(~inside))
        errs.append((y - ref)[inside])
    e = np.concatenate(errs)
    rms_db = 20 * np.log10(np.sqrt(np.mean(e ** 2)) / unit)
    return np.max(np.abs(e)), rms_db, clipped


def chosen():
    """The design as chosen: Q1.30 weights made by weights_cpp, sums exact, one rounding."""
    print("As chosen: weights_cpp in Q1.30, sums exact, one rounding; 64 fractions x 4096 frames:")
    print(f"{'format':6} {'read':8} {'level':>6} {'max err (LSB)':>14} {'rms err (dB re 1.0)':>20} {'clipped':>8}")
    for name, fmt in (("q15", "q15_fine"), ("q31", "q31_exact"), ("q4_27", "q4_27_exact")):
        for read in ("linear", "hermite"):
            for level in (-1.0, -6.0):
                m, r, c = run(fmt, read, "cpp", level)
                print(f"{name:6} {read:8} {level:6g} {m:14.3f} {r:20.1f} {c:8d}")
    print()
    print("Faded once, the gain exact, Hermite at the fraction to the truncated read, noise to -1 dBFS:")
    print(f"{'format':6} {'L':>6} {'k':>6} {'max err (LSB)':>14} {'rms err (dB re 1.0)':>20}")
    for name, fmt in (("q15", "q15_fine"), ("q31", "q31_exact"), ("q4_27", "q4_27_exact")):
        for L in (1000, 48000):
            for k in (1, L // 3, L // 2, L - 1):
                m, r, c = run(fmt, "hermite", "cpp", -1.0, frames=1024, seeds=16, fade=(L, k, "one"))
                print(f"{name:6} {L:6d} {k:6d} {m:14.3f} {r:20.1f}")


def main():
    print("At rest, noise uniform to -1 dBFS (1.0 for Q4.27), 64 fractions x 4096 frames:")
    print(f"{'format':8} {'read':8} {'weights':7} {'max err (LSB)':>14} {'rms err (dB re 1.0)':>20} {'clipped':>8}")
    for fmt in ("q15", "q15_fine", "q31", "q4_27"):
        for read in ("linear", "hermite"):
            for w in ("int", "float"):
                m, r, c = run(fmt, read, w, -1.0)
                print(f"{fmt:8} {read:8} {w:7} {m:14.3f} {r:20.1f} {c:8d}")
    print()
    print("Hermite with noise to +0 dBFS: the frames whose double read passes the rail")
    for fmt in ("q15", "q31"):
        m, r, c = run(fmt, "hermite", "int", 0.0)
        print(f"{fmt:8} clipped {c} of {64 * 4096} frames; elsewhere max err {m:.3f} LSB")
    print()
    for level in (-1.0, -6.0):
        print(f"A fade of 4096 frames from Hermite at the fraction to the truncated read, at frame k, noise to {level:g} dBFS,")
        print("integer weights, rounding each read and the fade (two) or the fade's sum once (one):")
        print(f"{'format':8} {'k':>5} {'mode':4} {'max err (LSB)':>14} {'rms err (dB re 1.0)':>20}")
        for fmt in ("q15", "q15_fine", "q31"):
            for k in (1, 1365, 2048, 4095):
                for mode in ("two", "one"):
                    m, r, c = run(fmt, "hermite", "int", level, frames=1024, seeds=16, fade=(4096, k, mode))
                    print(f"{fmt:8} {k:5d} {mode:4} {m:14.3f} {r:20.1f}")
        print()
    print("The fade's gain at frame k of L: k floor(2^32 / L) (step) or floor(k 2^32 / L) (exact), Hermite")
    print("faded once, q31, noise to -6 dBFS:")
    print(f"{'L':>6} {'k':>6} {'gain':5} {'max err (LSB)':>14}")
    for L in (1000, 48000):
        for k in (L // 3, L - 1):
            for gain in ("step", "exact"):
                m, r, c = run("q31", "hermite", "int", -6.0, frames=1024, seeds=8, fade=(L, k, "one", gain))
                print(f"{L:6d} {k:6d} {gain:5} {m:14.3f}")


if __name__ == "__main__":
    import sys
    chosen() if sys.argv[1:] == ["chosen"] else main()
