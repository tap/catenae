#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints count.py's records, counts_<key>.json, as the tables docs/design/oscillator.md quotes.

  python3 docs/sketches/oscillator/table.py

A call is 64 frames, and every workload runs 200 calls. Hexagon's count is of packets.
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4-softfp", "m4f", "m33", "m55", "hexagon"]
C = {k: json.load(open(os.path.join(HERE, f"counts_{k}.json"))) for k in KEYS}
FRAMES, CALLS, RATE = 64, 200, 48000.0


def row(label, value, form="%12.1f"):
    print(f"  {label:50s}" + "".join(form % value(C[k]) for k in KEYS))


def head(title):
    print(f"\n{title}\n  {'':50s}" + "".join(f"{k:>12s}" for k in KEYS))


def frame(name, frames=FRAMES):
    return lambda c: c[name]["mean"] / frames


def more(a, b):
    return lambda c: (c[a]["mean"] - c[b]["mean"]) / FRAMES


def edges(hz, width=None):
    """The edges a workload's 12,800 frames pass: the 32-bit phase stepped as the skeleton steps it."""
    inc, u, n = int(round(hz / RATE * 2 ** 32)), 0, 0
    w = None if width is None else int(round(width * 2 ** 32))
    for _ in range(FRAMES * CALLS):
        end = u + inc
        n += end >= 2 ** 32
        if w is not None:
            n += (u < w <= end) + (2 ** 32 + w <= end)
        u = end % 2 ** 32
    return n


def an_edge(high, low, hz_high, hz_low, width=None):
    passed = edges(hz_high, width) - edges(hz_low, width)
    return lambda c: (c[high]["mean"] - c[low]["mean"]) * CALLS / passed


def text(name):
    return lambda c: c[name]["text"]


def text_more(a, b):
    return lambda c: c[a]["text"] - c[b]["text"]


head("every scenario, instructions a call of 64 frames")
for name in sorted(C["m4f"]):
    row(name, lambda c, n=name: c[n]["mean"])

head("1. the free oscillator against tone, a stereo frame, the design a constant the compiler sees")
row("tone, its generate() bare", frame("tone"))
row("tone as emit{} in a chain", frame("tone_chain"))
row("saw at 440 Hz", frame("saw_free"))
row("pulse at 440 Hz", frame("pulse_free"))
row("triangle at 440 Hz", frame("triangle_free"))
row("its sine at 440 Hz", frame("sine_free"))
row("saw at 440 Hz as emit{} in a chain", frame("saw_free_chain"))
row("saw at 440 Hz, one channel", frame("saw_free_mono"))
row("saw at 7040 Hz", frame("saw_free_high"))
row("pulse at 7040 Hz", frame("pulse_free_high"))

head("2. the same, the design made at run time")
row("tone", frame("tone_rt"))
row("saw at 440 Hz", frame("saw_free_rt"))
row("pulse at 440 Hz", frame("pulse_free_rt"))
row("triangle at 440 Hz", frame("triangle_free_rt"))
row("its sine at 440 Hz", frame("sine_free_rt"))
row("saw at 7040 Hz", frame("saw_free_high_rt"))
row("saw, the shape fixed in the type", frame("saw_only_rt"))
row("sine, the shape fixed in the type", frame("sine_only_rt"))

head("3. an edge: what a workload at 7040 Hz adds to one at 440 Hz, over the edges it adds (%d for a saw, %d for a pulse)"
     % (edges(7040.0) - edges(440.0), edges(7040.0, 0.3) - edges(440.0, 0.3)))
row("two-point, a saw's wrap", an_edge("saw_free_high", "saw_free", 7040.0, 440.0))
row("two-point, a saw's wrap, a run-time design", an_edge("saw_free_high_rt", "saw_free_rt", 7040.0, 440.0))
row("two-point, a pulse's edge", an_edge("pulse_free_high", "pulse_free", 7040.0, 440.0, 0.3))
row("four-point, a saw's wrap", an_edge("saw4_free_high", "saw4_free", 7040.0, 440.0))
row("four-point, a saw's wrap, a run-time design", an_edge("saw4_free_high_rt", "saw4_free_rt", 7040.0, 440.0))

head("4. what a control adds, a frame")
row("saw: a frequency control that moves", more("saw_fm", "saw_free"))
row("saw: a frequency control that stands still", more("saw_fm_still", "saw_free"))
row("saw: rounding the control adds to one that moves", more("saw_fm_rounded", "saw_fm"))
row("triangle: a frequency control that moves", more("triangle_fm", "triangle_free"))
row("sine: a frequency control that moves", more("sine_fm", "sine_free"))
row("saw at 1043 Hz synced at 440 Hz, less a saw at 440", more("saw_sync", "saw_free"))
row("pulse the same", more("pulse_sync", "pulse_free"))
row("saw with both, less a saw at 440", more("saw_fm_sync", "saw_free"))
row("run-time design: a frequency control that moves", more("saw_fm_rt", "saw_free_rt"))
row("run-time design: sync", more("saw_sync_rt", "saw_free_rt"))
row("run-time design: both", more("saw_fm_sync_rt", "saw_free_rt"))
row("a phasor, a frame (one channel)", frame("phasor"))
row("a phasor with a frequency control, a frame", frame("phasor_fm"))

head("5. the four-point kernel beside the two-point, a stereo frame")
row("two-point saw at 440 Hz", frame("saw_free"))
row("four-point saw at 440 Hz", frame("saw4_free"))
row("two-point saw at 7040 Hz", frame("saw_free_high"))
row("four-point saw at 7040 Hz", frame("saw4_free_high"))
row("two-point saw, a frequency control", frame("saw_fm"))
row("four-point saw, a frequency control", frame("saw4_fm"))
row("two-point saw at 440 Hz, a run-time design", frame("saw_free_rt"))
row("four-point saw at 440 Hz, a run-time design", frame("saw4_free_rt"))
row("two-point saw at 7040 Hz, a run-time design", frame("saw_free_high_rt"))
row("four-point saw at 7040 Hz, a run-time design", frame("saw4_free_high_rt"))

head("6. a saw at twice the rate and a decimator by 2, an output frame")
row("emit{saw at 96 kHz} | down2", frame("saw_x2_down2"))
row("emit{saw at 96 kHz} | iir_down2", frame("saw_x2_iir_down2"))
row("the four-point saw at 48 kHz", frame("saw4_free"))
row("the two-point saw at 48 kHz", frame("saw_free"))
row("down2's part: the chain less two saw frames", lambda c: (c["saw_x2_down2"]["mean"] - 2 * c["saw_free"]["mean"]) / FRAMES)
row("iir_down2's part", lambda c: (c["saw_x2_iir_down2"]["mean"] - 2 * c["saw_free"]["mean"]) / FRAMES)

head("7. an image's .text, bytes, the design made at run time, and what one image has that another does not")
row("tone", text("tone_rt"), "%12d")
row("the sine alone in the type", text("sine_only_rt"), "%12d")
row("the saw alone in the type", text("saw_only_rt"), "%12d")
row("every shape", text("saw_free_rt"), "%12d")
row("every shape, less the saw alone", text_more("saw_free_rt", "saw_only_rt"), "%12d")
row("every shape, less the sine alone", text_more("saw_free_rt", "sine_only_rt"), "%12d")
row("every shape, less tone", text_more("saw_free_rt", "tone_rt"), "%12d")
row("a frequency control adds", text_more("saw_fm_rt", "saw_free_rt"), "%12d")
row("a sync control adds", text_more("saw_sync_rt", "saw_free_rt"), "%12d")
row("both add", text_more("saw_fm_sync_rt", "saw_free_rt"), "%12d")
row("the four-point kernel, less the two-point", text_more("saw4_free_rt", "saw_free_rt"), "%12d")

head("8. the same, the design a constant: the compiler keeps the one shape's code")
row("tone", text("tone"), "%12d")
row("saw", text("saw_free"), "%12d")
row("its sine", text("sine_free"), "%12d")
row("saw, less tone", text_more("saw_free", "tone"), "%12d")
row("a frequency control adds", text_more("saw_fm", "saw_free"), "%12d")
row("a sync control adds", text_more("saw_sync", "saw_free"), "%12d")
row("both add", text_more("saw_fm_sync", "saw_free"), "%12d")
row("a phasor, less tone", text_more("phasor", "tone"), "%12d")

head("9. the shape in the design: a run-time design's frame by the one loop, by a loop chosen by shape once a call, and the shape in the type")
row("saw at 440 Hz, the one loop", frame("saw_free_rt"))
row("saw at 440 Hz, the loop chosen by shape", frame("saw_loops_rt"))
row("saw at 440 Hz, the saw alone in the type", frame("saw_only_rt"))
row("pulse at 440 Hz, the one loop", frame("pulse_free_rt"))
row("pulse at 440 Hz, the loop chosen by shape", frame("pulse_loops_rt"))
row("saw at 7040 Hz, the one loop", frame("saw_free_high_rt"))
row("saw at 7040 Hz, the loop chosen by shape", frame("saw_loops_high_rt"))
row("saw, a frequency control, the one loop", frame("saw_fm_rt"))
row("saw, a frequency control, the loop chosen by shape", frame("saw_fm_loops_rt"))
row(".text: the loop chosen by shape, less the one loop", text_more("saw_loops_rt", "saw_free_rt"), "%12d")
row(".text: the same with a frequency control", text_more("saw_fm_loops_rt", "saw_fm_rt"), "%12d")
