#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/partitioned_fir/audit): writes a packed table of PARTITIONS partitions a
path, PATHS paths, at a hop of HOP frames, as the body of an array's initializer: lead_rom.cpp's
table in ROM. Each partition's DC and Nyquist bins are real.

  python3 lead_rom_gen.py HOP PARTITIONS PATHS > table.inc
"""
import sys

hop, partitions, paths = (int(a) for a in sys.argv[1:4])
out = []
seed = 1
for _ in range(partitions * paths):
    row = []
    for k in range(hop + 1):
        seed = (seed * 1103515245 + 12345) & 0x7FFFFFFF
        re = (seed % 2001 - 1000) / 8192.0
        im = 0.0 if k in (0, hop) else ((seed >> 11) % 2001 - 1000) / 8192.0
        row.append("{%rf,%rf}" % (re, im))
    out.append(",".join(row))
sys.stdout.write(",\n".join(out) + "\n")
