#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What the crossover costs at MinSizeRel with its section always inlined, beside the sketch's records.

    inlined.py WORK KEY...      reads WORK/inlined-KEY.json, which longer.sh counted, and the sketch's
                                small-KEY.json and counts-KEY.json of as_audited/bench/out
"""
import json
import pathlib
import sys

BENCH = pathlib.Path(__file__).resolve().parent.parent / "as_audited" / "bench" / "out"
FRAMES = 64000


def read(path, key):
    rows = json.loads(path.read_text())
    return rows[key]


def main():
    work = pathlib.Path(sys.argv[1])
    print("The static crossover, stereo, float, its design hidden: instructions a frame less the harness, at MinSizeRel as\n"
          "the sketch has it, there with the section always inlined, and at Release; and whether every row's checksum is one")
    for key in sys.argv[2:]:
        small = read(BENCH / f"small-{key}.json", key)
        inlined = read(work / f"inlined-{key}.json", key)
        release = read(BENCH / f"counts-{key}.json", key)
        same = all(inlined[row]["checksum"] == small[row]["checksum"] for row in small)
        print(f"  {key}: {len(small)} rows, checksums {'the same' if same else 'DIFFER'}")
        for bands, order in ((2, 4), (3, 4), (4, 4), (5, 4), (8, 4), (2, 8), (3, 8)):
            row = f"xo_steps_b{bands}_o{order}_n64"
            net = [(rows[row]["insns"] - rows["harness_n64"]["insns"]) / FRAMES for rows in (small, inlined, release)]
            print(f"    {bands} bands LR{order}: {net[0]:7.1f} {net[1]:7.1f} {net[2]:7.1f}   "
                  f"{net[0] / net[2]:.2f} times Release, inlined {net[1] / net[2]:.2f}")


if __name__ == "__main__":
    main()
