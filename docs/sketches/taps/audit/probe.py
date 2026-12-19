#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's check of the delay_line probe set's figures, by scripts/ceilings.py's own functions,
in a MinSizeRel tree of one key built with -DCATENAE_BUILD_BENCH=ON: each figure against its
ceiling in the checkout's bench/ceilings.json.

  python3 probe.py KEY CHECKOUT BUILD_DIR LABEL
"""
import json
import sys

key, checkout, build, label = sys.argv[1:5]
sys.path.insert(0, checkout + "/scripts")
import ceilings  # noqa: E402

limits = json.load(open(checkout + "/bench/ceilings.json"))[key]["delay_line"]
binary = ceilings.find_binary(build, "catenae_probe_delay_line")
figures = ceilings.measure_sizes(key, "catenae_probe_delay_line", binary)
figures.update(ceilings.measure_stack(key, build, "delay_line", binary))


for name, value in sorted(figures.items()):
    if not name.startswith("stack."):
        continue
    top = limits[name]["ceiling"]
    verdict = "ABOVE" if value > top else ("at" if value == top else "under")
    print(f"[probe] {key} {label:8s} {name:24s} {value:5} recorded {limits[name]['recorded']:5} ceiling {top:5} {verdict}")
