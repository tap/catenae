#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's checks for the second audit of docs/design/control.md
(docs/audits/2026-12-09-control-design-second.md), over the design and the sketch at 2f10df8.

Each section re-runs what a reviewer reported, and the audit's record quotes its lines. The C++
programs are audit2/*.cpp, each one file against the library as it stands. Four files there are
the contract reviewer's and not the lead's, kept as they were run and said to be so where the
record uses them: prototype.patch (3.1 to 3.8 and 8.3 written into a copy of the library's
headers), prototype_stages.h, nocost.cpp and group_rule.cpp. Throwaway evidence, as model.py is.

    cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j4
    python3 docs/sketches/control/audit2_checks.py            # every section, about three minutes
    python3 docs/sketches/control/audit2_checks.py shelf      # one of the names in SECTIONS

`nan` and `nocost` use clang++-18 where it is installed, and `nocost` arm-none-eabi-g++ too; each
says what it skipped. `nocost` and `group` want `patch`.
"""

import collections
import math
import os
import re
import shutil
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
BUILD = os.environ.get("CATENAE_CONTROL_BUILD", os.path.join(ROOT, "build-control"))
TMP = tempfile.mkdtemp(prefix="control-audit2-")
GENERATED = os.path.join(BUILD, "catenae", "generated", "include")
STD = ["-std=c++17", "-ffp-contract=off", "-fno-exceptions", "-fno-rtti"]
LINK = [os.path.join(BUILD, "catenae", "CMakeFiles", "catenae_trap_handler.dir", "src", "handler", "trap.cpp.o"),
        os.path.join(BUILD, "catenae", "libcatenae.a")]

sys.path.insert(0, HERE)
import model  # noqa: E402  (the sketch's model: count_points, steady_sum, hardest_control)


def run_cpp(name, more=()):
    out = os.path.join(TMP, name)
    cmd = (["g++"] + STD + ["-O2", "-I" + os.path.join(ROOT, "include"), "-I" + GENERATED, "-I" + HERE]
           + list(more) + [os.path.join(HERE, "audit2", name + ".cpp")] + LINK + ["-o", out])
    done = subprocess.run(cmd, capture_output=True, text=True)
    if done.returncode != 0:
        print("  does not compile:", (done.stderr.splitlines() or ["?"])[0])
        return
    print(subprocess.run([out], capture_output=True, text=True).stdout, end="")


def reports():
    run_cpp("reports")


def sums(g, k):
    """Each g's larger state sum, for an input within 1: the sum of the magnitudes of each state's
    response to an impulse, every g at once. Written again here, not model.steady_sum()."""
    g = np.asarray(g, dtype=float)
    a1 = 1.0 / (1.0 + g * (g + k))
    a2 = g * a1
    ic1, ic2 = 2.0 * a2, 2.0 * g * a2
    t1, t2 = np.abs(ic1), np.abs(ic2)
    n = 0
    while True:
        v1 = a1 * ic1 - a2 * ic2
        v2 = ic2 + g * v1
        ic1, ic2 = 2.0 * v1 - ic1, 2.0 * v2 - ic2
        t1 += np.abs(ic1)
        t2 += np.abs(ic2)
        n += 1
        if n % 256 == 0 and float(np.max(np.abs(ic1) + np.abs(ic2))) < 1e-12:
            return np.maximum(t1, t2)


def shelf_g(times, f):
    return times * np.tan(math.pi * np.asarray(f, dtype=float))


def displaced_points(lo, hi, times):
    """A candidate for what the count is missing: the corners at which a shelf's row has its g at a
    fraction of the rate, times * tan(pi f) = tan(pi p / q), each with a 64th of an octave either side."""
    points = set()
    for frac in model.rate_fractions(model.FRACTIONS):
        f = math.atan(math.tan(math.pi * frac) / times) / math.pi
        points.update(v for v in (f / model.SIDE, f, f * model.SIDE) if lo < v < hi)
    return sorted(points)


def shelf():
    run_cpp("shelf")
    print("  the sums, in double (this script's own sum; model.steady_sum gives %.3f where it gives %.3f):"
          % (model.steady_sum(1.0, 1.0 / 91.0), float(sums([1.0], 1.0 / 91.0)[0])))
    for name, db, high, q, lo, hi in (("high shelf", 24.0, True, 91.0, 0.10, 0.16), ("low shelf", 12.0, False, 91.0, 0.26, 0.32),
                                      ("high shelf", 24.0, True, 91.0, 0.10, 0.149), ("high shelf", 24.0, True, 95.0, 0.10, 0.149)):
        root = 10.0 ** (db / 80.0)
        times = root if high else 1.0 / root
        points = model.count_points(lo, hi)
        counted = float(np.max(sums(shelf_g(times, points), 1.0 / q)))
        corners = lo * (hi / lo) ** (np.arange(6001) / 6000.0)
        dense = sums(shelf_g(times, corners), 1.0 / q)
        over = corners[dense > 180.0]
        also = float(np.max(sums(shelf_g(times, points + displaced_points(lo, hi, times)), 1.0 / q)))
        print("    %s %+g dB, Q %g, %g to %g: the count's largest over its %d points %.2f, raised by 1/32 %.2f, so %s; the "
              "largest of 6,001 corners %.2f at %.6f (+%.2f %% on the count's); %d corners above 180%s; with the displaced "
              "fractions counted too, %.2f, raised %.2f"
              % (name, db, q, lo, hi, len(points), counted, counted * 33 / 32,
                 "accepted" if counted * 33 / 32 <= 180.0 else "refused", float(dense.max()), float(corners[dense.argmax()]),
                 100.0 * (float(dense.max()) / counted - 1.0), len(over),
                 ", %.6f to %.6f" % (over[0], over[-1]) if len(over) else "", also, also * 33 / 32))

    print("  what the count misses on a shelf, Q 50, over 5,000 ranges of a 16th of an octave to four and a half, their ends on a "
          "grid of 1,920 corners to the octave from 0.02 of the rate:")
    rng = np.random.default_rng(20261209)
    per = model.DENSE_PER_OCTAVE
    for db in (6.0, 12.0, 24.0):
        for high in (True, False):
            for sign in (1.0, -1.0):
                root = 10.0 ** (sign * db / 80.0)
                times = root if high else 1.0 / root
                top = min(0.49, math.atan(1.0 / math.tan(math.pi * 0.01) / times) / math.pi)   # g stays below fixed point's bound
                count = int(math.floor(math.log2(top / 0.02) * per))
                grid = top * 2.0 ** (-np.arange(count, -1, -1) / per)
                dense = sums(shelf_g(times, grid), 1.0 / 50.0)
                fractions = np.array([v for f in model.rate_fractions(model.FRACTIONS) for v in (f / model.SIDE, f, f * model.SIDE)])
                at_fractions = sums(shelf_g(times, fractions), 1.0 / 50.0)
                moved = np.array(displaced_points(0.0, 1.0, times))
                at_moved = sums(shelf_g(times, moved), 1.0 / 50.0)
                worst, where, fixed = 0.0, None, 0.0
                for _ in range(5000):
                    width = int(rng.integers(per // 16, int(4.5 * per)))
                    if width > count:
                        continue
                    a = int(rng.integers(0, count - width + 1))
                    b = a + width
                    lo, hi = grid[a], grid[b]
                    largest = max(float(dense[a]), float(dense[b]), max((float(dense[b - j * per // 2]) for j in
                                                                         range(1, 2 * width // per + 1)), default=0.0))
                    inside = (fractions > lo) & (fractions < hi)
                    if inside.any():
                        largest = max(largest, float(at_fractions[inside].max()))
                    found = float(dense[a:b + 1].max())
                    if found / largest - 1.0 > worst:
                        worst, where = found / largest - 1.0, (lo, hi, grid[a + int(dense[a:b + 1].argmax())])
                    inside = (moved > lo) & (moved < hi)
                    with_moved = max(largest, float(at_moved[inside].max())) if inside.any() else largest
                    fixed = max(fixed, found / with_moved - 1.0)
                print("    %-10s %+5.1f dB: at most %5.2f %% above the count's largest%s; with the displaced fractions counted too, "
                      "%.2f %%" % ("high shelf" if high else "low shelf", sign * db, 100.0 * worst,
                                   " (%.5f to %.5f, at %.5f)" % where if where else "", 100.0 * fixed))


def moving():
    print("== moving: the model's own search for the hardest control (model.hardest_control, nine values of g), on ranges 6.6's "
          "table does not have; one section, Q 100, of Nyquist")
    for lo, hi in ((0.46, 0.498), (0.0002, 0.498), (0.05, 0.498), (0.40, 0.56), (0.0002, 0.58), (0.30, 0.33), (0.0002, 0.664)):
        steady = model.steady_worst(lo, hi, 100.0)
        hard = model.hardest_control(lo, hi, 100.0)
        print("  %-6g to %-5g: steady, at its worst g, %.2f; the hardest control found %.2f (%+.2f %%)"
              % (lo, hi, steady, hard, 100.0 * (hard / steady - 1.0)), flush=True)


def prototype():
    """A copy of the library's headers with the contract reviewer's prototype.patch applied; None without `patch`."""
    target = os.path.join(TMP, "prototype")
    if os.path.isdir(target):
        return target
    if shutil.which("patch") is None:
        return None
    os.makedirs(os.path.join(target, "b"))
    shutil.copytree(os.path.join(ROOT, "include", "catenae"), os.path.join(target, "b", "catenae"))
    done = subprocess.run(["patch", "-s", "-p0", "-d", target, "-i", os.path.join(HERE, "audit2", "prototype.patch")],
                          capture_output=True, text=True)
    if done.returncode != 0:
        print("  the prototype's patch does not apply to these headers:", done.stdout.strip().splitlines()[:2])
        return None
    return target


def group():
    print("== group: 3.2's second refusal, 'is not frame-synchronous (input_group 1)', against 3.10's rows")
    run_cpp("group", ["-I" + os.path.join(ROOT, "tests", "fixtures")])
    proto = prototype()
    if proto is None:
        print("  the reviewer's prototype: skipped (no patch)")
        return
    for asked, reading in ((1, "the refusal asked of every type with a list, as 3.2 words it"),
                           (0, "asked of a stage that runs, not of a holder")):
        for which, what in ((1, "steady<chain<controlled stage, block_stage<2, 16>>>"),
                            (2, "gain | name<tail>(controlled stage | a decimator)")):
            done = subprocess.run(["g++"] + STD + ["-fsyntax-only", "-I" + os.path.join(proto, "b"), "-I" + GENERATED,
                                                   "-I" + os.path.join(HERE, "audit2"), "-I" + os.path.join(ROOT, "tests", "fixtures"),
                                                   "-DPROTO_GROUP_RULE_FOR_HOLDERS=%d" % asked, "-DWHICH=%d" % which,
                                                   os.path.join(HERE, "audit2", "group_rule.cpp")], capture_output=True, text=True)
            said = [line.split("error: ", 1)[1] for line in done.stderr.splitlines() if "error: " in line]
            print("  the reviewer's prototype, %s: %s: %s" % (reading, what, "compiles" if done.returncode == 0 else
                                                              "refused: " + (said[0] if said else "?")))


def nan():
    print("== nan: 6.4's clamp, c = !(c >= low) ? low : (c > high ? high : c), given a quiet NaN, the range 0.0002 to 0.98")
    for compiler in ("g++", "clang++-18"):
        if shutil.which(compiler) is None:
            print("  %s: not installed, skipped" % compiler)
            continue
        for flags in (["-O2"], ["-O2", "-ffinite-math-only"], ["-O2", "-ffast-math"]):
            out = os.path.join(TMP, "nan")
            done = subprocess.run([compiler, "-std=c++17"] + flags + [os.path.join(HERE, "audit2", "nan.cpp"), "-o", out],
                                  capture_output=True, text=True)
            said = subprocess.run([out], capture_output=True, text=True).stdout.strip() if done.returncode == 0 else "does not compile"
            print("  %-10s %-24s %s" % (compiler, " ".join(flags), said))


def bodies(objdump, path):
    """An object's functions as a multiset of bodies, symbol names and branch targets taken out, and its .text bytes."""
    text = subprocess.run([objdump, "-d", "--no-show-raw-insn", path], capture_output=True, text=True).stdout
    found, current = collections.Counter(), None
    for line in text.splitlines():
        if re.match(r"^[0-9a-f]+ <.*>:$", line):
            if current is not None:
                found[tuple(current)] += 1
            current = []
        else:
            m = re.match(r"^\s+[0-9a-f]+:\s+(.*)$", line)
            if m and current is not None:
                ins = re.sub(r"\s*<.*$", "", m.group(1))
                ins = re.sub(r"\s+[#@;].*$", "", ins)
                if re.match(r"^(j\w+|call\w*|b\w*|cb\w+)\s", ins):
                    ins = re.sub(r"\b[0-9a-f]+\s*$", "ADDR", ins)
                current.append(ins.strip())
    if current is not None:
        found[tuple(current)] += 1
    size = subprocess.run([objdump.replace("objdump", "size"), "-A", path], capture_output=True, text=True).stdout
    return found, sum(int(line.split()[1]) for line in size.splitlines() if line.startswith(".text"))


def nocost():
    print("== nocost: 3.5's 'no byte and no instruction' for a chain without a control: the reviewer's nocost.cpp built against the\n"
          "   library's headers and against the reviewer's prototype of the entries, and the object code compared (the lead's compare)")
    proto = prototype()
    if proto is None:
        print("  skipped (no patch)")
        return
    m4 = ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=hard", "-mfpu=fpv4-sp-d16", "-ffunction-sections", "-fdata-sections"]
    for compiler, objdump, flags in (("g++", "objdump", ["-O2"]), ("g++", "objdump", ["-Os"]), ("g++", "objdump", ["-O3"]),
                                     ("clang++-18", "objdump", ["-O2"]), ("clang++-18", "objdump", ["-Os"]),
                                     ("arm-none-eabi-g++", "arm-none-eabi-objdump", ["-O2"] + m4),
                                     ("arm-none-eabi-g++", "arm-none-eabi-objdump", ["-Os"] + m4)):
        if shutil.which(compiler) is None:
            print("  %s: not installed, skipped" % compiler)
            continue
        row = "  %-18s %-4s" % (compiler, flags[0])
        got = {}
        for which, include, more in (("library", os.path.join(ROOT, "include"), []), ("kept apart", os.path.join(proto, "b"), []),
                                     ("one path", os.path.join(proto, "b"), ["-DPROTO_UNIFORM=1"])):
            obj = os.path.join(TMP, "nocost.o")
            done = subprocess.run([compiler] + STD + flags + more + ["-I" + include, "-I" + GENERATED, "-c",
                                                                     os.path.join(HERE, "audit2", "nocost.cpp"), "-o", obj],
                                  capture_output=True, text=True)
            if done.returncode != 0:
                row += "; %s: does not compile" % which
                continue
            got[which] = bodies(objdump, obj)
            count = sum(len(body) * n for body, n in got[which][0].items())
            row += "; %s %d instructions, %d bytes of .text" % (which, count, got[which][1])
            if which != "library" and "library" in got:
                row += " (the same code)" if got[which][0] == got["library"][0] else " (not the same code)"
        print(row)


def damping():
    print("== damping: 6.10's figure for a float frame's damping under a control, over every float g the makers allow")
    run_cpp("damping")


SECTIONS = {"reports": reports, "shelf": shelf, "moving": moving, "group": group, "nan": nan, "nocost": nocost, "damping": damping}

if __name__ == "__main__":
    for section in (sys.argv[1:] or SECTIONS):
        SECTIONS[section]()
        print()
    shutil.rmtree(TMP, ignore_errors=True)
