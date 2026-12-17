#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/midi/audit): the lead's check of the helper's costs in the design's 6.7.
It reads the sketch's committed counts (../counts_<key>.json) and prints, at 1, 4 and 16 packets,
play()'s excess over the split by hand measured, the excess the design's two figures predict when
added (play()'s own at no packet plus n times the per-packet figure), and a fit of the measured
excess as a cost a call plus a cost a packet, by least squares over the three rows.

  python3 docs/sketches/midi/audit/play_cost.py
"""
import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
KEYS = ["m4f", "m4-softfp", "m33", "m55"]
NS = (1, 4, 16)


def main():
    for key in KEYS:
        c = json.load(open(os.path.join(HERE, "..", f"counts_{key}.json")))
        own = c["voice_play0"]["mean"] - c["voice"]["mean"]
        excess = {n: c[f"voice_play{n}_noop"]["mean"] - c[f"voice_split{n}_noop"]["mean"] for n in NS}
        per = {n: excess[n] / n for n in NS}
        print(f"{key}: play()'s own at no packet {own:.0f}")
        for n in NS:
            print(f"  {n:2} packets: excess measured {excess[n]:7.1f}, the design's figures added "
                  f"{own + n * per[n]:7.1f} ({own:.0f} + {n} x {per[n]:.1f})")
        mx = sum(NS) / 3
        my = sum(excess.values()) / 3
        slope = sum((n - mx) * (excess[n] - my) for n in NS) / sum((n - mx) ** 2 for n in NS)
        print(f"  fit: {my - slope * mx:.0f} a call + {slope:.1f} a packet; marginal 1 to 4 "
              f"{(excess[4] - excess[1]) / 3:.1f}, 4 to 16 {(excess[16] - excess[4]) / 12:.1f}")


if __name__ == "__main__":
    main()
