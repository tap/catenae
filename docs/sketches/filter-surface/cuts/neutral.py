#!/usr/bin/env python3
# Copyright 2026 Timothy Place
# neutral.py [DIR]: the neutral table of README.md as markdown, every cell copied from an output file beside
# this script (or in DIR): counts_m4f.txt and counts_host.txt (count.py), distance.txt (distance.cpp),
# links_m4f.txt (links.sh) and meaning.txt (meaning.cpp). It types no number of its own.
#   python3 neutral.py > neutral.md
import pathlib
import re
import sys

here = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).parent
cut = re.compile(r"(\S+)\s+(\S+)\s+(.*?)\s+(float|q31|q15)\s+order (\d) (in the type|in the spec of four sections)"
                 r"\s+([\d.]+) a frame\s+checksum (\S+)")
made = re.compile(r"(\S+)\s+(butterworth_design<S, 8>|svf_design<S, 4>)\s+(float|q31|q15)\s+order (\d)\s+from_spec\(\):"
                  r"(?: largest call\s+(\d+),)? mean\s+([\d.]+) instructions")
family_of = {"butterworth_design<S, 8>": "biquad", "svf_design<S, 4>": "svf"}


def counts(name):
    cells, designers = {}, {}
    for text in (here / name).read_text().splitlines():
        m = cut.match(text)
        if m:
            cells[(m[2], m[3].strip(), m[4], int(m[5]), m[6] == "in the type")] = (m[7], m[8])
        m = made.match(text)
        if m:
            designers[(family_of[m[2]], m[3], int(m[4]))] = (m[5], m[6])
    return cells, designers


def row(cells):
    return "| " + " | ".join(cells) + " |"


orders = [str(o) for o in range(1, 9)]
print("<!-- Copyright 2026 Timothy Place -->\n")
for key, name, title in (("m4f", "counts_m4f.txt", "the M4F"), ("host", "counts_host.txt", "the host (x86-64)")):
    cells, _ = counts(name)
    print(f"Cost at rest on {title}, instructions a stereo frame (`{name}`):\n")
    print(row(["family", "format", "the order is"] + ["order " + o for o in orders] + ["output"]))
    print(row(["---"] * 12))
    for s in ("float", "q31", "q15"):
        for family in ("biquad", "svf"):
            for own in (True, False):
                values = [cells[(family, "rest", s, o, own)][0] for o in range(1, 9)]
                note = ""
                if not own:
                    same = [cells[(family, "rest", s, o, True)][1] == cells[(family, "rest", s, o, False)][1]
                            for o in range(1, 9)]
                    note = "the type's" if all(same) else \
                        "differs at orders " + ", ".join(str(o + 1) for o in range(8) if not same[o])
                print(row([family, s, "the type's" if own else "the spec's, of four sections"] + values + [note]))
    print(f"\nCost while a ramp runs on {title}, instructions a stereo frame, every frame a ramp frame:\n")
    print(row(["family", "format", "order 2", "order 8"]))
    print(row(["---"] * 4))
    for s in ("float", "q31", "q15"):
        for family in ("biquad", "svf"):
            print(row([family, s] + [cells[(family, "ramping", s, o, True)][0] for o in (2, 8)]))
    print()

print("Distance from the double stage, RMS in dB below full scale, a high-pass, the order in its own type "
      "(`distance.txt`, which has the low-passes, Q4.27 and q15 too; `*`: the double output passes full scale, "
      "which the format holds at its rail):\n")
print(row(["format", "signal", "corner", "family"] + ["order " + o for o in orders]))
print(row(["---"] * 12))
for text in (here / "distance.txt").read_text().splitlines():
    m = re.match(r"(float|q31)\s+(biquad|svf)\s+high-pass\s+(\d+) Hz (noise|tone)\s+(.*)$", text)
    if m:
        print(row([m[1], m[4], m[3] + " Hz", m[2]] + m[5].split()))
print()

m4f, host = counts("counts_m4f.txt")[1], counts("counts_host.txt")[1]
links = {}
section = None
for text in (here / "links_m4f.txt").read_text().splitlines():
    if not text.startswith(" "):
        section = text.strip().rstrip(":")
        continue
    m = re.match(r"\s+cuts_link_(\d)_(\w+): text (\d+) bytes; (passes|REFUSED, (\d+))", text)
    if m and section == "bm4f":
        links[(("biquad", "svf")[int(m[1])], m[2])] = "none" if m[4] == "passes" else m[5] + " routines"
print("Design time, one `from_spec()` (`counts_m4f.txt`, `counts_host.txt`, `links_m4f.txt`): instructions on the "
      "M4F, the largest of 20 corners and their mean; the host's mean; and the software-double and double maths "
      "routines the designer links on the M4F:\n")
print(row(["family", "format", "order", "M4F, largest call", "M4F, mean", "host, mean", "software double linked"]))
print(row(["---"] * 7))
for family in ("biquad", "svf"):
    for s in ("float", "q31", "q15"):
        for o in (1, 4, 8):
            print(row([family, s, str(o), m4f[(family, s, o)][0], m4f[(family, s, o)][1], host[(family, s, o)][1],
                       links[(family, s)]]))
print()

print("The corners each format makes, cycles per sample, the order asked in the spec of the largest type "
      "(`meaning.txt`, part 2); outside them `from_spec()` answers `out_of_range`:\n")
print(row(["format", "family", "response", "orders", "lowest corner", "highest corner"]))
print(row(["---"] * 6))
groups = []
for text in (here / "meaning.txt").read_text().splitlines():
    m = re.match(r"\s+(\S+)\s+(biquad|svf)\s+(low-pass|high-pass)\s+order (\d): from (\S+) \(.*?\) to (\S+) \(", text)
    if m:
        key = (m[1], m[2], m[3], m[5], m[6])
        if groups and groups[-1][0] == key:
            groups[-1][1].append(m[4])
        else:
            groups.append((key, [m[4]]))
for key, which in groups:
    span = which[0] if len(which) == 1 else which[0] + " to " + which[-1]
    print(row([key[0], key[1], key[2], span, key[3], key[4]]))
