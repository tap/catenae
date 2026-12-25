#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""A key's counted rows as instructions a frame, one line a shape: the static form, the moving form
at rest and the moving form ramping every frame.

    python3 crossover/per_frame.py [KEY]     run from docs/sketches/multiband, after ./count.sh crossover KEY

Throwaway (docs/sketches/multiband). It reads crossover/out/icount-KEY.json, which count.sh records
(host by default), divides each row's count by the 64000 frames its 1000 buffers hold, and writes
what it prints to crossover/out/per-frame-KEY.txt. A frame is every channel's: a stereo row's frame
is two samples in and two for each band out.
"""

import json
import pathlib
import re
import sys

FRAMES = 64000


def main():
    key = sys.argv[1] if len(sys.argv) > 1 else "host"
    out = pathlib.Path(__file__).resolve().parent / "out"
    record = json.loads((out / f"icount-{key}.json").read_text())
    rows = record.get(key, record)
    counts = {}
    sums = {}
    for name, row in rows.items():
        found = re.fullmatch(r"crossover_(steps|rest|ramp)_(.+)", name)
        if found:
            counts.setdefault(found.group(2), {})[found.group(1)] = row["insns"] if isinstance(row, dict) else row
            if isinstance(row, dict) and "checksum" in row:
                sums.setdefault(found.group(2), {})[found.group(1)] = row["checksum"]

    def shape(tail):
        found = re.fullmatch(r"(\d+)(?:_(lr2|lr8|mono))?_(f32|f64)", tail)
        bands, what, kind = found.groups()
        order = {"lr2": "LR2", "lr8": "LR8"}.get(what, "LR4")
        return int(bands), order, "mono" if what == "mono" else "stereo", "float" if kind == "f32" else "double"

    lines = [f"Instructions a frame on {key}: {FRAMES} frames in buffers of 64 (crossover/out/icount-{key}.json).", "",
             f"{'bands':>5} {'order':5} {'channels':8} {'type':6} {'static':>9} {'at rest':>9} {'ramping':>9} "
             f"{'rest/static':>11} {'ramp/static':>11}  at rest it is the static form's checksum"]
    for tail in sorted(counts, key=lambda t: (shape(t)[1], shape(t)[3], shape(t)[2], shape(t)[0])):
        bands, order, channels, kind = shape(tail)
        row = counts[tail]
        same = sums.get(tail, {}).get("steps") == sums.get(tail, {}).get("rest") if tail in sums else None
        lines.append(f"{bands:5d} {order:5} {channels:8} {kind:6} {row['steps'] / FRAMES:9.1f} {row['rest'] / FRAMES:9.1f} "
                     f"{row['ramp'] / FRAMES:9.1f} {row['rest'] / row['steps']:11.4f} {row['ramp'] / row['steps']:11.4f}  "
                     f"{'yes' if same else ('no' if same is not None else '?')}")
    text = "\n".join(lines) + "\n"
    sys.stdout.write(text)
    (out / f"per-frame-{key}.txt").write_text(text)


if __name__ == "__main__":
    main()
