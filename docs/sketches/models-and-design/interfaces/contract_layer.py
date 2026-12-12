#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The contract layer held to its pages and its traits (choice B of the audit; throwaway).

    python3 contract_layer.py EXPORT ROOT MODELS_DIR

The contract pages stay the home of each member: the model names a member, with a one-line title
and an @Row that points at its row, and copies nothing else. This check holds the two together:

1. Each member a contract page's table names in its first column is named by an @Row of the
   model, except the rows that are not the contract layer's (EXEMPT, each with its reason).
2. Each @Row names a page that exists and a member its table names.
3. An operation whose definition carries an @Row is @Nothrow exactly where that row says
   noexcept.
4. Each member a trait requires, read from its static_assert messages ("a stage declares ...",
   "a junction writes ..."), is a member of the contract or of one of its facets, with an @Row.
5. No prose of the model holds a number: a doc or comment block, or a metadata reason, with a
   digit that is not part of a name (q31, float32, C++17). The pages hold the numbers. The rule
   is a pattern: it also refuses x86-64 and a year.

It prints each finding and exits 1 if there is any; an exempt row is listed, not failed.
"""
import json
import pathlib
import re
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[4] / "scripts"))
from check_model import Model  # noqa: E402

PAGES = ("stage", "junction", "mailbox", "analyzer", "generator", "control", "chain")
CONTRACT_PART = {"stage": "Stage", "junction": "Junction", "analyzer": "Analyzer", "generator": "Generator"}
TRAITS = {"stage": "stage_traits.h", "junction": "junction_traits.h", "analyzer": "analyzer_traits.h",
          "generator": "generator_traits.h"}
EXEMPT = {
    ("mailbox", "mailbox"): "a constructor: the class's, which no operation models",
    ("generator", "emit"): "a stage of its own, a part and not a member",
    ("generator", "overlay"): "a stage of its own, a part and not a member",
}
# control.md's member table is three rows; its other tables are the units and the holders.
CONTROL_MEMBERS = {"controls", "run", "run_held"}


def page_rows(root: pathlib.Path) -> tuple[dict[tuple[str, str], bool], dict[tuple[str, str], str]]:
    """Each (page, member) the pages' tables name in their first column, and whether any of its
    forms there says noexcept; and each that its row defers to another page's row of the same
    member ("As a stage's", or the control contract that "says the rest")."""
    rows: dict[tuple[str, str], bool] = {}
    defers: dict[tuple[str, str], str] = {}
    for page in PAGES:
        for line in (root / "docs" / "contracts" / f"{page}.md").read_text().splitlines():
            if not line.startswith("| `"):
                continue
            first, meaning = line.split("|")[1], "|".join(line.split("|")[2:])
            target = "stage" if meaning.strip().startswith("As a stage's") else (
                "control" if "control_contract" in meaning else None)
            for token in re.findall(r"`([^`]+)`", first.replace("\\|", "")):
                name = re.match(r"[A-Za-z_][A-Za-z_0-9]*", token)
                if not name or "::" in token:
                    continue
                member = name.group(0)
                if page == "control" and member not in CONTROL_MEMBERS:
                    continue
                rows[(page, member)] = rows.get((page, member), False) or "noexcept" in token
                if target and target != page:
                    defers[(page, member)] = target
    return rows, defers


def trait_members(root: pathlib.Path) -> dict[str, set[str]]:
    """Each member a trait's static_assert messages say a contract declares or writes."""
    out: dict[str, set[str]] = {}
    for page, header in TRAITS.items():
        text = (root / "include" / "catenae" / header).read_text()
        # Adjacent string literals are one message.
        text = re.sub(r'"\s*\n\s*"', "", text)
        found = set()
        for message in re.findall(r'"catenae: ([^"]*)"', text):
            if "never declares" in message:
                continue  # a member it forbids, not one it requires
            for clause in re.findall(r"(?:declares|writes) (.*?)(?:\(|,|$| = | the | its | for | which | a count)",
                                     message):
                words = clause.split()
                if words and re.fullmatch(r"[a-z_]+", words[-1]):
                    found.add(words[-1])
        out[page] = found
    return out


def main() -> int:
    export, root, models = sys.argv[1:4]
    root_path = pathlib.Path(root)
    m = Model(json.loads(pathlib.Path(export).read_text()))
    failures, listed = [], []

    def meta(i):
        return m.metadata(i)

    # The model's @Rows, with each one's element.
    rows_in_model: dict[tuple[str, str], list[str]] = {}
    for i in m.qname:
        row = meta(i).get("Row")
        if row:
            page = pathlib.Path((row.get("page") or ["?"])[0]).stem
            member = (row.get("member") or ["?"])[0]
            rows_in_model.setdefault((page, member), []).append(i)

    rows, defers = page_rows(root_path)
    for key in sorted(rows):
        if key in EXEMPT:
            listed.append(f"exempt: docs/contracts/{key[0]}.md's {key[1]}: {EXEMPT[key]}")
        elif key in rows_in_model:
            continue
        elif key in defers and (defers[key], key[1]) in rows_in_model:
            listed.append(f"deferred: docs/contracts/{key[0]}.md's {key[1]} is docs/contracts/{defers[key]}.md's")
        elif key not in rows_in_model:
            failures.append(f"1: docs/contracts/{key[0]}.md names {key[1]}, which no @Row of the model names")
    for key, elements in sorted(rows_in_model.items()):
        if key not in rows:
            for e in elements:
                failures.append(f"2: {m.q(e)}'s @Row names {key[1]} of docs/contracts/{key[0]}.md, which its table does not")

    for key, elements in sorted(rows_in_model.items()):
        if key not in rows:
            continue
        for e in elements:
            kind = m.by_id[e].get("@type", "")
            if kind not in ("ActionDefinition", "CalculationDefinition"):
                continue
            nothrow = "Nothrow" in meta(e)
            if nothrow != rows[key]:
                failures.append(f"3: {m.q(e)} is {'' if nothrow else 'not '}@Nothrow, and docs/contracts/{key[0]}.md's "
                                f"{key[1]} {'does not say' if nothrow else 'says'} noexcept")

    # Each member a trait requires is a contract's or a facet's in the model, by its @Row on the
    # trait's page or on a page that page defers to.
    contracts = "CatenaeContracts::"
    named = {key for key, elements in rows_in_model.items() if any(m.q(e).startswith(contracts) for e in elements)}
    for page, members in trait_members(root_path).items():
        for member in sorted(members):
            pages = {page, defers.get((page, member), page), "control" if page == "stage" else page}
            if not any((p, member) in named for p in pages):
                failures.append(f"4: {TRAITS[page]} requires {member}, which no member of the contract layer "
                                f"names by an @Row on docs/contracts/{page}.md")

    for path in sorted(pathlib.Path(models).rglob("*.sysml")):
        text = path.read_text()
        # A doc or comment block's text, and a metadata reason's: the model's prose.
        for doc in re.finditer(r"(?:doc|comment)\s*/\*(.*?)\*/|reason\s*=\s*\"([^\"]*)\"", text, re.S):
            group = 1 if doc.group(1) is not None else 2
            for n in re.finditer(r"(?<![\w+.])\d[\d.,]*", doc.group(group)):
                line = text[:doc.start(group) + n.start()].count("\n") + 1
                failures.append(f"5: {path.relative_to(models)}:{line}: doc text holds the number {n.group().rstrip('.,')}")

    for line in listed:
        print(line)
    for line in failures:
        print("FAIL " + line)
    deferred = sum(line.startswith("deferred") for line in listed)
    exempt = sum(line.startswith("exempt") for line in listed)
    print(f"contract layer: {len(rows)} page rows: {sum(k in rows_in_model for k in rows)} named by an @Row, "
          f"{deferred} deferred, {exempt} exempt; {len(rows_in_model)} members the model's @Rows name, "
          f"{sum(len(v) for v in trait_members(root_path).values())} members the traits require, "
          f"{len(failures)} failures")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
