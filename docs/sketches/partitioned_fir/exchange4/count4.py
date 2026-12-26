#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/partitioned_fir/exchange4): counts count4.cpp's images.

    count4.py host BUILD_DIR
    count4.py m4f BUILD_DIR PLUGIN.so

On the host by callgrind, collecting in catenae_host_counted() and dumping after each call of it; on
the M4F by the ratchet's plugin. Prints for each operation, design's size and count of generations
the mean and the most instructions of 1,000 calls, operation 0's, the brackets' own, taken off.
"""
import concurrent.futures
import glob
import pathlib
import re
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[4] / "scripts"))
import icount  # noqa: E402  the ratchet's machines and its host environment

OPS = {
    1: "post()",
    2: "retired(), a notice waiting",
    3: "retired(), none",
    4: "take_into(), nothing waits",
    5: "take_into(), a design, steps",
    7: "take_into(), a design, fades",
    8: "take_into(), a fade in progress",
    9: "take_into(), a fade just out",
    10: "slots<2>::writable_slot(), a notice waiting",
    11: "slots<2>::post()",
    12: "mailbox::post(), the same bytes",
    13: "mailbox::take(), a value waiting",
}
CALL_MAX = re.compile(r"CATENAE_CALL_MAX (\d+) call=(\d+) calls=(\d+) total=(\d+)")
TOTALS = re.compile(r"^totals: (\d+)", re.M)


def count(key, binary, plugin):
    if key == "host":
        with tempfile.TemporaryDirectory(prefix="count4-") as where:
            subprocess.run(["valgrind", "--tool=callgrind",
                            f"--toggle-collect={icount.HOST_COUNTED}",
                            f"--dump-after={icount.HOST_COUNTED}",
                            f"--callgrind-out-file={where}/out",
                            binary], capture_output=True, check=True, env=icount.HOST_ENV)
            files = sorted(glob.glob(f"{where}/out.*"),
                           key=lambda p: int(p.rsplit(".", 1)[1]))
            calls = [int(TOTALS.search(open(p).read()).group(1)) for p in files]
        return len(calls), sum(calls), max(calls)
    done = subprocess.run(["qemu-system-arm", "-M", icount.MACHINES[key], "-nographic",
                           "-semihosting", "-d", "plugin", "-plugin", plugin, "-kernel", binary],
                          capture_output=True, text=True, timeout=600)
    found = CALL_MAX.search(done.stdout + done.stderr)
    if not found:
        sys.exit(f"{binary}: no count")
    most, _, calls, total = (int(g) for g in found.groups())
    return calls, total, most


def main():
    key, build = sys.argv[1:3]
    plugin = sys.argv[3] if len(sys.argv) > 3 else None
    wanted = [(serial, size, op) for serial in (0, 1) for size in (16, 32, 64)
              for op in [0, *OPS]]
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        got = dict(zip(wanted, pool.map(
            lambda w: count(key, f"{build}/count4_{w[0]}_{w[1]}_{w[2]}", plugin), wanted)))
    print(f"{key}: instructions a call, the mean of 1,000 and the most, the brackets' own "
          "taken off")
    print(f"{'':38s}" + "".join(f"{s:>5d} B, {'64' if not c else '32'}-bit" for c in (0, 1)
                                 for s in (16, 32, 64)))
    for op, name in OPS.items():
        cells = ""
        for serial in (0, 1):
            for size in (16, 32, 64):
                calls0, total0, most0 = got[serial, size, 0]
                calls, total, most = got[serial, size, op]
                if calls != 1000 or calls0 != 1000 or total0 != most0 * calls0:
                    sys.exit("a count is not of 1,000 calls")
                cells += f"{total / calls - most0:9.1f}{most - most0:6d}"
        print(f"{name:38s}{cells}")


if __name__ == "__main__":
    main()
