# Copyright 2026 Timothy Place
"""Run the P0-P7 host probes with GCC and GNU binutils, writing CSV to stdout."""
import csv
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
os.chdir(root)
cxx = os.getenv("CXX", "g++")
writer = csv.writer(sys.stdout, lineterminator="\n")
writer.writerow(
    "compiler,profile,build,lto,text,rodata,data,bss,build_ms,compiler_kib,setup_ns,elapsed_ns,rounds,checksum".split(
        ","
    )
)
flags = [
    "-std=c++17",
    "-Os",
    "-ffunction-sections",
    "-fdata-sections",
    "-Wl,--gc-sections",
    "-fno-exceptions",
    "-fno-rtti",
]
version = subprocess.check_output([cxx, "-dumpfullversion"], text=True).strip()
expected = {}
with tempfile.TemporaryDirectory() as tmp:
    base = Path(tmp)
    subprocess.run([sys.executable, "tools/amalgamate.py", base], check=True)
    single = (
        (base / "grin.cpp").read_text()
        + "\n"
        + "\n".join(
            x
            for x in Path("bench/profiles.cpp").read_text().splitlines()
            if not x.startswith('#include "grin/')
        )
    )
    (base / "single.cpp").write_text(single)
    for profile in range(-1, 8):
        for lto in [0, 1]:
            for mode in ["direct", "hybrid", "single"] + (
                ["sorted"] if profile >= 4 else []
            ):
                exe = base / "run"
                sources = ["bench/profiles.cpp"]
                if mode in ("hybrid", "sorted"):
                    sources.extend(sorted(Path("src").glob("*.cpp")))
                if mode == "single":
                    sources = [base / "single.cpp"]
                cmd = [
                    cxx,
                    *flags,
                    "-Iinclude",
                    f"-DPROFILE={profile}",
                    f"-DSORTED={int(mode=='sorted')}",
                    f"-DDIRECT={int(mode=='direct')}",
                    *sources,
                    "-o",
                    exe,
                ]
                if lto:
                    cmd.append("-flto")
                before = time.monotonic_ns()
                pid = os.posix_spawnp(cxx, list(map(str, cmd)), os.environ)
                _, status, usage = os.wait4(pid, 0)
                if status:
                    raise RuntimeError(cmd)
                duration = (time.monotonic_ns() - before) // 1000000
                sizes = {
                    x.split()[0]: int(x.split()[1])
                    for x in subprocess.check_output(
                        ["size", "-A", exe], text=True
                    ).splitlines()
                    if x.startswith(".")
                }
                symbols = subprocess.check_output(["nm", "-uC", exe], text=True)
                if any(
                    x in symbols
                    for x in [
                        "operator new",
                        "operator delete",
                        "__cxa_throw",
                        "catenae::",
                        "malloc",
                        "pthread_",
                    ]
                ):
                    raise RuntimeError(symbols)
                checksum, setup, elapsed, rounds = (
                    subprocess.check_output([exe], text=True).strip().split(",")
                )
                if expected.setdefault(profile, checksum) != checksum:
                    raise RuntimeError("oracle mismatch")
                writer.writerow(
                    [
                        version,
                        profile,
                        mode,
                        lto,
                        *[
                            sizes.get(k, 0)
                            for k in [".text", ".rodata", ".data", ".bss"]
                        ],
                        duration,
                        usage.ru_maxrss,
                        setup,
                        elapsed,
                        rounds,
                        checksum,
                    ]
                )
                sys.stdout.flush()
