#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The stack of crossover_design::from_spec() by shape, from GCC's call graphs (stack.sh writes them).

  stack.py COMPILER SECTIONS GRAPH.ci...

COMPILER is the line that names it. SECTIONS is `nm -S`'s of an array path_BANDS_ORDER a shape, whose
size is the sections of that shape's longest path. Each .ci is what -fcallgraph-info=su writes: a node a
function, with the bytes of its frame where it is compiled there, and an edge a call. A function that
calls itself, a frame whose size GCC does not know and a shape with no from_spec() of its own stop it.
"""

import re
import sys


def read(paths):
    """Every function's (name, frame), the frame None where it is compiled in none of the files, and its calls."""
    names, frames, calls = {}, {}, {}
    for path in paths:
        for line in open(path, encoding="utf-8"):
            node = re.match(r'node: \{ title: "([^"]*)" label: "([^"]*)"', line)
            edge = re.match(r'edge: \{ sourcename: "([^"]*)" targetname: "([^"]*)"', line)
            if node:
                title, label = node.groups()
                names[title] = label.split("\\n")[0]
                frame = re.search(r"\\n(\d+) bytes \((\w+)\)", label)
                if frame:
                    if frame.group(2) != "static":
                        sys.exit(f"stack.py: a frame that is not static: {label}")
                    frames[title] = int(frame.group(1))
            elif edge:
                calls.setdefault(edge.group(1), set()).add(edge.group(2))
    return names, frames, calls


def deepest(title, frames, calls, over=()):
    """The bytes of the deepest chain of frames from this function down, and the chain."""
    if title in over:
        sys.exit(f"stack.py: {title} calls itself")
    if title not in frames:
        return 0, []
    under = [deepest(to, frames, calls, (*over, title)) for to in sorted(calls.get(title, ()))]
    most = max(under, default=(0, []), key=lambda chain: chain[0])
    return frames[title] + most[0], [title, *most[1]]


def main():
    compiler, sections, *graphs = sys.argv[1:]
    longest = {}
    for line in open(sections, encoding="utf-8"):
        found = re.match(r"\w+ (\w+) \w path_(\d+)_(\d+)$", line.strip())
        if found:
            longest[found.group(2), found.group(3)] = int(found.group(1), 16)
    names, frames, calls = read(graphs)
    print(f"== {compiler}, Cortex-M4F, -Os")
    print("from_spec(), by shape: the sections of its longest path, its own frame, and the whole call's, which is that")
    print("frame and the deepest chain of frames under it; bytes")
    chains, reached, shapes = {}, set(), 0
    for title, name in names.items():
        made = re.search(r"\bmade_(float|double)_(\d+)_(\d+)\(", name)
        if not made or title not in frames:
            continue
        makers = [to for to in calls[title] if "::from_spec(" in names[to] and to in frames]
        if len(makers) != 1:
            sys.exit(f"stack.py: {name} calls {len(makers)} functions named from_spec()")
        whole, chain = deepest(makers[0], frames, calls)
        kind, bands, order = made.groups()
        path = longest[bands, order]
        if frames[makers[0]] < path * (44 if kind == "float" else 88):
            sys.exit(f"stack.py: {name}: a frame of {frames[makers[0]]} bytes does not hold its path's sections")
        print(f"  {kind:6} {bands:>2} bands, order {order:>2}: {path:2} sections {frames[makers[0]]:5} {whole:5}")
        chains.setdefault((kind, tuple(chain[1:])), None)
        shapes += 1
        walk = [makers[0]]
        while walk:
            for to in calls.get(walk.pop(), ()):
                if to not in reached:
                    reached.add(to)
                    walk.append(to)
    print("The deepest chain under it, compiled once a type")
    for kind, chain in chains:
        print(f"  {kind}: {sum(frames[to] for to in chain)} bytes")
        for to in chain:
            print(f"    {frames[to]:5}  {names[to]}")
    outside = {re.sub(r"\(.*", "", names[to]).split()[-1] for to in reached if to not in frames}
    outside = sorted(name.replace("__builtin_", "") for name in outside)
    print("Called and compiled elsewhere, in no figure: " + ", ".join(outside))
    if not shapes:
        sys.exit("stack.py: no shape")


if __name__ == "__main__":
    main()
