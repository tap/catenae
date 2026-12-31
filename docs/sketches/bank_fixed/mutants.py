# Copyright 2026 Timothy Place
#
# Whether the comparison of model.py with the kernel can fail: model.py with one thing changed at a time, against
# the digests the kernel printed. Throwaway (docs/sketches/bank_fixed).
#
#   python3 mutants.py KERNEL_LINES      `kernel run`'s output

import pathlib
import sys
import types

CHANGES = [
    ("a state held at 181/256 of its word", "180 << (state - 9)", "181 << (state - 9)"),
    ("a joint held at 65/256", "64 << (state - 9)", "65 << (state - 9)"),
    ("v1 rounded down", "v1 = rnd(a1 * ic[0] + a2 * (v0 - ic[1]), PAIR)", "v1 = (a1 * ic[0] + a2 * (v0 - ic[1])) >> PAIR"),
    ("g v1 rounded down", "sat(rnd((ic[1] << ROW) + g * v1, ROW)", "sat(((ic[1] << ROW) + g * v1) >> ROW"),
    ("a joint rounded down", "v0 = sat(rnd(m1 * v1, ROW),", "v0 = sat((m1 * v1) >> ROW,"),
    ("a sample rounded twice", "sat(rnd(m1 * v1, ROW + form.below)", "sat(rnd(rnd(m1 * v1, ROW), form.below)"),
    ("a sample not saturated", "return sat(rnd(m1 * v1, ROW + form.below), form.least, form.most)",
     "return rnd(m1 * v1, ROW + form.below)"),
    ("the scale ahead of the section", "v1 = rnd(a1 * ic[0] + a2 * (v0 - ic[1]), PAIR)",
     "v0, m1 = rnd(m1 * v0, ROW), 1 << ROW\n        v1 = rnd(a1 * ic[0] + a2 * (v0 - ic[1]), PAIR)"),
    ("a1 with no Newton step", "a1 = (r * ((1 << 83) - divisor * r)) >> 82", "a1 = r"),
    ("a2 rounded down", "return a1, rnd(g * a1, ROW)", "return a1, (g * a1) >> ROW"),
    ("the ramp's step rounded to minus infinity", "return n // d if n >= 0 else -((-n) // d)", "return n // d"),
    ("a frame of ramp too few", "self.left = length", "self.left = max(length - 1, 0)"),
    ("only g ramped", "for g, n in zip(goal, was)]", "for g, n in ((goal[0], was[0]), (0, 0), (0, 0))]"),
    ("a level whose step is rounded", "levels[at] += (y * y - (levels[at] >> 32)) * a",
     "levels[at] += rnd((y * y - (levels[at] >> 32)) * a, 32) << 32"),
    ("a level's gap from all its bits", "(y * y - (levels[at] >> 32)) * a", "((y * y << 32) - levels[at]) * a >> 32"),
    ("the meter in q31's kernel", 'METER = FORMATS["q4_27"]', 'METER = FORMATS["q31"]'),
    ("the other form's rounding not fed back", "at[1] + z * at[2] - at[3]", "at[1]"),
    ("its double zero always at 0", "+ z * at[2] - at[3]", "+ 2 * at[2] - at[3]"),
    ("its joints not saturated", "x, x2 = sat(total >> 30, METER.least, METER.most), at[1]", "x, x2 = total >> 30, at[1]"),
    ("its input two frames ago, one ago", "taken, past[c][1]))", "taken, past[c][0]))"),
]

source = (pathlib.Path(__file__).resolve().parent / "model.py").read_text()
kernel = pathlib.Path(sys.argv[1]).read_text().splitlines()


def differing(text):
    """Scenarios whose bank, whose meter and whose other form are not the kernel's, over every third."""
    module = types.ModuleType("mutant")
    exec(compile(text, "mutant", "exec"), module.__dict__)
    bank = meter = other = count = 0
    for i, scenario in enumerate(module.scenarios()):
        if (i // 3) % 3 == 0:
            try:
                said = module.run(scenario).split()
            except AssertionError:
                said = ["", ""] + 3 * ["past the word"]
            held = kernel[i].split()
            bank += said[2] != held[2]
            meter += said[3] != held[3]
            other += said[4] != held[4]
            count += 1
    said = "of %d the bank's bits differ in %3d, the meter's in %3d, the other form's in %3d"
    return said % (count, bank, meter, other), bank + meter + other


print("%-44s %s" % ("model.py as it is", differing(source)[0]))
for name, old, new in CHANGES:
    if source.count(old) != 1:
        sys.exit(f"{name}: the text is there {source.count(old)} times")
    said, caught = differing(source.replace(old, new))
    print("%-44s %s%s" % (name, said, "" if caught else "  NOT CAUGHT"), flush=True)
