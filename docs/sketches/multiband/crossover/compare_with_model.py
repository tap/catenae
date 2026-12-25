#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The plain sum's flatness on the stage beside the model's figure for it.

    python3 crossover/compare_with_model.py [RECORD]     run from docs/sketches/multiband

Throwaway (docs/sketches/multiband). The model (model/q2_tree.py, its section D) runs each tree as a
recurrence in numpy and prints, in model/out/q2_tree.txt, the worst |sum| from 0 dB over 36 tones,
four layouts and 2 to 10 bands, in float32 by layout and over the four, and in double over the four.
The stage's test (test_crossover_response.cpp, TheSumIsFlatAsTheModelMeasuresIt) measures the same
tones, layouts and counts on the stage and prints the "[ crossover ] flat" lines, which build.sh
records with RECORD=1. This reads both files as they are and sets the figures side by side; it
types none in. RECORD is crossover/out/tests-host-g++-boundary.txt by default. It writes what it
prints to crossover/out/flatness-vs-model.txt, and returns 1 where a stage's figure is more than
twice the model's and above 1e-11 dB, the bound the test itself holds a settled layout to in double:
below it the two differ by the order of their operations and by their fits, and every quotient is
printed.
"""

import pathlib
import re
import sys


def main():
    sketch = pathlib.Path(__file__).resolve().parent.parent
    record = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else sketch / "crossover/out/tests-host-g++-boundary.txt"
    model = sketch / "model/out/q2_tree.txt"

    # The model's last table of section D: order, float32 by layout, float32 over the four, double over the four.
    text = model.read_text()
    start = text.index("The worst over 2 to 10 bands, dB, in float32 by layout")
    theirs = {}
    for line in text[start:].splitlines()[3:]:
        fields = re.split(r"\s{2,}", line.strip())
        if len(fields) != 7:
            break
        theirs[fields[0]] = [float(v) for v in fields[1:]]

    # The stage's lines: "flat, 2 to 10 bands and 36 tones, float, LR4: ... octave A, third B, low third C, wide D; the four E dB".
    pattern = re.compile(r"flat, 2 to 10 bands and 36 tones, (float|double), ([^:]+): .*octave ([-+.e\d]+), third ([-+.e\d]+), "
                         r"low third ([-+.e\d]+), wide ([-+.e\d]+); the four ([-+.e\d]+) dB")
    mine = {}
    for line in record.read_text().splitlines():
        found = pattern.search(line)
        if found:
            mine[(found.group(1), found.group(2))] = [float(found.group(i)) for i in range(3, 8)]

    lines = [f"The worst |sum| from 0 dB, in dB: the stage ({record.name}) beside the model (model/out/q2_tree.txt).", ""]
    lines.append(f"{'order':8} {'type':7} {'what':10} {'the stage':>10} {'the model':>10} {'stage / model':>14}")
    bad = False
    for order, row in theirs.items():
        if ("float", order) not in mine or ("double", order) not in mine:
            lines.append(f"{order:8} the record has no line for it")
            bad = True
            continue
        pairs = list(zip(("octave", "third", "low third", "wide", "the four"), mine[("float", order)], row[:5]))
        for what, a, b in pairs:
            ratio = f"{a / b:14.3f}" if b > 0 else f"{'-':>14}"
            lines.append(f"{order:8} {'float':7} {what:10} {a:10.3g} {b:10.5f} {ratio}")
            bad = bad or (a > 2 * b and a > 1e-11 and b > 5e-6)
        a, b = mine[("double", order)][4], row[5]
        ratio = f"{a / b:14.3f}" if b > 0 else f"{'-':>14}"
        lines.append(f"{order:8} {'double':7} {'the four':10} {a:10.3g} {b:10.3g} {ratio}")
        bad = bad or (a > 2 * b and a > 1e-11)
    lines.append("")
    lines.append("The model prints float32's figures to five decimals, so a quotient against a figure it prints as")
    lines.append("0.00000 or 0.00001 says little. Order 1's are the fit's floor in both.")
    lines.append("In double a figure under 1e-11 dB is some hundreds of the type's epsilon through a tree of low corners,")
    lines.append("where the stage's sections and the model's recurrences round in their own orders.")
    lines.append("a figure of the stage's is past twice the model's and above 1e-11 dB" if bad
                 else "every figure of the stage's is within twice the model's, or under 1e-11 dB")
    out = "\n".join(lines) + "\n"
    sys.stdout.write(out)
    (sketch / "crossover/out/flatness-vs-model.txt").write_text(out)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
