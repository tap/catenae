# Copyright 2026 Timothy Place
"""Counts the skeleton's workloads on the Cortex-M4F, as scripts/icount.py counts a callmax_
scenario: qemu-system-arm with tools/qemu_insn_plugin's plugin, the instructions between
tools/probe/call_marker.h's markers.

  python3 count_m4f.py BUILD_DIR PLUGIN.so [OUT.json]

Writes {scenario: {"mean": instructions a call, "worst": the worst call, "checksum": ...}}.
The mean is over 200 calls from rest; a call is 32 stereo frames of the scenario's lower rate.
"""
import concurrent.futures
import glob
import json
import os
import re
import subprocess
import sys

PREFIX = "catenae_icount_callmax_"
CALL_MAX = re.compile(r"CATENAE_CALL_MAX (\d+) call=(\d+) calls=(\d+) total=(\d+)")
DONE = re.compile(r"CATENAE_ICOUNT_DONE ok=1 checksum=(\S+)")


def count(binary, plugin):
    out = subprocess.run(["qemu-system-arm", "-M", "mps2-an386", "-nographic", "-semihosting", "-d", "plugin",
                          "-plugin", plugin, "-kernel", binary], capture_output=True, text=True, timeout=900)
    text = out.stdout + out.stderr
    c, d = CALL_MAX.search(text), DONE.search(text)
    if not c or not d:
        raise SystemExit(f"{binary}: no count\n{text[-2000:]}")
    worst, _, calls, total = (int(g) for g in c.groups())
    return os.path.basename(binary)[len(PREFIX):], {"mean": total / calls, "worst": worst, "checksum": d.group(1)}


def main():
    build, plugin = sys.argv[1], sys.argv[2]
    binaries = sorted(b for b in glob.glob(os.path.join(build, PREFIX + "*")) if os.access(b, os.X_OK))
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        results = dict(pool.map(lambda b: count(b, plugin), binaries))
    for name, r in sorted(results.items()):
        print(f"{name:45s} {r['mean']:10.1f} a call  (worst {r['worst']})")
    if len(sys.argv) > 3:
        json.dump(results, open(sys.argv[3], "w"), indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
