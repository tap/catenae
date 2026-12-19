# Copyright 2026 Timothy Place
# Compares two icount.py --record files of one key: each row's counts and checksums.
import json, sys
before, after = (json.load(open(p)) for p in sys.argv[1:3])
for key in before:
    b, a = before[key], after[key]
    for row in sorted(b):
        rb, ra = b[row], a[row]
        cb = rb["insns"] if isinstance(rb, dict) else rb
        ca = ra["insns"] if isinstance(ra, dict) else ra
        same = "same bits" if (not isinstance(rb, dict) or rb.get("checksum") == ra.get("checksum")) else "CHECKSUM MOVED"
        print(f"{key:10} {row:40} {cb:>10} {ca:>10} {100.0 * (ca - cb) / cb:+7.2f} %  {same}")
