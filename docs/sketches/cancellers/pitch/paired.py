#!/usr/bin/env python3
#
# Copyright 2026 Timothy Place

"""Pair two runs of the feedback claims, the same host and the same seeds.

    paired.py BEFORE AFTER

Each file is what `catenae_tests_feedback_claims` printed at one commit. The script pairs the
stable gains it prints over five seed sets (every row whose label holds "ASG"), seed by seed,
then the guard's A' on a held note and D's largest before a swap, as MuTap's audit asks a change
to the loop to be compared: per-seed differences, their median and their range.
"""

import re
import statistics
import sys

SETS = re.compile(r'^(\[ [a-z][^\]]*\] .*?): ((?:[+-]\d+\.\d+ ?)+); median ([+-]\d+\.\d+)$')
HELD = re.compile(r"^\[ howl guard \] (.*): A' on a held note at least (-?\d+\.\d+) dB$")
LARGEST = re.compile(r"^\[ howl guard \] (.*): D's largest from 2 s to the swap (-?\d+\.\d+) dB")


def read(path):
    sets, held, largest = {}, {}, {}
    with open(path, errors='replace') as f:
        for line in f:
            line = line.rstrip()
            m = SETS.match(line)
            if m:
                sets[m.group(1)] = [float(v) for v in m.group(2).split()]
            m = HELD.match(line)
            if m:
                held[m.group(1)] = float(m.group(2))
            m = LARGEST.match(line)
            if m:
                largest[m.group(1)] = float(m.group(2))
    return sets, held, largest


def main():
    (a, ha, la), (b, hb, lb) = read(sys.argv[1]), read(sys.argv[2])
    keys = sorted(k for k in a if k in b and 'ASG' in k and len(a[k]) == len(b[k]))
    d = [y - x for k in keys for x, y in zip(a[k], b[k])]
    print('stable gains: %d rows, %d per-seed differences' % (len(keys), len(d)))
    print('  median %+.2f dB, mean %+.3f, range %+.2f to %+.2f' %
          (statistics.median(d), statistics.mean(d), min(d), max(d)))
    print('  %d down, %d up, %d the same' %
          (sum(v < 0 for v in d), sum(v > 0 for v in d), sum(v == 0 for v in d)))
    row = [(statistics.median([y - x for x, y in zip(a[k], b[k])]), k) for k in keys]
    print('  rows whose median difference is below -0.5 dB: %d, above +0.5: %d' %
          (sum(m < -0.5 for m, _ in row), sum(m > 0.5 for m, _ in row)))
    for m, k in sorted(row):
        if abs(m) > 0.5:
            print('    %+.2f %s' % (m, k))
    h = [hb[k] - ha[k] for k in sorted(ha) if k in hb]
    if h:
        print("A' on a held note: %d values, median difference %+.3f dB, range %+.3f to %+.3f" %
              (len(h), statistics.median(h), min(h), max(h)))
    for k in sorted(la):
        if k in lb:
            print("D's largest, %s: %.3f dB before, %.3f after" % (k, la[k], lb[k]))


if __name__ == '__main__':
    main()
