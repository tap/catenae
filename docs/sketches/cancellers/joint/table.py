#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The joint update's tables, from what run.sh printed: the loop's medians by arm (7.7's rows) and
the stereo driver's lines, so that docs/design/joint_update.md quotes nothing typed in.

  python3 table.py OUTPUT...

Each OUTPUT is a file of run.sh's "[ joint ]" lines, or a counts_<key>.json that scripts/icount.py
--record wrote over CMakeLists.txt's images; several are read as one. It prints, for the
loop, each scene's stable gain and the paths' and the sum's misalignment by arm, the mix changes'
rises and recoveries, and the covariance checks; for the stereo driver, each scene's paths at 30 s,
the suppression before and after the move, the time to come back within 3 dB of the level before
it, and the lifts; and for the counts, each image's instructions a hop and a second of audio and
each coupled form's over the library's form at two references (the joint Kalman form's over the
diagonal form's, the coupled NLMS form's over the NLMS core's). Throwaway evidence: nothing in the
library builds on it.
"""
import json
import re
import sys

LINE = re.compile(r"^\[ joint \] (.*)$")
# The arms, the longest name of each family first so that a shorter one does not take its prefix.
ARM = (r"(?P<arm>diagonal|joint, full process noise|joint, clamped|joint|nlms, coupled, floored|nlms, coupled, smoothed|"
       r"nlms, own power, smoothed|nlms, coupled|nlms, own power|nlms)")
MEDIAN = re.compile(r"^" + ARM + r", (?P<room>cabin|mt5\+mt9), "
                    r"(?P<material>speech|music|voiced), (?P<scene>[^,]+), (?P<what>[^:]+(?:: [^:]+)?): "
                    r"(?P<values>[-+0-9. ]+); median (?P<median>[-+0-9.]+)$")
HOWL = re.compile(r"^" + ARM + r", (?P<room>cabin|mt5\+mt9), (?P<material>\w+), (?P<scene>.+): a mix change howled in "
                  r"(?P<n>\d+) of (?P<of>\d+) sets$")
CHECKS = re.compile(r"^" + ARM + r", (?P<what>.+): covariances past the product of their variances: (?P<n>\d+) of "
                    r"(?P<of>\d+)$")
STEREO = re.compile(r"^" + ARM + r", (?P<scene>[^:]+): paths at 15 s (?P<p0m>\S+) (?P<p1m>\S+) dB, at 30 s (?P<p0>\S+) "
                    r"(?P<p1>\S+); suppression, least over 10-15 s (?P<before>\S+) dB, after the move (?P<after>\S+), "
                    r"least over 25-30 s (?P<end>\S+);(?: lifts (?P<lifts>\d+), (?P<latched>[\w ]+);)? per 0.5 s: "
                    r"(?P<each>[-0-9 ]+)$")
SIZES = re.compile(r"^" + ARM + r", the state and workspace in bytes, (?P<rest>.+)$")
# Each counted kind: its preset, hops a second and references (count_main.cpp).
KINDS = {"echo": ("the echo preset, 16 kHz, hop 128, 8 partitions", 125.0),
         "feedback": ("the feedback preset behind the speech cascade, 48 kHz, hop 64, 16 partitions", 750.0)}
ARMS = ["diagonal", "joint", "joint, full process noise", "joint, clamped", "nlms", "nlms, own power",
        "nlms, coupled", "nlms, own power, smoothed", "nlms, coupled, smoothed", "nlms, coupled, floored"]
SCENES = ["one feed at +2 Hz", "two feeds at +2 Hz", "two feeds at +2 and -2 Hz"]


def short(arm):
    return {"diagonal": "diagonal", "joint": "joint", "joint, full process noise": "full",
            "joint, clamped": "clamped", "nlms": "nlms", "nlms, own power": "nlms, own",
            "nlms, coupled": "nlms, coupled", "nlms, own power, smoothed": "nlms, own, smoothed",
            "nlms, coupled, smoothed": "nlms, coupled, smoothed", "nlms, coupled, floored": "nlms, coupled, floored"}[arm]


def main(paths):
    medians = {}
    howls = {}
    checks = []
    stereo = {}
    sizes = []
    counts = {}
    for path in paths:
        if path.endswith(".json"):
            for key, images in json.load(open(path, encoding="utf-8")).items():
                counts[key] = images
            continue
        for raw in open(path, encoding="utf-8"):
            m = LINE.match(raw.rstrip("\n"))
            if not m:
                continue
            body = m.group(1)
            if (s := MEDIAN.match(body)):
                medians[(s["arm"], s["room"], s["material"], s["scene"], s["what"])] = float(s["median"])
            elif (s := HOWL.match(body)):
                howls[(s["arm"], s["room"], s["material"], s["scene"])] = (int(s["n"]), int(s["of"]))
            elif (s := CHECKS.match(body)):
                checks.append((s["arm"], s["what"], int(s["n"]), int(s["of"])))
            elif (s := STEREO.match(body)):
                stereo[(s["arm"], s["scene"])] = s
            elif (s := SIZES.match(body)):
                sizes.append((s["arm"], s["rest"]))
    arms = [a for a in ARMS if any(k[0] == a for k in medians) or any(k[0] == a for k in stereo)]

    if medians:
        for what, title in (("ASG", "stable gain, adapting, dB"), ("ASG, held at 0", "stable gain, held at 0, dB"),
                            ("path 0", "path 0's misalignment, dB"), ("path 1", "path 1's misalignment, dB"),
                            ("sum", "the sum's misalignment, dB"), ("down: rise", "a mix change down: the rise, dB"),
                            ("down: recovery, s", "its recovery, s"), ("up: rise", "a mix change up: the rise, dB"),
                            ("up: recovery, s", "its recovery, s")):
            rows = []
            for material in ("speech", "music", "voiced"):
                for room in ("cabin", "mt5+mt9"):
                    for scene in SCENES:
                        got = [medians.get((a, room, material, scene, what)) for a in arms]
                        if any(v is not None for v in got):
                            rows.append((material, room, scene, got))
            if not rows:
                continue
            print(f"## The loop: {title}, the median over five seed sets")
            print("| material | room | scene | " + " | ".join(short(a) for a in arms) + " |")
            print("|---|---|---|" + "---|" * len(arms))
            for material, room, scene, got in rows:
                cells = " | ".join("" if v is None else f"{v:+.2f}" for v in got)
                print(f"| {material} | {room} | {scene} | {cells} |")
            print()
        if howls:
            print("## The loop: a mix change howled, sets of five")
            for key, (n, of) in sorted(howls.items()):
                print(f"- {key[0]}, {key[1]}, {key[2]}, {key[3]}: {n} of {of}")
            print()

    if checks:
        print("## The covariance checks: a covariance past the product of its variances")
        for arm, what, n, of in checks:
            print(f"- {arm}, {what}: {n} of {of}")
        print()

    if stereo:
        print("## Open loop on the echo preset: paths at 30 s, dB; suppression, dB; back within 3 dB of the "
              "least over 10-15 s, s after the move")
        print("| scene | arm | path 0 | path 1 | 10-15 s | after the move | back, s | 25-30 s | lifts |")
        print("|---|---|---|---|---|---|---|---|---|")
        scenes = []
        for arm, scene in stereo:
            if scene not in scenes:
                scenes.append(scene)
        for scene in scenes:
            for arm in arms:
                s = stereo.get((arm, scene))
                if s is None:
                    continue
                each = [int(v) for v in s["each"].split()]
                before = float(s["before"])
                after = each[30:]
                back = next((i * 0.5 + 0.5 for i, v in enumerate(after) if v >= before - 3), None)
                lifts = s["lifts"] if s["lifts"] is not None else ""
                print(f"| {scene} | {short(arm)} | {s['p0']} | {s['p1']} | {s['before']} | {s['after']} | "
                      f"{'' if back is None else f'{back:.1f}'} | {s['end']} | {lifts} |")
        print()

    for arm, rest in sizes:
        print(f"- {arm}, the state and workspace in bytes, {rest}")
    if sizes:
        print()

    for key, images in counts.items():
        print(f"## {key}: instructions a hop, the mean over 400 hops, and millions a second of audio")
        print("| preset | references | form | a hop | millions a second | over the library's form |")
        print("|---|---|---|---|---|---|")
        for kind, (preset, rate) in KINDS.items():
            for name in (f"{kind}1_diagonal", f"{kind}2_diagonal", f"{kind}2_joint", f"{kind}1_nlms",
                         f"{kind}2_nlms", f"{kind}2_nlms_coupled"):
                if name not in images:
                    continue
                hop = images[name]["insns"] / 400.0
                refs = name[len(kind)]
                form = name.split("_", 1)[1]
                over = ""
                base = {"joint": "diagonal", "nlms_coupled": "nlms"}.get(form)
                if base is not None:
                    base = images[f"{kind}2_{base}"]["insns"] / 400.0
                    over = f"+{hop - base:,.0f} ({100.0 * (hop / base - 1.0):+.1f} %)"
                print(f"| {preset} | {refs} | {form} | {hop:,.0f} | {hop * rate / 1e6:,.1f} | {over} |")
        print()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    main(sys.argv[1:])
