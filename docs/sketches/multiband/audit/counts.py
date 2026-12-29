#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What the sketch's recorded counts say beside what the design quotes of them.

    python3 -B audit/counts.py              the records of as_audited/bench/out, read again
    python3 -B audit/counts.py KEY=JSON...  the rows longer.sh counted, a file a key

Throwaway (docs/sketches/multiband/audit). It counts nothing: as_audited/bench/out/counts-KEY.json is
the sketch's record, and longer.sh's files are what it prints. A percentage is given twice: of the row as
counted, which holds the harness (its input made and its checksum folded), and less the harness.
"""
import json
import pathlib
import sys

SKETCH = pathlib.Path(__file__).resolve().parent.parent / "as_audited"
KEYS = ("host", "m4-softfp", "m4f", "m33", "m55")
SHAPES = ((2, 4), (3, 4), (4, 4), (5, 4), (6, 4), (8, 4), (2, 8), (3, 8), (4, 8), (2, 1), (2, 2), (2, 3))
FRAMES = 1000


def rows(path):
    """A record's rows, name to {insns, checksum}."""
    return next(iter(json.loads(pathlib.Path(path).read_text()).values()))


def shape(bands, order):
    return f"{bands} bands order {order}"


def recorded():
    print("A. A frame that ramps over a frame at rest in the moving form, 64 stereo frames a call, the largest of")
    print("   twelve shapes: the stage called bare, which the design's table is, and in a chain")
    for key in KEYS:
        insns = {name: row["insns"] for name, row in rows(SKETCH / "bench" / "out" / f"counts-{key}.json").items()}
        found = []
        for way in ("xo", "xoc"):
            ratios = {(b, o): insns[f"{way}_ramp_b{b}_o{o}_n64"] / insns[f"{way}_rest_b{b}_o{o}_n64"] for b, o in SHAPES}
            most = max(ratios, key=ratios.get)
            found.append(f"{ratios[most]:.3f} at {shape(*most)}")
        print(f"  {key:9s}  bare {found[0]}; in a chain {found[1]}")
    print()
    print("B. The moving form at rest over the static form, in a chain, the largest of the same shapes and of the")
    print("   multibands and sums: as counted, and less the harness")
    for key in KEYS:
        insns = {name: row["insns"] for name, row in rows(SKETCH / "bench" / "out" / f"counts-{key}.json").items()}
        line = f"  {key:9s}"
        for frames in (1, 8, 64):
            harness = insns[f"harness_n{frames}"]
            pairs = [(insns[f"xoc_rest_b{b}_o{o}_n{frames}"], insns[f"xoc_steps_b{b}_o{o}_n{frames}"]) for b, o in SHAPES]
            line += f"  calls of {frames:2d}: {100 * max(r / s - 1 for r, s in pairs):5.2f} and " \
                    f"{100 * max((r - s) / (s - harness) for r, s in pairs):5.2f} %;"
        harness = insns["harness_n64"]
        pairs = [(insns[f"{w}_rest_b{b}"], insns[f"{w}_steps_b{b}"]) for w in ("split_sum", "mb_gain") for b in (2, 3, 4, 5, 6, 8)]
        line += f"  with a sum: {100 * max(r / s - 1 for r, s in pairs):4.2f} and " \
                f"{100 * max((r - s) / (s - harness) for r, s in pairs):4.2f} %"
        print(line)


def counted(files):
    for item in files:
        key, _, path = item.partition("=")
        got = rows(path)
        insns = {name: row["insns"] for name, row in got.items()}
        harness = insns["harness_mono_n64"]
        print(f"{key}: one channel, in a chain, calls of 64 frames, instructions a frame less the harness")
        for bands, order in SHAPES:
            still, rest, ramp = (f"audit_mono_{form}_b{bands}_o{order}" for form in ("steps", "rest", "ramp"))
            if still not in insns:
                continue
            same = "the same bits" if got[still]["checksum"] == got[rest]["checksum"] else "other bits"
            print(f"  {shape(bands, order):16s} static {(insns[still] - harness) / 64 / FRAMES:6.1f}, moving at rest "
                  f"{(insns[rest] - harness) / 64 / FRAMES:6.1f} ({100 * (insns[rest] / insns[still] - 1):+6.2f} % as counted, "
                  f"{same}); ramping over resting {insns[ramp] / insns[rest]:.3f}")
        harness = insns["harness_n64"]
        print(f"{key}: the multiband with a compressor in every band, stereo, a constant against one that is hidden")
        for level in ("18", "40"):
            for tail in ("b3_o4", "b5_o4", "b3_o8"):
                hidden, constant = (insns[f"audit_comp{level}_{form}_{tail}"] for form in ("steps", "const"))
                print(f"  threshold -{level} dB, {tail[1]} bands LR{tail[4]}: hidden {(hidden - harness) / 64 / FRAMES:7.1f} a "
                      f"frame, the constant {100 * (1 - constant / hidden):5.2f} % cheaper as counted")


if __name__ == "__main__":
    if len(sys.argv) > 1:
        counted(sys.argv[1:])
    else:
        recorded()
