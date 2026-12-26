#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Throwaway (docs/sketches/partitioned_fir/audit): counts the lead_count workloads a call at a time.

  python3 lead_count.py one BINARY ARGS...   each counted call's instructions, one line
  python3 lead_count.py rows WORK            the audit's rows, from the binaries checks.sh built in WORK

Each run is under valgrind's callgrind, collecting inside lead_counted() alone and dumping after
each call of it, so that a dump's total is one call's count. The lead's own, written for the
audit; the mechanism is the one scripts/icount.py uses on the host. A count is of this host's
x86-64 code (g++-13 -O3, the kernel at contraction off), as the sketches' host records are.
"""
import glob
import re
import shutil
import subprocess
import sys
import tempfile

TOTALS = re.compile(r"^totals: (\d+)", re.M)
KINDS = re.compile(r"^LEAD_KINDS (.*)$", re.M)


def counts(command, kinds=False):
    valgrind = shutil.which("valgrind") or sys.exit("valgrind not found on PATH")
    with tempfile.TemporaryDirectory(prefix="pfir-lead-") as where:
        out = subprocess.run([valgrind, "--tool=callgrind", "--toggle-collect=lead_counted",
                              "--dump-after=lead_counted", f"--callgrind-out-file={where}/out", *command],
                             capture_output=True, text=True, timeout=3000)
        if "LEAD_DONE" not in out.stdout:
            sys.exit(f"{command}: did not finish\n{out.stdout[-1000:]}{out.stderr[-1000:]}")
        dumps = sorted((int(p.rsplit(".", 1)[1]), p) for p in glob.glob(f"{where}/out.*"))
        calls = [int(TOTALS.search(open(p).read()).group(1)) for _, p in dumps]
    if not calls:
        sys.exit(f"{command}: nothing counted")
    if kinds:
        return calls, KINDS.search(out.stdout).group(1)
    return calls


def by_kind(work, binary, *args):
    """The worst counted callback of each kind: one that completes no hop, one that completes a hop
    on its last frame, and one that completes a hop inside it and holds frames of the next."""
    calls, kinds = counts([f"{work}/{binary}", *map(str, args)], kinds=True)
    if len(calls) != len(kinds):
        sys.exit(f"{binary}: {len(calls)} counts and {len(kinds)} kinds")
    worst = {k: max((c for c, kind in zip(calls, kinds) if kind == k), default=0) for k in ".es"}
    return calls, kinds, worst


def rows(work):
    def run(binary, *args):
        return counts([f"{work}/{binary}", *map(str, args)])

    print("Hop 512, 0.5 s a path (47 partitions), Spread 448, callbacks of 64 frames; the worst callback of 64 counted,")
    print("by how far into a hop the callbacks begin; in brackets over the same stage's worst callback, no design set,")
    print("callbacks begun on a hop's first frame (the design's share).")
    plain = {}
    for shape, ch in (("one path", 1), ("true stereo", 2)):
        plain[ch] = max(run(f"count_{ch}_plain", "callbacks", 0))
        for change, binary, sets in (("step, no design set", f"count_{ch}_step", 0),
                                     ("fade, a design before every hop", f"count_{ch}_fade", 1)):
            share = max(run(binary, "callbacks", 0))
            for phase in (0, 16, 32, 48, 63):
                worst = max(run(binary, "callbacks", phase, sets))
                print(f"{shape}, {change}, begun {phase:2d} frames in: {worst:7d} instructions ({worst / share:.3f}); "
                      f"{worst / plain[ch]:.3f} of the hop not spread ({plain[ch]})")
    print()
    print("Hop 512, 2 s (188 partitions), one path, step, no design set:")
    plain_2s = max(run("count_1_plain_2s", "callbacks", 0))
    for phase in (0, 63):
        worst = max(run("count_1_step_2s", "callbacks", phase))
        print(f"begun {phase:2d} frames in: {worst} instructions, {worst / plain_2s:.3f} of the hop not spread ({plain_2s})")
    print()
    print("Hop 512, 0.5 s, one path, step, no design set, callbacks of 48 frames (512 = 10 x 48 + 32), Spread 464:")
    calls = run("count_1_step_48", "callbacks", 0)
    summing = sorted(calls)[len(calls) // 2]
    print(f"{len(calls)} callbacks: the worst {max(calls)} instructions, the median {summing} "
          f"({max(calls) / summing:.2f} times it); {max(calls) / plain[1]:.3f} of the hop not spread; "
          f"the callbacks past 100,000: {sorted(set(c for c in calls if c > 100000))}")
    print()
    print("Hop 512, one path, step, no design set, callbacks of 480 frames (the hop less 32); over the hop of the stage")
    print("that does not spread, in callbacks of 64 frames, above:")
    for what, binary, whole in (("0.5 s, Spread 32", "count_1_step_480", plain[1]),
                                ("0.5 s, Spread 448", "count_1_step_480_448", plain[1]),
                                ("0.5 s, Spread 512", "count_1_step_480_512", plain[1]),
                                ("0.5 s, not spread", "count_1_plain_480", plain[1]),
                                ("2 s, Spread 32", "count_1_step_480_2s", plain_2s)):
        calls, kinds, _ = by_kind(work, binary, "callbacks", 0)
        print(f"{what}: {len(calls)} callbacks, {len(kinds) - kinds.count('.')} of them complete a hop: the worst "
              f"{max(calls)} instructions, {max(calls) / whole:.3f} of the hop not spread ({whole}); the least {min(calls)}")
    print()
    print("Hop 480 (a transform of 960, D60's), 0.5 s (50 partitions), Spread 416, callbacks of 64 frames (480 = 7.5 x 64):")
    print("the worst callback of each kind; a callback that completes a hop does so on its last frame every second hop")
    print("and inside it, 32 frames from its end, every other, and then holds 32 frames of the next hop. In brackets the")
    print("last over the worst of the other two; then the worst over the hop of the Hop 480 stage that does not spread.")
    plain_480 = {ch: max(counts([f"{work}/count480_{ch}_plain", "callbacks", "0"])) for ch in (1, 2)}
    for shape, ch in (("one path", 1), ("true stereo", 2)):
        for change, binary, sets in (("step, no design set", f"count480_{ch}_step", 0),
                                     ("fade, a design before every hop", f"count480_{ch}_fade", 1)):
            calls, kinds, worst = by_kind(work, binary, "callbacks", 0, sets)
            print(f"{shape}, {change}: {len(calls)} callbacks; completes no hop {worst['.']}, completes one on its "
                  f"last frame {worst['e']}, completes one inside it {worst['s']} instructions "
                  f"({worst['s'] / max(worst['.'], worst['e']):.3f}); the worst {max(calls) / plain_480[ch]:.3f} of the "
                  f"hop not spread ({plain_480[ch]})")
    print()
    print("One from_spec() of P partitions at Hop 512, one path, float, over one hop of the stage that runs its design")
    print("(not spread, a call of 512 frames, the mean of four):")
    for p in (1, 2, 10, 30, 47, 188):
        made = run("count_1_plain", "designer", p)[0]
        hop = run("count_1_plain", "hop", p)
        mean = sum(hop) / len(hop)
        print(f"P {p:3d}: the designer {made:9d} instructions, {made / p:.0f} a partition; a hop {mean:.0f}; "
              f"{made / mean:.2f} hops' work")


def main():
    if len(sys.argv) >= 3 and sys.argv[1] == "one":
        calls = counts(sys.argv[2:])
        print(f"calls {len(calls)} worst {max(calls)} mean {sum(calls) / len(calls):.1f} each {' '.join(map(str, calls))}")
    elif len(sys.argv) == 3 and sys.argv[1] == "rows":
        rows(sys.argv[2])
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
