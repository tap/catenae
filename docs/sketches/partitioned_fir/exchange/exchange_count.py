# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/partitioned_fir/exchange): counts exchange_count.cpp's images.

  python3 exchange_count.py MACHINE BUILD_DIR PLUGIN.so

MACHINE is QEMU's board (mps2-an386 for the M4F). Each image exchange_count_<bytes>_<op> runs under
qemu-system-arm with the ratchet's plugin (tools/qemu_insn_plugin/insn_count.c), which prints the
most instructions between the two markers and their sum over the 1,000 bracketed calls. Operation
0 brackets nothing; its count, the markers' own, is taken from every other. Instructions alone.
"""

import re
import subprocess
import sys

OPS = [
    (1, "post()"),
    (2, "released(), an acknowledgement waiting"),
    (3, "released(), none"),
    (4, "take(), a design waiting"),
    (5, "take(), none"),
    (6, "release(), a generation to say"),
    (7, "release(), nothing to say"),
    (8, "exchange_slots<3>::acquire()"),
    (9, "exchange_slots<3>::post()"),
    (10, "mailbox::post() of the same bytes"),
    (11, "mailbox::take() of them, a value waiting"),
    (12, "reporting_exchange::post()"),
    (13, "reporting_exchange::released()"),
    (14, "reporting_exchange::take(), a design waiting"),
    (15, "reporting_exchange::release(), to say"),
]
CALL_MAX = re.compile(r"CATENAE_CALL_MAX (\d+) call=(\d+) calls=(\d+) total=(\d+)")
DONE = re.compile(r"CATENAE_ICOUNT_DONE ok=1 checksum=(\S+)")


def count(machine, binary, plugin):
    done = subprocess.run(["qemu-system-arm", "-M", machine, "-nographic", "-semihosting", "-d", "plugin",
                           "-plugin", plugin, "-kernel", binary], capture_output=True, text=True, timeout=600)
    text = done.stdout + done.stderr
    found, ended = CALL_MAX.search(text), DONE.search(text)
    if not found or not ended:
        sys.exit(f"{binary}: no count\n{text}")
    worst, _, calls, total = (int(g) for g in found.groups())
    return worst, calls, total


def main():
    machine, build, plugin = sys.argv[1:4]
    print(f"instructions a call on {machine}, the markers' own taken off: the mean of 1,000 calls and the most")
    print(f"{'':46s} {'16 bytes':>16s} {'64 bytes':>16s} {'256 bytes':>16s}")
    table = {}
    for size in (16, 64, 256):
        worst0, calls0, total0 = count(machine, f"{build}/exchange_count_{size}_0", plugin)
        if total0 != worst0 * calls0:
            sys.exit("the markers' own count is not one number")
        for op, _ in OPS:
            worst, calls, total = count(machine, f"{build}/exchange_count_{size}_{op}", plugin)
            table[size, op] = (total / calls - worst0, worst - worst0)
    for op, name in OPS:
        cells = "".join(f" {table[size, op][0]:9.1f} {table[size, op][1]:6d}" for size in (16, 64, 256))
        print(f"{name:46s}{cells}")


if __name__ == "__main__":
    main()
