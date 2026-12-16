#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The coupled update's tables, from what run.sh printed: the loop's medians by arm (7.7's rows), the
stereo driver's lines and the alike scenes', so that docs/design/joint_update.md quotes nothing typed
in.

  python3 table.py OUTPUT...

Each OUTPUT is a file of run.sh's "[ joint ]" lines, or a counts_<key>.json that scripts/icount.py
--record wrote over CMakeLists.txt's images; several are read as one. audit/counts_<key>_as_audited.json,
read beside them, adds the coupled form as audited, without its holds (the "bare" form), and what the
holds cost a hop. It prints, for the
loop, each scene's stable gain and the paths' and the sum's misalignment by arm, two feeds' stable
gain over one feed's and each arm's over the library's, the canceller's share (adapting over held at
0, against one feed's), the mix changes' rises and recoveries, and the counts of the coupled arms; for
the stereo driver, each scene's paths at 30 s and their difference from the library's, the
suppression before and after the move, the time to come back within 3 dB of the level before it, and
the lifts; for the alike scenes, by arm, how many seed sets' residual was not finite and the sum's
misalignment over the finite ones; each arm's state in bytes and its difference from the library's;
and for the counts, each image's instructions a hop and a second of audio and each coupled form's
over the library's form at two references (the coupled Kalman form's over the diagonal form's, the
coupled NLMS form's over the NLMS core's), and that a partition and bin.

A stable gain of -6.00 dB is the bisection's floor. In the loop's runs every set there had a filter
not a number before the bisection began (the audit's lead_diverged.py), so such a median is printed
"diverged", with the count of its sets at -6.00, and its mix changes are not printed; a median not
a number is printed so. Throwaway
evidence: nothing in the library builds on it.
"""
import json
import re
import sys

LINE = re.compile(r"^\[ joint \] (.*)$")
# The arms, the longest name of each family first so that a shorter one does not take its prefix.
ARM = (r"(?P<arm>diagonal|coupled, full process noise|coupled, mean discount|coupled, clamp alone|"
       r"coupled, floor alone|coupled, bare|coupled|uncoupled, own discount|uncoupled, least discount|"
       r"uncoupled, mean discount|nlms, coupled, floored|nlms, coupled, smoothed|nlms, own power, smoothed|"
       r"nlms, coupled|nlms, own power|nlms)")
MEDIAN = re.compile(r"^" + ARM + r", (?P<room>cabin|mt5\+mt9), "
                    r"(?P<material>speech|music|voiced), (?P<scene>[^,]+), (?P<what>[^:]+(?:: [^:]+)?): "
                    r"(?P<values>[-+0-9.na ]+); median (?P<median>[-+]?nan|[-+0-9.]+)$")
HOWL = re.compile(r"^" + ARM + r", (?P<room>cabin|mt5\+mt9), (?P<material>\w+), (?P<scene>.+): a mix change howled in "
                  r"(?P<n>\d+) of (?P<of>\d+) sets$")
CHECKS = re.compile(r"^" + ARM + r", (?P<what>.+): covariances past the product of their variances: (?P<n>\d+) of "
                    r"(?P<of>\d+)(?:; the innovation's power below its floor: (?P<below>\d+) of (?P<bins>\d+))?$")
ALIKE = re.compile(r"^" + ARM + r", alike, (?P<precision>float|double), (?P<scene>.+), seed (?P<seed>\d+):"
                   r"(?: breaks (?P<breaks>\d+) of (?P<tested>\d+), below (?P<below>\d+) of (?P<bins>\d+);)? "
                   r"(?:finite|not finite from (?P<from>\S+) s, (?P<bad>\d+) of (?P<hops>\d+) hops); "
                   r"the sum's misalignment (?:(?P<mis>\S+) dB|not finite)$")
STEREO = re.compile(r"^" + ARM + r", (?P<scene>[^:]+): paths at 15 s (?P<p0m>\S+) (?P<p1m>\S+) dB, at 30 s (?P<p0>\S+) "
                    r"(?P<p1>\S+); suppression, least over 10-15 s (?P<before>\S+) dB, after the move (?P<after>\S+), "
                    r"least over 25-30 s (?P<end>\S+);(?: lifts (?P<lifts>\d+), (?P<latched>[\w ]+);)? per 0.5 s: "
                    r"(?P<each>[-0-9 ]+)$")
SIZES = re.compile(r"^" + ARM + r", the state and workspace in bytes, (?P<rest>.+)$")
# Each counted kind: its preset, hops a second and references (count_main.cpp).
KINDS = {"echo": ("the echo preset, 16 kHz, hop 128, 8 partitions", 125.0, 8 * 129),
         "feedback": ("the feedback preset behind the speech cascade, 48 kHz, hop 64, 16 partitions", 750.0, 16 * 65)}
ARMS = ["diagonal", "coupled", "coupled, mean discount", "coupled, bare", "coupled, clamp alone", "coupled, floor alone",
        "coupled, full process noise", "uncoupled, own discount", "uncoupled, least discount",
        "uncoupled, mean discount", "nlms", "nlms, own power", "nlms, coupled", "nlms, own power, smoothed",
        "nlms, coupled, smoothed", "nlms, coupled, floored"]
SHORT = {"diagonal": "diagonal", "coupled": "coupled", "coupled, mean discount": "coupled, mean",
         "coupled, bare": "bare", "coupled, clamp alone": "clamp", "coupled, floor alone": "floor",
         "coupled, full process noise": "full", "uncoupled, own discount": "uncoupled",
         "uncoupled, least discount": "uncoupled, least", "uncoupled, mean discount": "uncoupled, mean",
         "nlms": "nlms", "nlms, own power": "nlms, own", "nlms, coupled": "nlms, coupled",
         "nlms, own power, smoothed": "nlms, own, smoothed", "nlms, coupled, smoothed": "nlms, coupled, smoothed",
         "nlms, coupled, floored": "nlms, coupled, floored"}
# Each arm's library: the arm its differences are taken from.
LIBRARY = {a: ("nlms" if a.startswith("nlms") else "diagonal") for a in ARMS}
FLOOR = -6.00
SCENES = ["one feed at +2 Hz", "two feeds at +2 Hz", "two feeds at +2 and -2 Hz"]


def short(arm):
    return SHORT[arm]


def cell(v, values=None):
    """A median as the tables print it: blank where there is none, "diverged" at the bisection's floor."""
    if v is None:
        return ""
    if v != v:
        return "not a number"
    if v == FLOOR and values is not None:
        return f"diverged ({sum(1 for x in values if x == FLOOR)} of {len(values)})"
    return f"{v:+.2f}"


def main(paths):
    medians = {}
    values = {}
    howls = {}
    alike = {}
    checks = []
    stereo = {}
    sizes = []
    counts = {}
    for path in paths:
        if path.endswith(".json"):
            for key, images in json.load(open(path, encoding="utf-8")).items():
                # The counts as audited (audit/counts_<key>_as_audited.json) named the coupled form
                # without its holds "joint": it is the bare form here, beside the revised counts.
                counts.setdefault(key, {}).update(
                    {name.replace("_joint", "_bare"): image for name, image in images.items()
                     if "_joint" in name or "as_audited" not in path})
            continue
        for raw in open(path, encoding="utf-8"):
            m = LINE.match(raw.rstrip("\n"))
            if not m:
                continue
            body = m.group(1)
            if (s := MEDIAN.match(body)):
                key = (s["arm"], s["room"], s["material"], s["scene"], s["what"])
                medians[key] = float(s["median"])
                values[key] = [float(v) for v in s["values"].split()]
            elif (s := HOWL.match(body)):
                howls[(s["arm"], s["room"], s["material"], s["scene"])] = (int(s["n"]), int(s["of"]))
            elif (s := CHECKS.match(body)):
                checks.append((s["arm"], s["what"], int(s["n"]), int(s["of"]), s["below"], s["bins"]))
            elif (s := ALIKE.match(body)):
                alike.setdefault((s["scene"], s["precision"], s["arm"]), []).append(s)
            elif (s := STEREO.match(body)):
                stereo[(s["arm"], s["scene"])] = s
            elif (s := SIZES.match(body)):
                sizes.append((s["arm"], s["rest"]))
    arms = [a for a in ARMS if any(k[0] == a for k in medians) or any(k[0] == a for k in stereo)
            or any(k[2] == a for k in alike)]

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
                cells = " | ".join(cell(v, values.get((a, room, material, scene, what))) for a, v in zip(arms, got))
                print(f"| {material} | {room} | {scene} | {cells} |")
            print()
        diverged = {k[:4] for k, v in medians.items() if k[4] == "ASG" and v == FLOOR}

        def gain(a, room, material, scene, what="ASG"):
            v = medians.get((a, room, material, scene, what))
            return None if v is None or (a, room, material, scene) in diverged else v

        print("## The loop: two feeds' stable gain over one feed's, and each arm's over its library's, dB")
        print("| material | room | scene | arm | over one feed | over its library | the canceller's share over one "
              "feed's |")
        print("|---|---|---|---|---|---|---|")
        for material in ("speech", "music", "voiced"):
            for room in ("cabin", "mt5+mt9"):
                for scene in SCENES[1:]:
                    for a in arms:
                        two = gain(a, room, material, scene)
                        one = gain(a, room, material, SCENES[0])
                        lib = gain(LIBRARY[a], room, material, scene)
                        dry = gain(a, room, material, scene, "ASG, held at 0")
                        dry1 = gain(a, room, material, SCENES[0], "ASG, held at 0")
                        if two is None or one is None:
                            continue
                        over_lib = "" if a == LIBRARY[a] or lib is None else f"{two - lib:+.2f}"
                        share = "" if dry is None or dry1 is None else f"{(two - dry) - (one - dry1):+.2f}"
                        print(f"| {material} | {room} | {scene} | {short(a)} | {two - one:+.2f} | {over_lib} | "
                              f"{share} |")
        print()
        if howls:
            print("## The loop: a mix change howled, sets of five (not printed where the median diverged)")
            for key, (n, of) in sorted(howls.items()):
                if key not in diverged:
                    print(f"- {key[0]}, {key[1]}, {key[2]}, {key[3]}: {n} of {of}")
            print()

    if checks:
        # The loop prints a line a material; the stereo driver a line a scene, summed here by arm.
        summed = {}
        for arm, what, n, of, below, bins in checks:
            where = f"the loop, {what}" if what in ("speech", "music", "voiced") else "open loop, every scene"
            got = summed.setdefault((arm, where), [0, 0, 0, 0])
            got[0] += n
            got[1] += of
            got[2] += int(below or 0)
            got[3] += int(bins or 0)
        print("## The coupled arms' counts: a covariance past the product of its variances, or not a number, or a "
              "variance below 0; an innovation's power below its floor")
        print("| arm | where | covariances past | innovations below |")
        print("|---|---|---|---|")
        for (arm, where), (n, of, below, bins) in summed.items():
            print(f"| {short(arm)} | {where} | {n:,} of {of:,} | {below:,} of {bins:,} |")
        print()

    if alike:
        print("## Two alike references: sets whose residual was not finite, and the sum's misalignment over the "
              "finite sets, dB")
        print("| scene | precision | arm | not finite | first | the sum's misalignment | counted past | below its "
              "floor |")
        print("|---|---|---|---|---|---|---|---|")
        for (scene, precision, arm), lines in alike.items():
            bad = [m for m in lines if m["bad"] is not None]
            mis = [float(m["mis"]) for m in lines if m["bad"] is None and m["mis"] is not None]
            first = min((float(m["from"]) for m in bad), default=None)
            past = sum(int(m["breaks"]) for m in lines if m["breaks"] is not None)
            tested = sum(int(m["tested"]) for m in lines if m["tested"] is not None)
            below = sum(int(m["below"]) for m in lines if m["below"] is not None)
            bins = sum(int(m["bins"]) for m in lines if m["bins"] is not None)
            span = f"{max(mis):.1f} to {min(mis):.1f}" if mis else ""
            print(f"| {scene} | {precision} | {short(arm)} | {len(bad)} of {len(lines)} | "
                  f"{'' if first is None else f'{first:.2f} s'} | {span} | "
                  f"{f'{past} of {tested}' if tested else ''} | {f'{below} of {bins}' if bins else ''} |")
        print()
        # The same in brief: each arm's sets not finite, and the two forms' misalignment, a row a scene.
        scenes = list(dict.fromkeys((k[0], k[1]) for k in alike))
        shown = [a for a in ("diagonal", "coupled, bare", "coupled, clamp alone", "coupled, floor alone", "coupled")
                 if any(k[2] == a for k in alike)]

        def span(lines):
            mis = [float(m["mis"]) for m in lines if m["bad"] is None and m["mis"] is not None]
            return f"{max(mis):+.1f} to {min(mis):+.1f}" if mis else ""

        print("## Two alike references, in brief: sets not finite by arm, and the sum's misalignment over the "
              "finite sets, dB")
        print("| scene | precision | " + " | ".join(short(a) for a in shown) +
              " | the diagonal form's misalignment | the coupled form's |")
        print("|---|---|" + "---|" * (len(shown) + 2))
        for scene, precision in scenes:
            got = [alike.get((scene, precision, a)) for a in shown]
            cells = " | ".join("" if g is None else f"{sum(1 for m in g if m['bad'] is not None)} of {len(g)}"
                               for g in got)
            print(f"| {scene} | {precision} | {cells} | {span(alike.get((scene, precision, 'diagonal'), []))} | "
                  f"{span(alike.get((scene, precision, 'coupled'), []))} |")
        print()

    if stereo:
        print("## Open loop on the echo preset: paths at 30 s, dB; suppression, dB; back within 3 dB of the "
              "least over 10-15 s, s after the move")
        print("| scene | arm | path 0 | path 1 | 10-15 s | after the move | back, s | 25-30 s | lifts | paths over "
              "the library's |")
        print("|---|---|---|---|---|---|---|---|---|---|")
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
                lib = stereo.get((LIBRARY[arm], scene))
                over = ""
                if lib is not None and arm != LIBRARY[arm]:
                    over = (f"{float(s['p0']) - float(lib['p0']):+.1f}, "
                            f"{float(s['p1']) - float(lib['p1']):+.1f}")
                print(f"| {scene} | {short(arm)} | {s['p0']} | {s['p1']} | {s['before']} | {s['after']} | "
                      f"{'' if back is None else f'{back:.1f}'} | {s['end']} | {lifts} | {over} |")
        print()

    for arm, rest in sizes:
        print(f"- {arm}, the state and workspace in bytes, {rest}")
    if sizes:
        print()
        # The sixteen numbers in the order Sizes prints them: float, then double; the echo preset, then
        # the feedback preset; at one reference, then two; the state, then the workspace.
        numbers = {arm: [int(v) for v in re.findall(r"\d+", rest)] for arm, rest in sizes}
        print("## The state in bytes, and its difference from the library's")
        print("| arm | type | preset | one reference | two | at one over the library's | at two over the library's |")
        print("|---|---|---|---|---|---|---|")
        for arm, v in numbers.items():
            lib = numbers.get(LIBRARY[arm])
            for t, typ in enumerate(("float", "double")):
                for q, preset in enumerate(("echo", "feedback")):
                    at = 8 * t + 4 * q
                    one, two = v[at], v[at + 2]
                    o1 = "" if lib is None or arm == LIBRARY[arm] else f"{one - lib[at]:+,}"
                    o2 = "" if lib is None or arm == LIBRARY[arm] else f"{two - lib[at + 2]:+,}"
                    print(f"| {short(arm)} | {typ} | {preset} | {one:,} | {two:,} | {o1} | {o2} |")
        print()

    for key, images in counts.items():
        print(f"## {key}: instructions a hop, the mean over 400 hops, and millions a second of audio")
        print("| preset | references | form | a hop | millions a second | over the library's form | that a "
              "partition and bin | the holds a hop |")
        print("|---|---|---|---|---|---|---|---|")
        for kind, (preset, rate, cells) in KINDS.items():
            for name in (f"{kind}1_diagonal", f"{kind}2_diagonal", f"{kind}2_bare", f"{kind}2_coupled",
                         f"{kind}1_nlms", f"{kind}2_nlms", f"{kind}2_nlms_coupled"):
                if name not in images:
                    continue
                hop = images[name]["insns"] / 400.0
                refs = name[len(kind)]
                form = name.split("_", 1)[1]
                over = ""
                each = ""
                holds = ""
                base = {"coupled": "diagonal", "bare": "diagonal", "nlms_coupled": "nlms"}.get(form)
                if base is not None:
                    base = images[f"{kind}2_{base}"]["insns"] / 400.0
                    over = f"+{hop - base:,.0f} ({100.0 * (hop / base - 1.0):+.1f} %)"
                    each = f"{(hop - base) / cells:.1f}"
                if form == "coupled" and f"{kind}2_bare" in images:
                    holds = f"{hop - images[f'{kind}2_bare']['insns'] / 400.0:+,.0f}"
                print(f"| {preset} | {refs} | {form} | {hop:,.0f} | {hop * rate / 1e6:,.1f} | {over} | {each} | "
                      f"{holds} |")
        print()


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    main(sys.argv[1:])
