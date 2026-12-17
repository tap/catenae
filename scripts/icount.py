#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The deterministic instruction-count ratchet (bench/README.md).

Carried from SampleRateTap's scripts/icount.py (NOTICE.md), with DspTap's keys and its
--record; the markers and names are catenae's.

  icount.py --key KEY --build-dir DIR [--plugin LIB] [--baselines FILE] [--tolerance 0.03]
            [--update] [--record FILE] [--compare-json FILE] [--prefix catenae_icount_]
  icount.py --key KEY --build-dir DIR [--plugin LIB] --prefix catenae_layout_ --report-only
            [--record FILE]

KEY is m4-softfp, m4f, m33 or m55 (qemu-system-arm, with the counting plugin of
tools/qemu_insn_plugin), hexagon (qemu-hexagon built with plugin support) or host (x86-64
under valgrind's callgrind). Every catenae_icount_* binary in DIR is a scenario, named by the
rest of its name, and its count is gated two-sided against bench/baselines.json: a regression
beyond the tolerance fails, an improvement beyond it fails too (the baseline must be
re-recorded so the gate stays tight), and so do a scenario with no baseline and a baseline
with no binary. --update rewrites the key's entry to exactly the measured scenarios. --prefix
gates the binaries of another prefix the same way, against the baselines it is given: a library
written on catenae counts its own workloads with this script (docs/design/breakout.md, E16).

What a count is. Under QEMU, the whole run's executed instructions, start-up included; for a
callmax_* scenario, the most executed between one pair of tools/probe/call_marker.h's markers
(the worst single call). On the host, the instructions callgrind collects inside
catenae_host_counted() alone (--toggle-collect), with the environment pinned so the count
follows the binary and the C library, not the runner's CPU: eager binding, and glibc's
CPU-dispatched routines held to their x86-64 baseline. callmax_* scenarios are QEMU-only.

--prefix catenae_layout_ --report-only counts the layout benchmark (bench/layout/) and gates
nothing: each workload's count inside the brackets its DONE line declares (brackets=<n>), and
planar over interleaved per pair, with whether the pair's outputs are bit-identical. It fails
only when a binary yields no count. Carried from DspTap's --report-only. A workload that declares
no brackets is counted as the ratchet counts it, so --report-only over the ratchet's own
workloads counts a build the baselines do not cover (the FFT back ends' builds, bench.yml).

--record writes {key: {scenario: {insns, checksum}}} whatever the verdict, so a run that
fails for want of a baseline still hands back the numbers to commit. --compare-json gates
exactly (counts and checksums) against such a file instead of the baselines: D2's check that
the counts are equal at C++17, 20 and 23 measures the three trees with one toolchain and
compares the later two to the first.
"""
import argparse
import glob
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys

REPO = pathlib.Path(__file__).resolve().parent.parent
PREFIX = "catenae_icount_"
DONE = re.compile(r"CATENAE_ICOUNT_DONE ok=1 checksum=(\S+)")
COUNT = re.compile(r"CATENAE_INSN_COUNT (\d+)")
CALL_MAX = re.compile(r"CATENAE_CALL_MAX (\d+) call=(\d+) calls=(\d+) total=(\d+)")
CALL_MAX_PREFIX = "callmax_"
BRACKETS = re.compile(r"CATENAE_ICOUNT_DONE ok=1 checksum=\S+ brackets=(\d+)")
MACHINES = {"m4-softfp": "mps2-an386", "m4f": "mps2-an386", "m33": "mps2-an505", "m55": "mps3-an547"}
KEYS = sorted([*MACHINES, "hexagon", "host"])

# qemu-hexagon is a user-mode emulator: the guest's argv[0], its exec path and the host
# environment are copied onto the guest stack and static musl's start-up walks them, so their
# lengths leak into the count. Every workload runs from one fixed path, with a fixed argv[0]
# and an empty environment.
HEXAGON_RUN_DIR = "/tmp/catenae-icount"
HEXAGON_ARGV0 = "w"

HOST_COUNTED = "catenae_host_counted"
HOST_COLLECTED = re.compile(r"Collected : (\d+)")
HOST_ENV = {
    "LD_BIND_NOW": "1",
    "GLIBC_TUNABLES": "glibc.cpu.hwcaps=" + ",".join(
        "-" + f for f in ("AVX", "AVX2", "AVX512F", "AVX512VL", "AVX512BW", "AVX512DQ",
                          "ERMS", "FSRM", "FMA", "FMA4", "BMI1", "BMI2", "LZCNT", "MOVBE",
                          "POPCNT", "SSE4_1", "SSE4_2", "SSSE3", "AVX_Fast_Unaligned_Load",
                          "Prefer_No_VZEROUPPER", "Fast_Unaligned_Copy"))
    + ":glibc.cpu.x86_non_temporal_threshold=0x100000"
    + ":glibc.cpu.x86_rep_movsb_threshold=0x800"
    + ":glibc.cpu.x86_rep_stosb_threshold=0x800",
}


def run(cmd: list[str], env=None) -> str:
    try:
        proc = subprocess.run(cmd, timeout=600, capture_output=True, text=True, env=env)
    except subprocess.TimeoutExpired:
        raise SystemExit(f"{cmd[-1]}: timed out after 600 s")
    return proc.stdout + proc.stderr


def measure(key: str, plugin: str | None, binary: str, call_max: bool) -> tuple[int, str]:
    out, count = execute(key, plugin, binary)
    label = os.path.basename(binary)
    done = DONE.search(out)
    if not done:
        print(out, file=sys.stderr)
        raise SystemExit(f"{label}: the workload did not complete cleanly")
    if call_max:
        c = CALL_MAX.search(out)
        if not c:
            print(out, file=sys.stderr)
            raise SystemExit(f"{label}: no CATENAE_CALL_MAX (markers not found?)")
        worst, at, calls, total = (int(g) for g in c.groups())
        print(f"{label}: worst call {at} of {calls}: {worst} insns (mean {total / calls:.1f}, "
              f"whole run {count})")
        return worst, done.group(1)
    return count, done.group(1)


def execute(key: str, plugin: str | None, binary: str) -> tuple[str, int]:
    """Runs one workload: (its output, the count). Under QEMU the count is the whole run's;
    on the host, what callgrind collected inside catenae_host_counted()."""
    label = os.path.basename(binary)
    if key == "host":
        valgrind = shutil.which("valgrind") or sys.exit("valgrind not found on PATH")
        out = run([valgrind, "--tool=callgrind", f"--toggle-collect={HOST_COUNTED}",
                   "--callgrind-out-file=/dev/null", binary], env=HOST_ENV)
        count = HOST_COLLECTED.search(out)
        if not count or int(count.group(1)) == 0:
            print(out, file=sys.stderr)
            raise SystemExit(f"{label}: callgrind collected nothing (no {HOST_COUNTED}?)")
    else:
        if key == "hexagon":
            qemu = shutil.which("qemu-hexagon") or sys.exit("qemu-hexagon not found on PATH")
            os.makedirs(HEXAGON_RUN_DIR, exist_ok=True)
            fixed = os.path.join(HEXAGON_RUN_DIR, HEXAGON_ARGV0)
            shutil.copyfile(binary, fixed)
            os.chmod(fixed, 0o755)
            out = run([qemu, "-0", HEXAGON_ARGV0, "-d", "plugin", "-plugin", plugin, fixed], env={})
        else:
            # "-d plugin" routes qemu_plugin_outs() to stderr; without it the line is dropped.
            out = run(["qemu-system-arm", "-M", MACHINES[key], "-nographic", "-semihosting",
                       "-d", "plugin", "-plugin", plugin, "-kernel", binary])
        count = COUNT.search(out)
        if not count:
            print(out, file=sys.stderr)
            raise SystemExit(f"{label}: no CATENAE_INSN_COUNT (plugin not loaded?)")
    return out, int(count.group(1))


def report(args, binaries: list[str]) -> int:
    """--report-only: each workload's count, then planar over interleaved per pair; gates
    nothing (bench/README.md, "The layout benchmark"). A workload that declares brackets=<n>
    is counted inside its n brackets: under QEMU the plugin's sum over them, which must cover
    exactly n calls; on the host, callgrind's count inside catenae_host_counted(), the step
    the brackets enclose. A binary that yields no count fails the run."""
    measured, worst = {}, {}
    for binary in binaries:
        scenario = os.path.basename(binary)[len(args.prefix):]
        out, count = execute(args.key, args.plugin, binary)
        done, brackets = DONE.search(out), BRACKETS.search(out)
        if done and not brackets:
            # One of the ratchet's workloads: the whole run, or the worst call for callmax_*.
            if scenario.startswith(CALL_MAX_PREFIX):
                c = CALL_MAX.search(out)
                if not c:
                    print(out, file=sys.stderr)
                    raise SystemExit(f"{scenario}: no CATENAE_CALL_MAX (markers not found?)")
                count = int(c.group(1))
            measured[scenario] = {"insns": count, "checksum": done.group(1)}
            print(f"{scenario}: {count} insns, checksum {done.group(1)}")
            continue
        if not done:
            print(out, file=sys.stderr)
            raise SystemExit(f"{scenario}: the workload did not complete cleanly")
        if args.key != "host":
            c = CALL_MAX.search(out)
            if not c or c.group(3) != brackets.group(1):
                print(out, file=sys.stderr)
                raise SystemExit(f"{scenario}: the plugin did not see the {brackets.group(1)} brackets declared")
            worst[scenario] = int(c.group(1))
            count = int(c.group(4))
        measured[scenario] = {"insns": count, "checksum": done.group(1)}
        extra = f", worst step {worst[scenario]}" if scenario in worst else ""
        print(f"{scenario}: {count} insns in {brackets.group(1)} steps{extra}, checksum {done.group(1)}")

    def order(name: str):
        m = re.match(r"(.*)_ch(\d+)_", name)
        return (m.group(1), int(m.group(2))) if m else (name, 0)

    pairs = sorted((s for s in measured if s.endswith("_p") and s[:-2] + "_i" in measured), key=order)
    if pairs:
        print()
        print(f"{'pair':<20} {'interleaved':>13} {'planar':>13} {'p / i':>7}  output")
    for scenario in pairs:
        i, p = measured[scenario[:-2] + "_i"], measured[scenario]
        same = "bit-identical" if i["checksum"] == p["checksum"] else "DIFFERENT"
        print(f"{scenario[:-2]:<20} {i['insns']:>13} {p['insns']:>13} {p['insns'] / i['insns']:>7.3f}  {same}")
    # The mono configurations in a planar_section over the interleaved frames: the planar form
    # with its copies in and out.
    sections = sorted((s for s in measured if s.endswith("_s") and s[:-2] + "_i" in measured), key=order)
    if sections:
        print()
        print(f"{'section':<20} {'interleaved':>13} {'section':>13} {'s / i':>7}  output")
    for scenario in sections:
        i, s = measured[scenario[:-2] + "_i"], measured[scenario]
        same = "bit-identical" if i["checksum"] == s["checksum"] else "DIFFERENT"
        print(f"{scenario[:-2]:<20} {i['insns']:>13} {s['insns']:>13} {s['insns'] / i['insns']:>7.3f}  {same}")
    if args.record:
        record = pathlib.Path(args.record)
        doc = json.loads(record.read_text()) if record.exists() else {}
        doc[args.key] = dict(sorted(measured.items()))
        record.write_text(json.dumps(doc, indent=2, sort_keys=True) + "\n")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--key", required=True, choices=KEYS)
    ap.add_argument("--build-dir", required=True)
    ap.add_argument("--plugin", help="the QEMU counting plugin (not used by --key host)")
    ap.add_argument("--baselines", default=str(REPO / "bench" / "baselines.json"))
    ap.add_argument("--tolerance", type=float, default=0.03)
    ap.add_argument("--update", action="store_true")
    ap.add_argument("--record", help="write the measured counts and checksums here, whatever the verdict")
    ap.add_argument("--compare-json", help="gate exactly against a --record file instead of the baselines")
    ap.add_argument("--prefix", default=PREFIX, help="the binaries to count and gate (default: the ratchet's)")
    ap.add_argument("--report-only", action="store_true",
                    help="count and print, with planar / interleaved per pair; gate nothing")
    args = ap.parse_args()
    if args.key != "host" and not args.plugin:
        raise SystemExit(f"--plugin is required for --key {args.key}")
    if args.update and args.compare_json:
        raise SystemExit("--update and --compare-json are mutually exclusive")

    if args.report_only and (args.update or args.compare_json):
        raise SystemExit("--report-only gates nothing: it takes neither --update nor --compare-json")

    binaries = sorted(b for b in glob.glob(os.path.join(args.build_dir, "**", args.prefix + "*"), recursive=True)
                      if os.path.isfile(b) and os.access(b, os.X_OK))
    if args.key == "host":
        binaries = [b for b in binaries if not os.path.basename(b)[len(args.prefix):].startswith(CALL_MAX_PREFIX)]
    if not binaries:
        raise SystemExit(f"no {args.prefix}* binaries under {args.build_dir}")
    if args.report_only:
        return report(args, binaries)

    tolerance, checksums_ref = args.tolerance, {}
    path = pathlib.Path(args.baselines)
    baselines = json.loads(path.read_text()) if path.exists() else {}
    if args.compare_json:
        ref = json.loads(pathlib.Path(args.compare_json).read_text()).get(args.key, {})
        if not ref:
            raise SystemExit(f"{args.compare_json} has no {args.key} measurements")
        base = {k: v["insns"] for k, v in ref.items()}
        checksums_ref = {k: v["checksum"] for k, v in ref.items()}
        tolerance = 0.0
    elif not path.exists() and not args.update:
        raise SystemExit(f"baselines file {path} not found")
    else:
        base = baselines.get(args.key, {})

    failures, measured = [], {}
    for binary in binaries:
        scenario = os.path.basename(binary)[len(args.prefix):]
        count, checksum = measure(args.key, args.plugin, binary, scenario.startswith(CALL_MAX_PREFIX))
        measured[scenario] = {"insns": count, "checksum": checksum}
        recorded = base.get(scenario)
        if recorded is None:
            print(f"{scenario}: {count} insns, checksum {checksum} (NO BASELINE: commit this value)")
            failures.append(scenario)
            continue
        delta = (count - recorded) / recorded if recorded else float("inf")
        verdict = "ok"
        if tolerance == 0.0 and count != recorded:
            verdict = "MISMATCH (exact)"
        elif delta > tolerance:
            verdict = "REGRESSION"
        elif delta < -tolerance:
            verdict = "IMPROVED beyond tolerance: re-record the baseline (icount.py --update)"
        if verdict != "ok":
            failures.append(scenario)
        print(f"{scenario}: {count} insns vs {recorded} ({count - recorded:+d}, {delta:+.4%}) {verdict}")
        if scenario in checksums_ref and checksums_ref[scenario] != checksum:
            print(f"{scenario}: checksum {checksum} vs {checksums_ref[scenario]} MISMATCH")
            failures.append(scenario)
    # The measured set must be exactly the recorded one: a workload whose binary vanished
    # would otherwise simply stop being gated.
    for scenario in sorted(set(base) - set(measured)):
        print(f"{scenario}: recorded but NOT MEASURED (binary missing)")
        failures.append(scenario)

    if args.record:
        record = pathlib.Path(args.record)
        doc = json.loads(record.read_text()) if record.exists() else {}
        doc[args.key] = dict(sorted(measured.items()))
        record.write_text(json.dumps(doc, indent=2, sort_keys=True) + "\n")
    if args.update:
        baselines[args.key] = {k: v["insns"] for k, v in sorted(measured.items())}
        path.write_text(json.dumps(baselines, indent=2, sort_keys=True) + "\n")
        print(f"updated {path} ({args.key})")
        return 0
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
