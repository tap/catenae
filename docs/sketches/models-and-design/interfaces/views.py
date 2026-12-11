#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The amendment's three views of the drafted model, drawn by PlantUML (throwaway).

    python3 views.py EXPORT LIBRARY_REFERENCES OUT_DIR

EXPORT and LIBRARY_REFERENCES are as generate.py takes them. It writes into OUT_DIR, as PlantUML
sources and SVG drawn by the jar CATENAE_PLANTUML names, in check_model.py's style:
- interfaces: the contract layer's operations, each with what it takes and gives, and biquad,
  its designer, handoff and mailbox with their template parameters and the operations each
  declares or redefines;
- calls: which part's operation calls which other part's, from the `perform`s, and the include
  dependencies declared between parts;
- handoff_threads and redesign_across_threads: each interaction as a sequence, each message the
  operation it calls, with what it takes and gives and the requirements that pin it.
It reads the export through check_model.py's reader and generate.py's, so what it draws is what
the export carries. It is the amendment's evidence, not the views PR 4 would add.
"""
import json
import os
import pathlib
import subprocess
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[4] / "scripts"))
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from check_model import PUML_HEAD, Facts, ident, puml_name  # noqa: E402
from generate import Generator  # noqa: E402

CONTRACT = ["CatenaeContracts::Stage", "CatenaeContracts::RestsAtZero", "CatenaeContracts::Designed",
            "CatenaeContracts::MadeByDesigner", "CatenaeContracts::Designer", "CatenaeContracts::Junction",
            "CatenaeContracts::Mailbox"]
FAMILY = ["RecursiveFilters::Biquad", "RecursiveFilters::BiquadDesign", "ThreadsAndClocks::Handoff",
          "ThreadsAndClocks::Mailbox"]


def short(q: str) -> str:
    return q.split("::")[-1]


def signature(g: Generator, action: dict) -> str:
    m = g.m
    name = m.name(action) or m.name(m.by_id.get(g.redefined(action["@id"]) or "", {}))
    d = g.action_def(action["@id"])
    params = ", ".join(f"{dr} {n} : {short(t)}" for n, dr, t in g.parameters(d))
    mutating = " «mutating»" if "Mutating" in m.metadata(d) else ""
    return f"{name}({params}){mutating}"


def interfaces(g: Generator) -> str:
    m = g.m
    lines = [PUML_HEAD, "skinparam classAttributeIconSize 0\nhide circle\n"]
    for q in CONTRACT + FAMILY:
        i = g.by_q[q]
        attributes = g.owned(i, "AttributeUsage")
        if q in FAMILY:
            params = ", ".join(f"{m.name(a)} : {short(g.type_name(a['@id']) or 'any')}" for a in attributes)
            head = f'class "{short(q)}<{params}>" as {puml_name(q)} <<{q.split("::")[0]}>>'
            fields = []
        else:
            head = f'abstract class "{short(q)}" as {puml_name(q)} <<contract>>'
            fields = [f"  {{static}} {m.name(a)} : {short(g.type_name(a['@id']) or 'any')}\n" for a in attributes]
        methods = []
        for a in g.owned(i, "ActionUsage"):
            if q in FAMILY and not (g.redefined(a["@id"]) or m.name(a)):
                continue
            mark = " {redefines}" if q in FAMILY and g.redefined(a["@id"]) else ""
            methods.append(f"  {signature(g, a)}{mark}\n")
        lines.append(f"{head} {{\n{''.join(fields)}{''.join(methods)}}}\n")
    for q in FAMILY:
        for x in m.generals(g.by_q[q]):
            if m.q(x) in CONTRACT:
                lines.append(f"{puml_name(m.q(x))} <|-- {puml_name(q)}\n")
    return "".join(lines) + "@enduml\n"


def calls(g: Generator) -> str:
    m = g.m
    edges: dict[tuple[str, str], list[str]] = {}
    for e in m.of("PartDefinition"):
        part = m.q(e["@id"])
        for _, a in m.children(e["@id"]):
            if a.get("@type") != "ActionUsage":
                continue
            name = m.name(a) or m.name(m.by_id.get(g.redefined(a["@id"]) or "", {}))
            for _, p in m.children(a["@id"]):
                if p.get("@type") != "PerformActionUsage":
                    continue
                chain = [ident(x) for x in (m.by_id.get(m.referenced(p["@id"]), {}).get("chainingFeature") or [])]
                if len(chain) == 2:
                    callee = m.q(m.typing(chain[0]))
                    edges.setdefault((part, callee), []).append(f"{name} → {m.name(m.by_id.get(chain[1], {}))}")
    depends = []
    for d in m.of("Dependency"):
        for a in d.get("client") or []:
            for b in d.get("supplier") or []:
                qa, qb = m.q(ident(a)), m.q(ident(b))
                if qa.count("::") == 1 and qa.split("::")[0] == qb.split("::")[0]:
                    depends.append((qa, qb))
    nodes = sorted({x for pair in list(edges) + depends for x in pair})
    lines = [PUML_HEAD, "left to right direction\n"]
    for package in sorted({n.split("::")[0] for n in nodes}):
        lines.append(f'package "{package}" {{\n')
        lines += [f'  rectangle "{short(n)}" as {puml_name(n)}\n' for n in nodes if n.split("::")[0] == package]
        lines.append("}\n")
    for (a, b), labels in edges.items():
        label = "\\n".join(labels)
        lines.append(f"{puml_name(a)} --> {puml_name(b)} : {label}\n")
    for a, b in depends:
        if (a, b) not in edges:
            lines.append(f"{puml_name(a)} ..> {puml_name(b)} : includes\n")
    return "".join(lines) + "@enduml\n"


def sequences(g: Generator, facts: Facts) -> dict[str, str]:
    m = g.m
    out: dict[str, list[str]] = {}
    ends: dict[str, dict[str, str]] = {}
    for msg in facts.messages:
        occurrence = msg["name"].rsplit("::", 1)[0]
        for end, part in zip((msg["from"], msg["to"]), msg["parts"]):
            ends.setdefault(occurrence, {}).setdefault(str(end), part or "?")
    for occurrence, lifelines in ends.items():
        out[occurrence] = [PUML_HEAD] + [f'participant "{e} : {short(p)}" as {e}\n' for e, p in lifelines.items()]
    for msg in facts.messages:
        occurrence = msg["name"].rsplit("::", 1)[0]
        d = g.by_q.get(msg["item"] or "")
        params = ", ".join(f"{dr} {n} : {short(t)}" for n, dr, t in g.parameters(d)) if d else "?"
        # The receiver's operation of that action def, by its name in the receiver's contract.
        member = short(msg["item"] or "?")
        receiver = g.by_q.get(msg["parts"][1] or "") if len(msg["parts"]) > 1 else None
        for x in g.lineage(receiver) if receiver else []:
            named = [a for a in g.owned(x, "ActionUsage") if g.action_def(a["@id"]) == d and m.name(a)]
            if named:
                member = m.name(named[0])
                break
        label = "\\n".join([f"{member}({params})", *(msg["pinned"] or [])])
        out[occurrence].append(f"{msg['from']} -> {msg['to']} : {label}\n")
    names = {"HandoffThreads": "handoff_threads", "RedesignAcrossThreads": "redesign_across_threads"}
    return {names.get(short(o), short(o)): "".join(v) + "@enduml\n" for o, v in out.items()}


def main() -> int:
    export, library, out = sys.argv[1:]
    g = Generator(json.loads(pathlib.Path(export).read_text()), json.loads(pathlib.Path(library).read_text()))
    sources = {"interfaces": interfaces(g), "calls": calls(g), **sequences(g, Facts(g.m))}
    target = pathlib.Path(out)
    target.mkdir(parents=True, exist_ok=True)
    for key, text in sources.items():
        (target / f"{key}.puml").write_text(text)
    r = subprocess.run(["java", "-Djava.awt.headless=true", "-jar", os.environ["CATENAE_PLANTUML"], "-tsvg",
                        "-failfast2", *(str(target / f"{k}.puml") for k in sources)], capture_output=True, text=True)
    missing = [k for k in sources if not (target / f"{k}.svg").is_file()]
    if r.returncode or missing:
        print(f"views: PlantUML drew no {', '.join(missing) or 'view'}: {(r.stdout + r.stderr)[-600:]}", file=sys.stderr)
        return 1
    print(f"views: {', '.join(sorted(sources))} drawn into {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
