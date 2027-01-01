# Copyright 2026 Timothy Place
#
# design_time.py BEFORE.json AFTER.json: two records of scripts/icount.py --record, row by row: the
# instructions before and after, their ratio, and whether the row's checksum is the same.
import json
import sys

a = json.load(open(sys.argv[1]))
b = json.load(open(sys.argv[2]))
for key in a:
    print("%s" % key)
    print("%-36s %12s %12s %7s  %s" % ("row", "before", "after", "ratio", "checksum"))
    for row in sorted(a[key]):
        x, y = a[key][row], b[key].get(row)
        if y is None:
            print("%-36s %12d %12s" % (row, x["insns"], "none"))
            continue
        print("%-36s %12d %12d %7.3f  %s" % ("callmax_design" + row, x["insns"], y["insns"], y["insns"] / x["insns"],
                                              "the same" if x["checksum"] == y["checksum"] else "moved"))
