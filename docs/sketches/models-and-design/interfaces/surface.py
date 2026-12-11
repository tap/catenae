#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The other direction (throwaway): what a part's class offers that the model does not name.

    python3 surface.py EXPORT LIBRARY_REFERENCES DOXYGEN_XML Part...

DOXYGEN_XML is the XML directory of a Doxygen run over the parts' headers with docs/Doxyfile's
settings and GENERATE_XML=YES, so what it lists is the documented public surface the reference
carries. For each part named, each public member function and static data member of its class
that no operation or attribute of the part, its contract or its facets names is printed; a
constructor is not an operation and is not listed. It is the amendment's evidence for the
question of the other direction, not a check: nothing builds on it.
"""
import json
import pathlib
import sys
import xml.etree.ElementTree as ET

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from generate import Generator, snake  # noqa: E402


def main() -> int:
    export, library, xml_dir, *parts = sys.argv[1:]
    g = Generator(json.loads(pathlib.Path(export).read_text()), json.loads(pathlib.Path(library).read_text()))
    m = g.m
    total = 0
    for q in parts:
        i = g.by_q[q]
        cls = snake(m.name(m.by_id[i]))
        named = set()
        for x in g.lineage(i):
            for kind in ("ActionUsage", "AttributeUsage"):
                for a in g.owned(x, kind):
                    named.add(m.name(a) or m.name(m.by_id.get(g.redefined(a["@id"]) or "", {})))
        root = ET.parse(pathlib.Path(xml_dir) / f"classcatenae_1_1{cls}.xml").getroot()
        offered, missing = 0, []
        for member in root.iter("memberdef"):
            kind, name = member.get("kind"), member.findtext("name")
            if member.get("prot") != "public" or name == cls:
                continue
            if kind == "function" or (kind == "variable" and member.get("static") == "yes"):
                offered += 1
                if name not in named:
                    missing.append(f"{'static ' if member.get('static') == 'yes' else ''}{kind} {name}")
        total += len(missing)
        print(f"{q} (catenae::{cls}): {offered} documented public members, {len(missing)} the model does not name"
              + (f": {', '.join(missing)}" if missing else ""))
    print(f"not named by the model: {total}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
