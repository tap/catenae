# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/third-band): the skeleton's Q15 against fixed_model.py at three guard
# bits. They were written apart; the skeleton is what the counts of E8 and E9 ran.
#
#   host_check q15 | python3 check_skeleton_q15.py
#
# The designer's transparent design at divisor 1, full-scale noise: 3000 frames down, 1000 up.

import json
import sys

import fixed_model as fm


def main():
    design = next(d for d in json.load(open("designer_output.json"))
                  if d["profile"] == "transparent" and d["divisor"] == 1)
    n0, n1, _ = design["split"]
    c = design["coefficients"]
    paths = fm.quantised([c[:n0], c[n0:n0 + n1], c[n0 + n1:]])
    x, seed = [], 1
    for _ in range(3000):
        seed = (seed * 1664525 + 1013904223) & 0xFFFFFFFF
        x.append((seed >> 16) - 32768)
    rows = {}
    for line in sys.stdin:
        words = line.split()
        rows[words[0]] = [int(w) for w in words[1:]]
    for direction, drive in (("down", x), ("up", x[:1000])):
        ar = fm.Fixed(16, 3)
        want, _, _ = fm.run_fixed(paths, ar, direction, drive)
        got = rows[direction]
        differ = sum(1 for a, b in zip(want, got) if a != b) + abs(len(want) - len(got))
        rails = sum(1 for v in got if v in (32767, -32768))
        print("%-4s %5d outputs, %d differ from the model (%d at a rail)" % (direction, len(got), differ, rails))


main()
