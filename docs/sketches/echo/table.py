#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the echo sketch's counts as docs/design/feedback_delay.md's tables: instructions a frame (the
mean call over 64; packets on Hexagon), on each key that has a counts_<key>.json beside this
script; the worst call; then, on each key, the workloads that wrote the same bits, by their
checksums.

  python3 docs/sketches/echo/table.py
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon"]
FRAMES = 64

TABLES = [
    ("1. A frame at rest, stereo float unless it says mono", "mean", [
        ("echo_rest_trunc", "truncated"),
        ("echo_rest_linear", "linear"),
        ("echo_rest", "Hermite"),
        ("echo_rest_mono", "Hermite, mono"),
        ("echo_no_loop", "Hermite, no loop stage"),
        ("echo_svf", "Hermite, svf's low-pass in the loop"),
        ("echo_rest_chunk8", "Hermite, chunk 8"),
        ("echo_rest_chunk64", "Hermite, chunk 64"),
        ("trial_echo", "the trial's delay_line, Hermite"),
    ]),
    ("2. A frame while the time or the levels move", "mean", [
        ("echo_glide", "Hermite, gliding"),
        ("echo_glide_mono", "Hermite, gliding, mono"),
        ("echo_ramp", "Hermite, feedback and mix ramping"),
        ("echo_control_trunc", "truncated, the time a control"),
        ("echo_control", "Hermite, the time a control"),
    ]),
    ("3. The worst call of 64 frames, a frame of it", "worst", [
        ("echo_rest", "Hermite at rest"),
        ("echo_glide", "Hermite, gliding"),
        ("echo_ramp", "Hermite, ramping"),
        ("echo_control", "Hermite, the time a control"),
        ("trial_echo", "the trial's delay_line"),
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
    print("4. Each image's .text, in bytes")
    print(f"  {'':40s}" + "".join(f"{k:>11s}" for k in keys))
    for name in ("echo_rest", "echo_glide", "echo_control", "trial_echo"):
        print(f"  {name:40s}" + "".join(f"{counts[k][name]['text']:11d}" for k in keys))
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
