#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""A key's counted rows of the bank as instructions a frame, a table taken and a table made.

    python3 bank/cost.py [KEY]     run from docs/sketches/multiband, after ./count.sh bank KEY

Throwaway (docs/sketches/multiband). It reads bank/out/icount-KEY.json, which count.sh records
(host by default), and writes what it prints to bank/out/cost-KEY.txt. The first row is 1000
buffers of 64 mono frames through the 31 bands at three sections, 93 sections a frame; the second is
1000 times a design taken by from_table() and set, then one frame, so a table taken is that row's
count a call less a frame's, a call of one frame counted as a frame of a buffer of 64.

Then the ramping form (ramp_workload.cpp): what a call at rest costs over the static form's, a frame
inside a ramp, a ramp started, which is a call of one frame less a frame of a ramp, and each way a
new design could be noticed, a call.
"""

import json
import pathlib
import sys

FRAMES = 64000
CALLS = 1000
SECTIONS = 93
DESIGNS = 32


def main():
    key = sys.argv[1] if len(sys.argv) > 1 else "host"
    out = pathlib.Path(__file__).resolve().parent / "out"
    record = json.loads((out / f"icount-{key}.json").read_text())
    rows = record.get(key, record)
    frames = rows["bank_frames_31x3_f32"]["insns"]
    taken = rows["bank_take_table_31x3_f32"]["insns"]
    frame = frames / FRAMES
    take = taken / CALLS - frame
    lines = [
        f"Instructions on {key} (bank/out/icount-{key}.json): filter_bank<float, 1, 31, 3>, {SECTIONS} sections a frame.",
        f"a frame:        {frame:10.1f}   ({frames} over {FRAMES} frames; {frame / SECTIONS:.1f} a section)",
        f"a table taken:  {take:10.1f}   ({taken} over {CALLS} calls of from_table(), set_design() and one frame, "
        f"less a frame)",
        f"a table taken is {take / frame:.1f} frames of the bank, {take / SECTIONS:.1f} instructions a section checked",
    ]
    lines.append(f"a table made by filter_bank_table<float, Bands, Sections>::from_spec(), over {DESIGNS} each, and by "
                 "a design that views its")
    lines.append("table, from_spec(spec, table), which judges the spec and then writes, so designs the bands twice:")
    for shape in ("10x1", "31x1", "31x3"):
        made = rows[f"design_bank_{shape}_f32"]["insns"] / DESIGNS
        count = int(shape.split("x")[0]) * int(shape.split("x")[1])
        beside = f", {2 * made / (64 * frame):.0f} buffers of 64 frames of the bank, twice" if shape == "31x3" else ""
        lines.append(f"  {shape:5} {made:12,.0f} {2 * made:12,.0f}   {made / count:9,.0f} a section{beside}")
    lines.append("")
    lines.append("the ramping form, mono, calls of 64 frames:")
    lines.append("              at rest,   the static   more a call   of the      a frame of   of a frame   a ramp")
    lines.append("              a call     form's       at rest       call, %     a ramp       at rest      started")
    for shape in ("10x1", "31x3"):
        static, resting, running, starting = (
            rows[f"bank_{name}_{shape}_f32"]["insns"] / CALLS for name in ("static", "resting", "running", "starting"))
        lines.append(f"  {shape:5} {resting:12,.1f} {static:12,.1f} {resting - static:12,.1f} "
                     f"{100 * (resting - static) / static:10.2f} {running / 64:13,.1f} {running / static:12.2f} "
                     f"{starting - running / 64:12,.1f}")
    lines.append("")
    lines.append("a new design noticed, 31 bands of three sections, a call where nothing changed:")
    each = {name: rows[f"bank_notice_{name}_31x3_f32"]["insns"] / CALLS
            for name in ("words", "words_at_the_end", "memcmp", "stamp", "loop", "loop_with_words")}
    for name, words in (("words", "three words a section, stopping at a section that differs: what the bank does"),
                        ("words_at_the_end", "three words a section, one answer at the end"),
                        ("memcmp", "all five words of a copy, by the C library's memcmp"),
                        ("stamp", "one 64-bit word the design's maker hashed; blind to a table written again")):
        lines.append(f"  {each[name]:9,.1f}   {words}")
    lines.append(f"  {each['loop_with_words'] - each['loop']:9,.1f}   each band's three words as the resting loop loads "
                 "them, over the loop without")
    text = "\n".join(lines) + "\n"
    sys.stdout.write(text)
    (out / f"cost-{key}.txt").write_text(text)


if __name__ == "__main__":
    main()
