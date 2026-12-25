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
PROBED = [(2, 4), (3, 4), (4, 4), (5, 4), (8, 4), (2, 8), (3, 8)]  # the shapes counted inlined and on a long ramp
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
    for b, o in PROBED:
        pairs += [(f"xo_steps_b{b}_o{o}_n64", f"xo_{form}_b{b}_o{o}_n64_inl") for form in ("steps", "const")]
    for b in SUMS:
        pairs += [(f"split_sum_steps_b{b}", f"split_sum_rest_b{b}"), (f"mb_gain_steps_b{b}", f"mb_gain_rest_b{b}")]
    pairs.append(("split_sum_steps_b3_o8", "split_sum_rest_b3_o8"))
    for at, _, _ in ASKED:
        pairs += [(f"mb_comp_steps_{at}", f"mb_comp_rest_{at}"), (f"mb_comp_ramp_{at}", f"mb_comp_ramp_{at}_patched")]
    for b in (2, 3, 4, 8):
        pairs += [(f"xo_steps_b{b}_o4_n64", f"xo_const_b{b}_o4_n64"), (f"mb_gain_steps_b{b}", f"mb_gain_const_b{b}")]
    pairs += [(f"each_band_b{b}", f"{how}_b{b}") for b in (4, 8) for how in ("nested", "balanced")]
    pairs += [("today_gain_b2", "today_two_gain_b2"), ("svf4", "svf4_const"), ("harness_n64", "harness_n64_novec")]
    for k in keys:
        if k.library["svf_4"]["checksum"] != k.rows["svf4"]["checksum"]:
            BAD.append((k.key, "svf_4", "svf4"))
            say(f"{k.key}: svf4 DOES NOT print the checksum of the library's svf_4")
        missing = sorted({r for pair in pairs for r in pair if not k.has(r) and not r.startswith("mb_comp")})
        if missing:
            BAD.append((k.key, *missing))
            say(f"{k.key}: NOT COUNTED: {', '.join(missing)}")
        asked = [(x, y) for x, y in pairs if k.has(x) and k.has(y)]
        wrong = [(x, y) for x, y in asked if k.rows[x]["checksum"] != k.rows[y]["checksum"]]
        BAD.extend((k.key, *w) for w in wrong)
        say(f"{k.key}: {len(asked)} pairs of rows must print one checksum: "
            + ("all do" if not wrong else "THESE DO NOT: " + ", ".join(f"{x} and {y}" for x, y in wrong)))
    # The other parts' own rows of the same shapes and input, counted in their own build.
    for k in keys:
        path = HERE.parent / "crossover" / "out" / f"icount-{k.key}.json"
        if not path.exists():
            continue
        other = json.loads(path.read_text())
        other = other.get(k.key, other)
        same, moves = 0, []
        for form in ("steps", "rest", "ramp"):
            for name, b, o in [("2_f32", 2, 4), ("3_f32", 3, 4), ("4_f32", 4, 4), ("8_f32", 8, 4), ("4_lr8_f32", 4, 8)]:
                theirs, ours = other[f"crossover_{form}_{name}"], k.rows[f"xo_{form}_b{b}_o{o}_n64"]
                if theirs["checksum"] == ours["checksum"]:
                    same += 1
                else:
                    BAD.append((k.key, f"crossover_{form}_{name}", f"xo_{form}_b{b}_o{o}_n64"))
                moves.append((ours["insns"] - theirs["insns"]) / theirs["insns"])
        say(f"{k.key}: of the crossover part's 15 rows of the same shapes, {same} print the checksum of the row here; "
            f"the counts here are {min(moves):+.2%} to {max(moves):+.2%} of theirs")
    say()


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
    table("The resting loop inlined into the static form (SKETCH_CROSSOVER_SHARED_REST=0), over the one function the "
          "sketch has: its design hidden, and a constant the compiler sees; and the constant over the hidden, inlined.",
          keys, ["hidden", "constant", "const/hid"], probed,
          lambda k, r: [f"{k.n(f'xo_steps_{r[1]}_inl') / k.n(f'xo_steps_{r[1]}') - 1:+.1%}",
                        f"{k.n(f'xo_const_{r[1]}_inl') / k.n(f'xo_steps_{r[1]}') - 1:+.1%}",
                        f"{k.n(f'xo_const_{r[1]}_inl') / k.n(f'xo_steps_{r[1]}_inl') - 1:+.1%}"])
    table("As a chain of one, instructions a call over the bare stage's.", keys, ["steps", "rest", "ramp"], rows,
          lambda k, r: [f"{k.call(f'xoc_{f}_{r[1]}') - k.call(f'xo_{f}_{r[1]}'):+.0f}" for f in ("steps", "rest", "ramp")])
    rows = [(f"{b} bands", b) for b in (2, 3, 4, 8)]
    table("The static form as a constant the compiler sees, over the same held where it cannot, LR4: instructions a call "
          "of the bare crossover and of the multiband of gains.", keys, ["crossover", "%", "multiband", "%"], rows,
          lambda k, r: [f"{k.call(f'xo_const_b{r[1]}_o4_n64') - k.call(f'xo_steps_b{r[1]}_o4_n64'):+.0f}",
                        f"{k.n(f'xo_const_b{r[1]}_o4_n64') / k.n(f'xo_steps_b{r[1]}_o4_n64') - 1:+.2%}",
                        f"{k.call(f'mb_gain_const_b{r[1]}') - k.call(f'mb_gain_steps_b{r[1]}'):+.0f}",
                        f"{k.n(f'mb_gain_const_b{r[1]}') / k.n(f'mb_gain_steps_b{r[1]}') - 1:+.2%}"])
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
    table("Bytes of .text, and of them the C library's and the compiler runtime's; .rodata. `table`: a constant design; "
          "`spec`: made on the target by its designer.", boards, [".text", "runtime", ".rodata"],
          [(n, n) for n in names],
          lambda k, r: [str(k.code[r[1]]["text_over_none"]), str(k.code[r[1]]["runtime_text"]),
                        str(k.code[r[1]]["rodata_over_none"])])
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
    row = lambda name, f: say(f"{name:<98}" + "".join(f"{f(k):>11}" for k in keys))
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
    row("i: the static form as a constant over it hidden, 4 bands LR4, the resting loop one function (as it is)",
        lambda k: f"{k.n('xo_const_b4_o4_n64') / k.n('xo_steps_b4_o4_n64') - 1:+.1%}")
    row("   and with that loop inlined, the constant over it hidden",
        lambda k: f"{k.n('xo_const_b4_o4_n64_inl') / k.n('xo_steps_b4_o4_n64_inl') - 1:+.1%}")
    row("   the inlined loop over the one function, the design hidden",
        lambda k: f"{k.n('xo_steps_b4_o4_n64_inl') / k.n('xo_steps_b4_o4_n64') - 1:+.1%}")
    seven = lambda k, x, y: [(k.n(f"xo_{x[0]}_b{b}_o{o}_n64{x[1]}") / k.n(f"xo_{y[0]}_b{b}_o{o}_n64{y[1]}") - 1, f"{b}/{o}")
                             for b, o in PROBED]
    hidden, constant, as_is = ("steps", "_inl"), ("const", "_inl"), ("steps", "")
    for words, x, y in (("the constant over it hidden, inlined, the least of seven shapes", constant, hidden),
                        ("the one function over the inlined loop, hidden, the least of seven", as_is, hidden),
                        ("the one function over the inlined loop, constant, the least of seven", as_is, constant)):
        row(f"   {words}", lambda k: f"{min(seven(k, x, y))[0]:+.1%}")
        row("      at (bands/order)", lambda k: min(seven(k, x, y))[1])
        row("   and the most", lambda k: f"{max(seven(k, x, y))[0]:+.1%}")
        row("      at (bands/order)", lambda k: max(seven(k, x, y))[1])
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
