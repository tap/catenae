#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Check 13's prototype (throwaway): what a part's public header offers that the model does not name.

    python3 surface.py EXPORT LIBRARY_REFERENCES DOXYGEN_XML Part...

DOXYGEN_XML is the XML directory of a Doxygen run over the parts' headers with docs/Doxyfile's
settings, GENERATE_XML=YES and EXCLUDE_SYMBOLS limited to the detail namespaces, so the contract
members the reference documents once on their page are listed here too. The compounds are found
through index.xml, by the part's C++ name (its @Spelled, or its name in snake case in `catenae`).
For each part named, it prints each public member function, static data member and typedef of
the part's class, and each function, variable and typedef of namespace `catenae` that the part's
public header declares, that no feature of the part, of a refinement binding one of its template
arguments, of their contracts or of their facets names, and that no @Spelled member type of the
model (`typename {P}::state`) names. A constructor and a destructor are not operations and are
not listed.

Its limits, stated: a partial specialization is a compound of its own (`svf`'s controlled form),
which is not read; and a member the class takes from a base that Doxygen excludes (a base in a
detail namespace) is in no compound it reads, so such a member is not listed. The count of
classes whose index names a base it does not resolve is printed.
"""
import json
import pathlib
import re
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from generate import Generator  # noqa: E402

KINDS = ("ActionUsage", "CalculationUsage", "AttributeUsage", "ItemUsage", "PortUsage", "PartUsage", "ReferenceUsage")


def main() -> int:
    export, library, xml_dir, *parts = sys.argv[1:]
    g = Generator(json.loads(pathlib.Path(export).read_text()), json.loads(pathlib.Path(library).read_text()))
    m = g.m
    xml = pathlib.Path(xml_dir)
    index = ET.parse(xml / "index.xml").getroot()
    compounds = {c.findtext("name"): (c.get("kind"), c.get("refid")) for c in index.iter("compound")}
    spelled_members = set()
    for i in m.qname:
        for s in g.meta(i).get("Spelled", {}).get("cpp") or []:
            spelled_members |= set(re.findall(r"\{P\}::(\w+)", str(s)))
    namespace = ET.parse(xml / f"{compounds['catenae'][1]}.xml").getroot() if "catenae" in compounds else None

    total, hidden = 0, 0
    for q in parts:
        i = g.by_q[q]
        cpp, _ = g.class_cpp(i)
        cls = cpp.split("::")[-1]
        header = (g.meta(i).get("Public", {}).get("header") or [None])[0]
        named = set(spelled_members)
        # The part, and each refinement that binds one of its template arguments (`svf`'s
        # `Control`): the class template's primary offers what a refinement names.
        refinements = [d["@id"] for d in m.of("PartDefinition") if d["@id"] != i and i in g.lineage(d["@id"])]
        for x in {y for r in [i, *refinements] for y in g.lineage(r)}:
            for a in g.owned(x, *KINDS):
                for n in (m.name(a), g.name_of(a["@id"])):
                    if n:
                        named |= {n, f"{n}_port"}
        found = compounds.get(cpp)
        if found is None or found[0] not in ("class", "struct"):
            print(f"{q} ({cpp}): no class or struct of that name in Doxygen's index")
            total += 1
            continue
        members, todo, seen, unresolved = [], [found[1]], set(), False
        while todo:  # the class and the public bases it names, whose members it offers
            ref = todo.pop()
            if ref in seen:
                continue
            seen.add(ref)
            root = ET.parse(xml / f"{ref}.xml").getroot()
            members += [(md, "class") for md in root.iter("memberdef")]
            for b in root.iter("basecompoundref"):
                if not b.get("refid"):
                    unresolved = True
                elif b.get("prot") == "public":
                    todo.append(b.get("refid"))
        hidden += unresolved
        offered, missing = 0, []
        if namespace is not None and header:
            members += [(md, "namespace") for md in namespace.iter("memberdef")
                        if header.endswith("/" + (md.find("location").get("file") or "?"))]
        for md, where in members:
            kind, name = md.get("kind"), md.findtext("name")
            if where == "class" and (md.get("prot") != "public" or name.lstrip("~") in (cls, "chain_body")):
                continue
            if kind in ("function", "typedef") or (
                    kind == "variable" and (where == "namespace" or md.get("static") == "yes")):
                offered += 1
                if name not in named:
                    missing.append(f"{where} {'static ' if md.get('static') == 'yes' else ''}{kind} {name}")
        total += len(missing)
        print(f"{q} ({cpp}): {offered} documented public names, {len(missing)} the model does not name"
              + (f": {', '.join(missing)}" if missing else ""))
    print(f"not named by the model: {total}; classes whose index names a base it does not resolve "
          f"(an excluded base hides its members): {hidden}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
