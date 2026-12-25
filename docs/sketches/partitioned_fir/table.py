#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the partitioned convolution sketch's counts as the tables a design quotes, from the
counts_<key>.json beside this script (count.py writes them): instructions, and nothing else.

  python3 docs/sketches/partitioned_fir/table.py

A workload counts 4,096 frames in callbacks of 64 unless its row says otherwise. "A frame" is the
sum over the callbacks counted, over 4,096; "the worst callback" is the largest single one.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["host", "m4f", "m33", "m55"]
FRAMES = 4096
RATE = 48000
SHAPES = [("mono", "one path", 1), ("stereo", "true stereo, one stage", 4), ("four", "true stereo, four mono stages", 4)]
HOPS = [128, 512]
LENGTHS = [("0s05", 2400, "0.05 s"), ("0s25", 12000, "0.25 s"), ("0s5", 24000, "0.5 s"), ("2s", 96000, "2 s")]


def partitions(taps, hop):
    return (taps + hop - 1) // hop


def head(first, keys):
    print(f"| {first} | " + " | ".join(keys) + " |")
    print("|---|" + "---:|" * len(keys))


def main():
    counts = {k: json.load(open(os.path.join(HERE, f"counts_{k}.json"))) for k in KEYS
              if os.path.exists(os.path.join(HERE, f"counts_{k}.json"))}
    keys = [k for k in KEYS if k in counts]

    def has(k, name):
        return name in counts[k]

    def frame(k, name):
        return counts[k][name]["total"] / FRAMES

    def worst(k, name):
        return counts[k][name]["worst"]

    def cell(f, k, name, form="{:,.0f}"):
        return form.format(f(k, name)) if has(k, name) else "not counted"

    def row(label, f, name, form="{:,.0f}"):
        print(f"| {label} | " + " | ".join(cell(f, k, name, form) for k in keys) + " |")

    def ratio_row(label, f, over, under):
        print(f"| {label} | " + " | ".join(f"{f(k, over) / f(k, under):.3f}" if has(k, over) and has(k, under)
                                           else "not counted" for k in keys) + " |")

    grid = [(shape, text, paths, hop, tag, taps, seconds) for shape, text, paths in SHAPES for hop in HOPS
            for tag, taps, seconds in LENGTHS]

    def label(text, hop, taps, seconds):
        return f"{text}, hop {hop}, {seconds} ({partitions(taps, hop)} partitions)"

    print("Instructions. `host` is x86-64 under callgrind; `m4f`, `m33` and `m55` are under QEMU's plugin.\n")

    head("An output frame, the mean; the work on the completing call", keys)
    for shape, text, _, hop, tag, taps, seconds in grid:
        row(label(text, hop, taps, seconds), frame, f"{shape}_{hop}_{tag}", "{:,.1f}")
    print()
    head("An output frame, the mean; spread over the hop less a callback", keys)
    for shape, text, _, hop, tag, taps, seconds in grid:
        row(label(text, hop, taps, seconds), frame, f"{shape}_{hop}_{tag}_spread", "{:,.1f}")
    print()
    head("The worst callback of 64 frames; the work on the completing call", keys)
    for shape, text, _, hop, tag, taps, seconds in grid:
        row(label(text, hop, taps, seconds), worst, f"{shape}_{hop}_{tag}")
    print()
    head("The worst callback of 64 frames; spread over the hop less a callback", keys)
    for shape, text, _, hop, tag, taps, seconds in grid:
        row(label(text, hop, taps, seconds), worst, f"{shape}_{hop}_{tag}_spread")
    print()
    head("Spread over not spread, the worst callback", keys)
    for shape, text, _, hop, tag, taps, seconds in grid:
        ratio_row(label(text, hop, taps, seconds), worst, f"{shape}_{hop}_{tag}_spread", f"{shape}_{hop}_{tag}")
    print()
    head("Spread over not spread, the mean a frame", keys)
    for shape, text, _, hop, tag, taps, seconds in grid:
        ratio_row(label(text, hop, taps, seconds), frame, f"{shape}_{hop}_{tag}_spread", f"{shape}_{hop}_{tag}")
    print()

    # Which callback of the hop the worst one is: the last completes the hop.
    def place(k, name, hop, call=64):
        r = counts[k][name]
        per = hop // call
        at = (r["worst_call"] - 1) % per + 1
        return "the completing one" if at == per else f"{at} of {per}"

    head("Spread: which callback of the hop is the worst", keys)
    for shape, text, _, hop, tag, taps, seconds in grid:
        name = f"{shape}_{hop}_{tag}_spread"
        print(f"| {label(text, hop, taps, seconds)} | "
              + " | ".join(place(k, name, hop) if has(k, name) else "not counted" for k in keys) + " |")
    print()

    # A hop's cost as a line in its terms: the completing call of the stage that does not spread
    # is the hop's fixed part (the gather, the forward and inverse transforms, the interleave) and
    # a term (a partition's Hop + 1 bins times an input spectrum's, added) for each partition of
    # each path. The line is through the shortest and the longest response; the others test it.
    def line(k, shape, paths, hop):
        (t0, n0), (t1, n1) = [(paths * partitions(taps, hop), f"{shape}_{hop}_{tag}") for tag, taps, _ in (LENGTHS[0], LENGTHS[-1])]
        if not (has(k, n0) and has(k, n1)):
            return None
        term = (worst(k, n1) - worst(k, n0)) / (t1 - t0)
        fixed = worst(k, n0) - t0 * term
        miss = 0.0
        for tag, taps, _ in LENGTHS[1:-1]:
            name = f"{shape}_{hop}_{tag}"
            if has(k, name):
                miss = max(miss, abs(fixed + paths * partitions(taps, hop) * term - worst(k, name)) / worst(k, name))
        return term, fixed, miss

    def line_row(text, shape, paths, hop, f):
        cells = []
        for k in keys:
            fit = line(k, shape, paths, hop)
            cells.append(f(fit) if fit else "not counted")
        print(f"| {text} | " + " | ".join(cells) + " |")

    head("The completing call as a line in the hop's terms", keys)
    for shape, text, paths in SHAPES:
        for hop in HOPS:
            line_row(f"{text}, hop {hop}: a term, {hop + 1} bins", shape, paths, hop, lambda fit: f"{fit[0]:,.1f}")
            line_row(f"{text}, hop {hop}: a bin of a term", shape, paths, hop, lambda fit, hop=hop: f"{fit[0] / (hop + 1):.2f}")
            line_row(f"{text}, hop {hop}: the hop's fixed part (gather, transforms, interleave)", shape, paths, hop,
                     lambda fit: f"{fit[1]:,.0f}")
            line_row(f"{text}, hop {hop}: the partitions a path at which the sum is the fixed part", shape, paths, hop,
                     lambda fit, paths=paths: f"{fit[1] / (fit[0] * paths):.1f}")
            line_row(f"{text}, hop {hop}: the line's largest miss of the two responses between", shape, paths, hop,
                     lambda fit: f"{100.0 * fit[2]:.3f} %")
    print()

    head("By that line: the fixed part an output frame, and the sum's share of the completing call", keys)
    for shape, text, paths in SHAPES:
        for hop in HOPS:
            line_row(f"{text}, hop {hop}: the fixed part, a frame", shape, paths, hop,
                     lambda fit, hop=hop: f"{fit[1] / hop:,.1f}")
            for tag, taps, seconds in LENGTHS:
                line_row(f"{text}, hop {hop}, {seconds}: the sum's share", shape, paths, hop,
                         lambda fit, paths=paths, taps=taps, hop=hop:
                         f"{100.0 * paths * partitions(taps, hop) * fit[0] / (fit[1] + paths * partitions(taps, hop) * fit[0]):.1f} %")
    print()

    head("Four mono stages over the one stage, true stereo", keys)
    for hop in HOPS:
        for tag, taps, seconds in LENGTHS:
            ratio_row(f"hop {hop}, {seconds}: the mean a frame", frame, f"four_{hop}_{tag}", f"stereo_{hop}_{tag}")
            ratio_row(f"hop {hop}, {seconds}: the worst callback", worst, f"four_{hop}_{tag}", f"stereo_{hop}_{tag}")
            ratio_row(f"hop {hop}, {seconds}: the worst callback, both spread", worst, f"four_{hop}_{tag}_spread",
                      f"stereo_{hop}_{tag}_spread")
    print()

    head("True stereo, 0.5 s: the worst callback by the callback's frames", keys)
    for hop, calls in [(128, [16, 32, 64]), (512, [16, 32, 64, 128, 256])]:
        for call in calls:
            name = f"stereo_{hop}_0s5" + ("" if call == 64 else f"_c{call}")
            row(f"hop {hop}, callbacks of {call}: on the completing call", worst, name)
            row(f"hop {hop}, callbacks of {call}: spread over {hop - call} frames", worst, name + "_spread")
            ratio_row(f"hop {hop}, callbacks of {call}: spread over not spread", worst, name + "_spread", name)
    print()
    head("True stereo, 0.5 s: the mean a frame by the callback's frames", keys)
    for hop, calls in [(128, [16, 32, 64]), (512, [16, 32, 64, 128, 256])]:
        for call in calls:
            name = f"stereo_{hop}_0s5" + ("" if call == 64 else f"_c{call}")
            row(f"hop {hop}, callbacks of {call}: on the completing call", frame, name, "{:,.1f}")
            row(f"hop {hop}, callbacks of {call}: spread over {hop - call} frames", frame, name + "_spread", "{:,.1f}")
    print()

    if "host" in counts:
        print("Where a hop's work falls on the host, a callback at a time (true stereo, 0.5 s, callbacks of 64):\n")
        for hop in HOPS:
            for suffix, text in [("", "on the completing call"), ("_spread", f"spread over {hop - 64} frames")]:
                r = counts["host"].get(f"stereo_{hop}_0s5{suffix}")
                if r:
                    print(f"    hop {hop}, {text}: " + ", ".join(f"{v:,}" for v in r["hop"][:hop // 64]))
        print()

    head("True stereo, 0.5 s: the sum's order and the ring's form, a frame", keys)
    for hop in HOPS:
        row(f"hop {hop}: older partitions first, a ring of bins (the sketch's default)", frame, f"stereo_{hop}_0s5", "{:,.1f}")
        row(f"hop {hop}: input by input (the working design's wording)", frame, f"stereo_{hop}_0s5_byinput", "{:,.1f}")
        row(f"hop {hop}: a ring of scalars, a copy a hop", frame, f"stereo_{hop}_0s5_scalars", "{:,.1f}")
        row(f"hop {hop}: the worst callback, the default", worst, f"stereo_{hop}_0s5")
        row(f"hop {hop}: the worst callback, input by input", worst, f"stereo_{hop}_0s5_byinput")
        row(f"hop {hop}: the worst callback, a ring of scalars", worst, f"stereo_{hop}_0s5_scalars")
    print()

    head("True stereo, 0.5 s: the kernel kept scalar, and left to the compiler's vectorizer", keys)
    for hop in HOPS:
        base = f"stereo_{hop}_0s5"
        row(f"hop {hop}: kept scalar (every other row here), a frame", frame, base, "{:,.1f}")
        for suffix, text in [("_vector", "vectorized as it is written"), ("_twopass", "vectorized, each term in two loops")]:
            row(f"hop {hop}: {text}, a frame", frame, base + suffix, "{:,.1f}")
            ratio_row(f"hop {hop}: {text}, over scalar", frame, base + suffix, base)
            print(f"| hop {hop}: {text}, the scalar kernel's checksum | "
                  + " | ".join(("yes" if counts[k][base + suffix]["checksum"] == counts[k][base]["checksum"] else "no")
                               if has(k, base + suffix) and has(k, base) else "not counted" for k in keys) + " |")
    print()

    head("One partition: 255 taps in hops of 256, called bare", keys)
    for ch, text in [("mono", "mono"), ("stereo", "stereo, one response on each channel")]:
        row(f"{text}: `fft_fir_any`, a frame", frame, f"fft_fir_{ch}", "{:,.1f}")
        row(f"{text}: the sketch, a frame", frame, f"one_{ch}", "{:,.1f}")
        row(f"{text}: `fft_fir_any`, the worst callback", worst, f"fft_fir_{ch}")
        row(f"{text}: the sketch, the worst callback", worst, f"one_{ch}")
    print()

    head("Inside `steady<>` in a chain, 0.5 s", keys)
    for hop in HOPS:
        for shape, text in [("mono", "one path"), ("stereo", "true stereo")]:
            row(f"{text}, hop {hop}: bare, a frame", frame, f"{shape}_{hop}_0s5", "{:,.1f}")
            row(f"{text}, hop {hop}: in `steady<>`, a frame", frame, f"steady_{shape}_{hop}_0s5", "{:,.1f}")
            row(f"{text}, hop {hop}: in `steady<>`, spread, a frame", frame, f"steady_{shape}_{hop}_0s5_spread", "{:,.1f}")
            row(f"{text}, hop {hop}: bare, the worst callback", worst, f"{shape}_{hop}_0s5")
            row(f"{text}, hop {hop}: in `steady<>`, the worst callback", worst, f"steady_{shape}_{hop}_0s5")
            row(f"{text}, hop {hop}: in `steady<>`, spread, the worst callback", worst, f"steady_{shape}_{hop}_0s5_spread")
        row(f"`mix`, four `steady<>` in `parallel`, `mix`, hop {hop}: a frame", frame, f"chain_four_{hop}_0s5", "{:,.1f}")
        row(f"the same, spread: a frame", frame, f"chain_four_{hop}_0s5_spread", "{:,.1f}")
        row(f"`mix`, four `steady<>` in `parallel`, `mix`, hop {hop}: the worst callback", worst, f"chain_four_{hop}_0s5")
        row(f"the same, spread: the worst callback", worst, f"chain_four_{hop}_0s5_spread")
        ratio_row(f"the composed chain over `steady<>` of the one stage, hop {hop}: a frame", frame, f"chain_four_{hop}_0s5",
                  f"steady_stereo_{hop}_0s5")
    print()

    head("An exchange faded over its hop, 0.5 s: the worst callback", keys)
    for hop in HOPS:
        for shape, text in [("mono", "one path"), ("stereo", "true stereo")]:
            row(f"{text}, hop {hop}: a hop without", worst, f"{shape}_{hop}_0s5")
            row(f"{text}, hop {hop}: the faded hop", worst, f"xfade_{shape}_{hop}_0s5")
            ratio_row(f"{text}, hop {hop}: faded over not", worst, f"xfade_{shape}_{hop}_0s5", f"{shape}_{hop}_0s5")
    print()

    head("The designer, a response of 2 s (96,000 taps), one path, in double", keys)
    for hop in HOPS:
        n = partitions(96000, hop)
        row(f"hop {hop}: the call ({n} transforms of {2 * hop})", worst, f"design_{hop}_2s")
        print(f"| hop {hop}: a partition of it | "
              + " | ".join(f"{worst(k, f'design_{hop}_2s') / n:,.0f}" if has(k, f"design_{hop}_2s") else "not counted" for k in keys)
              + " |")
        print(f"| hop {hop}: over a hop of the stage running it | "
              + " | ".join(f"{worst(k, f'design_{hop}_2s') / worst(k, f'mono_{hop}_2s'):.1f}"
                           if has(k, f"design_{hop}_2s") and has(k, f"mono_{hop}_2s") else "not counted" for k in keys) + " |")
    print()

    # The checksums: one on every key, and the pairs that are one arithmetic.
    names = sorted(set().union(*(counts[k].keys() for k in keys)))
    everywhere = [n for n in names if all(has(k, n) for k in keys) and not n.endswith(("_vector", "_twopass"))]
    one = [n for n in everywhere if len({counts[k][n]["checksum"] for k in keys}) == 1]
    apart = [n for n in everywhere if n not in one]
    print(f"Of {len(everywhere)} workloads with the scalar kernel counted on every key, {len(one)} print one checksum on all of them"
          + ("." if not apart else "; the others: " + ", ".join(apart) + "."))

    def same(a, b):
        return all(counts[k][a]["checksum"] == counts[k][b]["checksum"] for k in keys if has(k, a) and has(k, b))

    pairs = [(n + "_spread", n) for n in names if n + "_spread" in names and not n.startswith(("steady", "chain"))]
    print(f"Spread and not spread print one checksum in {sum(same(a, b) for a, b in pairs)} of {len(pairs)} pairs of bare stages.")
    print("`fft_fir_any` and the sketch at one partition print one checksum: "
          + ", ".join(f"{ch} {'yes' if same(f'fft_fir_{ch}', f'one_{ch}') else 'NO'}" for ch in ("mono", "stereo")) + ".")
    print("A ring of scalars and a ring of bins print one checksum: "
          + ", ".join(f"hop {hop} {'yes' if same(f'stereo_{hop}_0s5_scalars', f'stereo_{hop}_0s5') else 'NO'}" for hop in HOPS) + ".")
    print("Input by input and older partitions first print one checksum: "
          + ", ".join(f"hop {hop} {'yes' if same(f'stereo_{hop}_0s5_byinput', f'stereo_{hop}_0s5') else 'no'}" for hop in HOPS) + ".")
    print()

    # Where the tables and rings were placed.
    head("Workloads whose tables and rings pass the tree's linker script's data: bytes placed by the sketch's fragment", keys)
    for n in names:
        if any(has(k, n) and counts[k][n]["big"] for k in keys):
            print(f"| {n} | " + " | ".join((f"{counts[k][n]['big']:,}" if counts[k][n]["big"] else "fits") if has(k, n)
                                           else "not counted" for k in keys) + " |")
    held = {k: sum(1 for n in names if has(k, n) and not counts[k][n]["big"]) for k in keys}
    print()
    print("Held by the tree's linker script as it is: " + ", ".join(f"{k} {held[k]} of {len(counts[k])}" for k in keys) + ".")


if __name__ == "__main__":
    main()
