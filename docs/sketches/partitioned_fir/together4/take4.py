#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/partitioned_fir/together4): counts take4.cpp's images by
../exchange4/count4.py's way of counting.

    take4.py host BUILD_DIR
    take4.py m4f BUILD_DIR PLUGIN.so

Prints the mean and the most instructions of 1,000 calls, the brackets' own taken off.
"""
import concurrent.futures
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "exchange4"))
import count4  # noqa: E402

OPS = {1: "nothing waits", 2: "a design waits, set inside a hop",
       3: "the callback after, the hop not out", 4: "the last hop of the old design out"}
RULES = {(0, 0): "next hop, step", (0, 1): "next hop, fade",
         (1, 0): "first frame, step", (1, 1): "first frame, fade"}


def main():
    key, build = sys.argv[1:3]
    plugin = sys.argv[3] if len(sys.argv) > 3 else None
    wanted = [(op, *rule, ch) for op in [0, *OPS] for rule in RULES for ch in (1, 2)]
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        got = dict(zip(wanted, pool.map(
            lambda w: count4.count(key, f"{build}/take4_{w[0]}_{w[1]}_{w[2]}_{w[3]}", plugin),
            wanted)))
    print(f"{key}: take_into() over the stage, instructions a call, the mean and the most")
    print(f"{'':20s}{'':38s}{'1 path':>15s}{'4 paths':>15s}")
    for rule, name in RULES.items():
        for op, what in OPS.items():
            cells = ""
            for ch in (1, 2):
                calls0, total0, most0 = got[0, *rule, ch]
                calls, total, most = got[op, *rule, ch]
                if calls != 1000 or calls0 != 1000 or total0 != most0 * calls0:
                    sys.exit("a count is not of 1,000 calls")
                cells += f"{total / calls - most0:9.1f}{most - most0:6d}"
            print(f"{name:20s}{what:38s}{cells}")


if __name__ == "__main__":
    main()
