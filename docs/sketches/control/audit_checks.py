#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's checks for the audit of docs/design/control.md (docs/audits/2026-12-09-control-design.md).

Each section re-runs, with a program of the lead's own, what a reviewer reported; the audit's
record quotes its lines. The C++ programs are audit/*.cpp, each one file against the library as
it stands (and, where it says so, the sketch as it was audited: control_sketch_as_audited.h, control_main_as_audited.cpp
and model_as_audited.py, which are the files at b30334f with their includes renamed). Throwaway
evidence, as model.py is.

    cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j4
    python3 docs/sketches/control/audit_checks.py            # every section
    python3 docs/sketches/control/audit_checks.py lookup     # one of the names in SECTIONS

The section `forms` builds for the Cortex-M4F and counts under qemu-system-arm: it wants
build-control-m4f (the README's command) and CATENAE_INSN_PLUGIN naming tools/qemu_insn_plugin's
plugin, and says so and is skipped without them. `table` needs mpmath, as model.py's `double` does.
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


def states():
    print("states: a g chosen every frame against the hardest steady g of its range (6.5)")
    import math
    import numpy as np
    sys.path.insert(0, HERE)
    import model_as_audited as M

    def search(lo, hi, q, rungs=9, grid=8192):
        """Value iteration on the adjoint over the direction of the functional; the policy's sequence
        is then run forward through the model's own frame(), and that is what is printed."""
        k = 1.0 / q
        ladder = np.geomspace(float(M.g_exact(lo)), float(M.g_exact(hi)), rungs)
        A, B = [], []
        for g in ladder:
            a1, a2 = M.derived(float(g), k)
            A.append(np.array([[2 * a1 - 1, -2 * a2], [2 * g * a1, 1 - 2 * g * a2]]))
            B.append(np.array([2 * a2, 2 * g * a2]))
        theta = (np.arange(grid) + 0.5) * math.pi / grid
        W = np.stack([np.cos(theta), np.sin(theta)], axis=1)
        gain, nxt, scale = [], [], []
        for a, b in zip(A, B):
            gain.append(np.abs(W @ b))
            w2 = W @ a
            scale.append(np.hypot(w2[:, 0], w2[:, 1]))
            ang = np.mod(np.arctan2(w2[:, 1], w2[:, 0]), math.pi)
            nxt.append(np.minimum((ang / math.pi * grid).astype(int), grid - 1))
        V = np.zeros(grid)
        for _ in range(200000):
            new = np.max([gn + sc * V[nx] for gn, sc, nx in zip(gain, scale, nxt)], axis=0)
            done = np.max(np.abs(new - V)) < 1e-10 * np.max(new)
            V = new
            if done:
                break
        policy = np.argmax([gn + sc * V[nx] for gn, sc, nx in zip(gain, scale, nxt)], axis=0)
        best = (0.0, 0)
        for j in (0, 1):
            w = np.array([1.0, 0.0]) if j == 0 else np.array([0.0, 1.0])
            seq = []
            for _ in range(60000):
                if math.hypot(w[0], w[1]) < 1e-13:
                    break
                i = min(int(math.fmod(math.atan2(w[1], w[0]) + 2 * math.pi, math.pi) / math.pi * grid), grid - 1)
                c = int(policy[i])
                seq.append((c, 1.0 if float(w @ B[c]) >= 0 else -1.0))
                w = w @ A[c]
            ic1 = ic2 = 0.0
            for c, s in reversed(seq):
                ic1, ic2 = M.frame(float(ladder[c]), k, ic1, ic2, s)
            reached = abs(ic1) if j == 0 else abs(ic2)
            if reached > best[0]:
                best = (reached, len({c for c, _ in seq}))
        steady = max(M.steady_sum(float(g), k) for g in np.geomspace(ladder[0], ladder[-1], 601))
        return steady, best[0], best[1]

    s, r, _ = search(0.3, 0.3, 2.0, rungs=1)
    print("  the search's own control, a ladder of one g: steady %.6f, reached %.6f" % (s, r))
    for lo, hi, q in ((0.02, 0.08, 20.0), (0.02, 0.08, 100.0), (0.2, 0.8, 20.0), (0.01, 0.5, 20.0), (0.1, 0.3, 2.0),
                      (0.25, 0.45, 3.0), (0.25, 0.45, 10.0), (0.42, 0.49, 97.0), (0.42, 0.49, 100.0),
                      (0.46, 0.498, 100.0), (0.44, 0.49, 20.0)):
        s, r, n = search(lo, hi, q)
        print("  %g to %g of Nyquist, Q %g: steady, worst g %.4f; a g chosen each frame reaches %.4f (%+.1f %%), "
              "%d values of g used" % (lo, hi, q, s, r, 100 * (r / s - 1), n))


def forms():
    print("forms: the port against the extra channel on the M4F, each with the ramp's bookkeeping or neither (7.2)")
    import re
    import shutil
    plugin = os.environ.get("CATENAE_INSN_PLUGIN")
    tree = os.environ.get("CATENAE_CONTROL_BUILD_M4F", os.path.join(ROOT, "build-control-m4f"))
    if not plugin or not shutil.which("arm-none-eabi-g++") or not os.path.isdir(tree):
        print("  skipped: needs arm-none-eabi-g++, qemu-system-arm, CATENAE_INSN_PLUGIN and build-control-m4f")
        return
    header = open(os.path.join(HERE, "control_sketch_as_audited.h")).read()
    ramp = header[header.index("            std::array<row_type, Sections> now{};\n            if (st.remaining > 0) {"):
                  header.index("            for (std::size_t s = 0; s < Sections; ++s) {\n                now[s][0]     = g;")]
    plain = "            std::array<row_type, Sections> now = st.goal;\n"
    assert header.count(ramp) == 1 and header.count(plain) == 1
    variants = {"as recorded": header,
                "neither carries the ramp": header.replace(ramp, plain),
                "both carry the ramp": header.replace(plain, ramp)}
    flags = ["-mcpu=cortex-m4", "-mthumb", "-mfpu=fpv4-sp-d16", "-mfloat-abi=hard", "-ffunction-sections",
             "-fdata-sections", "-O3", "-DNDEBUG"]
    for label, text in variants.items():
        where = tempfile.mkdtemp(prefix="forms-", dir=TMP)
        open(os.path.join(where, "control_sketch.h"), "w").write(text)
        main = open(os.path.join(HERE, "control_main_as_audited.cpp")).read()
        open(os.path.join(where, "control_main.cpp"), "w").write(main.replace("control_sketch_as_audited.h", "control_sketch.h"))
        shutil.copy(os.path.join(HERE, "control_tables.h"), where)
        counts = []
        for kind in (4, 7):
            obj, elf = os.path.join(where, "k%d.o" % kind), os.path.join(where, "k%d" % kind)
            subprocess.run(["arm-none-eabi-g++"] + flags + ["-DSK_CH=2", "-DSK_FIXED=0", "-DSK_KIND=%d" % kind, "-DSK_T=float",
                            "-I" + where, "-I" + os.path.join(ROOT, "tools", "probe"),
                            "-I" + os.path.join(tree, "catenae", "generated", "include"), "-I" + os.path.join(ROOT, "include"),
                            "-c", os.path.join(where, "control_main.cpp"), "-o", obj], check=True)
            subprocess.run(["arm-none-eabi-g++"] + flags + ["--specs=rdimon.specs", "-nostartfiles", "-Wl,--gc-sections",
                            "-T" + os.path.join(ROOT, "platform", "mps2_an386.ld"), "-x", "c",
                            os.path.join(ROOT, "platform", "cortexm_startup.c"), "-x", "none", obj,
                            os.path.join(tree, "catenae", "CMakeFiles", "catenae_trap_handler.dir", "src", "handler", "trap.cpp.obj"),
                            "-o", elf, os.path.join(tree, "catenae", "libcatenae.a")], check=True)
            out = subprocess.run(["qemu-system-arm", "-M", "mps2-an386", "-nographic", "-semihosting", "-d", "plugin",
                                  "-plugin", plugin, "-kernel", elf], capture_output=True, text=True, timeout=600)
            m = re.search(r"CATENAE_CALL_MAX (\d+) call=(\d+) calls=(\d+) total=(\d+)", out.stdout + out.stderr)
            counts.append(int(m.group(4)) / int(m.group(3)))
        print("  %-26s the port %8.1f a call, the extra channel %8.1f: %+.1f %%" %
              (label + ":", counts[0], counts[1], 100 * (counts[1] / counts[0] - 1)))


def count_range():
    print("range: 6.5's count over a range against the library's own make() inside it")
    import math
    sys.path.insert(0, HERE)
    import model_as_audited as M
    k = 1.0 / 93.0
    sums = {f: M.steady_sum(math.tan(math.pi * f), k) for f in (0.2, 0.25, 0.26)}
    print("  the model's state sums, Q 93: " + ", ".join("%.3f at %.2f" % (v, f) for f, v in sums.items()))
    counted = max(sums[0.2], sums[0.26])
    print("  a range of 0.2 to 0.26 is under an octave, so the count is of its two ends: %.3f, raised by 1/32 %.3f, "
          "against 180" % (counted, counted * 33 / 32))
    for q in (4.0, 10.0, 25.0, 100.0):
        peak = M.steady_sum(1.0, 1.0 / q)
        near = max(M.steady_sum(math.tan(math.pi * 0.25 * 2.0 ** (s / 16.0)), 1.0 / q) for s in (-1.0, 1.0))
        print("  Q %g: the sum at a quarter of the rate %.2f; a 16th of an octave either side at most %.2f (%.1f %% below)" %
              (q, peak, near, 100 * (1 - near / peak)))
    run_cpp("range")


def latency():
    print("latency: a deviation widened to a range's two ends against the designs between them (6.7)")
    run_cpp("latency")


def shelf_ramp():
    print("shelf_ramp: a shelf's gain from -12 to +12 dB over 4,800 frames under a held control (6.6)")
    import math

    def row(kind, corner, db, q=0.7071):
        a = 10.0 ** (db / 40.0)
        g, k = math.tan(math.pi * corner), 1.0 / q
        if kind == "low":
            return [g / math.sqrt(a), k, 1.0, k * (a - 1.0), a * a - 1.0], 1.0 / math.sqrt(a)
        return [g * math.sqrt(a), k, a * a, k * (1.0 - a) * a, 1.0 - a * a], math.sqrt(a)

    def run(kind, corner, tone, factor_ramps, frames=4800, before=20000, after=20000):
        (r0, f0), (r1, f1) = row(kind, corner, -12.0), row(kind, corner, 12.0)
        g_corner = math.tan(math.pi * corner)
        ic1 = ic2 = 0.0
        y = []
        for n in range(before + frames + after):
            t = min(max((n - before + 1) / frames, 0.0), 1.0)
            k, m0, m1, m2 = (r0[j] + (r1[j] - r0[j]) * t for j in (1, 2, 3, 4))
            factor = f0 + (f1 - f0) * t if factor_ramps else (f0 if n < before else f1)
            g = g_corner * factor
            a1 = 1.0 / (1.0 + g * (g + k))
            a2 = g * a1
            v0 = 0.25 * math.sin(2.0 * math.pi * tone * n)
            v1 = a1 * ic1 + a2 * (v0 - ic2)
            v2 = ic2 + g * v1
            ic1, ic2 = 2.0 * v1 - ic1, 2.0 * v2 - ic2
            y.append(m0 * v0 + m1 * v1 + m2 * v2)
        d2 = [abs(y[n + 1] - 2.0 * y[n] + y[n - 1]) for n in range(1, len(y) - 1)]
        steady = max(max(d2[before - 4000:before - 2]), max(d2[-4000:]))
        return max(d2[before - 2:before + frames + 2000]) / steady

    for kind in ("low", "high"):
        for corner, tone in ((0.01, 0.002), (0.01, 0.01), (0.2, 0.05), (0.2, 0.2)):
            print("  %-4s shelf at %.2f of the rate, a sine at %.3f: the output's largest second difference over the steady "
                  "signal's, the factor stepped %.1f, ramped %.1f" %
                  (kind, corner, tone, run(kind, corner, tone, False), run(kind, corner, tone, True)))


SECTIONS = {"lookup": lookup, "holders": holders, "entry": entry, "facts": facts, "held": held, "shelf": shelf,
            "table": table, "margin": margin, "states": states, "forms": forms, "range": count_range,
            "latency": latency, "shelf_ramp": shelf_ramp}

if __name__ == "__main__":
    for name in (sys.argv[1:] or list(SECTIONS)):
        SECTIONS[name]()
