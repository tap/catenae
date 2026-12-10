# Copyright 2026 Timothy Place
"""What a design notebook's first section shows: where its components sit, read from the tree when
the notebook runs and never copied into it.

    import where_it_sits as where
    where.family("models/families/threads_and_clocks.sysml", "ThreadsAndClocksFamily")
    where.requirements("handoff")          # requirements/handoff.sdoc, each with its citing tests
    where.card("include/catenae/handoff.h")

Each prints a table. The cells that call them are tagged `where-it-sits`: they execute, so a
reference that no longer resolves fails the notebook, and their outputs are compared, so a title
or a test that changes asks for the notebook to be executed again. The requirements and the tests that cite them come
from the trace's own readers (scripts/check_requirements.py), so a notebook shows what the trace
checks. The family is read from the model's source text, the part definitions a family's parts
name and their metadata; the drawn view is the site's (/architecture/families.svg), which needs
the SysML tools and Java that the notebooks do not.
"""
from __future__ import annotations

import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
import check_requirements  # noqa: E402  (the trace's readers)

_TESTS = None


def _tests():
    global _TESTS
    if _TESTS is None:
        _TESTS, _ = check_requirements.tests(ROOT)
    return _TESTS


def _fields(path: pathlib.Path) -> list[dict[str, str]]:
    """Each requirement of a StrictDoc document: its UID, TITLE and KIND."""
    found, node, block = [], None, False
    for line in path.read_text().splitlines():
        if block:
            block = line.strip() != "<<<"
            continue
        if line.startswith("["):
            node = {} if line.strip() == "[REQUIREMENT]" else None
            if node is not None:
                found.append(node)
            continue
        m = re.match(r"^([A-Z][A-Z_]*):\s*(.*)$", line)
        if m:
            block = m.group(2).strip() == ">>>"
            if node is not None and m.group(1) in ("UID", "TITLE", "KIND"):
                node[m.group(1)] = m.group(2).strip()
    return found


def citing(ident: str) -> list[str]:
    """The tests whose markers cite `ident`, as suite.name."""
    return sorted({t.label for t in _tests() if ident in t.markers})


def requirements(stem: str) -> list[dict[str, str]]:
    """Prints requirements/<stem>.sdoc's requirements, each with its kind, its title and the tests
    that cite it; returns them."""
    path = ROOT / "requirements" / f"{stem}.sdoc"
    rows = _fields(path)
    print(f"requirements/{stem}.sdoc: {len(rows)} requirements")
    for row in rows:
        tests = citing(row["UID"])
        print(f"  {row['UID']:<20} {row.get('KIND', ''):<10} {row.get('TITLE', '')}")
        for test in tests:
            print(f"  {'':<20} {'':<10}   cited by {test}")
        if not tests:
            print(f"  {'':<20} {'':<10}   cited by no test")
    return rows


def card(header: str) -> list[str]:
    """Prints the card's table from a header's opening comment, and its line of requirements;
    returns the table's lines."""
    lines = (ROOT / header).read_text().splitlines()
    table = [line[4:] for line in lines if line.startswith("/// |")]
    if not table:
        raise LookupError(f"{header} has no card")
    print(header)
    for line in table:
        print("  " + line)
    return table


def _defs(text: str) -> dict[str, str]:
    """Each `part def` of a model file, by name, and its body."""
    out = {}
    for m in re.finditer(r"part def (\w+)[^{]*\{", text):
        depth, i = 1, m.end()
        while depth and i < len(text):
            depth += {"{": 1, "}": -1}.get(text[i], 0)
            i += 1
        out[m.group(1)] = text[m.end():i - 1]
    return out


def family(sysml: str, name: str) -> list[dict]:
    """Prints a family's parts from the model's source text: each part, its definition, the file it
    owns, the document that specifies it, the notebook that details it and the library requirements
    it satisfies; returns them."""
    text = (ROOT / sysml).read_text()
    defs = _defs(text)
    if name not in defs:
        raise LookupError(f"{sysml} defines no part def {name}")
    body = defs[name]
    rows = []
    for m in re.finditer(r"^\s*part (\w+) : (\w+);", body, re.M):
        part, kind = m.group(1), m.group(2)
        if kind not in defs:
            raise LookupError(f"{sysml}: {name}'s part {part} is of {kind}, which it does not define")
        meta = defs[kind]

        def value(tag, member, meta=meta):
            found = re.search(r"@" + tag + r"\s*\{\s*" + member + r'\s*=\s*"([^"]+)"', meta)
            return found.group(1) if found else ""

        rows.append({"part": part, "definition": kind, "owns": value("Owns", "paths"),
                     "specified": value("Specified", "documents"), "detailed": value("Detailed", "notebook"),
                     "satisfies": re.findall(r"satisfy '([^']+)' by " + part + r";", body)})
    print(f"{sysml}: {name}, {len(rows)} parts (drawn on the site at /architecture/families.svg)")
    for row in rows:
        print(f"  {row['part']:<10} {row['definition']:<10} owns {row['owns']}")
        print(f"  {'':<10} {'':<10} specified by {row['specified'] or 'nothing'}")
        print(f"  {'':<10} {'':<10} detailed by {row['detailed'] or 'nothing'}")
        print(f"  {'':<10} {'':<10} satisfies {', '.join(row['satisfies']) or 'nothing'}")
    return rows
