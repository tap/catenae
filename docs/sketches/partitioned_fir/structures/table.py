#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the README's tables of instructions from counts_<key>.json (../count.py's records).

  python3 table.py [KEY ...]      the keys that have a record, unless some are named

A row is a structure and a column a hop, a length and a count of paths. Each cell is the worst
callback's instructions over P0's worst at rest: at rest / with a step in every hop / with a fade in
every hop. The line under each key's heading is P0's worst callback at rest itself. A second table
is the same of the sums over the 64 callbacks, at rest alone. Where the record has them, a third is
of the shorter responses and of C's other lengths, the worst callback at rest, and a last line is S1
at M 16 and Hop 512 counted over 32 hops.
"""
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
ROWS = [("p0", "P0"), ("kept", "A products_kept"), ("padded", "B padded, samples"),
        ("joined", "B padded, bins"), ("strided3", "C strided, M 3"), ("along4", "S1 along, M 4"),
        ("along8", "S1 along, M 8"), ("along16", "S1 along, M 16")]
KEYS = ("m4f", "m33", "m55", "host")
COLUMNS = [(hop, length) for hop in (128, 512) for length in ("0s5_2p", "0s5_4p", "2s_4p")]


SHORT_ROWS = [("p0", "P0"), ("strided2", "C, M 2"), ("strided3", "C, M 3"), ("strided7", "C, M 7"),
              ("along8", "S1, M 8")]
SHORT_COLUMNS = [(hop, paths) for hop in (128, 512) for paths in (2, 4)]


def heading(hop, length):
    seconds, paths = length.split("_")
    return f"{hop}, {seconds.replace('s5', '.5 s').replace('2s', '2 s')}, {paths[0]} paths"


def table(record, field, suffixes):
    columns = [c for c in COLUMNS if f"p0_{c[0]}_{c[1]}" in record]
    lines = ["| | " + " | ".join(heading(*c) for c in columns) + " |",
             "|---|" + "---|" * len(columns)]
    lines.append("| P0, instructions | "
                 + " | ".join(f"{record[f'p0_{h}_{l}'][field]:,}" for h, l in columns) + " |")
    for name, title in ROWS:
        cells = []
        for hop, length in columns:
            base = record[f"p0_{hop}_{length}"][field]
            counted = [record.get(f"{name}_{hop}_{length}{s}") for s in suffixes]
            cells.append(" / ".join(f"{r[field] / base:.2f}" for r in counted if r))
        lines.append(f"| {title} | " + " | ".join(cells) + " |")
    return "\n".join(lines)


def short(record):
    lines = ["| | | " + " | ".join(f"{h}, {p} paths" for h, p in SHORT_COLUMNS) + " |",
             "|---|---|" + "---|" * len(SHORT_COLUMNS)]
    for length in ("0s5", "0s2", "0s1", "0s04"):
        for name, title in SHORT_ROWS:
            rows = [f"{h}_{length}_{p}p" for h, p in SHORT_COLUMNS]
            if f"{name}_{rows[0]}" not in record:
                continue
            values = [record[f"{name}_{r}"]["worst"] for r in rows]
            cells = [f"{v:,}" for v in values] if name == "p0" else [
                f"{v / record[f'p0_{r}']['worst']:.2f}" for v, r in zip(values, rows)]
            seconds = length.replace("0s", "0.")
            lines.append(f"| {seconds} s | {title} | " + " | ".join(cells) + " |")
    return "\n".join(lines)


def main():
    keys = sys.argv[1:] or [k for k in KEYS if (HERE / f"counts_{k}.json").exists()]
    for key in keys:
        record = json.loads((HERE / f"counts_{key}.json").read_text())
        print(f"{key}: the worst callback, at rest / a step / a fade\n")
        print(table(record, "worst", ("", "_step", "_fade")) + "\n")
        print(f"{key}: the sum of the 64 callbacks, at rest\n")
        print(table(record, "total", ("",)) + "\n")
        if "strided3_128_0s1_2p" in record:
            print(f"{key}: shorter responses, and C's other lengths: the worst callback at rest\n")
            print(short(record) + "\n")
            for p in (2, 4):
                worst = record[f"along16_512_0s5_{p}p_long"]["worst"]
                ratio = worst / record[f"p0_512_0s5_{p}p"]["worst"]
                print(f"{key}: S1 at M 16, Hop 512, 0.5 s, {p} paths, over 32 hops: {worst:,}, "
                      f"{ratio:.2f} of P0\n")


if __name__ == "__main__":
    main()
