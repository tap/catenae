#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Part-level dependencies, the draft's declared against the code's includes (throwaway).

    python3 part_edges.py EXPORT MODEL_ROOT

The slice. Each part of the export that owns files (`@Owns`) has its files' quoted includes
resolved as scripts/check_model.py resolves them; an include from one part's file to another's in
the same package is a part-level edge, which the model would declare as a `ref part` (a call) or a
`dependency` (a type used). It prints the code's edges, the declared ones, each missing or stale,
and the cycles. Then each `perform`: the callee's name found in the caller's files, and the
callee's files reached through the caller's includes, directly or not.

The whole library. Each family of docs/sketches/models-and-design/families.py, each public header
a part with a source of its stem, each detail header and each other source a part of its own:
the edges within a family, which a whole model would declare, and the cycles among them.

MODEL_ROOT is the tree the export's paths are relative to (the repository). Evidence for the
amendment to the plan's section 5; nothing builds on it.
"""
import collections
import importlib.util
import json
import pathlib
import re
import sys

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[3] / "scripts"))
from check_model import Model, code_of, ident, includes  # noqa: E402

LAYER = "Contracts"  # the contract layer's family: its edges are counted, and only its cycles held


def tarjan(graph: dict[str, set[str]]) -> list[list[str]]:
    index, low, stack, on, sccs = {}, {}, [], set(), []

    def visit(v):
        index[v] = low[v] = len(index)
        stack.append(v)
        on.add(v)
        for w in sorted(graph.get(v, ())):
            if w not in index:
                visit(w)
                low[v] = min(low[v], low[w])
            elif w in on:
                low[v] = min(low[v], index[w])
        if low[v] == index[v]:
            comp = []
            while True:
                w = stack.pop()
                on.discard(w)
                comp.append(w)
                if w == v:
                    break
            sccs.append(comp)

    for v in sorted(graph):
        if v not in index:
            visit(v)
    return [sorted(c) for c in sccs if len(c) > 1]


def closure(root: pathlib.Path, files: list[str]) -> set[str]:
    seen, todo = set(), list(files)
    while todo:
        f = todo.pop()
        if f in seen:
            continue
        seen.add(f)
        todo += includes(root, f)[0]
    return seen


def slice_edges(m: Model, root: pathlib.Path) -> int:
    owner, files_of = {}, collections.defaultdict(list)
    for e in m.of("PartDefinition"):
        paths = m.metadata(e["@id"]).get("Owns", {}).get("paths") or []
        for p in paths:
            owner[p] = m.q(e["@id"])
            files_of[m.q(e["@id"])].append(p)

    code = collections.defaultdict(set)
    for part, files in files_of.items():
        for f in files:
            for target in includes(root, f)[0]:
                other = owner.get(target)
                if other and other != part and other.split("::")[0] == part.split("::")[0]:
                    code[part].add(other)

    declared, calls = collections.defaultdict(set), []
    for e in m.of("PartDefinition"):
        part = m.q(e["@id"])
        for _, c in m.children(e["@id"]):
            if c.get("@type") in ("PartUsage", "ReferenceUsage") and c.get("isReference"):
                t = m.q(m.typing(c["@id"]))
                if t.split("::")[0] == part.split("::")[0]:
                    declared[part].add(t)
            if c.get("@type") == "ActionUsage":
                for _, p in m.children(c["@id"]):
                    if p.get("@type") == "PerformActionUsage":
                        chain = [ident(x) for x in (m.by_id.get(m.referenced(p["@id"]), {}).get("chainingFeature") or [])]
                        if len(chain) == 2:
                            callee = m.q(m.typing(chain[0]))
                            calls.append((part, m.name(c), callee, m.name(m.by_id.get(chain[1], {}))))
    for d in m.of("Dependency"):
        for a in d.get("client") or []:
            for b in d.get("supplier") or []:
                qa, qb = m.q(ident(a)), m.q(ident(b))
                if "::" in qa and qa.split("::")[0] == qb.split("::")[0]:
                    declared[qa].add(qb)

    reached = collections.defaultdict(set)
    for part, files in files_of.items():
        for f in closure(root, files):
            other = owner.get(f)
            if other and other != part and other.split("::")[0] == part.split("::")[0]:
                reached[part].add(other)

    parts = sorted(set(code) | set(declared))
    layer = [p for p in parts if p.split("::")[0] == LAYER]
    rest = [p for p in parts if p.split("::")[0] != LAYER]
    n_layer = sum(len(code[p]) for p in layer)
    n_code = sum(len(code[p]) for p in rest)
    n_decl = sum(len(declared[p]) for p in rest)
    print(f"slice: {len(files_of)} parts own files; part-level include edges within a package: "
          f"{n_layer} in the contract layer ({len(layer)} parts), {n_code} in the families "
          f"({len(rest)} parts), {n_decl} declared there (ref part or dependency)")
    bad = 0
    for p in rest:
        for q in sorted(code[p] - declared[p]):
            print(f"  missing: {p} includes {q}'s file and declares neither a ref part nor a dependency")
            bad += 1
        for q in sorted(declared[p] - code[p]):
            how = "reaches its file through another include" if q in reached[p] else "reaches none of its files"
            print(f"  declared, not included directly: {p} -> {q} ({how})")
            bad += q not in reached[p]
    cycles = tarjan({p: set(v) for p, v in code.items()})
    print(f"  cycles among the slice's parts: {cycles or 'none'}")

    print(f"slice: {len(calls)} performs")
    for part, action, callee, name in calls:
        mine = files_of.get(part, [])
        text = "".join(code_of(root / f) for f in mine)
        named = re.search(rf"\b{re.escape(name or '?')}\b", text) is not None
        reach = closure(root, mine)
        direct = {t for f in mine for t in includes(root, f)[0]}
        theirs = set(files_of.get(callee, []))
        if callee.startswith("CatenaeContracts::"):
            how, found = "any part of the contract, through a template parameter", True
        else:
            how = "directly" if theirs & direct else ("through another include" if theirs & reach else "not reached")
            found = bool(theirs & reach)
        status = "ok" if named and found else "FAIL"
        bad += status != "ok"
        print(f"  {status}: {part}.{action} performs {callee}.{name}: "
              f"{'named' if named else 'NOT NAMED'} in its code, {how}")
    return bad


def whole_library(root: pathlib.Path) -> None:
    spec = importlib.util.spec_from_file_location("families", HERE.parent / "families.py")
    fam = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(fam)
    part_of, family_of = {}, {}
    for family, names in fam.FAMILIES.items():
        for name in names.split():
            path = fam.path_of(name)
            stem = pathlib.Path(path).stem
            header = f"include/catenae/{stem}.h"
            part = stem if path.startswith("src/") and header in {fam.path_of(n) for n in names.split()} \
                else name
            part_of[path] = part
            family_of[part] = family
    edges = collections.defaultdict(set)
    for path, part in part_of.items():
        if not (root / path).exists():
            continue
        for inc in fam.INCLUDE.findall((root / path).read_text()):
            target = "include/" + inc if inc.startswith("catenae/") else str(pathlib.Path(path).parent / inc)
            other = part_of.get(target)
            if other and other != part and family_of[other] == family_of[part]:
                edges[part].add(other)
    print("whole library, families.py's families (a public header with its source of one stem is a part):")
    total = 0
    for family in fam.FAMILIES:
        members = sorted(p for p, f in family_of.items() if f == family)
        n = sum(len(edges[p]) for p in members)
        total += n
        cycles = tarjan({p: edges[p] for p in members})
        print(f"  {family}: {len(members)} parts, {n} edges within it, cycles: {cycles or 'none'}")
    print(f"  total: {len(family_of)} parts, {total} edges within a family")


def main() -> int:
    export, root = sys.argv[1], pathlib.Path(sys.argv[2])
    bad = slice_edges(Model(json.loads(pathlib.Path(export).read_text())), root)
    whole_library(root)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
