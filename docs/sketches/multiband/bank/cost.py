#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""A key's counted rows of the bank as instructions a frame, a table taken and a table made.

    python3 bank/cost.py [KEY]     run from docs/sketches/multiband, after ./count.sh bank KEY

Throwaway (docs/sketches/multiband). It reads bank/out/icount-KEY.json, which count.sh records
(host by default), and writes what it prints to bank/out/cost-KEY.txt. The first row is 1000
buffers of 64 mono frames through the 31 bands at three sections, 93 sections a frame; the second is
1000 times a design taken by from_table() and set, then one frame, so a table taken is that row's
count a call less a frame's, a call of one frame counted as a frame of a buffer of 64.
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
    text = "\n".join(lines) + "\n"
    sys.stdout.write(text)
    (out / f"cost-{key}.txt").write_text(text)


if __name__ == "__main__":
    main()
