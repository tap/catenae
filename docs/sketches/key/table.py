#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the key sketch's counts as docs/design/key.md's tables: instructions a stereo frame
(the mean call over 64), on each key that has a counts_<key>.json beside this script; then, on
each key, the workloads that wrote the same bits, by their checksums.

  python3 docs/sketches/key/table.py
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon"]

TABLES = [
    ("1. A keyed compressor and expander in float, against the library's compressor", [
        ("comp", "the library's compressor<float, 2>"),
        ("comp_sketch", "the sketch's, detect::input<>"),
        ("comp_key1", "detect::key<1>"),
        ("comp_key2", "detect::key<2>"),
        ("comp_key1_held", "detect::key<1>, run_held (a flush)"),
        ("exp", "the library's expander<float, 2>"),
        ("exp_sketch", "the sketch's expander, detect::input<>"),
        ("exp_key1", "the sketch's expander, detect::key<1>"),
    ]),
    ("2. A filter over the detector's copy", [
        ("comp", "the library's compressor<float, 2>"),
        ("comp_deess", "detect::input<biquad<float, 2>>"),
        ("comp_key1_hp", "detect::key<1, biquad<float, 1>>"),
        ("comp_key1_hp_held", "the same, run_held (a flush)"),
        ("comp_q31", "the library's compressor<q31, 2>"),
        ("comp_q31_deess", "q31, detect::input<biquad<q4_27, 2>>"),
    ]),
    ("3. Fixed point, and the leveler", [
        ("comp_q15", "the library's compressor<q15, 2>"),
        ("comp_q15_key1", "q15, detect::key<1>"),
        ("comp_q31", "the library's compressor<q31, 2>"),
        ("comp_q31_key1", "q31, detect::key<1>"),
        ("agc", "the library's agc<float, 2>"),
        ("agc_key1", "agc<float, 2> keyed by one channel"),
        ("agc_key2", "agc<float, 2> keyed by two channels"),
        ("agc_q31", "the library's agc<q31, 2>"),
        ("agc_q31_key1", "agc<q31, 2> keyed by one channel"),
        ("agc_q31_key2", "agc<q31, 2> keyed by two channels"),
        ("agc_q15", "the library's agc<q15, 2>"),
        ("agc_q15_key1", "agc<q15, 2> keyed by one channel"),
        ("exp_q31", "the library's expander<q31, 2>"),
        ("exp_q31_key1", "q31's expander, detect::key<1>"),
    ]),
    ("4. Through a chain: a call of 64 frames", [
        ("comp", "compressor<float, 2>, run bare"),
        ("comp_chain", "the same in a chain, process()"),
        ("comp_key1", "detect::key<1>, run bare"),
        ("comp_key1_chain", "the same in a chain, process(..., key<K>(k))"),
    ]),
]


def main():
    counts = {}
    for k in KEYS:
        path = os.path.join(HERE, f"counts_{k}.json")
        if os.path.exists(path):
            counts[k] = json.load(open(path))
    keys = [k for k in KEYS if k in counts]
    for title, rows in TABLES:
        print(title)
        print(f"  {'':44s}" + "".join(f"{k:>11s}" for k in keys))
        chain = title.startswith("4.")
        for name, label in rows:
            cells = []
            for k in keys:
                mean = counts[k][name]["mean"]
                cells.append(f"{mean:11.1f}" if chain else f"{mean / 64:11.1f}")
            print(f"  {label:44s}" + "".join(cells))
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
    print()


if __name__ == "__main__":
    main()
