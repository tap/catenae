#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The amendment's three views of the drafted model, drawn by PlantUML (throwaway).

    python3 views.py EXPORT LIBRARY_REFERENCES OUT_DIR

EXPORT and LIBRARY_REFERENCES are as generate.py takes them. It writes into OUT_DIR, as PlantUML
sources and SVG drawn by the jar CATENAE_PLANTUML names, in check_model.py's style:
- interfaces: the contract layer's operations, each with what it takes and gives, and biquad,
  its designer, handoff and mailbox with their template parameters and the operations each
  declares or redefines;
- calls: which part's operation calls which other part's, from the `perform`s, and the
  dependencies declared between parts, drawn as "uses";
- handoff_threads and redesign_across_threads: each interaction as a sequence in an order its
  successions allow (messages.py reads it; one whose order check 9 refuses is refused here), each
  message the receiver's operation, with what it takes and gives, the other threads' messages it
  follows and the requirements that pin it; a message that follows none of another thread's may
  run before or after any of them, which the legend says.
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
from check_model import PUML_HEAD, ident, puml_name  # noqa: E402
from generate import Generator  # noqa: E402
import messages  # noqa: E402

CONTRACT = ["CatenaeContracts::Stage", "CatenaeContracts::RestsAtZero", "CatenaeContracts::Designed",
            "CatenaeContracts::MadeByDesigner", "CatenaeContracts::Designer", "CatenaeContracts::Junction",
            "CatenaeContracts::Mailbox"]
FAMILY = ["RecursiveFilters::Biquad", "RecursiveFilters::BiquadDesign", "ThreadsAndClocks::Handoff",
          "ThreadsAndClocks::Mailbox"]


def short(q: str) -> str:
    return q.split("::")[-1]


def parameters(g: Generator, d: str | None) -> str:
    """A definition's parameters as the view prints them: direction, name and type."""
    m, out = g.m, []
    for rel, c in m.children(d or ""):
        if rel.get("@type") == "ReturnParameterMembership" or c.get("direction"):
            direction = "return" if rel.get("@type") == "ReturnParameterMembership" else c["direction"]
            out.append(f"{direction} {m.name(c)} : {short(g.type_q(c['@id']) or 'any')}")
    return ", ".join(out)


def signature(g: Generator, action: dict) -> str:
    m = g.m
    d = g.defining(action["@id"])
    mutating = " «mutating»" if "Mutating" in g.meta(d) else ""
    static = "{static} " if "Static" in g.meta(d) else ""
    # Check 11 holds a @CallForm operation by its call, not by its exact type: the view says so.
    by_call = " «by its call»" if "CallForm" in g.meta(d) or "CallForm" in g.meta(action["@id"]) else ""
    return f"{static}{g.name_of(action['@id'])}({parameters(g, d)}){mutating}{by_call}"


def interfaces(g: Generator) -> str:
    m = g.m
    lines = [PUML_HEAD, "skinparam classAttributeIconSize 0\nhide circle\n"]
    for q in CONTRACT + FAMILY:
        i = g.by_q[q]
        attributes = g.owned(i, "AttributeUsage")
        if q in FAMILY:
            params = ", ".join(f"{m.name(a)} : {short(g.type_q(a['@id']) or 'any')}" for a in attributes
                               if "TemplateParameter" in g.meta(a["@id"]))
            head = f'class "{short(q)}<{params}>" as {puml_name(q)} <<{q.split("::")[0]}>>'
            fields = []
        else:
            head = f'abstract class "{short(q)}" as {puml_name(q)} <<contract>>'
            fields = [f"  {{static}} {m.name(a)} : {short(g.type_q(a['@id']) or 'any')}\n" for a in attributes]
        methods = []
        for a in g.owned(i, "ActionUsage", "CalculationUsage"):
            if not g.defining(a["@id"]):
                continue  # an operation of the part's own, named for its performs alone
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
            if a.get("@type") not in ("ActionUsage", "CalculationUsage"):
                continue
            name = g.name_of(a["@id"])
            for _, p in m.children(a["@id"]):
                if p.get("@type") != "PerformActionUsage":
                    continue
                target = m.by_id.get(m.referenced(p["@id"]) or "", {})
                chain = [ident(x) for x in target.get("chainingFeature") or []]
                if len(chain) == 2:
                    callee, op = m.q(m.typing(chain[0])), m.name(m.by_id.get(chain[1], {}))
                elif target:
                    callee, op = m.q(target["@id"]).rsplit("::", 1)[0], m.name(target)
                else:
                    continue
                if callee != part:
                    edges.setdefault((part, callee), []).append(f"{name} → {op}")
    uses = []
    for d in m.of("Dependency"):
        for a in d.get("client") or []:
            for b in d.get("supplier") or []:
                qa, qb = m.q(ident(a)), m.q(ident(b))
                if qa.count("::") == 1 and qa.split("::")[0] == qb.split("::")[0]:
                    uses.append((qa, qb))
    nodes = sorted({x for pair in list(edges) + uses for x in pair})
    lines = [PUML_HEAD, "left to right direction\n"]
    for package in sorted({n.split("::")[0] for n in nodes}):
        lines.append(f'package "{package}" {{\n')
        lines += [f'  rectangle "{short(n)}" as {puml_name(n)}\n' for n in nodes if n.split("::")[0] == package]
        lines.append("}\n")
    for (a, b), labels in edges.items():
        label = "\\n".join(labels)
        lines.append(f"{puml_name(a)} --> {puml_name(b)} : {label}\n")
    for a, b in uses:
        if (a, b) not in edges:
            lines.append(f"{puml_name(a)} ..> {puml_name(b)} : uses\n")
    return "".join(lines) + "@enduml\n"


def sequences(g: Generator) -> dict[str, str]:
    """Each interaction in an order its successions allow; one check 9 refuses is refused."""
    interactions, _, _ = messages.read(g.m)
    out = {}
    for it in interactions:
        if not it["ordered"]:
            raise SystemExit(f"views: {it['name']}'s messages are not ordered as check 9 asks")
        lines = [PUML_HEAD]
        seen = {}
        for msg in it["messages"]:
            for who, kind in ((msg["from"], "Thread"), (msg["to"], short(msg["to_type"]))):
                if who not in seen:
                    seen[who] = puml_name(who).replace(".", "_")
                    lines.append(f'participant "{who} : {kind}" as {seen[who]}\n')
        for msg in it["messages"]:
            follows = [f"after {', '.join(msg['after'])}"] if msg["after"] else []
            label = "\\n".join([f"{msg['operation']}({parameters(g, msg['definition'])})", *follows, *msg["pinned"]])
            lines.append(f"{seen[msg['from']]} -> {seen[msg['to']]} : {label}\n")
        lines.append("legend bottom\nEach thread's messages run top to bottom. Between threads a message\n"
                     "follows only those it names after; any other may run before or after it.\nendlegend\n")
        out[it["name"]] = "".join(lines) + "@enduml\n"
    names = {"HandoffThreads": "handoff_threads", "RedesignAcrossThreads": "redesign_across_threads"}
    return {names.get(short(o), short(o)): v for o, v in out.items()}


def main() -> int:
    export, library, out = sys.argv[1:]
    g = Generator(json.loads(pathlib.Path(export).read_text()), json.loads(pathlib.Path(library).read_text()))
    sources = {"interfaces": interfaces(g), "calls": calls(g), **sequences(g)}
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
