#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway evidence for docs/design/cancellers.md, section 11.5.

Reads the time each test took and prints them, slowest first, with the totals 11.5 asks for:

    summarize.py ctest LOG     ctest's own output, each test's seconds as ctest prints them
    summarize.py gtest LOG     time_lines.py's log of a one-shot GoogleTest image: each test's
                               seconds from its RUN line to its OK or FAILED line by the host

and, by suite (the name before the first '.', with a typed suite's instance), the count and the
seconds, so a claim group's cost is the sum of its suites'.
"""

import collections
import re
import sys

CTEST = re.compile(r"Test +#\d+: (\S+) \.+[* ]*(\w[\w ]*?) +([\d.]+) sec")
RUN = re.compile(r"^ *([\d.]+) \[ RUN      \] (\S+)")
END = re.compile(r"^ *([\d.]+) \[ +(OK|FAILED|SKIPPED) +\] (\S+)")


def from_ctest(text):
    return [(m.group(1), float(m.group(3)), m.group(2).strip()) for m in CTEST.finditer(text)]


def from_gtest(text):
    started, tests = {}, []
    for line in text.splitlines():
        m = RUN.match(line)
        if m:
            started[m.group(2)] = float(m.group(1))
            continue
        m = END.match(line)
        if m and m.group(3) in started:
            tests.append((m.group(3), float(m.group(1)) - started.pop(m.group(3)), m.group(2)))
    tests += [(name, float("nan"), "NOT FINISHED") for name in started]
    return tests


def main():
    kind, path = sys.argv[1], sys.argv[2]
    with open(path, encoding="utf-8", errors="replace") as f:
        text = f.read()
    tests = from_ctest(text) if kind == "ctest" else from_gtest(text)
    done = [t for t in tests if t[1] == t[1]]
    total = sum(t[1] for t in done)
    print(f"tests: {len(tests)}, finished: {len(done)}, seconds: {total:.1f}")
    for limit in (60, 300, 600):
        over = [t for t in done if t[1] > limit]
        print(f"over {limit} s: {len(over)}, costing {sum(t[1] for t in over):.1f} s")
    states = collections.Counter(t[2] for t in tests)
    print("states:", ", ".join(f"{k} {v}" for k, v in sorted(states.items())))
    print()
    suites = collections.defaultdict(lambda: [0, 0.0])
    for name, secs, _ in done:
        suite = name.split(".")[0]
        suites[suite][0] += 1
        suites[suite][1] += secs
    print("by suite, slowest first: seconds, tests, suite")
    for suite, (n, secs) in sorted(suites.items(), key=lambda kv: -kv[1][1]):
        print(f"{secs:10.1f} {n:5d} {suite}")
    print()
    print("by test, slowest first: seconds, state, test")
    for name, secs, state in sorted(tests, key=lambda t: -(t[1] if t[1] == t[1] else 1e18)):
        print(f"{secs:10.1f} {state:8s} {name}")


if __name__ == "__main__":
    main()
