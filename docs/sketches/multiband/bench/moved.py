#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""out/'s records beside the ones another commit holds, so that a row that moved is seen and explained:

    python3 -B moved.py COMMIT        run from anywhere in the repository; writes out/moved.txt

Throwaway (docs/sketches/multiband). For every key it says how many of the rows both hold have the same
count, and how far the others are, by what they run, at Release and at MinSizeRel, and it names the bank's
and the meter's rows that moved by 2 % or more. It returns 1 where a row's checksum is another. Two causes
are told apart: `with nothing asked inline` sets a row of COMMIT, which is of the sketch before it asked for
the section and the band's frame inline, beside this record's row of the same over patches/left, so those
that are equal moved by the ask alone; and `the library's own` rows, the harness and the holders hold none
of the sketch's filters."""

import json
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
KEYS = ["host", "m4-softfp", "m4f", "m33", "m55"]
CHAINED = ("xoc_", "split_sum", "mb_")


def kind(row):
    """What a row runs, for the lines of each key."""
    if not row.startswith(("xo_", *CHAINED)):
        return "the bank and the meter" if row.startswith(("bank_", "meter_")) else "nothing of the crossover's or the bank's"
    if row.endswith("_channel"):
        return "the crossover ramping, over the patch of patches/channel"
    if "_ramp_" in row or "_long_" in row:
        return "the crossover ramping, bare or in a chain, patched or not"
    return "the crossover static or at rest, " + ("in a chain" if row.startswith(CHAINED) else "bare")


KINDS = ["nothing of the crossover's or the bank's", "the crossover static or at rest, in a chain",
         "the crossover static or at rest, bare",
         "the crossover ramping, bare or in a chain, patched or not",
         "the crossover ramping, over the patch of patches/channel", "the bank and the meter"]


def then(commit, name):
    where = f"{commit}:docs/sketches/multiband/bench/out/{name}"
    return subprocess.run(["git", "-C", str(HERE), "show", where], check=True, capture_output=True, text=True).stdout


def main():
    commit = sys.argv[1]
    lines, bad = [f"The records here beside {commit}'s (moved.py)."], 0

    def say(text=""):
        lines.append(text)

    def beside(old, new, pairs, words):
        moves = sorted((new[y]["insns"] / old[x]["insns"] - 1, x) for x, y in pairs)
        moved = [m for m in moves if m[0] != 0]
        text = f"   {words}: {len(moves) - len(moved)} of {len(moves)} rows equal"
        if moved:
            text += f"; the others {moved[0][0]:+.2%} ({moved[0][1]}) to {moved[-1][0]:+.2%} ({moved[-1][1]})"
        say(text)
        return moved

    def left(old, new):
        for kind_of, words in (("xo", "the crossover's"), ("bank_", "the bank's"), ("meter_", "the meter's")):
            pairs = [(r, r + "_left") for r in old if r + "_left" in new and r.startswith(kind_of)]
            if pairs:
                beside(old, new, pairs, f"with nothing asked inline, {words}")

    for key in KEYS:
        old, new = json.loads(then(commit, f"counts-{key}.json"))[key], json.loads((HERE / "out" / f"counts-{key}.json").read_text())[key]
        both = [r for r in old if r in new]
        gone = sorted(set(old) - set(new))
        other = [r for r in both if old[r]["checksum"] != new[r]["checksum"]]
        bad += len(other)
        say()
        say(f"{key}: {len(both)} rows in both, {len(new) - len(both)} new, {len(gone)} gone{': ' + ', '.join(gone) if gone else ''}; "
            + ("every checksum the same" if not other else "ANOTHER CHECKSUM: " + ", ".join(other)))
        for words in KINDS:
            moved = beside(old, new, [(r, r) for r in both if kind(r) == words], words)
            for move, row in moved if words in (KINDS[0], KINDS[-1]) else []:
                if abs(move) >= 0.02:
                    say(f"      {row}: {old[row]['insns']} to {new[row]['insns']}, {move:+.2%}")
        left(old, new)
        small, less = (json.loads(t)[key] for t in (then(commit, f"small-{key}.json"), (HERE / "out" / f"small-{key}.json").read_text()))
        shared = [r for r in small if r in less]
        other = [r for r in shared if small[r]["checksum"] != less[r]["checksum"]]
        bad += len(other)
        beside(small, less, [(r, r) for r in shared], "at MinSizeRel, " + ("every checksum the same" if not other else "ANOTHER CHECKSUM"))
        left(small, less)
        library = json.loads(then(commit, f"baseline-{key}.json"))[key]
        now = json.loads((HERE / "out" / f"baseline-{key}.json").read_text())[key]
        for move, row in beside(library, now, [(r, r) for r in library if r in now], "the library's own"):
            say(f"      {row}: {library[row]['insns']} to {now[row]['insns']}, {move:+.2%}")
        if key == "host":
            continue
        code, here = json.loads(then(commit, f"code-{key}.json")), json.loads((HERE / "out" / f"code-{key}.json").read_text())
        images = [i for i in code if i in here]
        moved = [f"{i} {here[i]['text'] - code[i]['text']:+d}" for i in images if here[i]["text"] != code[i]["text"]]
        say(f"   the code images: {len(images) - len(moved)} of {len(images)} have the .text they had"
            + (f"; {', '.join(moved)}" if moved else ""))
        sizes, there = ({line.split()[1]: line for line in t.splitlines()}
                        for t in ((HERE / "out" / f"sizeof-{key}.txt").read_text(), then(commit, f"sizeof-{key}.txt")))
        same = [n for n in there if sizes.get(n) == there[n]]
        say(f"   the bytes of a type: {len(same)} of {len(there)} as they were"
            + "".join(f"; {n}" for n in there if n not in same))
    text = "\n".join(lines) + "\n"
    (HERE / "out" / "moved.txt").write_text(text)
    sys.stdout.write(text)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
