#!/usr/bin/env python3
# Copyright 2026 Timothy Place
# table.py [DIR]: the cost rows of the neutral table, from counts_m4f.txt and counts_host.txt beside this file
# (or in DIR), which count.py wrote. Instructions a stereo frame, a high-pass at 1 kHz of 48 kHz, buffers of 64
# frames; orders 1 to 8; "type" is the order in its own type, "spec" the order asked in the spec of a type of
# four sections. It prints whether the two give the same output (the workloads' checksums).
#   python3 table.py > table.txt
import pathlib
import re
import sys

here = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).parent
line = re.compile(r"(\S+)\s+(\S+)\s+(.*?)\s+(float|q31|q15)\s+order (\d) (in the type|in the spec of four sections)"
                  r"\s+([\d.]+) a frame\s+checksum (\S+)")


def load(name):
    cells = {}
    for text in (here / name).read_text().splitlines():
        m = line.match(text)
        if m:
            cells[(m[2], m[3].strip(), m[4], int(m[5]), m[6] == "in the type")] = (float(m[7]), m[8])
    return cells


for key, name in (("m4f", "counts_m4f.txt"), ("host", "counts_host.txt")):
    cells = load(name)
    print(f"{key}: instructions a stereo frame at rest; columns: orders 1 to 8")
    for family in ("biquad", "svf"):
        for s in ("float", "q31", "q15"):
            for own in (True, False):
                row = [cells[(family, "rest", s, o, own)][0] for o in range(1, 9)]
                note = ""
                if not own:
                    same = [cells[(family, "rest", s, o, True)][1] == cells[(family, "rest", s, o, False)][1]
                            for o in range(1, 9)]
                    note = "  the same output as the type's" if all(same) else \
                        "  output differs from the type's at orders " + ", ".join(str(o + 1) for o in range(8) if not same[o])
                print(f"  {family:6} {s:5} {'type' if own else 'spec'} " + " ".join(f"{x:7.1f}" for x in row) + note)
    print(f"{key}: instructions a stereo frame while a ramp runs (a new design every frame's ramp), orders 2 and 8")
    for family in ("biquad", "svf"):
        for s in ("float", "q31", "q15"):
            print(f"  {family:6} {s:5} " + " ".join(f"{cells[(family, 'ramping', s, o, True)][0]:7.1f}" for o in (2, 8)))
    print(f"{key}: the biquad's candidates in float, orders 2 and 8 (candidates.h; ramped_biquad is the library's)")
    for form in ("ramped_biquad at rest", "plain ramping", "bridge ramping", "direct ramping", "ahead ramping",
                 "direct at rest", "two stages and a fade"):
        print(f"  {form:24} " + " ".join(f"{cells[('biquad', form, 'float', o, True)][0]:7.1f}" for o in (2, 8)))
    counted = [(o, cells[("biquad", "counted at rest", "float", o, False)]) for o in (1, 2, 4, 6, 8)]
    same = all(c[1] == cells[("biquad", "rest", "float", o, True)][1] for o, c in counted)
    print("  counted at rest, orders 1, 2, 4, 6, 8 in the spec of four sections: "
          + " ".join(f"{c[0]:7.1f}" for _, c in counted)
          + ("  the same output as the type's" if same else "  output differs from the type's"))
    print()
