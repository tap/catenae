#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the revised partitioned convolution sketch's counts as the tables a design quotes, from the
counts_<key>.json beside this script (the first sketch's count.py writes them from a tree of
pfir2_main.cpp's workloads) and the first sketch's own records, ../counts_<key>.json: instructions,
and nothing else.

  python3 docs/sketches/partitioned_fir/second/table2.py                  every table, every key a column
  python3 docs/sketches/partitioned_fir/second/table2.py summary [KEY ...]  one key a table (m4f unless named),
                                                                            a workload a row and a shape a column

A workload counts 4,096 frames in callbacks of 64. "A frame" is the sum over the callbacks counted,
over 4,096; "the worst callback" is the largest single one. A workload named _set1 or _setlast has
a design set before the first or the last callback of every counted hop, so every counted hop is
exchanged; the set_design() itself is outside the count. _set4, at hop 512 alone, is before callback
4 of the hop's 8.
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FIRST = os.path.dirname(HERE)
KEYS = ["host", "m4f", "m33", "m55"]
FRAMES = 4096
CALL = 64
HOPS = [128, 512]
LENGTHS = [("0s5", 24000, "0.5 s"), ("2s", 96000, "2 s")]
SHAPES = [("mono", "one path"), ("stereo", "true stereo")]
VARIANTS = ["", "_spread", "_prop", "_fade", "_fade_spread", "_fade_prop", "_step_set1", "_step_spread_set1",
            "_step_spread_set4", "_step_spread_setlast", "_fade_set1", "_fade_spread_set1", "_fade_spread_set4",
            "_fade_spread_setlast", "_fade_prop_set1", "_fade_prop_setlast"]


def partitions(taps, hop):
    return (taps + hop - 1) // hop


def load(where):
    return {k: json.load(open(os.path.join(where, f"counts_{k}.json"))) for k in KEYS
            if os.path.exists(os.path.join(where, f"counts_{k}.json"))}


SUMMARY = [("", "no design set, not spread"), ("_spread", "no design set, spread over the hop less a callback"),
           ("_prop", "no design set, spread over the hop"),
           ("_step_spread_set1", "step, spread, set before the hop's first callback"),
           ("_step_spread_set4", "step, spread, set before callback 4 of 8"),
           ("_step_spread_setlast", "step, spread, set before the completing callback"),
           ("_fade_set1", "fade, not spread"),
           ("_fade_spread_set1", "fade, spread, set before the hop's first callback"),
           ("_fade_spread_set4", "fade, spread, set before callback 4 of 8"),
           ("_fade_spread_setlast", "fade, spread, set before the completing callback"),
           ("_fade_prop_set1", "fade, spread over the hop, set before the hop's first callback"),
           ("_fade_prop_setlast", "fade, spread over the hop, set before the completing callback")]


def summary(counts, keys):
    """One key a table: a workload a row, a shape a column; then each as a ratio to the shape's first row."""
    shapes = [(f"{shape}_{hop}_{tag}", f"{text}, hop {hop}, {seconds}") for shape, text in SHAPES for hop in HOPS
              for tag, _, seconds in LENGTHS]
    for k in keys:
        d = counts[k]
        for what, f, form in [("the worst callback of 64 frames", lambda r: r["worst"], "{:,.0f}"),
                              ("an output frame, the mean", lambda r: r["total"] / FRAMES, "{:,.1f}")]:
            for as_ratio in (False, True):
                print(f"| `{k}`: {what}" + (", over the shape's first row" if as_ratio else "") + " | "
                      + " | ".join(text for _, text in shapes) + " |")
                print("|---|" + "---:|" * len(shapes))
                for suffix, text in SUMMARY:
                    cells = []
                    for base, _ in shapes:
                        r = d.get(base + suffix)
                        if not r:
                            cells.append("not built")
                        elif as_ratio:
                            cells.append(f"{f(r) / f(d[base]):.3f}")
                        else:
                            cells.append(form.format(f(r)))
                    print(f"| {text} | " + " | ".join(cells) + " |")
                print()


def main():
    counts = load(HERE)
    first = load(FIRST)
    if len(sys.argv) > 1 and sys.argv[1] == "summary":
        summary(counts, sys.argv[2:] or ["m4f"])
        return
    keys = [k for k in KEYS if k in counts]

    def head(title):
        print(f"| {title} | " + " | ".join(keys) + " |")
        print("|---|" + "---:|" * len(keys))

    def get(k, name, source=None):
        return (source or counts).get(k, {}).get(name)

    def frame(r):
        return r["total"] / FRAMES

    def worst(r):
        return r["worst"]

    def row(label, f, name, form="{:,.0f}", source=None):
        print(f"| {label} | " + " | ".join(form.format(f(get(k, name, source))) if get(k, name, source) else "not counted"
                                           for k in keys) + " |")

    def ratio(label, f, over, under, over_source=None, under_source=None, form="{:.3f}"):
        cells = []
        for k in keys:
            a, b = get(k, over, over_source), get(k, under, under_source)
            cells.append(form.format(f(a) / f(b)) if a and b else "not counted")
        print(f"| {label} | " + " | ".join(cells) + " |")

    def place(label, name, hop):
        per = hop // CALL
        cells = []
        for k in keys:
            r = get(k, name)
            if not r:
                cells.append("not counted")
                continue
            at = (r["worst_call"] - 1) % per + 1
            cells.append("the completing one" if at == per else f"{at} of {per}")
        print(f"| {label} | " + " | ".join(cells) + " |")

    def yes(label, a, b, a_source=None, b_source=None):
        cells = []
        for k in keys:
            x, y = get(k, a, a_source), get(k, b, b_source)
            cells.append(("yes" if x["checksum"] == y["checksum"] else "no") if x and y else "not counted")
        print(f"| {label} | " + " | ".join(cells) + " |")

    grid = [(shape, text, hop, tag, taps, seconds) for shape, text in SHAPES for hop in HOPS for tag, taps, seconds in LENGTHS]

    def title(text, hop, taps, seconds):
        return f"{text}, hop {hop}, {seconds} ({partitions(taps, hop)} partitions)"

    print("Instructions. `host` is x86-64 under callgrind; `m4f`, `m33` and `m55` are under QEMU's plugin.\n")

    # 1. The revised stage beside the first sketch's.
    print("### Table 1. The revised stage beside the first sketch's\n")
    for suffix, text in [("", "the work on the completing call"), ("_spread", "spread over the hop less a callback")]:
        head(f"An output frame, the mean; {text}")
        for shape, what, hop, tag, taps, seconds in grid:
            name = f"{shape}_{hop}_{tag}{suffix}"
            row(f"{title(what, hop, taps, seconds)}: revised", frame, name, "{:,.1f}")
            row(f"{title(what, hop, taps, seconds)}: the first sketch's", frame, name, "{:,.1f}", first)
            ratio(f"{title(what, hop, taps, seconds)}: revised over the first", frame, name, name, None, first, "{:.4f}")
        print()
        head(f"The worst callback of 64 frames; {text}")
        for shape, what, hop, tag, taps, seconds in grid:
            name = f"{shape}_{hop}_{tag}{suffix}"
            row(f"{title(what, hop, taps, seconds)}: revised", worst, name)
            row(f"{title(what, hop, taps, seconds)}: the first sketch's", worst, name, "{:,.0f}", first)
            ratio(f"{title(what, hop, taps, seconds)}: revised over the first", worst, name, name, None, first, "{:.4f}")
            yes(f"{title(what, hop, taps, seconds)}: the first sketch's checksum", name, name, None, first)
        print()

    def spans(title, pairs, sources=(None, None)):
        """The least and the largest of f(over) / f(under) over `pairs`, a key a column."""
        for what, f in [("a frame", frame), ("the worst callback", worst)]:
            cells = []
            for k in keys:
                held = [f(get(k, a, sources[0])) / f(get(k, b, sources[1])) for a, b in pairs
                        if get(k, a, sources[0]) and get(k, b, sources[1])]
                cells.append(f"{min(held):.4f} to {max(held):.4f}" if held else "not counted")
            print(f"| {title}: {what} | " + " | ".join(cells) + " |")

    head("The least and the largest ratio of the rows above and below")
    both = [f"{shape}_{hop}_{tag}{suffix}" for shape, _, hop, tag, _, _ in grid for suffix in ("", "_spread")]
    spans("revised over the first sketch's, the 16 workloads", [(n, n) for n in both], (None, first))
    spans("`exchange::fade` with no design set over `exchange::step`, the 24 pairs",
          [(f"{shape}_{hop}_{tag}_fade{suffix}", f"{shape}_{hop}_{tag}{suffix}") for shape, _, hop, tag, _, _ in grid
           for suffix in ("", "_spread", "_prop")])
    print()

    head("`exchange::fade` with no design set, over `exchange::step`")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        for suffix, text in [("", "not spread"), ("_spread", "spread over the hop less a callback"), ("_prop", "spread over the hop")]:
            ratio(f"{title(what, hop, taps, seconds)}, {text}: a frame", frame, f"{base}_fade{suffix}", base + suffix, form="{:.4f}")
            ratio(f"{title(what, hop, taps, seconds)}, {text}: the worst callback", worst, f"{base}_fade{suffix}", base + suffix,
                  form="{:.4f}")
    print()

    head("The stage over the own-type designer's table, one path, 0.5 s")
    for hop in HOPS:
        row(f"hop {hop}: the double designer's table, a frame", frame, f"mono_{hop}_0s5", "{:,.1f}")
        row(f"hop {hop}: the own-type designer's table, a frame", frame, f"mono_{hop}_0s5_own", "{:,.1f}")
        row(f"hop {hop}: the double designer's table, the worst callback", worst, f"mono_{hop}_0s5")
        row(f"hop {hop}: the own-type designer's table, the worst callback", worst, f"mono_{hop}_0s5_own")
        yes(f"hop {hop}: one checksum", f"mono_{hop}_0s5_own", f"mono_{hop}_0s5")
    print()

    # 2. An exchange inside the stage.
    print("### Table 2. An exchange inside the stage: a design set before every counted hop\n")
    head("Not spread: the worst callback")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        t = title(what, hop, taps, seconds)
        row(f"{t}: a hop with no exchange", worst, base)
        row(f"{t}: step, set before the hop's first callback", worst, base + "_step_set1")
        ratio(f"{t}: step over no exchange", worst, base + "_step_set1", base, form="{:.4f}")
        row(f"{t}: fade, set before the hop's first callback", worst, base + "_fade_set1")
        ratio(f"{t}: fade over no exchange", worst, base + "_fade_set1", base)
        if any(get(k, f"xfade_{base}", first) for k in keys):
            row(f"{t}: the first sketch's fade outside the stage", worst, f"xfade_{base}", "{:,.0f}", first)
            ratio(f"{t}: the first sketch's fade over its hop with none", worst, f"xfade_{base}", base, first, first)
            ratio(f"{t}: the fade inside over the first sketch's fade outside", worst, base + "_fade_set1", f"xfade_{base}",
                  None, first, "{:.4f}")
    print()
    head("Not spread: an output frame, the mean, every hop exchanged")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        t = title(what, hop, taps, seconds)
        row(f"{t}: no exchange", frame, base, "{:,.1f}")
        row(f"{t}: step", frame, base + "_step_set1", "{:,.1f}")
        ratio(f"{t}: step over no exchange", frame, base + "_step_set1", base, form="{:.4f}")
        row(f"{t}: fade", frame, base + "_fade_set1", "{:,.1f}")
        ratio(f"{t}: fade over no exchange", frame, base + "_fade_set1", base)
    print()
    head("Spread over the hop less a callback: the worst callback")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        t = title(what, hop, taps, seconds)
        row(f"{t}: a spread hop with no exchange", worst, base + "_spread")
        row(f"{t}: the hop not spread, no exchange", worst, base)
        for kind in ("step", "fade"):
            for at, text in [("set1", "set before the hop's first callback"), ("setlast", "set before the completing callback")]:
                name = f"{base}_{kind}_spread_{at}"
                row(f"{t}: {kind}, {text}", worst, name)
                ratio(f"{t}: {kind}, {text}, over a spread hop with none", worst, name, base + "_spread")
                ratio(f"{t}: {kind}, {text}, over the hop not spread with none", worst, name, base)
                place(f"{t}: {kind}, {text}: which callback of the hop is the worst", name, hop)
        ratio(f"{t}: fade set before the completing callback, over the faded hop not spread", worst,
              base + "_fade_spread_setlast", base + "_fade_set1")
        if hop == 512:
            for kind in ("step", "fade"):
                name = f"{base}_{kind}_spread_set4"
                row(f"{t}: {kind}, set before callback 4 of 8", worst, name)
                ratio(f"{t}: {kind}, set before callback 4 of 8, over a spread hop with none", worst, name, base + "_spread")
                ratio(f"{t}: {kind}, set before callback 4 of 8, over the hop not spread with none", worst, name, base)
                place(f"{t}: {kind}, set before callback 4 of 8: which callback of the hop is the worst", name, hop)
    print()
    head("Spread over the hop less a callback: an output frame, the mean, every hop exchanged")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        t = title(what, hop, taps, seconds)
        row(f"{t}: no exchange", frame, base + "_spread", "{:,.1f}")
        for kind in ("step", "fade"):
            for at, text in [("set1", "set before the first callback"), ("setlast", "set before the completing callback")]:
                name = f"{base}_{kind}_spread_{at}"
                row(f"{t}: {kind}, {text}", frame, name, "{:,.1f}")
                ratio(f"{t}: {kind}, {text}, over no exchange", frame, name, base + "_spread")
            if hop == 512:
                name = f"{base}_{kind}_spread_set4"
                row(f"{t}: {kind}, set before callback 4 of 8", frame, name, "{:,.1f}")
                ratio(f"{t}: {kind}, set before callback 4 of 8, over no exchange", frame, name, base + "_spread")
    print()

    # 3. The proportional spread.
    print("### Table 3. The proportional spread (Spread = Hop) beside Spread = Hop less the callback\n")
    head("The worst callback of 64 frames, no exchange")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        t = title(what, hop, taps, seconds)
        row(f"{t}: not spread", worst, base)
        row(f"{t}: spread over {hop - CALL} frames", worst, base + "_spread")
        row(f"{t}: spread over {hop} frames", worst, base + "_prop")
        ratio(f"{t}: over {hop} frames, over {hop - CALL}", worst, base + "_prop", base + "_spread")
        ratio(f"{t}: over {hop - CALL} frames, over not spread", worst, base + "_spread", base)
        ratio(f"{t}: over {hop} frames, over not spread", worst, base + "_prop", base)
        place(f"{t}: over {hop - CALL} frames, which callback is the worst", base + "_spread", hop)
        place(f"{t}: over {hop} frames, which callback is the worst", base + "_prop", hop)
        n = hop // CALL
        print(f"| {t}: the hop not spread, over its {n} callbacks (an even share) | "
              + " | ".join(f"{worst(get(k, base)) / n:,.0f}" if get(k, base) else "not counted" for k in keys) + " |")
        for suffix, frames in (("_spread", hop - CALL), ("_prop", hop)):
            print(f"| {t}: over {frames} frames, the worst callback over an even share | "
                  + " | ".join(f"{worst(get(k, base + suffix)) * n / worst(get(k, base)):.3f}"
                               if get(k, base) and get(k, base + suffix) else "not counted" for k in keys) + " |")
    print()
    head("An output frame, the mean, no exchange")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        t = title(what, hop, taps, seconds)
        row(f"{t}: spread over {hop - CALL} frames", frame, base + "_spread", "{:,.1f}")
        row(f"{t}: spread over {hop} frames", frame, base + "_prop", "{:,.1f}")
        ratio(f"{t}: over {hop} frames, over {hop - CALL}", frame, base + "_prop", base + "_spread", form="{:.4f}")
    print()
    head("A faded exchange under either spread: the worst callback")
    for shape, what, hop, tag, taps, seconds in grid:
        base = f"{shape}_{hop}_{tag}"
        t = title(what, hop, taps, seconds)
        for at, text in [("set1", "set before the first callback"), ("setlast", "set before the completing callback")]:
            row(f"{t}: over {hop - CALL} frames, {text}", worst, f"{base}_fade_spread_{at}")
            row(f"{t}: over {hop} frames, {text}", worst, f"{base}_fade_prop_{at}")
            ratio(f"{t}: over {hop} frames, over {hop - CALL}, {text}", worst, f"{base}_fade_prop_{at}", f"{base}_fade_spread_{at}")
            ratio(f"{t}: over {hop} frames, {text}, over its hop with no exchange", worst, f"{base}_fade_prop_{at}", base + "_prop")
    print()

    if "host" in counts:
        print("Where a hop's work falls on the host, a callback at a time (the first counted hop; callbacks of 64):\n")
        for shape, hop, tag in [("stereo", 512, "0s5"), ("mono", 512, "2s"), ("stereo", 128, "0s5")]:
            for v in VARIANTS:
                r = counts["host"].get(f"{shape}_{hop}_{tag}{v}")
                if r:
                    print(f"    {shape}_{hop}_{tag}{v}: " + ", ".join(f"{x:,}" for x in r["hop"][:hop // CALL]))
            print()

    # 4. The designer.
    print("### Table 4. The designer, a response of 2 s (96,000 taps), one path\n")
    head("One `from_spec()`")
    for hop in HOPS:
        n = partitions(96000, hop)
        own, dbl, was, running = f"design_own_{hop}_2s", f"design_double_{hop}_2s", f"design_{hop}_2s", f"mono_{hop}_2s"
        row(f"hop {hop}: the stage's own type, the call ({n} transforms of {2 * hop})", worst, own)
        row(f"hop {hop}: in double, into the packed table, the call", worst, dbl)
        row(f"hop {hop}: the first sketch's, in double, the call", worst, was, "{:,.0f}", first)
        ratio(f"hop {hop}: the double designer over the own type", worst, dbl, own, form="{:.2f}")
        ratio(f"hop {hop}: the packed double designer over the first sketch's", worst, dbl, was, None, first, "{:.4f}")
        print(f"| hop {hop}: the own type, a partition of it | "
              + " | ".join(f"{worst(get(k, own)) / n:,.0f}" if get(k, own) else "not counted" for k in keys) + " |")
        print(f"| hop {hop}: in double, a partition of it | "
              + " | ".join(f"{worst(get(k, dbl)) / n:,.0f}" if get(k, dbl) else "not counted" for k in keys) + " |")
        row(f"hop {hop}: a hop of the stage running the design ({n} terms)", worst, running)
        ratio(f"hop {hop}: the own type's call, in hops of the stage running it", worst, own, running, form="{:.2f}")
        ratio(f"hop {hop}: the double designer's call, in hops of the stage running it", worst, dbl, running, form="{:.2f}")
        print(f"| hop {hop}: the own type, a partition in hops of the stage running it | "
              + " | ".join(f"{worst(get(k, own)) / n / worst(get(k, running)):.4f}" if get(k, own) and get(k, running)
                           else "not counted" for k in keys) + " |")
        print(f"| hop {hop}: in double, a partition in hops of the stage running it | "
              + " | ".join(f"{worst(get(k, dbl)) / n / worst(get(k, running)):.4f}" if get(k, dbl) and get(k, running)
                           else "not counted" for k in keys) + " |")
        short = f"mono_{hop}_0s5"
        between = n - partitions(24000, hop)

        def term(k):
            return (worst(get(k, running)) - worst(get(k, short))) / between

        print(f"| hop {hop}: a term of the stage's sum (the 2 s hop less the 0.5 s hop, over the {between} partitions between) | "
              + " | ".join(f"{term(k):,.1f}" if get(k, running) and get(k, short) else "not counted" for k in keys) + " |")
        print(f"| hop {hop}: the hop's fixed part (the 2 s hop less {n} such terms) | "
              + " | ".join(f"{worst(get(k, running)) - n * term(k):,.0f}" if get(k, running) and get(k, short)
                           else "not counted" for k in keys) + " |")
        print(f"| hop {hop}: the own type, a partition in terms of the stage's sum | "
              + " | ".join(f"{worst(get(k, own)) / n / term(k):.2f}" if get(k, own) and get(k, running) and get(k, short)
                           else "not counted" for k in keys) + " |")
        yes(f"hop {hop}: the packed double designer's table has the first sketch's checksum", dbl, was, None, first)
        yes(f"hop {hop}: the own type's table has the double designer's checksum", own, dbl)
    print()

    # 5. The checksums.
    print("### Table 5. The checksums\n")
    names = sorted(set().union(*(counts[k].keys() for k in keys)))
    everywhere = [n for n in names if all(get(k, n) for k in keys)]
    one = [n for n in everywhere if len({counts[k][n]["checksum"] for k in keys}) == 1]
    apart = [n for n in everywhere if n not in one]
    print(f"Of {len(everywhere)} workloads counted on every key ({', '.join(keys)}), {len(one)} print one checksum on all of them"
          + ("." if not apart else "; the others: " + ", ".join(apart) + "."))

    def same(group, k):
        held = [counts[k][n]["checksum"] for n in group if get(k, n)]
        return len(held) == len(group) and len(set(held)) == 1

    groups = {
        "no design set: not spread, spread over the hop less a callback and over the hop, step and fade (6 workloads a shape)":
            ["", "_spread", "_prop", "_fade", "_fade_spread", "_fade_prop"],
        "step, a design set: not spread and set first, spread and set first, spread and set last (3 a shape)":
            ["_step_set1", "_step_spread_set1", "_step_spread_setlast"],
        "fade, a design set: not spread, spread either way, set first and set last (5 a shape)":
            ["_fade_set1", "_fade_spread_set1", "_fade_spread_setlast", "_fade_prop_set1", "_fade_prop_setlast"],
    }
    shapes = [f"{shape}_{hop}_{tag}" for shape, _, hop, tag, _, _ in grid]
    head("Shapes of 8 whose workloads print one checksum")
    for text, suffixes in groups.items():
        print(f"| {text} | " + " | ".join(str(sum(same([s + v for v in suffixes], k) for s in shapes)) for k in keys) + " |")
    print("| no design set: the first sketch's checksum of the same shape | "
          + " | ".join(str(sum(1 for s in shapes if get(k, s) and get(k, s, first) and
                               counts[k][s]["checksum"] == first[k][s]["checksum"])) for k in keys) + " |")
    print("| step with a design set, fade with a design set and no design set: three checksums | "
          + " | ".join(str(sum(1 for s in shapes if all(get(k, s + v) for v in ("", "_step_set1", "_fade_set1")) and
                               len({counts[k][s + v]["checksum"] for v in ("", "_step_set1", "_fade_set1")}) == 3))
                       for k in keys) + " |")
    at512 = [s for s in shapes if "_512_" in s]
    for kind in ("step", "fade"):
        print(f"| hop 512, {kind}, spread, set before callback 4 of 8: the checksum of `_{kind}_set1` (shapes of {len(at512)}) | "
              + " | ".join(str(sum(1 for s in at512 if get(k, f"{s}_{kind}_spread_set4") and get(k, f"{s}_{kind}_set1") and
                                   counts[k][f"{s}_{kind}_spread_set4"]["checksum"] == counts[k][f"{s}_{kind}_set1"]["checksum"]))
                           for k in keys) + " |")
    print()
    head("The checksums of the exchanged workloads, true stereo, 0.5 s")
    for hop in HOPS:
        for v in ("", "_step_set1", "_fade_set1", "_fade_spread_setlast"):
            n = f"stereo_{hop}_0s5{v}"
            print(f"| `{n}` | " + " | ".join(counts[k][n]["checksum"] if get(k, n) else "not counted" for k in keys) + " |")
        n = f"xfade_stereo_{hop}_0s5"
        print(f"| the first sketch's `{n}` | "
              + " | ".join(first[k][n]["checksum"] if get(k, n, first) else "not counted" for k in keys) + " |")
    print()

    # Where the tables and rings were placed.
    print("### Table 6. What the boards hold\n")
    head("Workloads whose tables and ring pass the tree's linker script's data: bytes placed by the first sketch's fragment")
    for n in names:
        if any(get(k, n) and counts[k][n]["big"] for k in keys):
            print(f"| {n} | " + " | ".join((f"{counts[k][n]['big']:,}" if counts[k][n]["big"] else "fits") if get(k, n)
                                           else "not counted" for k in keys) + " |")
    print()
    print("Held by the tree's linker script as it is: "
          + ", ".join(f"{k} {sum(1 for n in names if get(k, n) and not counts[k][n]['big'])} of {len(counts[k])}" for k in keys)
          + ".")


if __name__ == "__main__":
    main()
