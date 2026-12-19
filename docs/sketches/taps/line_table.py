#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints docs/design/taps.md's tables of line.patch's cost to the two stages, from line_counts/:
the 29 ratchet rows of `delay_line` and `feedback_delay` on each key (25 on the host, which
counts no worst call) before the patch and after it, each beside its baseline in
bench/baselines.json; and the three probe sets' figures beside their ceilings.

  python3 docs/sketches/taps/line_table.py          the summaries, and every row or figure of note
  python3 docs/sketches/taps/line_table.py --all    every row and every figure that moves

A count is of instructions, of packets on Hexagon. The gate is two-sided at 3 % of the baseline
for a row, and one-sided at the ceiling for a probe's figure.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
COUNTS = os.path.join(HERE, "line_counts")
REPO = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon", "host"]
TOLERANCE = 3.0


def percent(new, old):
    return 100.0 * (new - old) / old


def rows(everything):
    baselines = json.load(open(os.path.join(REPO, "bench", "baselines.json")))
    print("| Key | Rows | Same checksum | Rows that move | Largest fall | Largest rise | Past 3 % of the baseline, before | after |")
    print("|---|---:|---:|---:|---|---|---:|---:|")
    notes = []
    for key in KEYS:
        before = json.load(open(os.path.join(COUNTS, f"{key}_before.json")))[key]
        after = json.load(open(os.path.join(COUNTS, f"{key}_after.json")))[key]
        base = baselines[key]
        moves = sorted((percent(after[r]["insns"], before[r]["insns"]), r) for r in before)
        moved = [m for m in moves if after[m[1]]["insns"] != before[m[1]]["insns"]]
        same = sum(1 for r in before if before[r]["checksum"] == after[r]["checksum"])
        past_before = [r for r in before if abs(percent(before[r]["insns"], base[r])) > TOLERANCE]
        past_after = [r for r in before if abs(percent(after[r]["insns"], base[r])) > TOLERANCE]
        fall = f"{moves[0][0]:+.2f} %, `{moves[0][1]}`" if moves[0][0] < 0 else "none"
        rise = f"{moves[-1][0]:+.2f} %, `{moves[-1][1]}`" if moves[-1][0] > 0 else "none"
        print(f"| {key} | {len(before)} | {same} | {len(moved)} | {fall} | {rise} | {len(past_before)} | {len(past_after)} |")
        for r in sorted(before):
            b, a = percent(before[r]["insns"], base[r]), percent(after[r]["insns"], base[r])
            if everything or abs(a) > 2.0 or abs(b) > 2.0:
                notes.append(f"| {key} | `{r}` | {base[r]:,} | {before[r]['insns']:,} | {b:+.2f} % | {after[r]['insns']:,} | {a:+.2f} % | "
                             f"{'past the gate' if abs(a) > TOLERANCE else ''} |")
    print()
    print("| Key | Row | Baseline | Before | against it | After | against it | |")
    print("|---|---|---:|---:|---:|---:|---:|---|")
    print("\n".join(notes))


def probes(everything):
    print("| Key | Set | Figure | Before | After | Ceiling | |")
    print("|---|---|---|---:|---:|---:|---|")
    summary = []
    for key in KEYS[:-1]:
        before = json.load(open(os.path.join(COUNTS, f"{key}_before_probes.json")))
        after = json.load(open(os.path.join(COUNTS, f"{key}_after_probes.json")))
        figures = moved = above_before = above_after = 0
        for name in before:
            for figure, b in before[name].items():
                a = after[name][figure]
                figures += 1
                moved += a["measured"] != b["measured"]
                over_b, over_a = b["measured"] > b["ceiling"], a["measured"] > a["ceiling"]
                above_before += over_b
                above_after += over_a
                at = a["measured"] == a["ceiling"] and a["measured"] != b["measured"]
                if over_a or over_b or at or (everything and a["measured"] != b["measured"]):
                    word = "above before the patch too" if over_b else "above" if over_a else "at the ceiling" if at else ""
                    print(f"| {key} | `{name}` | `{figure}` | {b['measured']:,} | {a['measured']:,} | {a['ceiling']:,} | {word} |")
        summary.append(f"| {key} | {figures} | {moved} | {above_before} | {above_after} |")
    print()
    print("| Key | Figures | That move | Above a ceiling before | after |")
    print("|---|---:|---:|---:|---:|")
    print("\n".join(summary))


def main():
    everything = "--all" in sys.argv[1:]
    rows(everything)
    print()
    probes(everything)


if __name__ == "__main__":
    main()
