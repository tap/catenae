#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""out/'s records beside the ones another commit holds, so that a row that moved is seen and explained:

    python3 -B moved.py COMMIT        run from anywhere in the repository; writes out/moved.txt

Throwaway (docs/sketches/multiband). For every key it says how many of the rows both hold have the same
count, and how far the others are, by what they run. It returns 1 where a row's checksum is another. `the same by one
function` compares a row of COMMIT with this record's row of the crossover whose resting loop is one
function of both forms, which is how the sketch stood at 07e11a7: those that are equal moved by the
resting loop alone."""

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
    if row.endswith("_inl"):
        return "the crossover, its resting loop inlined, as it was then"
    if row.endswith("_channel"):
        return "the crossover ramping, over the patch of patches/channel"
    if "_ramp_" in row or "_long_" in row:
        return "the crossover ramping, bare or in a chain, patched or not"
    return "the crossover static or at rest, " + ("in a chain" if row.startswith(CHAINED) else "bare")


KINDS = ["nothing of the crossover's or the bank's", "the crossover static or at rest, in a chain",
         "the crossover static or at rest, bare", "the crossover, its resting loop inlined, as it was then",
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
            if words in (KINDS[0], KINDS[-1]):
                for move, row in moved:
                    say(f"      {row}: {old[row]['insns']} to {new[row]['insns']}, {move:+.2%}")
        beside(old, new, [(r, r + "_one") for r in both if r + "_one" in new and not r.endswith("_one")], "and of the crossover, against the same row here by one function of both forms")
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
