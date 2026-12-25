#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What a crossover's design costs to make, beside what a buffer of it costs to run.

    python3 crossover/design_cost.py [KEY]   run from docs/sketches/multiband, after ./count.sh crossover KEY

Throwaway (docs/sketches/multiband). It reads crossover/out/icount-KEY.json, which count.sh records
(host by default), divides each design row's count by the 32 designs it makes and each running row's
by its 1000 buffers of 64 frames, and writes what it prints to crossover/out/design-cost-KEY.txt.
"""

import json
import pathlib
import sys

DESIGNS = 32
BUFFERS = 1000


def main():
    key = sys.argv[1] if len(sys.argv) > 1 else "host"
    out = pathlib.Path(__file__).resolve().parent / "out"
    record = json.loads((out / f"icount-{key}.json").read_text())
    rows = record.get(key, record)

    def of(name, over):
        return rows[name]["insns"] / over if name in rows else None

    lines = [f"Instructions a design on {key}, float: {DESIGNS} designs each (crossover/out/icount-{key}.json).",
             "'numbers' is the latency, the two tails and the residue, a part of from_spec()'s count, and 'latency' a",
             "part of those: what is left of 'numbers' is the tails' and the residue's bound, its share of the whole",
             "beside it. 'from_table()' is given numbers made once. 'a buffer' is the static form's run of 64 stereo",
             "frames, and 'buffers' how many of them one from_spec() is.", "",
             f"{'bands':>5} {'order':5} {'from_spec()':>12} {'numbers':>12} {'latency':>10} {'the bound':>10} "
             f"{'from_table()':>12} {'a buffer':>10} {'buffers':>8}"]
    for order in (4, 8):
        for bands in (2, 3, 4, 10):
            tail = f"{bands}_lr{order}_f32"
            spec, numbers, latency, table = (of(f"design_{what}_{tail}", DESIGNS)
                                             for what in ("spec", "numbers", "latency", "table"))
            run = of(f"crossover_steps_{bands}_f32" if order == 4 else f"crossover_steps_{bands}_lr8_f32", BUFFERS)
            lines.append(f"{bands:5d} LR{order:<3} {spec:12,.0f} {numbers:12,.0f} {latency:10,.0f} "
                         f"{(numbers - latency) / spec:10.0%} {table:12,.0f} "
                         + (f"{run:10,.0f} {spec / run:8.1f}" if run else f"{'-':>10} {'-':>8}"))
    lines.append(f"catenae::svf_design<float, 1>::from_spec(), a low-pass: {of('design_svf_f32', DESIGNS):,.0f}")
    text = "\n".join(lines) + "\n"
    sys.stdout.write(text)
    (out / f"design-cost-{key}.txt").write_text(text)


if __name__ == "__main__":
    main()
