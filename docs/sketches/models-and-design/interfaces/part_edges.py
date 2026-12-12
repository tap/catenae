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
# A function's definition: a line whose return type stands before the name and its parenthesis
# (the house layout writes both on one line); the line is not a statement that calls it.
DEFINITION = re.compile(r"(?m)^(?!\s*(?:return|if|while|for|else|case|using|typedef)\b)"
                        r"[^\n;=(){}]*?[\w>&*]\s+(\w+)\s*\(")
DETAIL_CALL = re.compile(r"\bdetail::(\w+)\s*(?:<[^;(){}]*>)?\s*\(")
# A detail namespace's body, as the house layout writes it: opened at the margin, its contents
# indented, and closed by the first brace at the margin (comments are already stripped).
DETAIL_BODY = re.compile(r"(?ms)^namespace detail \{\n(.*?)^\}[ \t]*$")
OPERATION_KINDS = ("ActionUsage", "CalculationUsage")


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
    # A refinement that owns nothing (a binding of its class template's argument, as `svf`'s
    # `Control` is bound) is its general's code, the specialization being in that header: what it
    # declares and performs is counted as the general's, since a file cannot tell the two apart.
    home = {}
    for e in m.of("PartDefinition"):
        part, todo, seen = m.q(e["@id"]), list(m.generals(e["@id"])), set()
        while part not in files_of and part not in home and todo:
            g = todo.pop(0)
            if g in seen:
                continue
            seen.add(g)
            if m.q(g) in files_of and m.q(g).split("::")[0] == part.split("::")[0]:
                home[part] = m.q(g)
            todo += m.generals(g)

    code = collections.defaultdict(set)
    for part, files in files_of.items():
        for f in files:
            for target in includes(root, f)[0]:
                other = owner.get(target)
                if other and other != part and other.split("::")[0] == part.split("::")[0]:
                    code[part].add(other)

    declared, calls, unresolved, own_ops = collections.defaultdict(set), [], [], collections.defaultdict(set)
    for e in m.of("PartDefinition"):
        part = m.q(e["@id"])
        part = home.get(part, part)
        for _, c in m.children(e["@id"]):
            if c.get("@type") in ("PartUsage", "ReferenceUsage") and c.get("isReference"):
                t = m.q(m.typing(c["@id"]))
                if t.split("::")[0] == part.split("::")[0]:
                    declared[part].add(home.get(t, t))
            if c.get("@type") not in OPERATION_KINDS:
                continue
            own_ops[part].add(m.name(c))
            for _, p in m.children(c["@id"]):
                if p.get("@type") != "PerformActionUsage":
                    continue
                target = m.by_id.get(m.referenced(p["@id"]) or "")
                chain = [ident(x) for x in (target or {}).get("chainingFeature") or []]
                if target is None or len(chain) not in (0, 2):
                    unresolved.append((part, m.name(c), "the performed feature resolves to no action"))
                    continue
                if len(chain) == 2:
                    callee, name = m.q(m.typing(chain[0])), m.name(m.by_id.get(chain[1], {}))
                    callee = home.get(callee, callee)
                else:
                    callee, name = m.q(target["@id"]).rsplit("::", 1)[0], m.name(target)
                callee = home.get(callee, callee)
                if callee == "?" or not name:
                    unresolved.append((part, m.name(c), "the callee's part or operation is not named"))
                    continue
                calls.append((part, m.name(c), callee, name))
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
    missing = sum(len(code[p] - declared[p]) for p in rest)
    print(f"slice: {len(files_of)} parts own files; part-level include edges within a package: "
          f"{n_layer} in the contract layer ({len(layer)} parts), {n_code} in the families "
          f"({len(rest)} parts), {n_decl} declared there (ref part or dependency), {missing} not "
          f"declared, which is free within a family")
    bad = 0
    for p in rest:
        for q in sorted(declared[p] - code[p]):
            how = "reaches its file through another include" if q in reached[p] else "reaches none of its files"
            print(f"  declared, not included directly: {p} -> {q} ({how})")
            if q not in reached[p]:
                print(f"  FAIL: {p} declares {q} and reaches none of its files")
                bad += 1
    cycles = tarjan({p: set(v) for p, v in code.items()} | {p: set(v) for p, v in declared.items() if p not in code})
    print(f"  cycles among the slice's parts, reported and not failed: {cycles or 'none'}")

    for part, action, why in unresolved:
        print(f"  FAIL: {part}.{action} has a perform the reader cannot resolve: {why}")
        bad += 1
    defines: dict[str, set[str]] = collections.defaultdict(set)
    for f, part in owner.items():
        for name in DEFINITION.findall(code_of(root / f)):
            defines[name].add(part)
    performed = {(p, callee, name) for p, _, callee, name in calls}
    own = [c for c in calls if c[2] == c[0]]
    across = [c for c in calls if c[2] != c[0]]
    print(f"slice: {len(calls)} performs, {len(own)} of a part's own function and {len(across)} "
          f"into another part")
    blind = 0
    for part, action, callee, name in calls:
        mine = files_of.get(part, [])
        text = "".join(code_of(root / f) for f in mine)
        named = re.search(rf"\b{re.escape(name)}\b", text) is not None
        if callee == part:
            ok = named and name in own_ops[part]
            print(f"  {'ok' if ok else 'FAIL'}: {part}.{action} performs its own {name}: "
                  f"{'named' if named else 'NOT NAMED'} in its code")
            bad += not ok
            continue
        # The name search cannot fail where the caller's own code defines a function of the same
        # name or the caller has an operation of that name: its text holds the name either way.
        if part in defines.get(name, set()) or name in own_ops[part]:
            blind += 1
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
    print(f"  limit: {blind} of the {len(across)} performs into another part name an operation the "
          f"caller's own code or model also names, so the name search cannot fail for them")

    counts, outside = collections.Counter(), set()
    for part, files in sorted(files_of.items()):
        if part.split("::")[0] == LAYER:
            continue
        text = "".join(code_of(root / f) for f in files)
        for name in sorted(set(DETAIL_CALL.findall(text))):
            where = defines.get(name, set())
            if not where:
                counts["outside the slice"] += 1
                outside.add(name)
            elif part in where:
                counts["its own"] += 1
            elif any(w.split("::")[0] == LAYER for w in where):
                # A name the contract layer defines is the layer's: a variable initialised with
                # parentheses reads as a definition too (`span<...> made(...)` in svf_design.cpp).
                counts["the contract layer's, exempt"] += 1
            else:
                counts["another part's"] += 1
                if not any((part, w, name) in performed for w in where):
                    print(f"  FAIL: {part} calls detail::{name}, which "
                          f"{' and '.join(sorted(where))} defines, and performs it nowhere")
                    bad += 1
    detail_defines: dict[str, set[str]] = collections.defaultdict(set)
    for f, part in owner.items():
        for body in DETAIL_BODY.findall(code_of(root / f)):
            for name in DEFINITION.findall(body):
                detail_defines[name].add(part)
    unqualified = 0
    for part, files in sorted(files_of.items()):
        if part.split("::")[0] == LAYER:
            continue
        texts = [code_of(root / f) for f in files]
        # Code inside a detail namespace, and code after a using-declaration or -directive that
        # brings a detail name into scope.
        bodies = "".join(b for t in texts for b in DETAIL_BODY.findall(t))
        bodies += "".join(t for t in texts if re.search(r"\busing\s+(?:namespace\s+)?detail\b", t))
        for name, where in sorted(detail_defines.items()):
            others = {w for w in where if w != part and w.split("::")[0] != LAYER}
            if not others or part in where:
                continue
            # A name the contract layer defines is the layer's, as above: `made`, public since D64's
            # merge, against a variable of that name initialised in svf_design.cpp's detail code.
            if any(w.split("::")[0] == LAYER for w in defines.get(name, ())):
                continue
            if re.search(rf"(?<![\w.:>]){re.escape(name)}\s*(?:<[^;(){{}}]*>)?\s*\(", bodies):
                unqualified += 1
                if not any((part, w, name) in performed for w in others):
                    print(f"  FAIL: {part} calls {name}, which {' and '.join(sorted(others))} defines in "
                          f"its detail namespace, unqualified, and performs it nowhere")
                    bad += 1
    print(f"slice: {unqualified} calls into another part's detail namespace, unqualified, by name, from a "
          f"detail namespace or after a using of detail (a name the caller also defines is not searched)")
    print("slice: detail:: functions called, by where the name is defined: "
          + ", ".join(f"{n} {k}" for k, n in sorted(counts.items()))
          + (f" ({', '.join(sorted(outside))})" if outside else ""))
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
            if target == "include/catenae/config.h":
                target = "include/catenae/compiler.h"  # generated from tools/config/config.h.in, owned with it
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
