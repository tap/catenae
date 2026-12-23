# Copyright 2026 Timothy Place
#
# The table of keys.sh's counts: feedback_delay's ratchet rows on the five QEMU keys, HEAD's tree
# beside the held step's four variants.
#
#   python3 docs/sketches/multitap_fixed/keys.py [DIR]        (DIR: out/keys beside this file)
#
# A row is printed where any variant's count is not HEAD's, with each variant's change in per cent
# and, for a row that glides on every frame, in instructions a frame (the row's frames are the
# workload's, bench/icount/feedback_delay_main.cpp: 64,000). Rows that no variant moves are counted
# in one line a key. A checksum that is not HEAD's is said: none is expected.
import json
import os
import sys

KEYS = ("m4-softfp", "m4f", "m33", "m55", "hexagon")
VARIANTS = ("held", "clamped", "speed", "both")
FRAMES = 64000


def load(directory, key, variant):
    path = os.path.join(directory, "%s_%s.json" % (key, variant))
    if not os.path.exists(path):
        return None
    return json.load(open(path))[key]


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    directory = sys.argv[1] if len(sys.argv) > 1 else os.path.join(here, "out", "keys")
    print("# keys.py: feedback_delay's ratchet rows over the held step, by key (keys.sh's counts)")
    print("# held: held_step.patch; clamped: its error spelled as a clamp; speed: the new speed held")
    print("# to 2^61 too; both: clamped and speed. A hexagon count is of packets.")
    for key in KEYS:
        head = load(directory, key, "head")
        if head is None:
            print("\n## %s: not counted" % key)
            continue
        rows = {v: load(directory, key, v) for v in VARIANTS}
        print("\n## %s" % key)
        print("%-36s %12s  %s" % ("row", "HEAD", "  ".join("%22s" % v for v in VARIANTS)))
        same = []
        for name in sorted(head):
            base = head[name]["insns"]
            cells = []
            moved = False
            for v in VARIANTS:
                if rows[v] is None or name not in rows[v]:
                    cells.append("%22s" % "not counted")
                    continue
                got = rows[v][name]
                delta = got["insns"] - base
                moved = moved or delta != 0
                cell = "%+.2f %%" % (100.0 * delta / base)
                if "glide" in name:
                    cell += ", %+.2f" % (delta / FRAMES)
                if got["checksum"] != head[name]["checksum"]:
                    cell += " CHECKSUM"
                cells.append("%22s" % cell)
            if moved:
                print("%-36s %12d  %s" % (name, base, "  ".join(cells)))
            else:
                same.append(name)
        print("no variant moves: %s" % (", ".join(same) if same else "none"))


main()
