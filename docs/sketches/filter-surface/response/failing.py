# Copyright 2026 Timothy Place
#
# failing.py FILE...: each failing test of a GoogleTest output, with how many expectations failed in it
# and the first of them (its place and its values).
import re
import gzip
import sys

for path in sys.argv[1:]:
    opened = gzip.open(path, "rt", errors="replace") if path.endswith(".gz") else open(path, errors="replace")
    lines = opened.read().split("\n")
    block, count, first = [], 0, None
    for i, line in enumerate(lines):
        if re.search(r": Failure$", line):
            count += 1
            if first is None:
                j = i + 1
                while j < len(lines) and not re.search(r": Failure$|^\[", lines[j]):
                    j += 1
                first = " | ".join(x.strip() for x in lines[i:j] if x.strip())
        m = re.match(r"\[  FAILED  \] (\S+?),? ", line + " ")
        if m and first is not None:
            print("%s: %s: %d failed; first: %s" % (path.split("/")[-1], m.group(1), count, re.sub(r"\S*/after/", "", first)[:420]))
            count, first = 0, None
    done = [l for l in lines if re.search(r"tests? ran|PASSED|FAILED TEST", l)]
    print("%s: %s" % (path.split("/")[-1], "; ".join(done)))
