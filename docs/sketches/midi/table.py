#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Prints the MIDI sketch's counts (counts_<key>.json, written by count.py) as docs/design/midi.md's
tables, and the workloads whose bits agree.

  python3 docs/sketches/midi/table.py
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4f", "m4-softfp", "m33", "m55"]


def load():
    return {k: json.load(open(os.path.join(HERE, f"counts_{k}.json"))) for k in KEYS}


def row(label, values, fmt="{:,.0f}"):
    print(f"| {label} | " + " | ".join(fmt.format(v) for v in values) + " |")


def main():
    c = load()
    print("| The producer's side, instructions | " + " | ".join(KEYS) + " |")
    print("|---|" + "--:|" * len(KEYS))
    for name, label in [("parse_note", "parse a byte, mixed stream"), ("parse_sysex", "parse a byte of SysEx"),
                        ("translate", "translate a packet"), ("stamp", "stamp"),
                        ("stamp_behind", "stamp a reading behind the buffer's start"),
                        ("parse_translate_push", "a byte: parse, translate, stamp, push"),
                        ("parse_two_push", "a byte of F0 01 F6: parse, translate, stamp, push")]:
        row(label + ", mean", [c[k][name]["mean"] for k in KEYS], "{:,.1f}")
        row(label + ", worst", [c[k][name]["worst"] for k in KEYS])
    print()
    print("| The audio side, instructions a call of 64 frames | " + " | ".join(KEYS) + " |")
    print("|---|" + "--:|" * len(KEYS))
    for name, label in [("voice", "the voice, process()"), ("voice_play0", "by play(), no packet"),
                        ("drain_empty2", "by play(), two empty queues")]:
        row(label, [c[k][name]["mean"] for k in KEYS])
    for n in (1, 4, 16):
        row(f"{n} packets: split by hand, nothing set", [c[k][f"voice_split{n}_noop"]["mean"] for k in KEYS])
        row(f"{n} packets: by play(), nothing set", [c[k][f"voice_play{n}_noop"]["mean"] for k in KEYS])
        row(f"{n} packets: by play(), a gain set", [c[k][f"voice_play{n}"]["mean"] for k in KEYS])
    print()
    print("| Derived, instructions | " + " | ".join(KEYS) + " |")
    print("|---|" + "--:|" * len(KEYS))
    row("play() over process(), no packet", [c[k]["voice_play0"]["mean"] - c[k]["voice"]["mean"] for k in KEYS])
    for n in (1, 4, 16):
        row(f"a split's own, at {n} a call, each", [(c[k][f"voice_split{n}_noop"]["mean"] - c[k]["voice"]["mean"]) / n for k in KEYS])
    for n in (1, 4, 16):
        row(f"play() over the split by hand, {n} packets",
            [c[k][f"voice_play{n}_noop"]["mean"] - c[k][f"voice_split{n}_noop"]["mean"] for k in KEYS])
    # The excess over the hand split as a cost a call and a cost a packet, by least squares over
    # the three rows: the two are not to be added to the row above, which holds both.
    fits = []
    for k in KEYS:
        ex = {n: c[k][f"voice_play{n}_noop"]["mean"] - c[k][f"voice_split{n}_noop"]["mean"] for n in (1, 4, 16)}
        mx = sum(ex) / 3
        my = sum(ex.values()) / 3
        slope = sum((n - mx) * (ex[n] - my) for n in ex) / sum((n - mx) ** 2 for n in ex)
        fits.append((my - slope * mx, slope))
    row("that excess fitted: a call", [f[0] for f in fits])
    row("that excess fitted: a packet", [f[1] for f in fits], "{:,.1f}")
    row(".text, play() over the split by hand, 1 packet (bytes)",
        [c[k]["voice_play1"]["text"] - c[k]["voice_split1"]["text"] for k in KEYS])
    print()
    same = all(c[k][f"voice_play{n}"]["checksum"] == c[k][f"voice_split{n}"]["checksum"] for k in KEYS for n in (1, 4, 16))
    print(f"play() writes the bits of the calls split by hand, at 1, 4 and 16 packets on every key: {same}")


if __name__ == "__main__":
    main()
