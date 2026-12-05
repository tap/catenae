# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/third-band, CT's fourth part): reads count_m4f.py's counts of the
# library's own stage by 3.
#
#   python3 analyse_library_counts.py [counts_library_m4f.json [counts_m4f.json]]
#
# A count is ratchet instructions on the Cortex-M4F for one call of 32 stereo frames of the
# scenario's lower rate, the mean of 200 calls from rest; a frame's is that over 32. Beside each
# variant of `iir_down3` and `iir_up3` at divisor 1: the FIR `down3` or `up3` and the
# exploration's skeleton, from the exploration's own counts; and the library's near-linear
# half-band beside the FIR by 2, the relation Q6 takes the near-linear stage by 3 to be a sibling
# of.

import json
import sys

PROFILES = ["super_economy", "economy", "balanced", "transparent"]
FRAMES = 32


def main():
    new = json.load(open(sys.argv[1] if len(sys.argv) > 1 else "counts_library_m4f.json"))
    old = json.load(open(sys.argv[2] if len(sys.argv) > 2 else "counts_m4f.json"))
    print("Instructions a frame of the lower rate (stereo), M4F, and each stage's share of its FIR's.\n")
    print("| Format | Profile | | FIR by 3 | Skeleton | Nonlinear | Near-linear | FIR by 2 | Near-linear half-band |")
    print("|---|---|---|---|---|---|---|---|---|")
    for fmt in ("f32", "q15"):
        for profile in PROFILES:
            for direction in ("down", "up"):
                fir = old[f"go_fir_{direction}3_{profile}_{fmt}"]["mean"] / FRAMES
                skeleton = old[f"go_iir_{direction}3_{profile}_{fmt}"]["mean"] / FRAMES
                nonlinear = new[f"lib_nonlinear_{direction}3_{profile}_{fmt}"]["mean"] / FRAMES
                near = new[f"lib_near_linear_{direction}3_{profile}_{fmt}"]["mean"] / FRAMES
                fir2 = new[f"lib_fir_{direction}2_{profile}_{fmt}"]["mean"] / FRAMES
                near2 = new[f"lib_near_linear_{direction}2_{profile}_{fmt}"]["mean"] / FRAMES
                print(f"| {fmt} | {profile} | {direction} | {fir:.1f} | {skeleton:.1f} | {nonlinear:.1f}: "
                      f"{nonlinear / fir:.3f} | {near:.1f}: {near / fir:.3f} | {fir2:.1f} | {near2:.1f}: "
                      f"{near2 / fir2:.3f} |")


if __name__ == "__main__":
    main()
