#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the taps sketch's counts as docs/design/taps.md's tables: instructions a frame (the
mean call over 64; packets on Hexagon) on each key that has a counts_<key>.json beside this
script, then what a tap adds, and the worst call.

  python3 docs/sketches/taps/table.py
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon"]
FRAMES = 64

ROWS = [
    ("taps1_rest", "1 tap at rest"),
    ("taps8_rest_trunc", "8 taps at rest, truncated"),
    ("taps8_rest_linear", "8 taps at rest, linear"),
    ("taps8_rest", "8 taps at rest, Hermite"),
    ("taps16_rest", "16 taps at rest"),
    ("taps8_rest_stereo", "8 taps at rest, stereo in"),
    ("lines8", "8 delay_line, a line each"),
    ("taps8_mix", "8 taps, then mix to 2 channels"),
    ("taps8_summed", "8 taps summed inside to 2"),
    ("taps1_glide", "1 tap gliding"),
    ("taps8_one_glide", "8 taps, 1 gliding"),
    ("taps8_glide", "8 taps, all gliding"),
]

BY_TAP = [
    ("taps8_rest", "taps8_rest_bytap", "8 taps at rest"),
    ("taps16_rest", "taps16_rest_bytap", "16 taps at rest"),
    ("taps8_mix", "taps8_mix_bytap", "8 taps, then mix to 2 channels"),
    ("taps8_glide", "taps8_glide_bytap", "8 taps, all gliding"),
]


def main():
    counts = {}
    for key in KEYS:
        path = os.path.join(HERE, f"counts_{key}.json")
        if os.path.exists(path):
            counts[key] = json.load(open(path))
    keys = [k for k in KEYS if k in counts]
    print("| A frame, float | " + " | ".join(keys) + " |")
    print("|---|" + "---:|" * len(keys))
    for name, label in ROWS:
        print(f"| {label} | " + " | ".join(f"{counts[k][name]['mean'] / FRAMES:.1f}" for k in keys) + " |")
    print()
    print("| A frame, by frame and by tap | " + " | ".join(keys) + " |")
    print("|---|" + "---:|" * len(keys))
    for a, b, label in BY_TAP:
        print(f"| {label}, frame by frame | " + " | ".join(f"{counts[k][a]['mean'] / FRAMES:.1f}" for k in keys) + " |")
        print(f"| {label}, tap by tap | " + " | ".join(f"{counts[k][b]['mean'] / FRAMES:.1f}" for k in keys) + " |")
    print(f"| 8 delay_line, a line each | " + " | ".join(f"{counts[k]['lines8']['mean'] / FRAMES:.1f}" for k in keys) + " |")
    same = all(counts[k][a]["checksum"] == counts[k][b]["checksum"] for k in keys for a, b, _ in BY_TAP)
    print()
    print("The two orders print the same checksums on every key." if same else "THE TWO ORDERS' CHECKSUMS DIFFER.")
    print()
    print("| What it adds, a frame | " + " | ".join(keys) + " |")
    print("|---|" + "---:|" * len(keys))
    derived = [
        ("a Hermite tap at rest (16 taps less 8, over 8)", lambda c: (c["taps16_rest"]["mean"] - c["taps8_rest"]["mean"]) / 8),
        ("the same, tap by tap", lambda c: (c["taps16_rest_bytap"]["mean"] - c["taps8_rest_bytap"]["mean"]) / 8),
        ("a tap's glide (8 gliding less 8 at rest, over 8)", lambda c: (c["taps8_glide"]["mean"] - c["taps8_rest"]["mean"]) / 8),
        ("the same, tap by tap", lambda c: (c["taps8_glide_bytap"]["mean"] - c["taps8_rest_bytap"]["mean"]) / 8),
        ("the mix of 8 to 2 (8 taps and mix, less 8 taps)", lambda c: c["taps8_mix"]["mean"] - c["taps8_rest"]["mean"]),
        ("summing inside (summed, less 8 taps)", lambda c: c["taps8_summed"]["mean"] - c["taps8_rest"]["mean"]),
        ("8 lines over 8 taps on one frame by frame, times", None),
    ]
    for label, f in derived:
        if f is None:
            print(f"| {label} | " + " | ".join(f"{counts[k]['lines8']['mean'] / counts[k]['taps8_rest']['mean']:.2f}" for k in keys) + " |")
        else:
            print(f"| {label} | " + " | ".join(f"{f(counts[k]) / FRAMES:.1f}" for k in keys) + " |")
    print()
    print("| The worst call of 64 frames, a frame of it | " + " | ".join(keys) + " |")
    print("|---|" + "---:|" * len(keys))
    for name, label in [("taps8_rest", "8 taps at rest"), ("taps8_glide", "8 taps, all gliding")]:
        print(f"| {label} | " + " | ".join(f"{counts[k][name]['worst'] / FRAMES:.1f}" for k in keys) + " |")


if __name__ == "__main__":
    main()
