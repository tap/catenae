#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints bank/small.sh's counts: WORK/inlined-KEY.json beside WORK/left-KEY.json, and Release's records.

    small.py WORK KEY...
"""
import json
import pathlib
import sys

OUT = pathlib.Path(__file__).resolve().parent / "out"
FRAMES = 64000
ROWS = [
    ("the static form, 10 bands of 1 section", "bank_static_10x1_f32"),
    ("the static form, 31 bands of 3", "bank_static_31x3_f32"),
    ("the ramping form at rest, 10 of 1", "bank_resting_10x1_f32"),
    ("the ramping form at rest, 31 of 3", "bank_resting_31x3_f32"),
    ("a frame of a ramp, 10 of 1", "bank_running_10x1_f32"),
    ("a frame of a ramp, 31 of 3", "bank_running_31x3_f32"),
]


def rows_of(path, key):
    record = json.loads(path.read_text())
    return record.get(key, record)


def main():
    work = pathlib.Path(sys.argv[1])
    print("Instructions a mono frame, calls of 64 frames, at MinSizeRel: a section's frame and a ramp's word left to\n"
          "the compiler, always inlined as the header has them, and the same at Release (bank/out/icount-KEY.json);\n"
          "and whether the rows' checksums are the same. A workload is built with the compiler's own contraction, so on\n"
          "a core with a fused multiply-add a Release row may round apart from an -Os one")
    for key in sys.argv[2:]:
        left = rows_of(work / f"left-{key}.json", key)
        inlined = rows_of(work / f"inlined-{key}.json", key)
        release = rows_of(OUT / f"icount-{key}.json", key)
        same = all(left[r]["checksum"] == inlined[r]["checksum"] for r in inlined)
        apart = [r for r in inlined if inlined[r]["checksum"] != release[r]["checksum"]]
        print(f"  {key}: {len(inlined)} rows, the first two's checksums {'the same' if same else 'DIFFER'}, "
              f"Release's {'the same' if not apart else 'the same but ' + ', '.join(apart)}")
        for title, row in ROWS:
            a, b, c = (rows[row]["insns"] / FRAMES for rows in (left, inlined, release))
            print(f"    {title:40} {a:9.1f} {b:9.1f} {c:9.1f}   {a / b:.2f} times inlined")
        if not same:
            return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
