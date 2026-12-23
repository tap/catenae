# Copyright 2026 Timothy Place
#
# agree.py: the model (model.py) against the composition over the library (compose), wherever the two
# overlap. Throwaway evidence for docs/design/taps.md section 5 (H17).
#
#   python3 docs/sketches/multitap_fixed/agree.py BIN OUT
#
# BIN holds build.sh's compose, compose_ubsan, compose_wrapv, compose_bounded, compose_ubsan_held and library; its
# work files go to BIN/agree. OUT
# takes the digests of scenarios.txt (model_digests.txt, model_states.txt, compose_digests.txt,
# compose_states.txt). The report is written to stdout, and the exit status is 0 only if nothing
# differs that should not. Two processes run at a time at most. Every draw is seeded.
#
# The two programs were written apart and meet through the scenario format (README.md) and, for the
# search, through the cases `model.py cases` writes. What is compared:
#
#   1  scenarios.txt     every output value (the digest) and every tap's state on every frame
#   2  smoke.txt         the composition's own scenarios, the same way
#   3  undefined.txt     the scenarios whose library step leaves int64: the model's two's complement
#                        words against the build with -fwrapv, and where the sanitizer stops each
#   4  drawn scenarios   `model.py fuzz`, four seeds
#   5  the search        `model.py cases` replayed by both, case by case
#   6  the sizes         the model's layout against sizeof
#   7  the library's own feedback_delay beside a tap, on the one-tap scenarios, and the stage with
#      held_step.patch applied beside the held tap
#   8  the library's own multitap<double> and delay_line beside the model's transcriptions of them

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
MODEL = os.path.join(HERE, "model.py")
BUILDS = ("compose", "compose_ubsan", "compose_wrapv")
BOUNDED = "compose_bounded"  # the held step with its new speed held to 2^61 too (held_step.h)
FUZZ = ((20261223, 300), (1, 700), (2, 700), (3, 700))
SEARCH = (3000, 20000)  # the runs a range, and the frames the last design is given

failures = []


def fail(what):
    failures.append(what)
    print("  DIFFERS: %s" % what)


def start(cmd, out, err):
    return subprocess.Popen(cmd, stdout=open(out, "w"), stderr=open(err, "w"), cwd=ROOT)


def together(jobs):
    """Runs (cmd, out, err) jobs two at a time; returns their exit statuses in order."""
    status = [None] * len(jobs)
    for i in range(0, len(jobs), 2):
        running = [(k, start(*jobs[k])) for k in range(i, min(i + 2, len(jobs)))]
        for k, p in running:
            status[k] = p.wait()
    return status


def lines_of(path):
    with open(path) as f:
        return [line.rstrip("\n") for line in f]


def table(path):
    """A file of "<name> <digest>" lines as a dictionary, in order."""
    out = {}
    for line in lines_of(path):
        name, value = line.split(" ", 1)
        out[name] = value
    return out


def sanitizer(path):
    """The sanitizer's lines in a stderr file, the checkout's path taken off."""
    return [line.replace(ROOT + "/", "") for line in lines_of(path) if "runtime error" in line]


def differing(a, b):
    names = [n for n in a if a.get(n) != b.get(n)] + [n for n in b if n not in a]
    return names


def pairs(digests):
    """How many (base, step) pairs differ between the two orders, and (base, order) pairs between the
    two steps, of those the file holds both of."""
    orders = steps = order_pairs = step_pairs = 0
    for name, value in digests.items():
        base, step, order = name.rsplit("_", 2)
        if order == "frames":
            other = "%s_%s_chunks" % (base, step)
            if other in digests:
                order_pairs += 1
                orders += 1 if digests[other] != value else 0
        if step == "library":
            other = "%s_held_%s" % (base, order)
            if other in digests:
                step_pairs += 1
                steps += 1 if digests[other] != value else 0
    return order_pairs, orders, step_pairs, steps


def blocks(path):
    """A scenario file's scenarios: (name, the lines of its block)."""
    out, cur = [], None
    for line in lines_of(path):
        if line.startswith("scenario "):
            cur = [line]
        elif cur is not None:
            cur.append(line)
            if line == "end":
                out.append((cur[0].split(" ")[1], cur))
                cur = None
    return out


def write_blocks(path, chosen):
    with open(path, "w") as f:
        for _, body in chosen:
            f.write("\n".join(body) + "\n")


def compare_file(label, path, work, builds, states_for=("compose",), keep=None):
    """Runs the model and each build over a scenario file and compares digests and states. Returns the
    model's digests. `keep`, a directory, takes the model's and compose's four files."""
    tag = os.path.join(work, label)
    jobs = [([sys.executable, MODEL, "run", path], tag + ".model.digests", tag + ".model.err"),
            ([sys.executable, MODEL, "run", path, "--states"], tag + ".model.states", tag + ".model.states.err")]
    for b in builds:
        jobs.append(([os.path.join(BIN, b), "run", path], "%s.%s.digests" % (tag, b), "%s.%s.err" % (tag, b)))
        if b in states_for:
            jobs.append(([os.path.join(BIN, b), "run", path, "--states"], "%s.%s.states" % (tag, b),
                         "%s.%s.states.err" % (tag, b)))
    status = together(jobs)
    if any(status):
        fail("%s: a program's exit status is not 0: %s" % (label, status))
    model = table(tag + ".model.digests")
    model_states = table(tag + ".model.states")
    order_pairs, orders, step_pairs, steps = pairs(model)
    print("  %d scenarios; the model: %d pairs of orders, %d differ; %d pairs of steps, %d differ"
          % (len(model), order_pairs, orders, step_pairs, steps))
    if orders:
        fail("%s: the model's two orders differ" % label)
    for b in builds:
        got = table("%s.%s.digests" % (tag, b))
        off = differing(model, got)
        text = "  %-16s outputs: %d of %d digests differ from the model's" % (b + ":", len(off), len(model))
        if b in states_for:
            off_states = differing(model_states, table("%s.%s.states" % (tag, b)))
            text += "; states: %d of %d" % (len(off_states), len(model_states))
            off = off + off_states
        o_pairs, o_off, s_pairs, s_off = pairs(got)
        text += "; its own pairs of orders: %d of %d differ, of steps %d of %d" % (o_off, o_pairs, s_off, s_pairs)
        errors = sanitizer("%s.%s.err" % (tag, b))
        if b == "compose_ubsan":
            text += "; the sanitizer's reports: %d" % len(errors)
        print(text)
        if off or o_off or errors:
            fail("%s, %s: %s" % (label, b, ", ".join(off[:4]) or "its orders or the sanitizer"))
    if keep is not None:
        for kind in ("digests", "states"):
            for who, name in (("model", "model"), ("compose", "compose")):
                with open(os.path.join(keep, "%s_%s.txt" % (name, kind)), "w") as f:
                    f.write("\n".join(lines_of("%s.%s.%s" % (tag, who, kind))) + "\n")
    return model


def main():
    work = os.path.join(BIN, "agree")
    os.makedirs(work, exist_ok=True)
    print("# python3 docs/sketches/multitap_fixed/agree.py BIN OUT")
    print("# The model against the composition over the library. compose is -O2, compose_ubsan the")
    print("# undefined-behaviour sanitizer's build, compose_wrapv -O2 -fwrapv, and compose_bounded -O2 with the")
    print("# held step's new speed held to 2^61 as well. A digest is FNV-1a 64 over a scenario's output values;")
    print("# a state digest is over every tap's point, speed, flag, sigma and read on every frame (--states).")
    print("# \"differ\" counts scenarios.")
    print()

    # 0: the two scenario files are the model's output
    for name, args in (("scenarios.txt", ["scenarios"]), ("undefined.txt", ["scenarios", "undefined"])):
        text = subprocess.run([sys.executable, MODEL] + args, stdout=subprocess.PIPE, cwd=ROOT).stdout.decode()
        same = text == open(os.path.join(HERE, name)).read()
        print("%s is `model.py %s`: %s" % (name, " ".join(args), "yes" if same else "NO"))
        if not same:
            fail("%s is not the model's output" % name)
    print()

    print("## 1. scenarios.txt")
    compare_file("scenarios", os.path.join(HERE, "scenarios.txt"), work, BUILDS + (BOUNDED,),
                 ("compose", "compose_wrapv", BOUNDED), keep=OUT)
    print()

    print("## 2. smoke.txt, the composition's own scenarios")
    smoke = os.path.join(HERE, "smoke.txt")
    start([sys.executable, MODEL, "run", smoke], os.path.join(work, "smoke.probe"), os.path.join(work, "smoke.probe.err")).wait()
    undefined = set(line.split(": ")[1] for line in lines_of(os.path.join(work, "smoke.probe.err")) if "left int64" in line)
    defined = [b for b in blocks(smoke) if b[0] not in undefined]
    write_blocks(os.path.join(work, "smoke_defined.txt"), defined)
    print("  %d of its %d scenarios run the library's step past int64 (%s): those with -fwrapv alone"
          % (len(undefined), len(blocks(smoke)), ", ".join(sorted(undefined))))
    print("  the %d others:" % len(defined))
    compare_file("smoke_defined", os.path.join(work, "smoke_defined.txt"), work, BUILDS, ("compose", "compose_wrapv"))
    print("  all %d, the library's step read as two's complement:" % len(blocks(smoke)))
    compare_file("smoke", smoke, work, ("compose_wrapv",), ("compose_wrapv",))
    print()

    print("## 3. undefined.txt: the library's step past int64")
    path = os.path.join(HERE, "undefined.txt")
    print("  the model's two's complement words against the build with -fwrapv:")
    compare_file("undefined", path, work, ("compose_wrapv",), ("compose_wrapv",))
    print("  compose_ubsan, a scenario at a time (run FILE --dump NAME): where it stops")
    for name, _ in blocks(path):
        err = os.path.join(work, "undefined.%s.err" % name)
        status = start([os.path.join(BIN, "compose_ubsan"), "run", path, "--dump", name], os.devnull, err).wait()
        reports = sanitizer(err)
        print("  %-44s exit %d  %s" % (name, status, reports[0] if reports else "no report"))
        if status == 0 or not reports:
            fail("undefined.txt, %s: the sanitizer did not stop it" % name)
    print()

    print("## 4. Drawn scenarios (model.py fuzz SEED N)")
    drawn = [0, 0, 0, 0, 0]  # scenarios, bases, pairs of orders, pairs of steps, bases that run held alone
    for seed, count in FUZZ:
        path = os.path.join(work, "fuzz_%d.txt" % seed)
        start([sys.executable, MODEL, "fuzz", str(seed), str(count)], path, path + ".err").wait()
        print("  seed %d, %d bases: %s" % (seed, count, lines_of(path)[-1].lstrip("# ")))
        got = compare_file("fuzz_%d" % seed, path, work, ("compose", "compose_ubsan", BOUNDED), ("compose", BOUNDED))
        order_pairs, _, step_pairs, _ = pairs(got)
        drawn = [drawn[0] + len(got), drawn[1] + count, drawn[2] + order_pairs, drawn[3] + step_pairs,
                 drawn[4] + count - step_pairs // 2]
    print("  in all: %d scenarios of %d bases, %d pairs of orders and %d pairs of steps; %d bases run held alone"
          % tuple(drawn))
    print()

    print("## 5. The search, case by case (model.py cases RANGE %d %d; replay FILE STEP)" % SEARCH)
    print("  A case is a tap at rest and four designs, the model's own draws (seed 7); each program prints a line")
    print("  a case: what left int64 first (with the held step, what was first held), at which design and frame,")
    print("  the frames the point and the error were held, and the point, the speed and the flag at the end. With")
    print("  the library's step a case stops before the step that leaves int64.")
    for which in ("multitap", "feedback"):
        cases = os.path.join(work, "cases_%s.txt" % which)
        start([sys.executable, MODEL, "cases", which, str(SEARCH[0]), str(SEARCH[1])], cases, cases + ".err").wait()
        jobs = [([sys.executable, MODEL, "replay", cases, step], "%s.model.%s" % (cases, step), "%s.model.%s.err" % (cases, step))
                for step in ("library", "held")]
        for step in ("library", "held"):
            for b in BUILDS + (BOUNDED,):
                jobs.append(([os.path.join(BIN, b), "replay", cases, step], "%s.%s.%s" % (cases, b, step),
                             "%s.%s.%s.err" % (cases, b, step)))
        if any(together(jobs)):
            fail("the search, %s: a program's exit status is not 0" % which)
        for step in ("library", "held"):
            model = lines_of("%s.model.%s" % (cases, step))
            rows = [line.split(" ") for line in model]
            first = {}
            for r in rows:
                if r[1] != "none":
                    first[r[1]] = first.get(r[1], 0) + 1
            text = "  %s, step %s: %d cases" % (which, step, len(rows))
            if step == "library":
                text += "; %d leave int64 (%s)" % (sum(first.values()),
                                                  ", ".join("%s first in %d" % kv for kv in sorted(first.items())) or "none")
            else:
                text += ("; the point held in %d and the error in %d; 2 v + a e or the speed left int64 in %d"
                         % (sum(1 for r in rows if int(r[4])), sum(1 for r in rows if int(r[5])),
                            sum(1 for r in rows if "sum" in r[1] or "speed" in r[1])))
            text += "; still gliding at the end: %d" % sum(int(r[8]) for r in rows)
            print(text)
            if first:
                r = next(r for r in rows if r[1] != "none")
                print("    the first: case %s, %s, design %s, frame %s" % (r[0], r[1], r[2], r[3]))
            for b in BUILDS + (BOUNDED,):
                got = lines_of("%s.%s.%s" % (cases, b, step))
                off = sum(1 for x, y in zip(model, got) if x != y) + abs(len(model) - len(got))
                errors = sanitizer("%s.%s.%s.err" % (cases, b, step))
                print("    %-16s %d of %d lines differ from the model's%s"
                      % (b + ":", off, len(model), "; the sanitizer's reports: %d" % len(errors) if b == "compose_ubsan" else ""))
                if off or errors:
                    fail("the search, %s, %s, %s" % (which, step, b))
            err = "%s.through.%s.err" % (cases, step)
            status = start([os.path.join(BIN, "compose_ubsan"), "replay", cases, step, "--through"], os.devnull, err).wait()
            reports = sanitizer(err)
            told = [line for line in lines_of(err) if line.startswith("case ")]
            print("    compose_ubsan, the overflowing step taken (--through): exit %d%s"
                  % (status, "; %s; %s" % (told[0].split(";")[0], reports[0]) if reports else "; no report"))
            expect = step == "library" and bool(first)
            if expect != bool(reports):
                fail("the search, %s, %s: the sanitizer %s" % (which, step, "is silent" if expect else "reports"))
    print()

    print("## 6. The sizes: model.py state (the layout) against compose sizes (sizeof), bytes")
    start([sys.executable, MODEL, "state"], os.path.join(work, "state.model"), os.path.join(work, "state.model.err")).wait()
    start([os.path.join(BIN, "compose"), "sizes"], os.path.join(work, "sizes.compose"), os.path.join(work, "sizes.err")).wait()
    a = [line for line in lines_of(os.path.join(work, "state.model")) if line.startswith("= ")]
    b = [line for line in lines_of(os.path.join(work, "sizes.compose")) if line.startswith("= ")]
    for line in a:
        print("  %-22s model %s, compose %s" % (line[2:].rsplit(" ", 1)[0], line.rsplit(" ", 1)[1],
                                               next((x.rsplit(" ", 1)[1] for x in b if x.rsplit(" ", 1)[0] == line.rsplit(" ", 1)[0]), "-")))
    print("  %d of %d differ" % (sum(1 for line in a if line not in b), len(a)))
    if set(a) != set(b):
        fail("the sizes")
    print()

    print("## 7. The library's own feedback_delay beside a tap (compose feedback FILE)")
    print("  catenae::feedback_delay at a chunk of 1, no feedback and a mix of all repeats, run a frame a call")
    print("  beside one tap of the kernel: the read point's state (point, goal, speed, flag) after every frame.")
    print("  A scenario is run where it has one tap, a longest time and times the feedback delay's designer")
    print("  accepts, and no design that keeps a time and brings a new glide.")
    print("  Where the library's step stays inside int64 (the scenarios that run both steps), frame by frame:")
    for label, path in [("scenarios.txt", os.path.join(HERE, "scenarios.txt"))] + [
            ("drawn, seed %d" % seed, os.path.join(work, "fuzz_%d.txt" % seed)) for seed, _ in FUZZ]:
        all_blocks = blocks(path)
        names = set(name for name, _ in all_blocks)
        both = os.path.join(work, "feedback.%s.in" % os.path.basename(path))
        write_blocks(both, [b for b in all_blocks if b[0].replace("_held_", "_library_") in names])
        for build in ("compose", "compose_ubsan"):
            out = os.path.join(work, "feedback.%s.%s" % (os.path.basename(path), build))
            status = start([os.path.join(BIN, build), "feedback", both], out, out + ".err").wait()
            ran = [line.split(" ") for line in lines_of(out) if " skipped: " not in line]
            off = [r[0] for r in ran if r[-1] != "0" or r[-2] != "differ"]
            reports = sanitizer(out + ".err")
            print("  %-22s %-14s %4d scenarios run (%d with the library's step, %d with the held), %7d frames, %7d of them"
                  " gliding: the state differs in %d%s"
                  % (label + ",", build + ":", len(ran), sum(1 for r in ran if "_library_" in r[0]),
                     sum(1 for r in ran if "_held_" in r[0]), sum(int(r[2]) for r in ran), sum(int(r[4]) for r in ran), len(off),
                     "; the sanitizer's reports: %d" % len(reports) if build == "compose_ubsan" else ""))
            if off or reports or status:
                fail("feedback_delay beside a tap, %s, %s: %s" % (label, build, ", ".join(off[:4]) or "the sanitizer"))
    print("  Where it does not (undefined.txt):")
    held = os.path.join(work, "undefined_held.txt")
    with open(held, "w") as f:
        f.write(open(os.path.join(HERE, "undefined.txt")).read().replace("step library", "step held").replace("_library_", "_held_"))
    for label, path, build in (("the tap with the library's step, -fwrapv", os.path.join(HERE, "undefined.txt"), "compose_wrapv"),
                               ("the tap with the held step, -fwrapv", held, "compose_wrapv")):
        out = os.path.join(work, "feedback.%s" % os.path.basename(path))
        start([os.path.join(BIN, build), "feedback", path], out, out + ".err").wait()
        print("  %s:" % label)
        for line in lines_of(out):
            if " skipped: " not in line:
                print("    %s" % line)
    print("  compose_ubsan, the tap with the held step, so that only the library's stage can overflow:")
    for name, _ in blocks(held):
        if not name.endswith("_frames"):
            continue
        out = os.path.join(work, "feedback.ubsan.%s" % name)
        status = start([os.path.join(BIN, "compose_ubsan"), "feedback", held, name], out, out + ".err").wait()
        reports = sanitizer(out + ".err")
        said = lines_of(out)
        if said and " skipped: " in said[0]:
            continue
        print("    %-44s exit %d  %s" % (name, status, reports[0] if reports else "no report"))
        if not reports:
            fail("feedback_delay under the sanitizer, %s: no report" % name)
    print("  compose_ubsan_held: the sanitizer's build over the headers with held_step.patch applied, so the stage")
    print("  beside the tap is the patched feedback_delay, and the tap has the held step. On those chains:")
    for name, _ in blocks(held):
        if not name.endswith("_frames"):
            continue
        out = os.path.join(work, "feedback.ubsan_held.%s" % name)
        status = start([os.path.join(BIN, "compose_ubsan_held"), "feedback", held, name], out, out + ".err").wait()
        reports = sanitizer(out + ".err")
        said = lines_of(out)
        if said and " skipped: " in said[0]:
            continue
        print("    exit %d, %s: %s" % (status, "the sanitizer reports %d" % len(reports) if reports else "no report",
                                     said[0] if said else "nothing printed"))
        if reports or status or not said or said[0].split(" ")[-2:] != ["differ", "0"]:
            fail("the patched feedback_delay under the sanitizer, %s" % name)
    print("  And on every scenario that runs the held step, those too whose library step leaves int64:")
    for label, path in [("scenarios.txt", os.path.join(HERE, "scenarios.txt"))] + [
            ("drawn, seed %d" % seed, os.path.join(work, "fuzz_%d.txt" % seed)) for seed, _ in FUZZ]:
        mine = os.path.join(work, "feedback_held.%s.in" % os.path.basename(path))
        write_blocks(mine, [b for b in blocks(path) if "_held_" in b[0]])
        out = os.path.join(work, "feedback_held.%s" % os.path.basename(path))
        status = start([os.path.join(BIN, "compose_ubsan_held"), "feedback", mine], out, out + ".err").wait()
        ran = [line.split(" ") for line in lines_of(out) if " skipped: " not in line]
        off = [r[0] for r in ran if r[-1] != "0" or r[-2] != "differ"]
        reports = sanitizer(out + ".err")
        print("  %-22s %4d scenarios run, %7d frames, %7d of them gliding: the state differs in %d; the sanitizer's"
              " reports: %d" % (label + ",", len(ran), sum(int(r[2]) for r in ran), sum(int(r[4]) for r in ran), len(off),
                               len(reports)))
        if off or reports or status:
            fail("the patched feedback_delay beside the held tap, %s: %s" % (label, ", ".join(off[:4]) or "the sanitizer"))
    print()

    print("## 8. The library's own double and delay_line beside the model's (library.cpp)")
    print("  `library double`: each row of `model.py corner` and of `model.py floor-glide`'s first table through")
    print("  the library's multitap<double> (stage) and through its double designer and step with no stage (bare),")
    print("  against `model.py double-rows`, the model's double as those tables print it.")
    mine = os.path.join(work, "double.model")
    theirs = os.path.join(work, "double.library")
    together([([sys.executable, MODEL, "double-rows"], mine, mine + ".err"),
              ([os.path.join(BIN, "library"), "double"], theirs, theirs + ".err")])
    model = lines_of(mine)
    for how in ("stage", "bare"):
        got = dict((line[len(how) + 1:].split(": ")[0], line[len(how) + 1:]) for line in lines_of(theirs)
                   if line.startswith(how + " "))
        off = [line for line in model if line.split(": ")[0] in got and got[line.split(": ")[0]] != line]
        print("  %-6s %d of the model's %d rows run (%d corner, %d glide): %d differ"
              % (how + ":", len(got), len(model), sum(1 for k in got if k.startswith("corner")),
                 sum(1 for k in got if k.startswith("glide")), len(off)))
        if off or not got or (how == "bare" and len(got) != len(model)):
            fail("the library's double, %s: %s" % (how, "; ".join(off[:2]) or "rows missing"))
    print("  `library rest`: `model.py rest-cases`' inputs (floor-rest's noise at CAT-DELAY-LINE-027's seven fractions")
    print("  and at 1, 2^31 and 2^32 - 1 of 2^32, three seeds, and what its search for the bound found) through the")
    print("  library's delay_line in fixed point and in double: the largest |fixed - double| in the last bit.")
    cases = os.path.join(work, "rest_cases.txt")
    mine = os.path.join(work, "rest.model")
    theirs = os.path.join(work, "rest.library")
    start([sys.executable, MODEL, "rest-cases", cases], mine, mine + ".err").wait()
    start([os.path.join(BIN, "library"), "rest", cases], theirs, theirs + ".err").wait()
    a, b = lines_of(mine), lines_of(theirs)
    off = sum(1 for x, y in zip(a, b) if x.rsplit(" ", 1)[0] != y.rsplit(" ", 1)[0]
              or abs(float(x.rsplit(" ", 1)[1]) - float(y.rsplit(" ", 1)[1])) > 2e-6) + abs(len(a) - len(b))
    print("  %d cases: %d differ by more than 2e-6 of the last bit; %d lines are not the same text"
          % (len(a), off, sum(1 for x, y in zip(a, b) if x != y)))
    most = {}
    for line in b:
        fmt, read, _, e = line.split(" ")
        most[(fmt, read)] = max(most.get((fmt, read), 0.0), float(e))
    print("  the library's largest by format and read, noise and the search's inputs together: %s"
          % ", ".join("%s %s %.6f" % (fmt, read, e) for (fmt, read), e in sorted(most.items())))
    for line in b[len(b) - 3:]:
        print("    the search's input, through the library: %s" % line)
    if off or not a:
        fail("the library's delay_line against the model's read at rest")
    print()

    if failures:
        print("# %d THINGS DIFFER THAT SHOULD NOT:" % len(failures))
        for f in failures:
            print("#   %s" % f)
        return 1
    print("# Nothing differs that should not: the two programs print the same digest and the same states for every")
    print("# scenario, the same line for every case of the search, and the same sizes; wherever the library's")
    print("# step stays inside int64 a tap's read point is the library's feedback_delay's on every frame; with")
    print("# held_step.patch applied the stage's is the held tap's on every frame, those chains included; and the")
    print("# library's own double glide and its delay_line print what the model's transcriptions of them print.")
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: agree.py BIN OUT")
    BIN = os.path.abspath(sys.argv[1])
    OUT = os.path.abspath(sys.argv[2])
    sys.exit(main())
