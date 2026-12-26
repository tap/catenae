#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/partitioned_fir/together4): each form of mistakes4.cpp under each rule,
and what catches it: the replay on one thread and on two, and the thread sanitizer.

    mistakes4.py BUILD_DIR [DESIGNS]      300 designs a cell where the count is not given

A cell is `ok`, or `bits` where values differ from the replay's, `stuck` where the control side was
left without a slot, and `race` with the count of the sanitizer's reports.
"""
import re
import subprocess
import sys

LINE = re.compile(r"^(.{46}) (.{17}) +(\d+) unlike of +(\d+), .*posted(, STUCK)?$", re.M)
RULES = ["next hop, step", "next hop, fade", "first frame, step", "first frame, fade"]


def verdict(match, races):
    what = [f"bits {match[3]}"] if match[3] != "0" else []
    what += ["stuck"] if match[5] else []
    what += [f"race {races}"] if races else []
    return ", ".join(what) or "ok"


def main():
    build = sys.argv[1]
    designs = sys.argv[2] if len(sys.argv) > 2 else "300"
    turns = subprocess.run([f"{build}/mistakes4", "turns", "0", "0", designs],
                           capture_output=True, text=True, check=True).stdout
    one = {(m[1].strip(), m[2].strip()): m for m in LINE.finditer(turns)}
    names = list(dict.fromkeys(name for name, _ in one))
    for form, name in enumerate(names, 1):
        for rule, called in enumerate(RULES, 1):
            cells = [verdict(one[name, called], 0)]
            for binary in ("mistakes4", "mistakes4_tsan"):
                run = subprocess.run([f"{build}/{binary}", "threads", str(form), str(rule),
                                      designs], capture_output=True, text=True)
                races = run.stderr.count("WARNING: ThreadSanitizer: data race")
                cells.append(verdict(LINE.search(run.stdout), races))
            print(f"{name:42s} {called:18s} one thread: {cells[0]:22s} two: {cells[1]:22s} "
                  f"sanitized: {cells[2]}", flush=True)


if __name__ == "__main__":
    main()
