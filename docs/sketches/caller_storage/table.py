#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the caller-storage sketch's counts as docs/design/caller_storage.md's tables:
instructions a frame (the mean call over 64; packets on Hexagon), on each key that has a
counts_<key>.json beside this script; the worst call of a fade; the reset of a backing; then, on
each key, the workloads that wrote the same bits, by their checksums.

  python3 docs/sketches/caller_storage/table.py
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon"]
FRAMES = 64
BACKING_VALUES = 2 * 96_003  # reset_2s: a stereo line of 2 s at 48 kHz and Hermite's reach

TABLES = [
    ("1. A frame at rest, stereo float unless it says mono", "mean", [
        ("delay_fixed", "the library's delay<float, 2, 4800>"),
        ("trunc_rest", "truncated"),
        ("linear_rest", "linear"),
        ("hermite_rest", "Hermite, fixed weights (D1)"),
        ("hermite_horner_rest", "Hermite in the Horner form"),
        ("trial_delay", "the trial's delay_line, Hermite"),
        ("hermite_rest_mono", "Hermite, mono"),
    ]),
    ("2. A frame in a crossfade", "mean", [
        ("trunc_fade2", "truncated, two reads"),
        ("trunc_fade3", "truncated, three reads"),
        ("linear_fade2", "linear, two reads"),
        ("linear_fade3", "linear, three reads"),
        ("hermite_fade2", "Hermite, two reads"),
        ("hermite_fade3", "Hermite, three reads"),
        ("hermite_fade3_mono", "Hermite, three reads, mono"),
    ]),
    ("3. The worst call of 64 frames, a frame of it", "worst", [
        ("hermite_rest", "Hermite at rest"),
        ("hermite_fade2", "Hermite, two reads"),
        ("hermite_fade3", "Hermite, three reads"),
    ]),
]


def main():
    counts = {}
    for k in KEYS:
        path = os.path.join(HERE, f"counts_{k}.json")
        if os.path.exists(path):
            with open(path) as f:
                counts[k] = json.load(f)
    keys = [k for k in KEYS if k in counts]
    for title, field, rows in TABLES:
        print(title)
        print(f"  {'':40s}" + "".join(f"{k:>11s}" for k in keys))
        for name, label in rows:
            print(f"  {label:40s}" + "".join(f"{counts[k][name][field] / FRAMES:11.1f}" for k in keys))
        print()
    print("4. The reset of a stereo backing of 2 s at 48 kHz (192,006 values)")
    print(f"  {'':40s}" + "".join(f"{k:>11s}" for k in keys))
    print(f"  {'the call':40s}" + "".join(f"{counts[k]['reset_2s']['mean']:11.0f}" for k in keys))
    print(f"  {'a value':40s}" + "".join(f"{counts[k]['reset_2s']['mean'] / BACKING_VALUES:11.2f}" for k in keys))
    print()
    print("5. The workloads that wrote the same bits (each line one checksum)")
    for k in keys:
        groups = {}
        for name, record in sorted(counts[k].items()):
            groups.setdefault(record.get("checksum", "?"), []).append(name)
        print(f"  {k}")
        for checksum, names in sorted(groups.items(), key=lambda item: item[1]):
            if len(names) > 1:
                print(f"    {checksum}  {' '.join(names)}")
    sums = {name: {counts[k][name]["checksum"] for k in keys} for name in counts[keys[0]]}
    differing = [name for name, s in sorted(sums.items()) if len(s) != 1]
    print(f"  every workload's checksum the same on every key: {'yes' if not differing else differing}")
    print()


if __name__ == "__main__":
    main()
