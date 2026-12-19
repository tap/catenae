#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints docs/design/taps.md's table of line.patch's counts: on each key, how many of the two
stages' 25 ratchet rows there are, how many print the checksum they printed before the patch, and
the largest move in instructions (packets on Hexagon) and the largest fall and rise of a row's
count, from line_counts/.

  python3 docs/sketches/taps/line_table.py
"""
import json
import os

HERE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "line_counts")
KEYS = ["host", "m4-softfp", "m4f", "m33", "m55", "hexagon"]


def main():
    print("| Key | Rows | Same checksum | Largest move, instructions | Largest fall | Largest rise |")
    print("|---|---:|---:|---:|---|---|")
    for key in KEYS:
        rows = []
        for stage in ("delay_line", "feedback_delay"):
            before = json.load(open(os.path.join(HERE, f"{key}_before_{stage}.json")))[key]
            after = json.load(open(os.path.join(HERE, f"{key}_after_{stage}.json")))[key]
            for name in sorted(before):
                change = 100.0 * (after[name]["insns"] - before[name]["insns"]) / before[name]["insns"]
                rows.append((change, stage + name, before[name]["checksum"] == after[name]["checksum"],
                             abs(after[name]["insns"] - before[name]["insns"])))
        fall, rise = min(rows), max(rows)
        print(f"| {key} | {len(rows)} | {sum(1 for r in rows if r[2])} | {max(r[3] for r in rows):,} | {fall[0]:+.2f} %, `{fall[1]}` | "
              f"{rise[0]:+.2f} %, `{rise[1]}` |")


if __name__ == "__main__":
    main()
