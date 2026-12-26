#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the README's tables of instructions from counts_<key>.json (../count.py's records).

  python3 table4.py [KEY ...]      the keys that have a record, unless some are named

For each key: the worst callback of 64 frames and the mean at rest, five lengths; what of the worst
is the transforms' and what the sum's; the worst with a step and with a fade a hop at 0.5 s under
both rules, over the worst at rest, and the means over the mean at rest, the design set before a
hop's first callback and before its last; the three orders of the sum; the designer over its stage's
hop; and catenae::fft_fir beside the stage, one path.
"""
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
KEYS = ("m4f", "m55", "host")
HOPS = (128, 512)
PATHS = (1, 2, 4)
LENGTHS = ("0s04", "0s1", "0s2", "0s5", "2s")


def rows(heading, lines):
    print("| " + " | ".join(heading) + " |\n|" + "---|" * len(heading))
    for line in lines:
        print("| " + " | ".join(line) + " |")
    print()


def seconds(length):
    return length.replace("0s", "0.").replace("2s", "2") + " s"


def main():
    for key in sys.argv[1:] or [k for k in KEYS if (HERE / f"counts_{k}.json").exists()]:
        record = json.loads((HERE / f"counts_{key}.json").read_text())
        columns = [(h, p) for h in HOPS for p in PATHS]
        heading = [f"{h}, {p} path{'s' if p > 1 else ''}" for h, p in columns]

        def worst(name):
            return record[name]["worst"]

        def mean(name):
            return record[name]["mean"]

        print(f"{key}: at rest, the worst callback / the mean\n")
        rows(["taps"] + heading,
             [[seconds(n)] + [f"{worst(f'rest_{h}_{n}_{p}p'):,} / {mean(f'rest_{h}_{n}_{p}p'):,.0f}"
                              for h, p in columns] for n in LENGTHS])
        print(f"{key}: a completing callback as a line in the partitions a path, through 0.5 s and "
              "2 s\n")
        lines = {what: [] for what in (
            "its fixed part", "a partition's term", "the same a bin",
            "the taps a path whose sum equals the fixed part", "the sum's share at 2 s")}
        for h, p in columns:
            short, long = (-(-taps // (3 * h)) for taps in (24000, 96000))
            step = (worst(f"rest_{h}_2s_{p}p") - worst(f"rest_{h}_0s5_{p}p")) / (long - short)
            fixed = worst(f"rest_{h}_0s5_{p}p") - short * step
            for row, cell in zip(lines.values(), (
                    f"{fixed:,.0f}", f"{step / p:,.0f}", f"{step / p / (2 * h + 1):.1f}",
                    f"{fixed / step * 3 * h:,.0f}",
                    f"{1 - fixed / worst(f'rest_{h}_2s_{p}p'):.1%}")):
                row.append(cell)
        rows(["what"] + heading, [[what] + cells for what, cells in lines.items()])
        print(f"{key}: a design set in every hop, 0.5 s, over the same at rest: "
              "the worst / the mean\n")
        lines = []
        for kind in ("step", "fade"):
            for rule, words in (("next", "the hop that completes next"),
                                ("first", "a first frame")):
                for when in ("early", "late"):
                    cells = []
                    for h, p in columns:
                        base, name = f"rest_{h}_0s5_{p}p", f"{kind}_{h}_0s5_{p}p_{rule}_{when}"
                        cells.append(f"{worst(name) / worst(base):.4f} / "
                                     f"{mean(name) / mean(base):.4f}")
                    lines.append([f"{kind}, {words}, {when}"] + cells)
        rows(["what"] + heading, lines)
        print(f"{key}: the orders of the sum, 0.5 s, the worst callback; "
              "the designer over its hop\n")
        orders = (("rest", "input by input, oldest first"), ("newest", "partition 0 first"),
                  ("draft", "the draft's"))
        lines = [[words] + [f"{worst(f'{name}_{h}_0s5_{p}p'):,}" for h, p in columns]
                 for name, words in orders]
        cells = []
        for h, p in columns:
            cost = worst(f"design_{h}_0s5_{p}p")
            cells.append(f"{cost:,}, {cost / worst(f'rest_{h}_0s5_{p}p'):.2f} hops")
        lines.append(["the designer"] + cells)
        rows(["order"] + heading, lines)
        print(f"{key}: one path, each stage's worst callback / mean\n")
        lines = []
        for taps in sorted({int(n.split("_")[2]) for n in record if n.startswith("library_")}):
            for kind, words in (("library", "fft_fir"), ("short", "this")):
                hops = sorted(int(n.split("_")[1]) for n in record
                              if n.startswith(f"{kind}_") and n.split("_")[2] == str(taps))
                lines += [[f"{taps:,}", words, f"{h:,}", f"{worst(f'{kind}_{h}_{taps}_1p'):,}",
                           f"{mean(f'{kind}_{h}_{taps}_1p'):,.0f}"] for h in hops]
        rows(["taps", "stage", "Hop", "worst", "mean"], lines)


if __name__ == "__main__":
    main()
