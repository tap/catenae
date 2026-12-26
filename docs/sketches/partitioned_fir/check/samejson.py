# Copyright 2026 Timothy Place
# samejson.py MINE THEIRS: the records two count.py runs wrote, field by field.
import json, sys
mine, theirs = json.load(open(sys.argv[1])), json.load(open(sys.argv[2]))
names = sorted(set(mine) | set(theirs))
other = [n for n in names if mine.get(n) != theirs.get(n)]
print("%d workloads in mine, %d in theirs, %d differ in some field" % (len(mine), len(theirs), len(other)))
for n in other[:10]:
    print(" ", n, mine.get(n), theirs.get(n))
