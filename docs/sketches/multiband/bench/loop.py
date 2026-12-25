#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What a board's resting loop of the static crossover is made of, a constant design against one function:

    python3 -B loop.py COPY [KEY]        m4f by default; writes out/loop-KEY.txt

Throwaway (docs/sketches/multiband). It disassembles the crossover's resting function in the rows
xo_const_*_n64 of COPY/build-KEY, as the sketch stands and by one function of both forms (_one), and counts
its instructions: the loads, the stores, the moves between registers, and the arithmetic. Every one of the
function's is counted, once, so the few before and after the loop are in it."""

import collections
import pathlib
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent
SHAPES = [(2, 4), (3, 4), (4, 4), (5, 4), (8, 4), (2, 8), (3, 8)]
KINDS = {"loads": ("vldr", "vldm", "ldr", "ldm", "pop", "vpop"), "stores": ("vstr", "vstm", "str", "stm", "push", "vpush"),
         "moves": ("vmov",), "arithmetic": ("vmul", "vadd", "vsub", "vfma", "vfms", "vfnma", "vfnms", "vneg", "vdiv")}


def loop(image):
    text = subprocess.run(["arm-none-eabi-objdump", "-dC", str(image)], check=True, capture_output=True, text=True).stdout
    found = [f for f in text.split("\n\n") if "crossover_kernel" in f.split("\n")[0] and "::rest<" in f.split("\n")[0]]
    if len(found) != 1:
        raise SystemExit(f"{image}: {len(found)} resting functions")
    ops = [line.split("\t")[2].split()[0].split(".")[0] for line in found[0].split("\n")[1:] if line.count("\t") >= 2]
    counts = collections.Counter(next((k for k, names in KINDS.items() if op.startswith(names)), "other") for op in ops)
    return len(ops), counts, "constprop" in found[0].split("\n")[0]


def main():
    copy, key = pathlib.Path(sys.argv[1]).resolve(), sys.argv[2] if len(sys.argv) > 2 else "m4f"
    lines = [f"The static crossover's resting function on {key}, its design a constant, by its instructions (loop.py): as the",
             "sketch stands, and one function of both forms.", "",
             f"{'':14}{'':24}{'all':>7}" + "".join(f"{k:>12}" for k in (*KINDS, "other")) + "   copied"]
    for b, o in SHAPES:
        for tail, words in (("", "each form's own"), ("_one", "one of both")):
            total, counts, copied = loop(copy / f"build-{key}" / "bench" / "sketch" / f"catenae_sketch_xo_const_b{b}_o{o}_n64{tail}")
            lines.append(f"{f'{b} bands LR{o}' if not tail else '':14}{words:24}{total:>7}"
                         + "".join(f"{counts[k]:>12}" for k in (*KINDS, "other")) + f"   {'yes' if copied else 'no'}")
    text = "\n".join(lines) + "\n"
    (HERE / "out" / f"loop-{key}.txt").write_text(text)
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
