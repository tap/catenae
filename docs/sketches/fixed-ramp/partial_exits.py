#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Find the loops of a Hexagon build that clang 22.1.8's hardware-loop pass can count wrongly (R14).

Compiles each source of the build's compile_commands.json again by its own command, to LLVM's
optimised intermediate code, and looks for a loop unrolled by k, a power of two, whose latch
compares its index plus k for equality with a bound that an earlier exit compares the index plus
j with, 0 < j < k. Such a loop may end j into its body, and the pass counts its bound over k,
rounded down. A loop it names is a candidate: the pass may leave it alone, or its bound may
always be a multiple of k.

  partial_exits.py BUILD_DIR [--jobs N] [--only TEXT] [-- extra compiler options]

The link tests' second builds of the core (tests/link) and GoogleTest are left out.
"""
import argparse
import concurrent.futures
import json
import pathlib
import re
import shlex
import subprocess
import tempfile

POWERS = (2, 4, 8, 16, 32)
STEP = re.compile(r"\s+(%\S+) = (?:add|or)(?: \w+)* i\d+ (%\S+), (\d+)\s*$")
PHI = re.compile(r"\s+(%\S+) = phi ")
EQUAL = re.compile(r"\s+%\S+ = icmp (?:samesign )?(?:eq|ne) i\d+ (%\S+), (\S+)$")


def functions(text):
    """Each function's name and its lines."""
    name, body = None, []
    for line in text.splitlines():
        if line.startswith("define"):
            name, body = re.search(r'@("[^"]+"|[^"(]+)\(', line).group(1), []
        elif line.startswith("}") and name:
            yield name, body
            name = None
        elif name:
            body.append(line)


def candidates(text):
    """(function, k) for each loop of the shape above."""
    found = set()
    for name, body in functions(text):
        phis = {m.group(1) for m in map(PHI.match, body) if m}
        steps = {m.group(1): (m.group(2), int(m.group(3))) for m in map(STEP.match, body) if m and m.group(2) in phis}
        tests = [(steps[m.group(1)], m.group(2)) for m in map(EQUAL.match, body) if m and m.group(1) in steps]
        latch = {}
        for line in body:
            m = PHI.match(line)
            for value in re.findall(r"\[ (%\S+), ", line) if m else ():
                if value in steps and steps[value][0] == m.group(1):
                    latch[m.group(1)] = steps[value][1]
        for (index, k), bound in tests:
            if k in POWERS and latch.get(index) == k:
                if any(i == index and 0 < j < k and b == bound for (i, j), b in tests):
                    found.add((name, k))
    return sorted(found)


def commands(build, only):
    """One (file, directory, command) for each different compilation of catenae's own sources."""
    seen = {}
    for entry in json.loads((build / "compile_commands.json").read_text()):
        words = shlex.split(entry["command"])
        at = words.index("-o")
        output = words[at + 1]
        if "_deps" in entry["file"] or "tests/link" in entry["directory"] + output or only not in entry["file"]:
            continue
        words = [w for w in words[:at] + words[at + 2:] if w != "-Werror"]
        seen[tuple(words)] = (entry["file"], entry["directory"], words)
    return sorted(seen.values())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("build", type=pathlib.Path)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--only", default="", help="sources whose path holds this")
    parser.add_argument("extra", nargs="*", help="options added to each command, after --")
    args = parser.parse_args()

    def one(command):
        source, directory, words = command
        with tempfile.TemporaryDirectory() as scratch:
            out = pathlib.Path(scratch) / "out.ll"
            subprocess.run(words + ["-w", "-S", "-emit-llvm", "-o", str(out)] + args.extra, cwd=directory, check=True)
            return source, candidates(out.read_text(errors="replace"))

    work = commands(args.build, args.only)
    places = 0
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        for source, found in pool.map(one, work):
            for name, k in found:
                places += 1
                print(f"{source}: by {k}, in {name[:160]}", flush=True)
    print(f"{len(work)} compilations, {places} candidate loops")


if __name__ == "__main__":
    main()
