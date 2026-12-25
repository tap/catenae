#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Counts the partitioned convolution sketch's workloads a callback at a time, as scripts/icount.py
counts a callmax_ scenario: the instructions between tools/probe/call_marker.h's markers.

  python3 count.py KEY BUILD_DIR [--plugin PLUGIN.so] [--out OUT.json] [--jobs 2] [--only REGEX]

KEY is m4f, m33 or m55: qemu-system-arm with tools/qemu_insn_plugin's plugin, whose
CATENAE_CALL_MAX line gives the worst bracket, which it was and the brackets' sum. Or host: valgrind's
callgrind, collecting inside catenae_host_counted() alone as scripts/icount.py does and under the
environment it pins, and dumping after each call of that function (--dump-after), so that each
dump's total is one callback's count; their sum is checked against what callgrind collected.
catenae_host_counted() holds the two markers and the callback's work between them, so the two
counts are of the same code; the host's includes the function's own entry and exit.

Prints each scenario's mean instructions a callback, its worst callback and which it was, and
writes {scenario: {"calls", "total", "mean", "worst", "worst_call", "checksum", "big", and on a
QEMU key "text", on the host "hop"}}: "big" the bytes of the image's .pfir_big section (0 when the
tree's linker script holds the workload), "text" the bytes of .text, "hop" the counts of the
first 32 callbacks counted. JOBS emulators run at once, 2 unless it is given.
"""
import argparse
import concurrent.futures
import glob
import json
import os
import pathlib
import re
import shutil
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[3] / "scripts"))
import icount  # noqa: E402  the ratchet's machines, its host environment and the function it collects in

PREFIX = "catenae_icount_callmax_"
CALL_MAX = re.compile(r"CATENAE_CALL_MAX (\d+) call=(\d+) calls=(\d+) total=(\d+)")
DONE = re.compile(r"CATENAE_ICOUNT_DONE ok=1 checksum=(\S+)")
COLLECTED = re.compile(r"Collected : (\d+)")
TOTALS = re.compile(r"^totals: (\d+)", re.M)


def sections(binary):
    """{name: size} of an ELF's sections, 32-bit or 64-bit, little-endian."""
    data = open(binary, "rb").read()
    if data[:4] != b"\x7fELF" or data[5] != 1:
        raise SystemExit(f"{binary}: not a little-endian ELF")
    if data[4] == 1:
        shoff, = struct.unpack_from("<I", data, 0x20)
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x2E)
        rows = [struct.unpack_from("<IIIIII", data, shoff + i * shentsize) for i in range(shnum)]
        rows = [(r[0], r[4], r[5]) for r in rows]  # name, offset, size
    else:
        shoff, = struct.unpack_from("<Q", data, 0x28)
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x3A)
        rows = [struct.unpack_from("<IIQQQQ", data, shoff + i * shentsize) for i in range(shnum)]
        rows = [(r[0], r[4], r[5]) for r in rows]
    names = rows[shstrndx][1]
    return {data[names + n:data.index(b"\0", names + n)].decode(): size for n, _, size in rows}


def count(key, binary, plugin):
    name = os.path.basename(binary)[len(PREFIX):]
    held = sections(binary)
    result = {"big": held.get(".pfir_big", 0)}
    if key == "host":
        valgrind = shutil.which("valgrind") or sys.exit("valgrind not found on PATH")
        with tempfile.TemporaryDirectory(prefix="pfir-count-") as where:
            out = subprocess.run([valgrind, "--tool=callgrind", f"--toggle-collect={icount.HOST_COUNTED}",
                                  f"--dump-after={icount.HOST_COUNTED}", f"--callgrind-out-file={where}/out", binary],
                                 capture_output=True, text=True, timeout=3600, env=icount.HOST_ENV)
            text = out.stdout + out.stderr
            dumps = sorted((int(p.rsplit(".", 1)[1]), p) for p in glob.glob(f"{where}/out.*"))
            calls = [int(TOTALS.search(open(p).read()).group(1)) for _, p in dumps]
        d, collected = DONE.search(text), COLLECTED.search(text)
        if not d or not collected or not calls:
            raise SystemExit(f"{binary}: no count\n{text[-2000:]}")
        if sum(calls) != int(collected.group(1)):
            raise SystemExit(f"{binary}: the dumps' totals sum to {sum(calls)}, callgrind collected {collected.group(1)}")
        worst = max(calls)
        result.update(calls=len(calls), total=sum(calls), worst=worst, worst_call=calls.index(worst) + 1, hop=calls[:32])
    else:
        out = subprocess.run(["qemu-system-arm", "-M", icount.MACHINES[key], "-nographic", "-semihosting", "-d", "plugin",
                              "-plugin", plugin, "-kernel", binary], capture_output=True, text=True, timeout=3600)
        text = out.stdout + out.stderr
        c, d = CALL_MAX.search(text), DONE.search(text)
        if not c or not d:
            raise SystemExit(f"{binary}: no count\n{text[-2000:]}")
        worst, at, calls, total = (int(g) for g in c.groups())
        result.update(calls=calls, total=total, worst=worst, worst_call=at, text=held[".text"])
    result.update(mean=result["total"] / result["calls"], checksum=d.group(1))
    return name, result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("key", choices=["host", "m4f", "m33", "m55"])
    parser.add_argument("build")
    parser.add_argument("--plugin")
    parser.add_argument("--out")
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--only", default="")
    args = parser.parse_args()
    if args.key != "host" and not args.plugin:
        sys.exit("a QEMU key needs --plugin")
    binaries = sorted(b for b in glob.glob(os.path.join(args.build, PREFIX + "*"))
                      if os.access(b, os.X_OK) and re.search(args.only, os.path.basename(b)[len(PREFIX):]))
    results = {}
    if args.out and os.path.exists(args.out) and args.only:
        results = json.load(open(args.out))  # a part counted again: the rest kept
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        results.update(pool.map(lambda b: count(args.key, b, args.plugin), binaries))
    for name, r in sorted(results.items()):
        print(f"{name:32s} {r['mean']:13.1f} a callback  (worst {r['worst']:9d}, callback {r['worst_call']:3d} of "
              f"{r['calls']:3d})  {r['checksum']}" + (f"  .pfir_big {r['big']}" if r["big"] else ""))
    if args.out:
        json.dump(results, open(args.out, "w"), indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
