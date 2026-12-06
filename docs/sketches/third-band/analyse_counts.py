# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/third-band, E8 and E9): reads count_m4f.py's counts.
#
#   python3 analyse_counts.py [counts_m4f.json]
#
# A count is ratchet instructions on the Cortex-M4F for one call of 32 stereo frames of the
# scenario's lower rate, the mean of 200 calls from rest; a frame's is that over 32.
#
# E9: the skeleton by 3 at divisor 1 against the library's FIR `down3` and `up3`, bare and behind
# (ahead of, interpolating) the nonlinear guard band filter, against Q13's two thirds.
# E8: every order of the factors 6, 12 and 24, an order written from the high-rate end, summed over
# the four profiles in float and Q15; the half-band at a divisor the library has no design for (3, 6,
# 12) is stood in for by a library design of the same coefficient count (make_scenarios.py).
# Beside the counts, each order's multiplies a frame of the lowest rate, which the compiler's
# treatment of the constants does not move: a stage of n coefficients at design divisor d runs
# n d of them (designer_output.json's counts; the half-band's from tools/tablegen/iir_design.h).

import json
import sys

PROFILES = ["super_economy", "economy", "balanced", "transparent"]
FRAMES = 32
ORDERS = {6: ["32", "23"], 12: ["322", "232", "223"], 24: ["3222", "2322", "2232", "2223"]}


THIRD = {p: {} for p in PROFILES}
HALF = {70: {1: 4, 2: 2, 3: 2, 4: 2, 6: 1, 8: 1, 12: 1}, 120: {1: 8, 2: 4, 3: 3, 4: 3, 6: 3, 8: 2, 12: 2}}


def multiplies(order, profile):
    total = 0
    for i, ch in enumerate(order):
        below = 1
        for c in order[i + 1:]:
            below *= int(c)
        n = THIRD[profile][below] if ch == "3" else HALF[120 if profile == "transparent" else 70][below]
        total += n * below
    return total


def new_divisors(order):
    # The divisor of each stage by 2: the product of the factors below it.
    out = []
    for i, ch in enumerate(order):
        below = 1
        for c in order[i + 1:]:
            below *= int(c)
        if ch == "2" and below not in (1, 2, 4, 8):
            out.append(below)
    return out


def main():
    counts = json.load(open(sys.argv[1] if len(sys.argv) > 1 else "counts_m4f.json"))
    get = lambda name: counts[name]["mean"]
    for d in json.load(open("designer_output.json")):
        THIRD[d["profile"]][d["divisor"]] = len(d["coefficients"])
    print("E9. Instructions a frame of the lower rate (stereo), M4F; the skeleton's share of the FIR's.")
    print("    bar: at most 0.667\n")
    print("    %-13s %-4s %-4s %9s %9s %9s   %6s %6s   %s" % (
        "profile", "dir", "fmt", "FIR", "IIR", "IIR+guard", "bare", "guard", "worst call, guard / FIR"))
    worst = (0.0, "")
    for profile in PROFILES:
        for direction in ("down", "up"):
            for fmt in ("f32", "q15"):
                key = "%s3_%s_%s" % (direction, profile, fmt)
                fir, iir, guard = get("go_fir_" + key), get("go_iir_" + key), get("go_iirguard_" + key)
                call = counts["go_iirguard_" + key]["worst"] / counts["go_fir_" + key]["worst"]
                print("    %-13s %-4s %-4s %9.1f %9.1f %9.1f   %6.3f %6.3f   %6.3f" % (
                    profile, direction, fmt, fir / FRAMES, iir / FRAMES, guard / FRAMES, iir / fir, guard / fir, call))
                worst = max(worst, (guard / fir, key))
    print("\n    the largest share with the guard band filter: %.3f at %s" % worst)

    print("\nE8. Each order's instructions a frame of the lowest rate, summed over the four profiles,")
    print("    float + Q15; the cheapest marked. new: divisors it needs a half-band design at.\n")
    for direction in ("down", "up"):
        for factor, orders in ORDERS.items():
            rows = []
            for order in orders:
                f32 = sum(get("cas_%s%d_%s_%s_f32" % (direction, factor, order, p)) for p in PROFILES) / FRAMES
                q15 = sum(get("cas_%s%d_%s_%s_q15" % (direction, factor, order, p)) for p in PROFILES) / FRAMES
                per = ["%7.1f/%7.1f" % (get("cas_%s%d_%s_%s_f32" % (direction, factor, order, p)) / FRAMES,
                                        get("cas_%s%d_%s_%s_q15" % (direction, factor, order, p)) / FRAMES)
                       for p in PROFILES]
                rows.append((f32 + q15, order, f32, q15, per, [multiplies(order, p) for p in PROFILES]))
            best = min(rows)[0]
            for total, order, f32, q15, per, mults in rows:
                print("    %-4s by %-2d  %-4s  float %8.1f  Q15 %8.1f  sum %8.1f %s %5.1f%%  new: %-8s  multiplies %-12s %3d | %s" % (
                    direction, factor, order, f32, q15, total, "<-" if total == best else "  ",
                    100.0 * (total / best - 1.0), ",".join(str(d) for d in new_divisors(order)) or "none",
                    "/".join(str(m) for m in mults), sum(mults), "  ".join(per)))
            print()


main()
