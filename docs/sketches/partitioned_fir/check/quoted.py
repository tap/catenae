# Copyright 2026 Timothy Place
# quoted.py README FIRST LAST OUTPUT...: every number of 3 digits or more, or with a decimal point,
# that README's lines FIRST to LAST quote, and whether the outputs print it (commas removed).
import re, sys
readme, first, last = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
text = "".join(open(readme).readlines()[first - 1:last])
out = " ".join(open(p, errors="replace").read() for p in sys.argv[4:]).replace(",", "")
tokens = set(re.findall(r"(?<![\w.])[-+]?\d[\d,]*\.?\d*(?![\w])", text))
found, missing = [], []
for t in sorted(tokens):
    n = t.replace(",", "").rstrip(".")
    bare = n.lstrip("+")
    if "." not in bare and len(bare.lstrip("-")) < 3:
        continue
    pattern = r"(?<![\d.])" + re.escape(bare) + r"(?![\d])"
    alt = r"(?<![\d.])" + re.escape(bare.lstrip("-")) + r"(?![\d])"
    (found if re.search(pattern, out) or re.search(alt, out) else missing).append(t)
print("%d numbers quoted, %d printed by the outputs, %d not:" % (len(found) + len(missing), len(found), len(missing)))
print(" ".join(missing))
