#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Counts the taps sketch's workloads as scripts/icount.py counts a callmax_ scenario: under
QEMU with tools/qemu_insn_plugin's plugin, the instructions between tools/probe/call_marker.h's
markers.

  python3 count.py KEY BUILD_DIR PLUGIN.so [OUT.json [JOBS]]

KEY is m4-softfp, m4f, m33, m55 (qemu-system-arm) or hexagon (a qemu-hexagon built with plugins,
on PATH). Prints each scenario's mean instructions a call (a call is 64 frames), its worst call
and the bytes of its image's .text, and writes {scenario: {"mean", "worst", "checksum", "text"}}.
On Hexagon the count is of packets. JOBS emulators run at once, 4 unless it is given.
"""
import concurrent.futures
import glob
import json
import os
import secrets
import re
import shutil
import struct
import subprocess
import sys

PREFIX = "catenae_icount_callmax_"
CALL_MAX = re.compile(r"CATENAE_CALL_MAX (\d+) call=(\d+) calls=(\d+) total=(\d+)")
DONE = re.compile(r"CATENAE_ICOUNT_DONE ok=1 checksum=(\S+)")
MACHINES = {"m4-softfp": "mps2-an386", "m4f": "mps2-an386", "m33": "mps2-an505", "m55": "mps3-an547"}


def text_bytes(binary):
    """The size of a 32-bit little-endian ELF's .text section."""
    data = open(binary, "rb").read()
    if data[:6] != b"\x7fELF\x01\x01":
        raise SystemExit(f"{binary}: not a 32-bit little-endian ELF")
    shoff, = struct.unpack_from("<I", data, 0x20)
    shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 0x2E)
    sections = [struct.unpack_from("<IIIIIIIIII", data, shoff + i * shentsize) for i in range(shnum)]
    names = sections[shstrndx][4]
    for name, _, _, _, _, size, *_ in sections:
        if data[names + name:data.index(b"\0", names + name)] == b".text":
            return size
    raise SystemExit(f"{binary}: no .text")


RUN_TAG = f"{secrets.randbits(32):08x}"


def count(key, binary, plugin):
    name = os.path.basename(binary)[len(PREFIX):]
    if key == "hexagon":
        # A directory of its own for each run, its path always the same length so the guest's
        # argv takes the same stack (the audit's note 41: concurrent runs shared one).
        run_dir = f"/tmp/catenae-icount-taps-{RUN_TAG}"
        os.makedirs(run_dir, exist_ok=True)
        fixed = os.path.join(run_dir, name)
        shutil.copyfile(binary, fixed)
        os.chmod(fixed, 0o755)
        command, env = ["qemu-hexagon", "-0", "w", "-d", "plugin", "-plugin", plugin, fixed], {"PATH": os.environ["PATH"]}
    else:
        command = ["qemu-system-arm", "-M", MACHINES[key], "-nographic", "-semihosting", "-d", "plugin", "-plugin", plugin,
                   "-kernel", binary]
        env = None
    out = subprocess.run(command, capture_output=True, text=True, timeout=1800, env=env)
    text = out.stdout + out.stderr
    c, d = CALL_MAX.search(text), DONE.search(text)
    if not c or not d:
        raise SystemExit(f"{binary}: no count\n{text[-2000:]}")
    worst, _, calls, total = (int(g) for g in c.groups())
    return name, {"mean": total / calls, "worst": worst, "checksum": d.group(1), "text": text_bytes(binary)}


def main():
    key, build, plugin = sys.argv[1], sys.argv[2], sys.argv[3]
    binaries = sorted(b for b in glob.glob(os.path.join(build, PREFIX + "*")) if os.access(b, os.X_OK))
    jobs = int(sys.argv[5]) if len(sys.argv) > 5 else 4
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as pool:
        results = dict(pool.map(lambda b: count(key, b, plugin), binaries))
    for name, r in sorted(results.items()):
        print(f"{name:28s} {r['mean']:10.1f} a call  (worst {r['worst']:6d})  .text {r['text']:6d}  {r['checksum']}")
    if len(sys.argv) > 4:
        json.dump(results, open(sys.argv[4], "w"), indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
