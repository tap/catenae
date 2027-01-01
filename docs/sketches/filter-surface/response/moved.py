# Copyright 2026 Timothy Place
#
# moved.py BEFORE AFTER: compares two outputs of moved.cpp line by line. For each family and format it prints
# how many designs there are and, for each of the five numbers, how many differ and the largest difference
# (in frames, and as a part of the old value), with the design it is at, and for the latency's two how many
# moved by more than each of four parts of 1 + |old|.
import gzip
import sys
from collections import defaultdict

def opened(path):
    return gzip.open(path, "rt") if path.endswith(".gz") else open(path)


names = ["nominal", "deviation", "exact tail", "practical tail", "residue", "held words"]
a = [l.rstrip("\n").split(" | ") for l in opened(sys.argv[1])]
b = dict(l.rstrip("\n").split(" | ") for l in opened(sys.argv[2]))
count = defaultdict(int)
moved = defaultdict(lambda: [0] * 6)
worst = defaultdict(lambda: [(0.0, 0.0, "")] * 6)
most_rel = defaultdict(lambda: [(0.0, "")] * 6)
missing = 0
steps = [1e-6, 1e-3, 1e-2, 1e-1]
by = defaultdict(lambda: [[0] * 4, [0] * 4])
for key, numbers in a:
    family = " ".join(key.split()[:2])
    if key not in b:
        missing += 1
        continue
    count[family] += 1
    old = [float(x) for x in numbers.split()]
    new = [float(x) for x in b[key].split()]
    for i in range(6):
        if old[i] != new[i]:
            moved[family][i] += 1
            d = abs(new[i] - old[i])
            if d > worst[family][i][0]:
                worst[family][i] = (d, old[i], key + " -> %g" % new[i])
            rel = d / abs(old[i]) if old[i] != 0 else float("inf")
            if i < 2:
                scale = d / (1 + abs(old[i]))
                for j, t in enumerate(steps):
                    if scale > t:
                        by[family][i][j] += 1
            if rel > most_rel[family][i][0]:
                most_rel[family][i] = (rel, key + " %g -> %g" % (old[i], new[i]))
print("designs in the first alone: %d; in the second alone: %d" % (missing, len(b) - (len(a) - missing)))
total = [0] * 6
for family in count:
    print("%s: %d designs" % (family, count[family]))
    for i in range(6):
        total[i] += moved[family][i]
        if moved[family][i]:
            d, old, where = worst[family][i]
            print("    %-14s %5d moved; largest by %.6g (from %.9g: %s); largest part %.3g (%s)"
                  % (names[i], moved[family][i], d, old, where, most_rel[family][i][0], most_rel[family][i][1]))
            if i < 2:
                print("        by more than 1e-6, 1e-3, 1e-2, 1e-1 of 1 + |old|: %s" % by[family][i])
print("all: %d designs; moved: " % sum(count.values()) + ", ".join("%s %d" % (names[i], total[i]) for i in range(6)))

# A float biquad's nominal latency by its corner: how far reading the held float rows moves it.
print("biquad float, the nominal latency by corner: designs, moved by more than 1e-3 and 1e-1 of 1 + |old|, the largest part")
corners = defaultdict(lambda: [0, 0, 0, 0.0])
for key, numbers in a:
    parts = key.split()
    if parts[0] != "biquad" or parts[1] != "float" or key not in b:
        continue
    old, new = float(numbers.split()[0]), float(b[key].split()[0])
    part = abs(new - old) / (1 + abs(old))
    c = corners[parts[3]]
    c[0] += 1
    c[1] += part > 1e-3
    c[2] += part > 1e-1
    c[3] = max(c[3], part)
for corner, c in corners.items():
    print("    %-14s %4d %4d %4d  %.3g" % (corner, c[0], c[1], c[2], c[3]))
