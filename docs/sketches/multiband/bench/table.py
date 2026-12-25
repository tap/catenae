#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The tables of out/'s records, and what the rows must agree on:

    python3 -B table.py [KEY...]      every key there is a record for by default; run from anywhere

Throwaway (docs/sketches/multiband). It prints and writes out/tables.txt, and returns 1 where two rows
that must write one output print two checksums. A count is one row's whole run, or on the host what
callgrind collected in it: 1000 calls of 64 frames unless a row's name says otherwise, the input made
and two values folded a call included, as in every row of the ratchet's. `less the harness` takes from it
the count of the row that does that alone. A stereo row's frame is both channels'."""

import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
OUT = HERE / "out"
KEYS = ["host", "m4-softfp", "m4f", "m33", "m55"]
CALLS = 1000
FRAMES = 64
LENGTHS = (1, 8, 64, 512)
SHAPES = [(2, 4), (3, 4), (4, 4), (5, 4), (6, 4), (8, 4), (2, 8), (3, 8), (4, 8), (2, 1), (2, 2), (2, 3)]
PROBED = [(2, 4), (3, 4), (4, 4), (5, 4), (8, 4), (2, 8), (3, 8)]  # the shapes counted each way and on a long ramp
# How the crossover's resting loop is compiled: a row's ending, and the way in words.
WAYS = [("", "each form's own"), ("_one", "one of both"), ("_inl", "inlined"), ("_nc", "own, not copied")]
BANKS = [(10, 1), (31, 1), (31, 3)]  # the banks counted in both forms
COMPOSED = [("b3", 3, 4), ("b4", 4, 4), ("b5", 5, 4), ("b3_o8", 3, 8)]  # the multibands of compressors held as constants
ASKED = [("b2", 2, 4), ("b3", 3, 4), ("b4", 4, 4), ("b5", 5, 4), ("b6", 6, 4), ("b3_o8", 3, 8)]  # catedyn's battery's
SUMS = (2, 3, 4, 5, 6, 8)
LINES = []
BAD = []


def say(text=""):
    LINES.append(text.rstrip())


def load(name):
    path = OUT / name
    return json.loads(path.read_text()) if path.exists() else {}


def order(o):
    return f"LR{o}" if o % 2 == 0 else f"BW{o}"


def shape_name(b, o):
    return f"{b} bands {order(o)}"


class Key:
    def __init__(self, key):
        self.key = key
        self.rows = load(f"counts-{key}.json")[key]
        self.library = load(f"baseline-{key}.json").get(key, {})
        self.code = load(f"code-{key}.json")
        self.small = load(f"small-{key}.json").get(key, {})

    def has(self, row):
        return row in self.rows

    def n(self, row):
        return self.rows[row]["insns"]

    def call(self, row):
        return self.n(row) / CALLS

    def frame(self, row, frames=FRAMES):
        return self.n(row) / CALLS / frames

    def net(self, row, harness="harness_n64", frames=FRAMES):
        return (self.n(row) - self.n(harness)) / CALLS / frames


def table(title, keys, head, rows, cell):
    """One line a row, one group of columns a key; `cell(key, row)` gives the group's strings."""
    say(title)
    say()
    first = max([len(str(r[0])) for r in rows] + [4])
    groups = {k.key: [cell(k, r) for r in rows] for k in keys}
    widths = [max([len(h)] + [len(g[i]) for k in keys for g in groups[k.key]]) for i, h in enumerate(head)]
    wide = sum(widths) + 2 * (len(head) - 1)
    say(" " * first + "".join(f"  | {k.key:<{wide}}" for k in keys))
    say(" " * first + "".join("  | " + "  ".join(f"{h:>{w}}" for h, w in zip(head, widths)) for _ in keys))
    for at, r in enumerate(rows):
        say(f"{r[0]:<{first}}" + "".join("  | " + "  ".join(f"{c:>{w}}" for c, w in zip(groups[k.key][at], widths))
                                        for k in keys))
    say()


def bank_row(form, b, s, c, n, bare=False):
    """The row of a bank in a form, in a chain of one or bare; the static form's of 64 frames in a chain has a short name."""
    if form == "steps" and not bare:
        return f"bank_{b}x{s}_ch{c}" + ("" if n == 64 else f"_n{n}")
    return f"bank_{'bare_' if bare else ''}{form}_{b}x{s}_ch{c}_n{n}"


def must_agree(keys):
    pairs = []
    for b, o in SHAPES:
        for n in LENGTHS:
            tail = f"b{b}_o{o}_n{n}"
            pairs += [(f"xo_steps_{tail}", f"xo_rest_{tail}"), (f"xo_steps_{tail}", f"xoc_steps_{tail}"),
                      (f"xo_steps_{tail}", f"xoc_rest_{tail}")]
        at = f"b{b}_o{o}_n64"
        pairs += [(f"xo_ramp_{at}", f"xoc_ramp_{at}"), (f"xo_ramp_{at}", f"xo_ramp_{at}_patched"),
                  (f"xo_ramp_{at}", f"xo_ramp_{at}_channel")]
        pairs += [(f"xo_{form}_{at}", f"xo_{form}_{at}_novec") for form in ("steps", "rest", "ramp")]
        pairs += [(f"xo_steps_{at}", f"xo_const_{at}"), (f"xo_steps_{at}", f"xoc_const_{at}")]
    for b, o in PROBED:
        pairs += [(f"xo_steps_b{b}_o{o}_n64", f"xo_{form}_b{b}_o{o}_n64{way}")
                  for form in ("steps", "const", "rest") for way, _ in WAYS[1:]]
        pairs += [(f"xo_steps_b{b}_o{o}_n64", f"xoc_{form}_b{b}_o{o}_n64{way}") for form in ("steps", "const") for way, _ in WAYS[1:]]
    for b in SUMS:
        pairs += [(f"split_sum_steps_b{b}", f"split_sum_rest_b{b}"), (f"mb_gain_steps_b{b}", f"mb_gain_rest_b{b}")]
    pairs.append(("split_sum_steps_b3_o8", "split_sum_rest_b3_o8"))
    for at, _, _ in ASKED:
        pairs += [(f"mb_comp_steps_{at}", f"mb_comp_rest_{at}"), (f"mb_comp_ramp_{at}", f"mb_comp_ramp_{at}_patched")]
    for b in (2, 3, 4, 8):
        pairs += [(f"mb_gain_steps_b{b}", f"mb_gain_{form}_b{b}{way}") for form in ("steps", "const")
                  for way in ("", "_one", "_inl") if form + way != "steps"]
        pairs += [(f"split_sum_steps_b{b}", f"split_sum_{form}_b{b}{way}") for form in ("steps", "const")
                  for way in ("", "_one", "_inl") if form + way != "steps"]
    for at, _, _ in COMPOSED:
        pairs += [(f"mb_comp_{form}_{at}", f"mb_comp_{form}_{at}{way}") for form in ("steps", "const") for way in ("_one", "_inl")]
    # Where the compiler may fuse, a constant compressor's bits are its own (below): asked of the rows that fuse nothing.
    pairs += [("compressor_off", "compressor_const_off"), ("mb_comp_steps_b3_off", "mb_comp_const_b3_off")]
    for b, s in BANKS:
        for c in (1, 2):
            for n in LENGTHS:
                pairs.append((bank_row("steps", b, s, c, n), bank_row("rest", b, s, c, n)))
            pairs += [(bank_row("steps", b, s, c, 64), bank_row(form, b, s, c, 64, True)) for form in ("steps", "rest")]
            pairs += [(bank_row("steps", b, s, c, 64), f"bank_const_{b}x{s}_ch{c}"),
                      (bank_row("ramp", b, s, c, 64), bank_row("ramp", b, s, c, 64, True))]
    pairs += [(f"each_band_b{b}", f"{how}_b{b}") for b in (4, 8) for how in ("nested", "balanced")]
    pairs += [("today_gain_b2", "today_two_gain_b2"), ("svf4", "svf4_const"), ("harness_n64", "harness_n64_novec")]
    for k in keys:
        if k.library["svf_4"]["checksum"] != k.rows["svf4"]["checksum"]:
            BAD.append((k.key, "svf_4", "svf4"))
            say(f"{k.key}: svf4 DOES NOT print the checksum of the library's svf_4")
        missing = sorted({r for pair in pairs for r in pair if not k.has(r) and not r.startswith(("mb_comp", "compressor"))})
        if missing:
            BAD.append((k.key, *missing))
            say(f"{k.key}: NOT COUNTED: {', '.join(missing)}")
        asked = [(x, y) for x, y in pairs if k.has(x) and k.has(y)]
        wrong = [(x, y) for x, y in asked if k.rows[x]["checksum"] != k.rows[y]["checksum"]]
        BAD.extend((k.key, *w) for w in wrong)
        say(f"{k.key}: {len(asked)} pairs of rows must print one checksum: "
            + ("all do" if not wrong else "THESE DO NOT: " + ", ".join(f"{x} and {y}" for x, y in wrong)))
        if k.has("compressor_const"):
            alike = [w for w, x, y in (("the compressor alone", "compressor", "compressor_const"),
                                       ("the multiband of three", "mb_comp_steps_b3", "mb_comp_const_b3"))
                     if k.rows[x]["checksum"] == k.rows[y]["checksum"]]
            say(f"{k.key}: at the compiler's own contraction, a constant compressor's bits are a hidden one's in "
                + (" and ".join(alike) if alike else "neither the compressor alone nor the multiband of three"))
    # The other parts' own rows of the same shapes and input, counted in their own build.
    for k in keys:
        path = HERE.parent / "crossover" / "out" / f"icount-{k.key}.json"
        if not path.exists():
            continue
        other = json.loads(path.read_text())
        other = other.get(k.key, other)
        # Their static form is a constant the compiler sees, and `hidden` is the same held as the rows here are.
        beside = [(f"crossover_{form}_{name}", f"xo_{here}_b{b}_o{o}_n64")
                  for form, here in (("steps", "const"), ("hidden", "steps"), ("rest", "rest"), ("ramp", "ramp"))
                  for name, b, o in [("2_f32", 2, 4), ("3_f32", 3, 4), ("4_f32", 4, 4), ("8_f32", 8, 4), ("4_lr8_f32", 4, 8)]]
        say(compared(k, other, "crossover", beside))
    for k in keys:
        path = HERE.parent / "bank" / "out" / f"icount-{k.key}.json"
        if not path.exists():
            continue
        other = json.loads(path.read_text())
        other = other.get(k.key, other)
        beside = [(f"bank_{form}_{b}x{s}_f32", bank_row(here, b, s, 1, 64, True))
                  for form, here in (("static", "steps"), ("resting", "rest")) for b, s in ((10, 1), (31, 3))]
        say(compared(k, other, "bank", beside))
    say()


def compared(k, other, part, beside):
    """How another part's rows, counted in its own build, stand to the rows here: (theirs, ours)."""
    same, moves = 0, []
    for theirs, ours in beside:
        if other[theirs]["checksum"] == k.rows[ours]["checksum"]:
            same += 1
        else:
            BAD.append((k.key, theirs, ours))
        moves.append(k.n(ours) / other[theirs]["insns"] - 1)
    return (f"{k.key}: of the {part} part's {len(beside)} rows of the same shapes, {same} print the checksum of the row "
            f"here; the counts here are {min(moves):+.2%} to {max(moves):+.2%} of theirs")


def baselines(keys):
    recorded = json.loads((HERE.parents[3] / "bench" / "baselines.json").read_text())
    say("1. The library's own rows, counted here and in bench/baselines.json (instructions; the ratchet's tolerance is 3 %)")
    say()
    say(f"{'key':<10} {'row':<30} {'here':>12} {'recorded':>12} {'move':>10}")
    total, rows, most = 0, 0, 0.0
    for k in keys:
        worst, equal = 0.0, 0
        for row, got in k.library.items():
            want = recorded[k.key][row]
            move = (got["insns"] - want) / want
            worst = max(worst, abs(move))
            equal += got["insns"] == want
            say(f"{k.key:<10} {row:<30} {got['insns']:>12} {want:>12} {'equal' if move == 0 else f'{move:+.4%}':>10}")
        say(f"{k.key:<10} {equal} of {len(k.library)} equal, the largest move {worst:.4%}: "
            + ("within the tolerance" if worst <= 0.03 else "BEYOND THE TOLERANCE"))
        say()
        total, rows, most = total + equal, rows + len(k.library), max(most, worst)
    say(f"of all the keys' {rows} rows {total} are equal, and the largest move is {most:.4%}")
    say()


def scale(keys):
    say("2. For scale: the library's rows here, and the harness alone")
    say()
    rows = [("recursive (4th-order Butterworth, gain)", "recursive"), ("svf_1", "svf_1"), ("svf_2", "svf_2"),
            ("svf_4", "svf_4")]
    table("Instructions a stereo frame, and less the harness.", keys, ["a frame", "less"], rows,
          lambda k, r: [f"{k.library[r[1]]['insns'] / 64000:.1f}",
                        f"{(k.library[r[1]]['insns'] - k.n('harness_n64')) / 64000:.1f}"])
    rows = [("svf of four sections, its design hidden from the compiler", "svf4"), ("the same, a constant it sees", "svf4_const")]
    table("The library's svf of four sections counted as the sketch's stages are, its input made out of line "
          "(svf_4's checksum), and less the harness.", keys, ["a frame", "less"], rows,
          lambda k, r: [f"{k.frame(r[1]):.1f}", f"{k.net(r[1]):.1f}"])
    rows = [(f"{n} stereo frames", f"harness_n{n}") for n in LENGTHS]
    rows += [("64 stereo frames, no vectoriser", "harness_n64_novec")]
    rows += [("64 mono frames", "harness_mono_n64"), ("64 frames of 8 channels", "harness_c8_n64"),
             ("64 frames of 16 channels", "harness_c16_n64")]
    table("The harness, instructions a call.", keys, ["a call"], rows, lambda k, r: [f"{k.call(r[1]):.0f}"])


def crossovers(keys):
    rows = [(shape_name(b, o), f"b{b}_o{o}_n64") for b, o in SHAPES]
    say("3. The crossover, stereo, float, calls of 64 frames")
    say()
    table("Bare (its run alone), instructions a stereo frame: static, moving at rest, ramping (63 of the 64 frames, the "
          "last a frame at rest).", keys,
          ["steps", "rest", "ramp"], rows,
          lambda k, r: [f"{k.frame(f'xo_{f}_{r[1]}'):.1f}" for f in ("steps", "rest", "ramp")])
    table("The same less the harness.", keys, ["steps", "rest", "ramp"], rows,
          lambda k, r: [f"{k.net(f'xo_{f}_{r[1]}'):.1f}" for f in ("steps", "rest", "ramp")])
    table("The moving form at rest over the static form, instructions a call of 64 and of the static row; "
          "and a ramping call over one at rest.", keys, ["a call", "rest", "ramp/rest"], rows,
          lambda k, r: [f"{k.call(f'xo_rest_{r[1]}') - k.call(f'xo_steps_{r[1]}'):+.0f}",
                        f"{k.n(f'xo_rest_{r[1]}') / k.n(f'xo_steps_{r[1]}') - 1:+.2%}",
                        f"{k.n(f'xo_ramp_{r[1]}') / k.n(f'xo_rest_{r[1]}'):.3f}"])
    table("What a ramping call costs over the call at rest as the sketch is compiled: as it is; with the compiler's "
          "vectorisers off in both; with a barrier between the channels (patches/patched/ramp_barrier.patch), and a channel "
          "at a time (patches/channel/ramp_by_channel.patch), each over the sketch's own at rest.", keys,
          ["as it is", "none", "barrier", "channel"], rows,
          lambda k, r: [f"{k.n(f'xo_ramp_{r[1]}') / k.n(f'xo_rest_{r[1]}'):.2f}",
                        f"{k.n(f'xo_ramp_{r[1]}_novec') / k.n(f'xo_rest_{r[1]}_novec'):.2f}",
                        f"{k.n(f'xo_ramp_{r[1]}_patched') / k.n(f'xo_rest_{r[1]}'):.2f}",
                        f"{k.n(f'xo_ramp_{r[1]}_channel') / k.n(f'xo_rest_{r[1]}'):.2f}"])
    table("The same four as instructions a stereo frame; and the vectorisers' own part in the call at rest: without them, "
          "over with.", keys, ["as it is", "none", "barrier", "channel", "rest"], rows,
          lambda k, r: [f"{k.frame(f'xo_ramp_{r[1]}'):.1f}", f"{k.frame(f'xo_ramp_{r[1]}_novec'):.1f}",
                        f"{k.frame(f'xo_ramp_{r[1]}_patched'):.1f}", f"{k.frame(f'xo_ramp_{r[1]}_channel'):.1f}",
                        f"{k.n(f'xo_rest_{r[1]}_novec') / k.n(f'xo_rest_{r[1]}') - 1:+.2%}"])
    probed = [(shape_name(b, o), f"b{b}_o{o}_n64") for b, o in PROBED]
    table("A ramp of 4,096 frames set again before every call, so that every frame ramps, over a call at rest, and the "
          "ramp of a call's length again.", keys, ["4,096", "64"], probed,
          lambda k, r: [f"{k.n(f'xo_long_{r[1]}') / k.n(f'xo_rest_{r[1]}'):.3f}",
                        f"{k.n(f'xo_ramp_{r[1]}') / k.n(f'xo_rest_{r[1]}'):.3f}"])
    ways = [w for _, w in WAYS]
    say("The rows of the next eight tables run the crossover bare: its run(), called at one place with a length the compiler "
        "sees, 64, so a copy of the resting function has that length folded into it, and the words where the design is a "
        "constant too.")
    say()
    for form, words in (("steps", "The static form, its design hidden from the compiler"),
                        ("const", "The static form, its design a constant the compiler sees"),
                        ("rest", "The moving form at rest")):
        table(f"{words}, by how the resting loop is compiled (MB42): a function of each form that the compiler may copy, as "
              "the sketch stands; one function of both forms, never copied (SKETCH_CROSSOVER_SHARED_REST=2); inlined into "
              "each form (0); and a function of each form that GCC is told to copy for no constants (-fno-ipa-cp). "
              "Instructions a stereo frame.", keys, ways, probed,
              lambda k, r: [f"{k.frame(f'xo_{form}_{r[1]}{w}'):.1f}" for w, _ in WAYS])
        table("The same over the one function of both.", keys, [ways[0], ways[2], ways[3]], probed,
              lambda k, r: [f"{k.n(f'xo_{form}_{r[1]}{w}') / k.n(f'xo_{form}_{r[1]}_one') - 1:+.1%}" for w in ("", "_inl", "_nc")])
    for form, words in (("steps", "its design hidden"), ("const", "all of the chain a constant the compiler sees")):
        table(f"The static form as a chain of one, {words}: instructions a stereo frame, by how the resting loop is compiled.",
              keys, ways, probed, lambda k, r: [f"{k.frame(f'xoc_{form}_{r[1]}{w}'):.1f}" for w, _ in WAYS])
    table("The chain of one, a function of each form and the loop inlined, over the one function of both: the design hidden and "
          "a constant.", keys, ["own, hid", "own, const", "inl, hid", "inl, const"], probed,
          lambda k, r: [f"{k.n(f'xoc_{f}_{r[1]}{w}') / k.n(f'xoc_{f}_{r[1]}_one') - 1:+.1%}" for w in ("", "_inl")
                        for f in ("steps", "const")])
    table("The constant over the hidden design, bare, each way.", keys, ways, probed,
          lambda k, r: [f"{k.n(f'xo_const_{r[1]}{w}') / k.n(f'xo_steps_{r[1]}{w}') - 1:+.1%}" for w, _ in WAYS])
    if all(k.small for k in keys):
        table("The static form at MinSizeRel, where every other count is Release: its design hidden and a constant, and each "
              "over the one function of both.", keys, ["hidden", "const", "hid/one", "const/one"], probed,
              lambda k, r: [f"{k.small[f'xo_{f}_{r[1]}']['insns'] / 64000:.1f}" for f in ("steps", "const")]
              + [f"{k.small[f'xo_{f}_{r[1]}']['insns'] / k.small[f'xo_{f}_{r[1]}_one']['insns'] - 1:+.1%}"
                 for f in ("steps", "const")])
        small = [(shape_name(b, o), f"xo_steps_b{b}_o{o}_n64", "harness_n64") for b, o in PROBED]
        small += [("svf of four sections", "svf4", "harness_n64"),
                 ("31 bands of 1 section, mono", "bank_31x1_ch1", "harness_mono_n64")]
        table("Instructions a frame less the harness at MinSizeRel and at Release, and the first over the second.", keys,
              ["small", "Release", "over"], small,
              lambda k, r: (lambda x, y: [f"{x:.1f}", f"{y:.1f}", f"{x / y:.2f}"])(
                  (k.small[r[1]]["insns"] - k.small[r[2]]["insns"]) / 64000, k.net(r[1], r[2])))
    table("As a chain of one, instructions a call over the bare stage's.", keys, ["steps", "rest", "ramp"], rows,
          lambda k, r: [f"{k.call(f'xoc_{f}_{r[1]}') - k.call(f'xo_{f}_{r[1]}'):+.0f}" for f in ("steps", "rest", "ramp")])
    rows = [(shape_name(b, o), f"b{b}_o{o}_n64") for b, o in SHAPES]
    table("The static form as a constant the compiler sees, over the same held where it cannot, as the sketch stands: "
          "instructions a call, bare and as a chain of one.", keys, ["bare", "%", "chain", "%"], rows,
          lambda k, r: [c for kind in ("xo", "xoc") for c in
                        (f"{k.call(f'{kind}_const_{r[1]}') - k.call(f'{kind}_steps_{r[1]}'):+.0f}",
                         f"{k.n(f'{kind}_const_{r[1]}') / k.n(f'{kind}_steps_{r[1]}') - 1:+.2%}")])
    rows = [(f"{shape_name(b, o)}, calls of {n}", f"b{b}_o{o}_n{n}") for b, o in SHAPES for n in LENGTHS]
    table("Bare, by the length of a call: instructions a call, and the moving form at rest over the static form.", keys,
          ["steps", "rest", "over", "%"], rows,
          lambda k, r: [f"{k.call(f'xo_steps_{r[1]}'):.0f}", f"{k.call(f'xo_rest_{r[1]}'):.0f}",
                        f"{k.call(f'xo_rest_{r[1]}') - k.call(f'xo_steps_{r[1]}'):+.0f}",
                        f"{k.n(f'xo_rest_{r[1]}') / k.n(f'xo_steps_{r[1]}') - 1:+.2%}"])
    table("The same as a chain of one, whose chunk is 64 frames.", keys, ["steps", "rest", "over", "%"], rows,
          lambda k, r: [f"{k.call(f'xoc_steps_{r[1]}'):.0f}", f"{k.call(f'xoc_rest_{r[1]}'):.0f}",
                        f"{k.call(f'xoc_rest_{r[1]}') - k.call(f'xoc_steps_{r[1]}'):+.0f}",
                        f"{k.n(f'xoc_rest_{r[1]}') / k.n(f'xoc_steps_{r[1]}') - 1:+.2%}"])


def composed(keys):
    """The rows of a multiband held as a constant, (name, row with a form in it)."""
    rows = [(f"{words}, {b} bands LR4", f"{row}_{{}}_b{b}") for words, row in
            (("crossover | band_sum", "split_sum"), ("multiband of gains", "mb_gain")) for b in (2, 3, 4, 8)]
    if keys[0].has("mb_comp_const_b3"):
        rows += [(f"multiband of compressors, {shape_name(b, o)}", f"mb_comp_{{}}_{at}") for at, b, o in COMPOSED]
    return rows


def held(k, row, bands):
    return k.net(f"{row}_b{bands}", f"harness_c{2 * bands}_n64")


def in_place(k, at):
    return k.frame(f"mb_comp_steps_{at}") - k.frame(f"split_sum_steps_{at}")


def workspace(k, name):
    """The workspace bytes of the stage alone, from the key's record."""
    path = OUT / f"sizeof-{k.key}.txt"
    found = re.search(rf"^SIZEOF {name}\s+stage\s+\d+\s+\d+\s+(\d+)", path.read_text(), re.M)
    return int(found.group(1))


def multibands(keys):
    say("4. The band sum, the holder and the multiband, LR4, stereo, float, calls of 64 frames")
    say()
    rows = [(f"{what}, {b} bands", f"{row}_{{}}_b{b}") for what, row in
            (("crossover | band_sum", "split_sum"), ("multiband of gains", "mb_gain")) for b in SUMS]
    rows.append(("crossover | band_sum, 3 bands LR8", "split_sum_{}_b3_o8"))
    if keys[0].has("mb_comp_steps_b2"):
        rows += [(f"multiband of compressors, {shape_name(b, o)}", f"mb_comp_{{}}_{at}") for at, b, o in ASKED]
    table("Instructions a stereo frame, by the crossover's form.", keys, ["steps", "rest", "ramp"], rows,
          lambda k, r: [f"{k.frame(r[1].format(f)):.1f}" for f in ("steps", "rest", "ramp")])
    table("The same with steps, all of a chain a constant the compiler sees, instructions a stereo frame, and over the same "
          "held where it cannot; and with the crossover's resting loop a function of each form (own) and inlined (inl), each over "
          "one function of both, the constant and the hidden.", keys,
          ["constant", "/hidden", "own, const", "own, hid", "inl, const", "inl, hid"], composed(keys),
          lambda k, r: (lambda const, hidden: [f"{k.frame(const):.1f}", f"{k.n(const) / k.n(hidden) - 1:+.1%}"]
                        + [f"{k.n(x + w) / k.n(x + '_one') - 1:+.1%}" for w in ("", "_inl") for x in (const, hidden)])(
              r[1].format("const"), r[1].format("steps")))
    rows = [("today: mix | parallel | mix", "today_gain_b2"), ("today, a band's sections in one stage", "today_two_gain_b2"),
            ("the multiband of 2 gains", "mb_gain_steps_b2")]
    table("Two bands of gains as composed today (tests/test_multiband.cpp of catedyn's, two biquads of a section a band; and "
          "with one of two) and the multiband, steps: a stereo frame, less the harness, and that over the multiband's.",
          keys, ["a frame", "less", "over"], rows,
          lambda k, r: [f"{k.frame(r[1]):.1f}", f"{k.net(r[1]):.1f}", f"{k.net(r[1]) / k.net('mb_gain_steps_b2'):.2f}"])
    rows = [(f"{b} bands", b) for b in (2, 3, 4, 8)]
    table("What each part adds, steps, instructions a stereo frame: the crossover in a chain less the harness, the "
          "band sum, and the holder with its gains.", keys, ["crossover", "sum", "holder"], rows,
          lambda k, r: [f"{k.net(f'xoc_steps_b{r[1]}_o4_n64'):.1f}",
                        f"{k.frame(f'split_sum_steps_b{r[1]}') - k.frame(f'xoc_steps_b{r[1]}_o4_n64'):.1f}",
                        f"{k.frame(f'mb_gain_steps_b{r[1]}') - k.frame(f'split_sum_steps_b{r[1]}'):.1f}"])
    if keys[0].has("mb_comp_steps_b2"):
        rows = [(shape_name(b, o), at, b) for at, b, o in ASKED]
        table("The multiband of compressors, steps, less the harness; what it counts over crossover | band_sum of the same "
              "shape, the holder and its compressors in place, and as a part of the whole; and the compressor alone on the "
              "whole band's noise, less the harness, times the bands, as a part.", keys, ["whole", "in place", "part", "alone"],
              rows, lambda k, r: [f"{k.net(f'mb_comp_steps_{r[1]}'):.1f}", f"{in_place(k, r[1]):.1f}",
                                  f"{in_place(k, r[1]) / k.net(f'mb_comp_steps_{r[1]}'):.0%}",
                                  f"{r[2] * k.net('compressor') / k.net(f'mb_comp_steps_{r[1]}'):.0%}"])
        table("The multiband of compressors ramping, over it at rest: as the sketch is, and with the barrier between the "
              "channels.", keys, ["as it is", "barrier"], rows,
              lambda k, r: [f"{k.n(f'mb_comp_ramp_{r[1]}') / k.n(f'mb_comp_rest_{r[1]}'):.2f}",
                            f"{k.n(f'mb_comp_ramp_{r[1]}_patched') / k.n(f'mb_comp_rest_{r[1]}'):.2f}"])
    rows = [(f"{b} stereo gains", b) for b in (4, 8)]
    table("each_band of gains against nested parallels of them, in a chain, less the harness of as many channels: "
          "instructions a frame of every band; nested one a level, parallel{a, parallel{b, ...}}, and in halves.", keys,
          ["each_band", "one", "halves", "one/each", "halves/each"], rows,
          lambda k, r: [f"{held(k, 'each_band', r[1]):.1f}", f"{held(k, 'nested', r[1]):.1f}",
                        f"{held(k, 'balanced', r[1]):.1f}",
                        f"{held(k, 'nested', r[1]) / held(k, 'each_band', r[1]):.2f}",
                        f"{held(k, 'balanced', r[1]) / held(k, 'each_band', r[1]):.2f}"])


def banks(keys):
    say("5. The filter bank and the meter, float, calls of 64 frames, in a chain")
    say()
    shapes = [(10, 1), (31, 1), (31, 3), (24, 1)]
    names = {10: "10 octave bands", 31: "31 third-octave bands", 24: "24 bands of Q 20"}
    harness = {1: "harness_mono_n64", 2: "harness_n64"}
    rows = [(f"{names[b]} x {s}, {'mono' if c == 1 else 'stereo'}", f"bank_{b}x{s}_ch{c}", b * s * c, c)
            for b, s in shapes for c in (1, 2)]
    rows += [(f"tap{{band_meter}} over 31 x {s}, {'mono' if c == 1 else 'stereo'}", f"meter_31x{s}_ch{c}", 31 * s * c, c)
             for s in (1, 3) for c in (1, 2)]
    table("Instructions a frame of every channel, and less the harness a section of a band of a channel.", keys,
          ["a frame", "a section"], rows,
          lambda k, r: [f"{k.frame(r[1]):.1f}", f"{k.net(r[1], harness[r[3]]) / r[2]:.2f}"])
    both = [(bank_name(b, s, c), b, s, c) for b, s in BANKS for c in (1, 2)]
    long = [(f"{r[0]}, calls of {n}", *r[1:], n) for r in both for n in LENGTHS]
    table("The ramping bank at rest beside the static one, whose run is 64 frames at most: instructions a call, by the length "
          "of a call.", keys, ["steps", "rest", "over", "%"], long,
          lambda k, r: (lambda x, y: [f"{k.call(x):.0f}", f"{k.call(y):.0f}", f"{k.call(y) - k.call(x):+.0f}",
                                      f"{k.n(y) / k.n(x) - 1:+.2%}"])(bank_row("steps", *r[1:]), bank_row("rest", *r[1:])))
    table("The ramping bank with a new design before every call of 64 frames, over one at rest: a ramp of 64, 63 frames "
          "ramping and the last at rest; and a ramp of 4,096, so that every frame ramps.", keys, ["64", "4,096"], both,
          lambda k, r: [f"{k.n(bank_row(f, *r[1:], 64)) / k.n(bank_row('rest', *r[1:], 64)):.2f}" for f in ("ramp", "long")])
    table("Taken apart, instructions: a call that finds no new design over the static form's, 64 frames, and that a section; a "
          "design taken up and its ramp started, which is a ramping call of 1 frame over a resting one, less what a ramping "
          "frame costs over a resting one, and that a section; and a ramping frame, (a call of 64 less a call of 1) / 63, over "
          "a resting one.", keys, ["no news", "a section", "taken up", "a section", "a frame", "over"], both, apart)
    direct = [k for k in keys if noticed(k)]
    if direct:
        rows = [("the ramping bank at rest over the static, a call, 31 x 3 mono", None),
                ("bank/ramp_workload.cpp's comparison alone, a call", "bank_notice_words_31x3_f32")]
        table("The first of those, and the comparison alone as the bank part counts it (bank/out/icount-*.json).", direct,
              ["a call"], rows,
              lambda k, r: [f"{noticed(k)[r[1]]['insns'] / CALLS:.0f}" if r[1] else f"{apart(k, ('', 31, 3, 1))[0]}"])
    table("The static bank as a constant the compiler sees, over the same held where it cannot, calls of 64.", keys,
          ["%"], both, lambda k, r: [f"{k.n(f'bank_const_{r[1]}x{r[2]}_ch{r[3]}') / k.n(bank_row('steps', *r[1:], 64)) - 1:+.2%}"])


def bank_name(b, s, c):
    return f"{b} bands x {s}, {'mono' if c == 1 else 'stereo'}"


def noticed(k):
    path = HERE.parent / "bank" / "out" / f"icount-{k.key}.json"
    other = json.loads(path.read_text()) if path.exists() else {}
    return other.get(k.key, other)


def apart(k, r):
    """What a ramping bank's call pays beside its frames."""
    b, s, c = r[1:]
    call = lambda form, n: k.call(bank_row(form, b, s, c, n))
    ramping, resting = ((call(form, 64) - call(form, 1)) / 63 for form in ("long", "rest"))
    news = call("rest", 64) - call("steps", 64)
    taken = call("long", 1) - call("rest", 1) - (ramping - resting)
    return [f"{news:.0f}", f"{news / (b * s):.1f}", f"{taken:.0f}", f"{taken / (b * s):.1f}", f"{ramping:.1f}",
            f"{ramping / resting:.2f}"]


def sizes(keys):
    say("6. The bytes of every type counted")
    say()
    texts = {}
    for k in keys:
        path = OUT / f"sizeof-{k.key}.txt"
        if path.exists():
            texts.setdefault(path.read_text(), []).append(k.key)
    for text, where in texts.items():
        say(f"{', '.join(where)}: the stage or chain itself, and the chain of it a row runs: configuration, state, workspace; "
            "and the table a design views.")
        say()
        say(f"{'':<22} {'alone':>20}  {'in a chain':>21}  {'table':>5}")
        for line in text.splitlines():
            found = re.match(r"SIZEOF (\S+)\s+stage\s+(\d+)\s+(\d+)\s+(\d+)\s+chain\s+(\d+)\s+(\d+)\s+(\d+)\s+table\s+(\d+)",
                             line)
            f = found.groups()
            say(f"{f[0]:<22} {f[1]:>5} {f[2]:>6} {f[3]:>7}  {f[4]:>6} {f[5]:>6} {f[6]:>7}  {f[7] if f[7] != '0' else '':>5}")
        say()


def code(keys):
    boards = [k for k in keys if k.code]
    if not boards:
        return
    say("7. Code at MinSizeRel: one image a stage, in a chain, over the image that holds none")
    say()
    names = [n for n in boards[0].code if n not in ("none", "with_double")]
    beside = [(f"{b} bands x {s}, {what}", f"{b}x{s}_{what}") for b, s in BANKS for what in ("table", "spec")]
    table("Bytes of .text, and of them the C library's and the compiler runtime's; .rodata. `table`: a constant design; "
          "`spec`: made on the target by its designer.", boards, [".text", "runtime", ".rodata"],
          [(n, n) for n in names],
          lambda k, r: [str(k.code[r[1]]["text_over_none"]), str(k.code[r[1]]["runtime_text"]),
                        str(k.code[r[1]]["rodata_over_none"])])
    table("The ramping bank's .text beside the static bank's, stereo.", boards, ["steps", "ramps", "more"], beside,
          lambda k, r: (lambda x, y: [str(x), str(y), f"+{y - x}"])(k.code[f"bank_{r[1]}"]["text_over_none"],
                                                                    k.code[f"bank_ramps_{r[1]}"]["text_over_none"]))
    for k in boards:
        refused = {n: r["software_double"] for n, r in k.code.items() if r["software_double"]}
        failed = [n for n, r in k.code.items() if r["returned"] != 0]
        say(f"{k.key}: catenae's link-stage gate passes {len(k.code) - len(refused)} of {len(k.code)} images"
            + "".join(f"; REFUSES {n}: {', '.join(s)}, from {'; '.join(k.code[n]['called_by'])}" for n, s in refused.items())
            + (f"; these did not return 0: {', '.join(failed)}" if failed else "; every image returned 0"))
    say("(`with_double` is the image the gate must refuse; on the M55 a double product is an instruction, which the gate "
        "cannot see.)")
    say()


def quoted(keys):
    """The figures a design would quote, each from the tables above."""
    say("8. The figures to quote, by key")
    say()
    row = lambda name, f: say(f"{name:<98}" + "".join(f"{f(k):>15}" for k in keys))
    row("", lambda k: k.key)
    for b in (2, 3, 4, 5, 6, 8):
        row(f"a: crossover, {b} bands LR4, static, instructions a stereo frame less the harness",
            lambda k: f"{k.net(f'xo_steps_b{b}_o4_n64'):.1f}")
    row("   3 bands LR8", lambda k: f"{k.net('xo_steps_b3_o8_n64'):.1f}")
    row("   and svf of four sections, counted and held as they are, for scale", lambda k: f"{k.net('svf4'):.1f}")
    row("   4 bands LR4 over it", lambda k: f"{k.net('xo_steps_b4_o4_n64') / k.net('svf4'):.2f}")
    row("   8 bands LR4 over 4", lambda k: f"{k.net('xo_steps_b8_o4_n64') / k.net('xo_steps_b4_o4_n64'):.2f}")
    rested = lambda k, kind, n: [(k.n(f"{kind}_rest_b{b}_o{o}_n{n}"), k.n(f"{kind}_steps_b{b}_o{o}_n{n}")) for b, o in SHAPES]
    for kind, words in (("xo", "bare"), ("xoc", "in a chain of one, whose run is 64 frames")):
        row(f"b: the moving form at rest over the static, {words}, the most of the twelve shapes,",
            lambda k: "")
        for n in LENGTHS:
            row(f"   a call of {n} frame{'s' if n > 1 else ''}",
                lambda k: f"{max(r / s - 1 for r, s in rested(k, kind, n)):+.2%}")
        row("   and in instructions a call of 64 frames",
            lambda k: f"{max(r - s for r, s in rested(k, kind, 64)) / CALLS:+.0f}")
    def held_most(k):
        names = [(f"{what}_rest_b{b}", f"{what}_steps_b{b}") for what in ("split_sum", "mb_gain") for b in SUMS]
        return max(k.n(x) / k.n(y) - 1 for x, y in names)
    row("   in crossover | band_sum and the multiband of gains, 2 to 8 bands, the most, calls of 64",
        lambda k: f"{held_most(k):+.2%}")
    kinds = (("as it is", "", ""), ("no vectoriser", "_novec", "_novec"), ("barrier", "_patched", ""), ("channel", "_channel", ""))
    for at, words in (("b4_o4", "4 bands LR4"), ("b5_o4", "5 bands LR4"), ("b3_o8", "3 bands LR8")):
        for name, ramp, rest in kinds:
            row((f"c: a call that ramps over one at rest, {words}, " if not ramp else "   ") + name,
                lambda k: f"{k.n(f'xo_ramp_{at}_n64{ramp}') / k.n(f'xo_rest_{at}_n64{rest}'):.2f}")
    for name, ramp, rest in kinds:
        row(("   the most of the twelve shapes, " if not ramp else "   ") + name,
            lambda k: f"{max(k.n(f'xo_ramp_b{b}_o{o}_n64{ramp}') / k.n(f'xo_rest_b{b}_o{o}_n64{rest}') for b, o in SHAPES):.2f}")
    longer = lambda k: [(k.n(f"xo_long_b{b}_o{o}_n64") - k.n(f"xo_ramp_b{b}_o{o}_n64")) / k.n(f"xo_rest_b{b}_o{o}_n64")
                        for b, o in PROBED]
    row("   a ramp of 4,096 frames over a ramp of 64, the ratio's largest change over seven shapes",
        lambda k: f"{max(longer(k), key=abs):+.3f}")
    bare = lambda k: [k.n(f"xo_{f}_b{b}_o{o}_n64_novec") / k.n(f"xo_{f}_b{b}_o{o}_n64") - 1 for b, o in SHAPES for f in ("steps", "rest")]
    row("   what the vectorisers change at rest and static, the largest of the twelve shapes",
        lambda k: f"{max(bare(k), key=abs):+.2%}")
    if keys[0].has("mb_comp_steps_b2"):
        for at, words in (("b5", "5 bands LR4"), ("b3_o8", "3 bands LR8")):
            row(f"   the multiband of compressors ramping over at rest, {words}, as it is",
                lambda k: f"{k.n(f'mb_comp_ramp_{at}') / k.n(f'mb_comp_rest_{at}'):.2f}")
            row("   barrier", lambda k: f"{k.n(f'mb_comp_ramp_{at}_patched') / k.n(f'mb_comp_rest_{at}'):.2f}")
    for b in (4, 8):
        row(f"d: parallels nested one a level over each_band, {b} stereo gains, less the harness",
            lambda k: f"{held(k, 'nested', b) / held(k, 'each_band', b):.2f}")
        row("   and nested in halves", lambda k: f"{held(k, 'balanced', b) / held(k, 'each_band', b):.2f}")
        row("   the workspaces, bytes: each_band's, one a level, in halves",
            lambda k: "/".join(str(workspace(k, f"{how}_b{b}")) for how in ("each_band", "nested", "balanced"))
            if k.key == "m4f" else "")
    row("e: today's composition over the multiband, 2 bands of gains, less the harness",
        lambda k: f"{k.net('today_gain_b2') / k.net('mb_gain_steps_b2'):.2f}")
    row("   with a band's two sections in one biquad", lambda k: f"{k.net('today_two_gain_b2') / k.net('mb_gain_steps_b2'):.2f}")
    if keys[0].has("mb_comp_steps_b2"):
        for at, b, o in ASKED[1:]:
            row(f"f: {shape_name(b, o)} with a compressor each, a stereo frame less the harness",
                lambda k: f"{k.net(f'mb_comp_steps_{at}'):.0f}")
        row("   the holder and its compressors' part of it at 4 bands, in place",
            lambda k: f"{in_place(k, 'b4') / k.net('mb_comp_steps_b4'):.0%}")
        row("   at 4 bands LR4, millions of instructions a second at 48 kHz",
            lambda k: f"{k.net('mb_comp_steps_b4') * 48000 / 1e6:.1f}")
    row("   and the crossover of 4 bands LR4 alone", lambda k: f"{k.net('xo_steps_b4_o4_n64') * 48000 / 1e6:.1f}")
    row("g: 31 third-octave bands of 3 sections, mono, less the harness, a section of a band",
        lambda k: f"{k.net('bank_31x3_ch1', 'harness_mono_n64') / 93:.1f}")
    for s, c in ((3, 1), (3, 2), (1, 1), (1, 2)):
        row(("h: a band of a channel of the meter over the bank's (a level kept, no output written), " if (s, c) == (3, 1)
             else "   ") + f"{s} section{'s' if s > 1 else ''}, {'mono' if c == 1 else 'stereo'}",
            lambda k: f"{(k.frame(f'meter_31x{s}_ch{c}') - k.frame(f'bank_31x{s}_ch{c}')) / 31 / c:+.1f}")
    seven = lambda k, x, y: [(k.n(f"{x[0]}_b{b}_o{o}_n64{x[1]}") / k.n(f"{y[0]}_b{b}_o{o}_n64{y[1]}") - 1, f"{b}/{o}")
                             for b, o in PROBED]

    def spread(words, x, y):
        row(f"   {words}, the least of seven shapes", lambda k: f"{min(seven(k, x, y))[0]:+.1%}")
        row("      at (bands/order)", lambda k: min(seven(k, x, y))[1])
        row("   and the most", lambda k: f"{max(seven(k, x, y))[0]:+.1%}")
        row("      at (bands/order)", lambda k: max(seven(k, x, y))[1])

    for kind, words in (("xo", "bare"), ("xoc", "in a chain of one")):
        for form, held_as in (("steps", "the design hidden"), ("const", "a constant")):
            row(f"i: the resting loop a function of each form (as it is), 4 bands LR4, {words}, {held_as}, a stereo frame",
                lambda k: f"{k.frame(f'{kind}_{form}_b4_o4_n64'):.1f}")
            row("   one function of both forms, never copied", lambda k: f"{k.frame(f'{kind}_{form}_b4_o4_n64_one'):.1f}")
            row("   inlined into each", lambda k: f"{k.frame(f'{kind}_{form}_b4_o4_n64_inl'):.1f}")
    for kind, words in (("xo", "bare"), ("xoc", "in a chain")):
        for form, held_as in (("steps", "hidden"), ("const", "constant")):
            spread(f"each form's over the one function, {words}, {held_as}", (f"{kind}_{form}", ""), (f"{kind}_{form}", "_one"))
            spread(f"inlined over the one function, {words}, {held_as}", (f"{kind}_{form}", "_inl"), (f"{kind}_{form}", "_one"))
        spread(f"a constant over a hidden design, each form's, {words}", (f"{kind}_const", ""), (f"{kind}_steps", ""))
    spread("each form's, not copied, over the one function, bare, constant", ("xo_const", "_nc"), ("xo_const", "_one"))
    if all(k.small for k in keys):
        row("   each form's over the one function at MinSizeRel, constant or hidden, the most of seven shapes",
            lambda k: f"{max((k.small[f'xo_{f}_b{b}_o{o}_n64']['insns'] / k.small[f'xo_{f}_b{b}_o{o}_n64_one']['insns'] - 1 for f in ('steps', 'const') for b, o in PROBED), key=abs):+.1%}")
    over = lambda k, form, way: [k.n(at.format(form) + way) / k.n(at.format(form) + "_one") - 1 for _, at in composed(keys)]
    for form, held_as in (("const", "a constant"), ("steps", "hidden")):
        for way, words in (("", "each form's"), ("_inl", "inlined")):
            row(f"   the {len(composed(keys))} chains with a sum, {held_as}, {words} over the one function, the least and the most",
                lambda k: f"{min(over(k, form, way)):+.1%}/{max(over(k, form, way)):+.1%}")
    every = [(b, s, c) for b, s in BANKS for c in (1, 2)]
    row("k: the ramping bank at rest over the static, in a chain, whose run is 64 frames, the most of six shapes,", lambda k: "")
    for n in LENGTHS:
        row(f"   a call of {n} frame{'s' if n > 1 else ''}",
            lambda k: f"{max(k.n(bank_row('rest', *at, n)) / k.n(bank_row('steps', *at, n)) - 1 for at in every):+.2%}")
    for b, s in BANKS:
        row(f"   {b} bands of {s} section{'s' if s > 1 else ''}, mono, a call that finds no new design, instructions",
            lambda k: f"+{apart(k, ('', b, s, 1))[0]}")
        row("   a design taken up and its ramp started", lambda k: f"+{apart(k, ('', b, s, 1))[2]}")
    for b, s, c in every:
        row(f"k: a call of the bank that ramps over one at rest, {bank_name(b, s, c)}",
            lambda k: f"{k.n(bank_row('ramp', b, s, c, 64)) / k.n(bank_row('rest', b, s, c, 64)):.2f}")
    boards = [k for k in keys if k.code]
    if boards:
        row("j: of the .text a static crossover of 4 LR4 bands made on the target adds, the C library's",
            lambda k: f"{k.code['xo_steps_b4_spec']['runtime_text'] / k.code['xo_steps_b4_spec']['text_over_none']:.0%}"
            if k.code else "")
    say()


def main():
    wanted = sys.argv[1:] or [k for k in KEYS if (OUT / f"counts-{k}.json").exists()]
    keys = [Key(k) for k in wanted]
    say("The multiband sketch, counted by catenae's bench (table.py, from out/*.json). No Hexagon: there is no toolchain here.")
    say()
    must_agree(keys)
    baselines(keys)
    scale(keys)
    crossovers(keys)
    multibands(keys)
    banks(keys)
    sizes(keys)
    code(keys)
    quoted(keys)
    text = "\n".join(LINES).rstrip() + "\n"
    sys.stdout.write(text)
    if not sys.argv[1:]:
        (OUT / "tables.txt").write_text(text)
    return 1 if BAD else 0


if __name__ == "__main__":
    sys.exit(main())
