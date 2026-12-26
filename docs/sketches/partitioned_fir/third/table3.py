#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the third header's counts beside the second sketch's, from the counts_<key>.json beside this
script (the first sketch's count.py writes them from a tree of pfir3_main.cpp's workloads) and the
second sketch's records, ../second/counts_<key>.json: instructions, and nothing else.

  python3 docs/sketches/partitioned_fir/third/table3.py [KEY ...]     host and m4f unless named

A workload counts 4,096 frames, 8 hops of 512, in callbacks of 64. "A frame" is the sum over the
callbacks counted, over 4,096; "the worst callback" is the largest single one, and which callback
of its hop it was (8 completes the hop). Every row is spread over the hop less a callback, 448
frames. A row "over none set" is the figure over the same header's row with no design set and the
same step or fade. Then the checksums: whether a workload prints the same on every key, and whether
it prints the second sketch's.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SECOND = os.path.join(os.path.dirname(HERE), "second")
FRAMES = 4096
PER = 8
SHAPES = [("mono", "one path, 0.5 s"), ("stereo", "true stereo, 0.5 s")]
ROWS = [("spread", "step, no design set", "spread"),
        ("step_spread_set1", "step, set before a hop's first callback", "spread"),
        ("step_spread_set4", "step, set before callback 4 of 8", "spread"),
        ("step_spread_setlast", "step, set before the completing callback", "spread"),
        ("fade_spread", "fade, no design set", "fade_spread"),
        ("fade_spread_set1", "fade, set before a hop's first callback", "fade_spread"),
        ("fade_spread_set4", "fade, set before callback 4 of 8", "fade_spread"),
        ("fade_spread_setlast", "fade, set before the completing callback", "fade_spread")]


def load(where, key):
    path = os.path.join(where, f"counts_{key}.json")
    return json.load(open(path)) if os.path.exists(path) else None


def cell(record):
    if record is None:
        return "not counted", None, None
    return record["worst"], (record["worst_call"] - 1) % PER + 1, record["total"] / FRAMES


def main():
    keys = sys.argv[1:] or ["host", "m4f"]
    third = {k: load(HERE, k) for k in keys}
    second = {k: load(SECOND, k) for k in keys}
    failed = 0
    for k in keys:
        if third[k] is None:
            print(f"`{k}`: third/counts_{k}.json is not there")
            failed += 1
            continue
        for shape, text in SHAPES:
            print(f"`{k}`, {text}, Hop 512, spread 448")
            print("| workload | second: worst callback | which | over none set | a frame | over none set "
                  "| third: worst callback | which | over none set | a frame | over none set "
                  "| third over second, worst | a frame |")
            print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
            for suffix, what, base in ROWS:
                name = f"{shape}_512_0s5_{suffix}"
                cells = []
                figures = []
                for counts in (second[k], third[k]):
                    record = counts.get(name) if counts else None
                    steady = counts.get(f"{shape}_512_0s5_{base}") if counts else None
                    if record is None or steady is None:
                        cells += ["not counted"] * 5
                        figures.append(None)
                        continue
                    worst, which, frame = cell(record)
                    steady_worst, _, steady_frame = cell(steady)
                    cells += [f"{worst:,}", str(which), f"{worst / steady_worst:.3f}", f"{frame:,.1f}",
                              f"{frame / steady_frame:.3f}"]
                    figures.append((worst, frame))
                if figures[0] and figures[1]:
                    cells += [f"{figures[1][0] / figures[0][0]:.3f}", f"{figures[1][1] / figures[0][1]:.3f}"]
                else:
                    cells += ["", ""]
                print(f"| {what} | " + " | ".join(cells) + " |")
            print()
    # The checksums.
    names = sorted({n for k in keys if third[k] for n in third[k]})
    same_keys = 0
    same_second = 0
    compared_second = 0
    for name in names:
        sums = {k: third[k][name]["checksum"] for k in keys if third[k] and name in third[k]}
        alike = len(set(sums.values())) == 1 and len(sums) == len([k for k in keys if third[k]])
        same_keys += 1 if alike else 0
        theirs = {k: second[k][name]["checksum"] for k in keys if second[k] and name in second[k]}
        if theirs:
            compared_second += 1
            same_second += 1 if all(sums.get(k) == v for k, v in theirs.items()) else 0
        print(f"{name}: " + ", ".join(f"{k} {v}" for k, v in sums.items())
              + ("" if alike else "  DIFFERS between keys")
              + ("" if not theirs or all(sums.get(k) == v for k, v in theirs.items())
                 else "  not the second sketch's: " + ", ".join(f"{k} {v}" for k, v in theirs.items())))
    print(f"\n{len(names)} workloads: {same_keys} print one checksum on every key counted ({', '.join(keys)}); "
          f"{same_second} of {compared_second} print the second sketch's")
    failed += len(names) - same_keys
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
