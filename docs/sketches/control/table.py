#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints count.py's records, counts_<key>.json, as the tables docs/design/control.md quotes.

  python3 docs/sketches/control/table.py

A call is 64 frames. Hexagon's count is of packets.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon"]
C = {k: json.load(open(os.path.join(HERE, f"counts_{k}.json"))) for k in KEYS}


def row(label, value):
    print(f"  {label:44s}" + "".join(f"{value(C[k]):12.1f}" for k in KEYS))


def head(title):
    print(f"\n{title}\n  {'':44s}" + "".join(f"{k:>12s}" for k in KEYS))


def mean(name):
    return lambda c: c[name]["mean"]


def a_frame(a, b, frames=64.0):
    return lambda c: (c[a]["mean"] - c[b]["mean"]) / frames


head("every scenario, instructions a call of 64 frames")
for name in sorted(C["m4f"]):
    row(name, mean(name))

head("1. a call split in two (17 and 47 frames), the instructions it adds")
row("three stages", a_frame("chain3_split", "chain3_whole", 1.0))
row("six stages", a_frame("chain6_split", "chain6_whole", 1.0))

head("2. a control as one more channel against a control port, a call")
row("float, two channels, the port", mean("ctl_fit_f32_2"))
row("float, two channels, the extra channel", mean("ctl_extra_f32_2"))

head("3. g from c and c from octaves alone, a frame")
row("tan in float", lambda c: c["g_tan_f32"]["mean"] / 64)
row("the fit in float", lambda c: c["g_fit_f32"]["mean"] / 64)
row("the fit in q31", lambda c: c["g_fit_q31"]["mean"] / 64)
row("octaves by the maths library's exp2f", lambda c: c["octaves_libm_f32"]["mean"] / 64)
row("octaves by the log domain's fit, float", lambda c: c["octaves_fit_f32"]["mean"] / 64)
row("octaves by the log domain's exp2, q31", lambda c: c["octaves_fit_q31"]["mean"] / 64)

head("4. svf of two sections, a frame, by channel count")
for fmt in ("f32", "q31", "q15"):
    for ch in (1, 2, 8):
        row(f"{fmt} steady, {ch} ch", lambda c, f=fmt, n=ch: c[f"svf_steady_{f}_{n}"]["mean"] / 64)
    if fmt != "q15":
        for ch in (1, 2, 8):
            row(f"{fmt} ramping, {ch} ch", lambda c, f=fmt, n=ch: c[f"svf_ramp_{f}_{n}"]["mean"] / 64)
        for ch in (1, 2, 8):
            row(f"{fmt} one long ramp, {ch} ch", lambda c, f=fmt, n=ch: c[f"svf_ramp_long_{f}_{n}"]["mean"] / 64)
    for ch in (1, 2, 8):
        row(f"{fmt} control by the fit, {ch} ch", lambda c, f=fmt, n=ch: c[f"ctl_fit_{f}_{n}"]["mean"] / 64)
    if fmt == "f32":
        for ch in (1, 2, 8):
            row(f"{fmt} control by tan, {ch} ch", lambda c, f=fmt, n=ch: c[f"ctl_tan_{f}_{n}"]["mean"] / 64)
    if fmt == "q31":
        for ch in (1, 2, 8):
            row(f"{fmt} fast control, {ch} ch", lambda c, f=fmt, n=ch: c[f"ctl_fit_fast_{f}_{n}"]["mean"] / 64)

head("5. what a control adds to the steady filter, a frame (two sections), by channel count")
for fmt in ("f32", "q31", "q15"):
    for ch in (1, 2, 8):
        row(f"{fmt} by the fit, {ch} ch", a_frame(f"ctl_fit_{fmt}_{ch}", f"svf_steady_{fmt}_{ch}"))
for ch in (1, 2, 8):
    row(f"f32 by tan, {ch} ch", a_frame(f"ctl_tan_f32_{ch}", f"svf_steady_f32_{ch}"))
for ch in (1, 2, 8):
    row(f"q31 fast control, {ch} ch", a_frame(f"ctl_fit_fast_q31_{ch}", f"svf_steady_q31_{ch}"))

head("6. two channels: the control carrying g itself, and a ramp of k and the mixes beside the control, a frame")
row("f32: g itself, less the steady filter", a_frame("ctl_g_f32_2", "svf_steady_f32_2"))
row("q31: g itself, less the steady filter", a_frame("ctl_g_q31_2", "svf_steady_q31_2"))
row("f32: the ramp beside the control adds", a_frame("ctl_fit_ramp_f32_2", "ctl_fit_f32_2"))
row("q31: the ramp beside the control adds", a_frame("ctl_fit_ramp_q31_2", "ctl_fit_q31_2"))
row("f32: a ramp frame today, less steady", a_frame("svf_ramp_f32_2", "svf_steady_f32_2"))
row("q31: a ramp frame today, less steady", a_frame("svf_ramp_q31_2", "svf_steady_q31_2"))

row("f32: a frame of one long ramp, less steady", a_frame("svf_ramp_long_f32_2", "svf_steady_f32_2"))
row("q31: a frame of one long ramp, less steady", a_frame("svf_ramp_long_q31_2", "svf_steady_q31_2"))

head("7. what one more channel costs a frame, from one channel to eight (two sections)")
for fmt, kinds in (("f32", ("svf_steady", "svf_ramp", "svf_ramp_long", "ctl_fit", "ctl_tan")),
                   ("q31", ("svf_steady", "svf_ramp", "svf_ramp_long", "ctl_fit")),
                   ("q15", ("svf_steady", "ctl_fit"))):
    for kind in kinds:
        row(f"{fmt} {kind}", lambda c, f=fmt, k=kind: (c[f"{k}_{f}_8"]["mean"] - c[f"{k}_{f}_1"]["mean"]) / 64 / 7)

head("8. a split's instructions as a share of the whole call, per cent")
row("three stages", lambda c: 100 * (c["chain3_split"]["mean"] - c["chain3_whole"]["mean"]) / c["chain3_whole"]["mean"])
row("six stages", lambda c: 100 * (c["chain6_split"]["mean"] - c["chain6_whole"]["mean"]) / c["chain6_whole"]["mean"])

head("9. two images of one filter: the steady filter through the chain and its run() called bare, two channels, a frame")
for fmt in ("f32", "q31"):
    row(f"{fmt} through the chain", lambda c, f=fmt: c[f"svf_steady_{f}_2"]["mean"] / 64)
    row(f"{fmt} run() bare", lambda c, f=fmt: c[f"svf_bare_{f}_2"]["mean"] / 64)

head("10. a control less one long ramp, a frame, by channel count (a control costs less where it is below 0)")
for fmt, kinds in (("f32", ("ctl_fit",)), ("q31", ("ctl_fit", "ctl_fit_fast"))):
    for kind in kinds:
        for ch in (1, 2, 8):
            row(f"{fmt} {kind}, {ch} ch", a_frame(f"{kind}_{fmt}_{ch}", f"svf_ramp_long_{fmt}_{ch}"))
