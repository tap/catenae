# Copyright 2026 Timothy Place
#
# Whether agree.sh can fail: model.py with one thing changed, over the scenarios of the shapes below, against
# the digests the library's kernel printed. Throwaway (docs/sketches/crossover_fixed).
#
#   python3 mutants.py KERNEL_LINES      `kernel run`'s output, agree.sh's BIN/kernel.lines

import contextlib
import io
import pathlib
import sys
import types

CHANGES = [
    ("a state held at 181 full scales", "STATE_LIMIT = 180 * FULL", "STATE_LIMIT = 181 * FULL"),
    ("a joint held at 65", "JOINT_LIMIT = 64 * FULL", "JOINT_LIMIT = 65 * FULL"),
    ("a sample rounded down", "[sat32(rnd(v[o], BELOW))", "[sat32(v[o] >> BELOW)"),
    ("a sample not saturated", "[sat32(rnd(v[o], BELOW))", "[(rnd(v[o], BELOW))"),
    ("the sum not saturated", "return sat32(sum(bands))", "return sum(bands)"),
    ("a high-pass rounded down", "raw = rnd(((v0 - v2) << ROW) - k * v1, ROW)", "raw = (((v0 - v2) << ROW) - k * v1) >> ROW"),
    ("an all-pass rounded down", "raw = rnd((v0 << ROW) - 2 * k * v1, ROW)", "raw = ((v0 << ROW) - 2 * k * v1) >> ROW"),
    ("one Newton step in a ramp", "                    a1 = newton(newton(a1, d), d)\n                else:\n                    a1 = reciprocal(d)\n                    self",
     "                    a1 = newton(a1, d)\n                else:\n                    a1 = reciprocal(d)\n                    self"),
    ("the quotient in every ramping frame", "if abs(d - before) <= before >> 8:\n                    a1 = newton(newton(a1, d), d)\n                else:\n                    a1 = reciprocal(d)\n                    self",
     "if False:\n                    pass\n                else:\n                    a1 = reciprocal(d)\n                    self"),
    ("the ramp's step rounded to minus infinity", "return n // d if n >= 0 else -((-n) // d)", "return n // d"),
    ("a frame of ramp too many", "if self.remaining > 1:", "if self.remaining > 0:"),
    ("all-passes in a split's memory swapped", "above = highs + side - 1", "above = highs + side"),
    ("a side's pairs in the other order", "ops.append((kind, mid, j % pairs,", "ops.append((kind, mid, (j + 1) % pairs,"),
    ("a split a band further up", "return lo + (hi - lo - 1) // 2", "return lo + (hi - lo) // 2"),
]

here = pathlib.Path(__file__).resolve().parent
source = (here / "model.py").read_text()
kernel = {line.split()[0]: line for line in pathlib.Path(sys.argv[1]).read_text().splitlines()}
SHAPES = {(3, 4), (6, 4), (13, 4), (3, 8), (6, 8), (3, 16)}


def run(text):
    module = types.ModuleType("mutant")
    exec(compile(text, "mutant", "exec"), module.__dict__)
    whole = module.scenarios
    module.scenarios = lambda: [s for s in whole() if (s[1], s[2]) in SHAPES]
    said = io.StringIO()
    with contextlib.redirect_stdout(said):
        module.run_scenarios()
    lines = said.getvalue().splitlines()
    return sum(kernel[line.split()[0]] != line for line in lines), len(lines)


print("%-46s %d of %d scenarios differ" % (("model.py as it is",) + run(source)))
for name, old, new in CHANGES:
    if source.count(old) != 1:
        sys.exit(f"{name}: the text is there {source.count(old)} times")
    try:
        said = "%d of %d scenarios differ" % run(source.replace(old, new))
    except IndexError:
        said = "does not run"
    print("%-46s %s" % (name, said), flush=True)
