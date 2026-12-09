#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's checks for the audit of docs/design/control.md (docs/audits/2026-12-09-control-design.md).

Each section re-runs, with a program of the lead's own, what a reviewer reported; the audit's
record quotes its lines. The C++ programs are audit/*.cpp, each one file against the library as
it stands (and, where it says so, the sketch's header as it was audited). Throwaway evidence, as
model.py is.

    cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j4
    python3 docs/sketches/control/audit_checks.py            # every section
    python3 docs/sketches/control/audit_checks.py lookup     # one of the names in SECTIONS
"""

import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
BUILD = os.environ.get("CATENAE_CONTROL_BUILD", os.path.join(ROOT, "build-control"))
TMP = tempfile.mkdtemp(prefix="control-audit-")


def compile_cpp(name, defines=()):
    """Builds audit/<name>.cpp; returns (the binary's path or None, the compiler's catenae messages)."""
    out = os.path.join(TMP, name + "".join(defines).replace("=", ""))
    cmd = ["g++", "-std=c++17", "-O2", "-ffp-contract=off", "-fno-exceptions", "-fno-rtti",
           "-I" + os.path.join(ROOT, "include"), "-I" + os.path.join(BUILD, "catenae", "generated", "include"),
           "-I" + HERE] + ["-D" + d for d in defines] + [
           os.path.join(HERE, "audit", name + ".cpp"),
           os.path.join(BUILD, "catenae", "CMakeFiles", "catenae_trap_handler.dir", "src", "handler", "trap.cpp.o"),
           os.path.join(BUILD, "catenae", "libcatenae.a"), "-o", out]
    done = subprocess.run(cmd, capture_output=True, text=True)
    said = [line.split("error: ", 1)[1] for line in done.stderr.splitlines() if "error: " in line and "catenae:" in line]
    return (out if done.returncode == 0 else None), said


def run_cpp(name, defines=()):
    binary, said = compile_cpp(name, defines)
    if binary is None:
        print("  does not compile:", said[0] if said else "(no message of catenae's)")
        return
    print(subprocess.run([binary], capture_output=True, text=True).stdout, end="")


def lookup():
    print("lookup: a stage named `cutoff`, asked for from the outer chain (3.4, 3.9, 4.1)")
    for which, what in enumerate(("gain | (named | gain), which the pipe flattens",
                                  "gain | with_block<16>(named | gain)",
                                  "gain | steady{named | gain}",
                                  "gain | name<section>(named | gain)")):
        binary, said = compile_cpp("lookup", ("WHICH=%d" % which,))
        print("  %-48s %s" % (what, "found" if binary else "refused: " + (said[0] if said else "?")))


def holders():
    print("holders: a stage with both of 3.2's forms of run, inside what holds a stage today")
    run_cpp("holders")


def entry():
    print("entry: what 3.5's rule reads, and what a stage after up2 | down2 is handed")
    run_cpp("entry")


def facts():
    print("facts: exact latencies (3.7) and a design's bytes (S28)")
    run_cpp("facts")


def held():
    print("held: the designed filter against a control held at its corner, g by the fit (6.8, 3.10)")
    run_cpp("held")


def shelf():
    print("shelf: what the designer accepts of a shelf, and what the fit times its factor reaches (6.1, 6.2, 6.4)")
    run_cpp("shelf")


def table():
    print("table: the tangent table's system solved at a generator host's precisions (6.3)")
    import mpmath as mp
    import numpy as np

    def quotient(u):
        if u == 0:
            return mp.pi / 2
        s = mp.sqrt(u)
        return mp.tan(mp.pi * s / 2) * (1 - u) / s

    def solve(degree, prec):
        mp.mp.prec = prec
        n = degree + 1
        pts = [mp.mpf(1) / 2 + mp.cos(mp.pi * (k + mp.mpf(1) / 2) / n) / 2 for k in range(n)]
        a = [[p**j for j in range(n)] + [quotient(p)] for p in pts]
        for i in range(n):
            piv = max(range(i, n), key=lambda r: abs(a[r][i]))
            a[i], a[piv] = a[piv], a[i]
            for r in range(i + 1, n):
                f = a[r][i] / a[i][i]
                for c in range(i, n + 1):
                    a[r][c] -= f * a[i][c]
        x = [mp.mpf(0)] * n
        for i in reversed(range(n)):
            x[i] = (a[i][n] - sum(a[i][j] * x[j] for j in range(i + 1, n))) / a[i][i]
        return [float(v) for v in x]

    for degree, what, cast in ((11, "degree 11, as doubles", float), (5, "degree 5, as floats", np.float32)):
        ref = solve(degree, 400)
        for prec, name in ((53, "53 bits, a long double that is a double"), (64, "64 bits, the x87's"),
                           (113, "113 bits, aarch64 Linux's")):
            got = solve(degree, prec)
            same = sum(cast(g) == cast(r) for g, r in zip(got, ref))
            print("  %s, the solve in %s: %d of %d coefficients are the 400-bit solve's" % (what, name, same, degree + 1))


def margin():
    print("margin: 6.5's 1/32 against the accepted set's edge (svf.md 10.5)")
    edge, limit = 176.2, 180.0
    print("  %.1f full scales raised by 1 + 2^-10: %.2f; by 1 + 1/32: %.2f; the limit is %.0f" %
          (edge, edge * (1 + 2.0**-10), edge * (1 + 1.0 / 32), limit))


SECTIONS = {"lookup": lookup, "holders": holders, "entry": entry, "facts": facts, "held": held, "shelf": shelf,
            "table": table, "margin": margin}

if __name__ == "__main__":
    for name in (sys.argv[1:] or list(SECTIONS)):
        SECTIONS[name]()
