# Copyright 2026 Timothy Place
#
# Throwaway evidence for P1. Reads the counts that scripts/icount.py --record wrote for the
# sketch's workloads (measure_q15_32.sh) and prints the instructions a frame, a channel and a
# section: the whole run's count over 64,000 frames, 2 channels and the stage's sections, as
# bench/README.md divides the ratchet's; then the same with the harness's own count taken off
# (sketch_icount_harness: the input made and hashed, no filter). And how far the 32-bit kernel's
# count moves with its headroom.
#
#   python3 tables.py counted-m4-softfp.json [counted-m4f.json ...]
import json
import sys

FRAMES, CHANNELS = 64000, 2
KEYS = ["m4-softfp", "m4f", "m33", "m55"]


def main() -> int:
    counted = {}
    for path in sys.argv[1:]:
        with open(path) as f:
            counted.update(json.load(f))
    for key in [k for k in KEYS if k in counted] + [k for k in counted if k not in KEYS]:
        runs = {name: v["insns"] for name, v in counted[key].items()}
        harness = runs.get("harness", 0)
        print(f"== {key}: instructions a frame, a channel and a section (the whole run; net of the harness's "
              f"{harness / (FRAMES * CHANNELS):.2f} a frame and a channel)")
        print(f"  {'':<14}" + "".join(f"{f'{m} {n}':>18}" for m in ("steady", "ramp") for n in (1, 2, 4)))

        def cell(name: str, sections: int) -> str:
            if name not in runs:
                return f"{'-':>18}"
            whole = runs[name] / (FRAMES * CHANNELS * sections)
            net = (runs[name] - harness) / (FRAMES * CHANNELS * sections)
            return f"{f'{whole:.2f} ({net:.2f})':>18}"

        for h in range(4, 9):
            print(f"  {f'32-bit H {h}':<14}" + "".join(cell(f"q15_32_{'ramp_' if m else ''}h{h}_{n}", n)
                                                    for m in (0, 1) for n in (1, 2, 4)))
        print(f"  {'64-bit q15':<14}" + "".join(cell(f"q15_64_{'ramp_' if m else ''}{n}", n)
                                                for m in (0, 1) for n in (1, 2, 4)))
        print(f"  {'biquad q15':<14}" + cell("biquad_q15", 2) + "   (butterworth<q15, 2, 4>: two sections, steady)")
        moved, ratio = [], []
        for m in ("", "ramp_"):
            for n in (1, 2, 4):
                at = [runs[f"q15_32_{m}h{h}_{n}"] for h in range(4, 9) if f"q15_32_{m}h{h}_{n}" in runs]
                if not at:
                    continue
                label = f"{'ramp' if m else 'steady'} {n}"
                moved.append(f"{label} {max(at) - min(at)}")
                wide = runs.get(f"q15_64_{m}{n}")
                if wide is not None:
                    ratio.append(f"{label} {(wide - harness) / (min(at) - harness):.2f}")
        print(f"  the 32-bit kernel's whole run, the largest less the smallest over H 4 to 8: {', '.join(moved)}")
        print(f"  the 64-bit q15 stage over the 32-bit kernel at its fewest, net of the harness: {', '.join(ratio)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
