#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's checks for the audit of docs/design/oscillator.md
(docs/audits/2026-12-10-oscillator-design.md), over the design and the sketch at 940df07.

Each section re-runs what a reviewer reported, and the audit's record quotes its lines. The C++
programs are audit/*.cpp, each one file against the skeleton and the library as it stands. The
skeleton, the model and the counts they read are the ones that were audited, kept in as_audited/
(oscillator_sketch.h, model.py and counts_<key>.json at 940df07), so that this still prints what
the record quotes now that the sketch beside it is revised. Three files there are the contract reviewer's and not the lead's, kept as they were
run and said to be so where the record uses them, each a patch of the library's include/:
prototype_generators.patch (the three generator files of the second control audit's prototype),
shape_a.patch (that shape with 3.1's five refusals written) and shape_b.patch (emit's and inject's
run from a base chosen by the generator's list). Throwaway evidence, as model.py is.

    cmake -S docs/sketches/oscillator -B build-oscillator -DCMAKE_BUILD_TYPE=Release && cmake --build build-oscillator -j4
    python3 docs/sketches/oscillator/audit_checks.py            # every section, about forty seconds
    python3 docs/sketches/oscillator/audit_checks.py held       # one of the names in SECTIONS

`shapes` wants `patch`, and `fixed` numpy; each says what it skipped.
"""

import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
AUDITED = os.path.join(HERE, "as_audited")
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", ".."))
BUILD = os.environ.get("CATENAE_OSCILLATOR_BUILD", os.path.join(ROOT, "build-oscillator"))
TMP = tempfile.mkdtemp(prefix="oscillator-audit-")
GENERATED = os.path.join(BUILD, "catenae", "generated", "include")
STD = ["-std=c++17", "-ffp-contract=off", "-fno-exceptions", "-fno-rtti"]
INCLUDE = ["-I" + os.path.join(ROOT, "include"), "-I" + GENERATED, "-I" + AUDITED]
LINK = [os.path.join(BUILD, "catenae", "CMakeFiles", "catenae_trap_handler.dir", "src", "handler", "trap.cpp.o"),
        os.path.join(BUILD, "catenae", "libcatenae.a")]


def source(name):
    return os.path.join(HERE, "audit", name + ".cpp")


def run_cpp(name, more=(), compiler="g++", args=()):
    """Build audit/<name>.cpp against the skeleton and the library, run it, print what it prints."""
    out = os.path.join(TMP, name)
    cmd = [compiler] + STD + ["-O2"] + list(more) + INCLUDE + [source(name)] + LINK + ["-o", out]
    done = subprocess.run(cmd, capture_output=True, text=True)
    if done.returncode != 0:
        print("  does not compile:", (done.stderr.splitlines() or ["?"])[0])
        return
    print(subprocess.run([out] + list(args), capture_output=True, text=True).stdout, end="")


def compiles(name, more=(), compiler="g++"):
    """Whether audit/<name>.cpp compiles with these definitions, and the first error where not."""
    cmd = [compiler] + STD + ["-fsyntax-only"] + INCLUDE + list(more) + [source(name)]
    done = subprocess.run(cmd, capture_output=True, text=True)
    if done.returncode == 0:
        return "compiles"
    errors = [line for line in done.stderr.splitlines() if "error" in line]
    return "does not compile: " + (errors[0].split("error: ", 1)[-1] if errors else "?")


def held():
    """The held form from a reset against generate at the control's rest value (CAT-STAGE-021)."""
    run_cpp("held_rest")


def tone():
    """The free sine against tone at and past the ends of the design's range."""
    run_cpp("tone_edge")


def snippets():
    """3.2's and 4.7's forms against the library as pull request 83 leaves it."""
    for case, what in ((1, "chain(name<lead>(emit{...})) called with process"),
                       (2, "3.2 as written, name<lead>(emit{...}) called with process"),
                       (3, "4.7 as written, emit{...} called with process")):
        print("  %-58s %s" % (what + ":", compiles("snippets", ["-DCASE=%d" % case])))


def counts(key):
    with open(os.path.join(AUDITED, "counts_%s.json" % key)) as f:
        return json.load(f)


def stop6():
    """Section 10's sixth stop: a free shape's frame against tone's, from the committed counts."""
    frames, low, high = 64.0, 440.0, 7040.0
    pairs = (("saw, a constant design", "saw_free", "saw_free_high", "tone"),
             ("saw, a design made at run time", "saw_free_rt", "saw_free_high_rt", "tone_rt"),
             ("saw, its loop chosen, at run time", "saw_loops_rt", "saw_loops_high_rt", "tone_rt"),
             ("pulse, a constant design", "pulse_free", "pulse_free_high", "tone"))
    print("  instructions a stereo frame (Hexagon: packets) at 440 Hz and at 7040 Hz, tone's, and the")
    print("  frequency at which the shape's passes tone's, the cost taken as linear in the edges a frame:")
    for key in ("m4-softfp", "m4f", "m33", "m55", "hexagon"):
        c = counts(key)
        for what, a, b, t in pairs:
            at_low, at_high, ref = c[a]["mean"] / frames, c[b]["mean"] / frames, c[t]["mean"] / frames
            slope = (at_high - at_low) / (high - low)
            crosses = low + (ref - at_low) / slope
            where = ("passes tone's at %.0f Hz" % crosses if low < crosses < 24000.0
                     else "under tone's to 24 kHz" if crosses >= 24000.0 else "over tone's at every frequency")
            print("    %-10s %-34s %7.1f %7.1f   tone %7.1f   %s" % (key, what, at_low, at_high, ref, where))


def twice():
    """4.5's chain: the largest sample out of a decimator by 2, and the decimators' gain near 28 kHz."""
    run_cpp("twice_peak")


def sine():
    """4.8's synced sine before the clamp: the reviewer's closed form, built, and a grid."""
    run_cpp("sine_sync")


def fraction_held():
    """A copy of the skeleton whose edge in a restarted frame has its fraction held to 1."""
    with open(os.path.join(AUDITED, "oscillator_sketch.h")) as f:
        text = f.read()
    text, count = re.subn(r"correct\(p, (after \+ count<S>\([^)]*\) / mag),", r"correct(p, at_most_one(\1),", text)
    helper = ("    /// The audit's: a fraction of a frame held to 1.\n    template <typename S>\n"
              "    constexpr S at_most_one(S d) noexcept {\n        return d > S(1) ? S(1) : d;\n    }\n\n")
    mark = "    /// The edges a move of `delta`"
    assert count == 6 and mark in text
    where = os.path.join(TMP, "held")
    os.makedirs(where, exist_ok=True)
    with open(os.path.join(where, "oscillator_sketch.h"), "w") as f:
        f.write(text.replace(mark, helper + mark, 1))
    return where


def step1():
    """4.4's bound in a restarted frame's first part: on an edge, backwards, restarted."""
    print("  the skeleton as it was audited:")
    run_cpp("step1")
    print("  the same with the six fractions of edges() held to 1:")
    run_cpp("step1", ["-I" + fraction_held()])


def phasor():
    """4.6's synced oscillator on a phasor of its own design against itself free, by frequency."""
    run_cpp("phasor_free")


def small():
    """What the skeleton does against the design's words: five small cases."""
    run_cpp("small")


def fixed():
    """Section 6's integer kernel against the double one, at increments that are not the model's."""
    sys.path.insert(0, AUDITED)
    import numpy as np
    import model
    q30 = float(1 << 30)
    cases = (("the model's 2403 x 2^16", 2403 << 16), ("2403 x 2^16 + 0xFFFF", (2403 << 16) + 0xFFFF),
             ("0x8000FFFF >> 4", 0x8000FFFF >> 4), ("440 Hz of 48 kHz", round(440.0 / 48000.0 * model.ONE)),
             ("1000 Hz of 48 kHz", round(1000.0 / 48000.0 * model.ONE)), ("5000 Hz of 44.1 kHz", round(5000.0 / 44100.0 * model.ONE)))
    print("  the largest difference from the double kernel, in q15 steps, over %d frames, fractions of 16 bits:" % model.N)
    for name, inc in cases:
        incs = np.full(2 * model.N, inc, dtype=np.int64)
        row = []
        for shape in ("saw", "pulse", "triangle"):
            r = model.rows(shape)
            y64 = model.kernel_run(r, incs)[model.N:]
            yq = model.kernel_fixed(r, incs, fraction_bits=16)[model.N:]
            row.append(float(np.max(np.abs(yq / q30 - y64))) * 32768.0)
        print("    %-24s saw %.2f  pulse %.2f  triangle %.2f" % ((name,) + tuple(row)))


def amended(patch_name):
    """A copy of include/ with one of audit/*.patch applied, or untouched: the directory to include."""
    where = os.path.join(TMP, patch_name or "as_built")
    if not os.path.isdir(where):
        shutil.copytree(os.path.join(ROOT, "include"), os.path.join(where, "include"))
        if patch_name:
            with open(os.path.join(HERE, "audit", patch_name + ".patch")) as f:
                done = subprocess.run(["patch", "-p1", "-s", "-d", where], stdin=f, capture_output=True, text=True)
            if done.returncode != 0:
                sys.exit("audit/%s.patch does not apply: %s" % (patch_name, done.stdout + done.stderr))
    return os.path.join(where, "include")


SHAPES = ((None, "the headers as built"),
          ("prototype_generators", "the second control audit's prototype, its three generator files"),
          ("shape_a", "the contract reviewer's shape A: that prototype with 3.1's five refusals"),
          ("shape_b", "the contract reviewer's shape B: emit's run from a base chosen by the list"))


def shapes():
    """3.1's refusals and 3.2's "today's type", against the prototype and the reviewer's two shapes."""
    if shutil.which("patch") is None:
        print("  skipped: no patch")
        return
    cases = ((0, "no defect"), (1, "controls is not a list"), (2, "controls lists a plain port"),
             (3, "a generate of two, not noexcept, beside the list"), (4, "a generate of two, noexcept, beside the list"),
             (5, "no generate_held"))
    for patch_name, what in SHAPES:
        print("  %s:" % what)
        include = ["-I" + amended(patch_name)]
        run_cpp("members", include)
        if patch_name is None:
            continue
        for case, defect in cases:
            cmd = ["g++"] + STD + ["-fsyntax-only", "-DCASE=%d" % case] + include + INCLUDE + [source("refusals")]
            done = subprocess.run(cmd, capture_output=True, text=True)
            errors = [line.split("error: ", 1)[1] for line in done.stderr.splitlines() if "error: " in line]
            said = [e for e in errors if "catenae:" in e]
            verdict = ("compiles" if done.returncode == 0
                       else "%d error%s, %s" % (len(errors), "" if len(errors) == 1 else "s",
                                                 said[0].split("static assertion failed: ", 1)[-1] if said else "none of them catenae's"))
            print("    %-50s %s" % (defect + ":", verdict))


SECTIONS = {
    "held": held,
    "tone": tone,
    "snippets": snippets,
    "stop6": stop6,
    "twice": twice,
    "sine": sine,
    "step1": step1,
    "phasor": phasor,
    "small": small,
    "fixed": fixed,
    "shapes": shapes,
}


def main():
    names = sys.argv[1:] or list(SECTIONS)
    for name in names:
        if name not in SECTIONS:
            sys.exit("no section %r: one of %s" % (name, ", ".join(SECTIONS)))
        print("== %s: %s" % (name, SECTIONS[name].__doc__.strip()))
        SECTIONS[name]()
        print()


if __name__ == "__main__":
    main()
