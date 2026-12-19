#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the taps sketch's counts as docs/design/taps.md's tables, from the counts_<key>.json
beside this script: instructions a frame (the mean call over 64; packets on Hexagon), the two
orders of the loop for each read, what each thing adds, and the worst calls.

  python3 docs/sketches/taps/table.py

The order a row is counted in is the one the design chooses for its read: a truncated and a
linear read frame by frame, a Hermite read tap by tap.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon"]
FRAMES = 64
F, T = "_byframe", "_bytap"

# (workload, label), each in its read's chosen order
ROWS = [
    ("taps1_rest" + T, "1 tap at rest"),
    ("taps8_rest_trunc" + F, "8 taps at rest, truncated"),
    ("taps8_rest_linear" + F, "8 taps at rest, linear"),
    ("taps8_rest" + T, "8 taps at rest, Hermite"),
    ("taps16_rest" + T, "16 taps at rest"),
    ("taps8_rest_stereo" + T, "8 taps at rest, stereo in"),
    ("lines8_trunc", "8 `delay_line`, a line each, truncated"),
    ("lines8_linear", "8 `delay_line`, a line each, linear"),
    ("lines8", "8 `delay_line`, a line each, Hermite"),
    ("taps8_mix" + T, "8 taps, then `mix` to 2 channels"),
    ("taps8_summed" + T, "8 taps summed inside to 2"),
    ("taps1_glide" + T, "1 tap gliding"),
    ("taps8_one_glide" + T, "8 taps, 1 gliding"),
    ("taps8_glide_trunc" + F, "8 taps, all gliding, truncated"),
    ("taps8_glide_linear" + F, "8 taps, all gliding, linear"),
    ("taps8_glide" + T, "8 taps, all gliding, Hermite"),
    ("taps8_retime" + T, "8 taps, a new time for each before every call"),
]

PAIRS = [
    ("taps8_rest_trunc", "8 at rest, truncated"),
    ("taps8_rest_linear", "8 at rest, linear"),
    ("taps8_rest", "8 at rest, Hermite"),
    ("taps16_rest", "16 at rest"),
    ("taps1_rest", "1 at rest"),
    ("taps8_rest_stereo", "8 at rest, stereo in"),
    ("taps8_mix", "8 at rest, then `mix`"),
    ("taps8_summed", "8 at rest, summed inside"),
    ("taps8_glide_trunc", "8 gliding, truncated"),
    ("taps8_glide_linear", "8 gliding, linear"),
    ("taps8_glide", "8 gliding, Hermite"),
    ("taps1_glide", "1 gliding"),
    ("taps8_one_glide", "8 taps, 1 gliding"),
    ("taps8_retime", "8 taps, a new time each call"),
]


def head(first, keys):
    print(f"| {first} | " + " | ".join(keys) + " |")
    print("|---|" + "---:|" * len(keys))


def main():
    counts = {k: json.load(open(os.path.join(HERE, f"counts_{k}.json"))) for k in KEYS
              if os.path.exists(os.path.join(HERE, f"counts_{k}.json"))}
    keys = [k for k in KEYS if k in counts]

    def mean(k, name):
        return counts[k][name]["mean"] / FRAMES

    head("A frame, `float`", keys)
    for name, label in ROWS:
        print(f"| {label} | " + " | ".join(f"{mean(k, name):.1f}" for k in keys) + " |")
    print()

    head("Tap by tap over frame by frame", keys)
    for name, label in PAIRS:
        print(f"| {label} | " + " | ".join(f"{100.0 * (mean(k, name + T) - mean(k, name + F)) / mean(k, name + F):+.1f} %"
                                           for k in keys) + " |")
    print()
    head("A frame, each order", keys)
    for name, label in PAIRS:
        print(f"| {label}, frame by frame | " + " | ".join(f"{mean(k, name + F):.1f}" for k in keys) + " |")
        print(f"| {label}, tap by tap | " + " | ".join(f"{mean(k, name + T):.1f}" for k in keys) + " |")
    pairs_same = all(counts[k][n + F]["checksum"] == counts[k][n + T]["checksum"] for k in keys for n, _ in PAIRS)
    mix_same = all(counts[k]["taps8_mix" + o]["checksum"] == counts[k]["taps8_summed" + o]["checksum"]
                   for k in keys for o in (F, T))
    total = len(counts[keys[0]])
    one = sum(1 for n in counts[keys[0]] if len({counts[k][n]["checksum"] for k in keys}) == 1)
    apart = {k: sum(1 for n in counts[k] if counts[k][n]["checksum"] != counts["m4f"][n]["checksum"]) for k in keys}
    print()
    print("Each pair of orders prints one checksum on every key." if pairs_same else "A PAIR OF ORDERS' CHECKSUMS DIFFER.")
    print("The mix after and the sum inside print one checksum on every key." if mix_same
          else "The mix after and the sum inside print different checksums.")
    print(f"Of {total} workloads {one} print one checksum on all the keys; against the M4F's, "
          + ", ".join(f"{k} differs on {n}" for k, n in apart.items() if k != "m4f")
          + " (a key fuses a multiply-add or does not, at the compiler's default).")
    print()

    head("What it adds, a frame", keys)
    derived = [
        ("a Hermite tap at rest, tap by tap (16 taps less 8, over 8)", lambda k: (mean(k, "taps16_rest" + T) - mean(k, "taps8_rest" + T)) / 8),
        ("the same, frame by frame", lambda k: (mean(k, "taps16_rest" + F) - mean(k, "taps8_rest" + F)) / 8),
        ("a tap of eight, Hermite, tap by tap (8 taps, over 8)", lambda k: mean(k, "taps8_rest" + T) / 8),
        ("a `delay_line` of eight, Hermite (8 lines, over 8)", lambda k: mean(k, "lines8") / 8),
        ("a Hermite tap's glide, tap by tap (8 gliding less 8 at rest, over 8)", lambda k: (mean(k, "taps8_glide" + T) - mean(k, "taps8_rest" + T)) / 8),
        ("a linear tap's glide, frame by frame", lambda k: (mean(k, "taps8_glide_linear" + F) - mean(k, "taps8_rest_linear" + F)) / 8),
        ("a truncated tap's glide, frame by frame", lambda k: (mean(k, "taps8_glide_trunc" + F) - mean(k, "taps8_rest_trunc" + F)) / 8),
        ("the `mix` of 8 to 2, tap by tap (8 taps and `mix`, less 8 taps)", lambda k: mean(k, "taps8_mix" + T) - mean(k, "taps8_rest" + T)),
        ("summing inside, tap by tap (summed, less 8 taps)", lambda k: mean(k, "taps8_summed" + T) - mean(k, "taps8_rest" + T)),
        ("summing inside, frame by frame", lambda k: mean(k, "taps8_summed" + F) - mean(k, "taps8_rest" + F)),
        ("taking up eight new times (retime less gliding, tap by tap)", lambda k: mean(k, "taps8_retime" + T) - mean(k, "taps8_glide" + T)),
    ]
    for label, f in derived:
        print(f"| {label} | " + " | ".join(f"{f(k):.1f}" for k in keys) + " |")
    print()

    head("8 `delay_line` over the multitap in its order", keys)
    for read, lines, taps in [("truncated", "lines8_trunc", "taps8_rest_trunc" + F), ("linear", "lines8_linear", "taps8_rest_linear" + F),
                              ("Hermite", "lines8", "taps8_rest" + T)]:
        print(f"| {read} | " + " | ".join(f"{100.0 * (mean(k, lines) - mean(k, taps)) / mean(k, taps):+.1f} %" for k in keys) + " |")
    print()

    head("The worst call of 64 frames, a frame of it", keys)
    for name, label in [("taps8_rest_trunc" + F, "8 taps at rest, truncated"), ("taps8_rest_linear" + F, "8 taps at rest, linear"),
                        ("taps8_rest" + T, "8 taps at rest, Hermite"), ("taps8_glide" + T, "8 taps, all gliding, Hermite"),
                        ("taps8_retime" + T, "8 taps, a new time for each before every call")]:
        print(f"| {label} | " + " | ".join(f"{counts[k][name]['worst'] / FRAMES:.1f}" for k in keys) + " |")
    print()
    head("A call", keys)
    print("| a design of 8 Hermite taps made from its spec | " + " | ".join(f"{counts[k]['design8']['mean']:.0f}" for k in keys) + " |")


if __name__ == "__main__":
    main()
