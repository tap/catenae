#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The requirements trace (PLAN.md sections 8 and 11.2): every requirement is cited by a test,
and every test cites one.

    scripts/check_requirements.py [--root DIR] [--trace FILE]
    scripts/check_requirements.py [--root DIR] --gtest-filter

A requirement is a `[REQUIREMENT]` of a StrictDoc document (requirements/*.sdoc), with its
`UID: CAT-<AREA>-<nnn>`, a WHEN and a THEN. A test cites it with a marker in the comment
directly above it, `// @relation(CAT-GAIN-001, scope=function)`, which StrictDoc reads. A test
is any GoogleTest TEST, TEST_F, TEST_P, TYPED_TEST or TYPED_TEST_P under tests/, and each source
of the compile-fail battery and the link tests (tests/compile_fail/*.cpp, tests/link/*.cpp),
whose marker, of `scope=line`, stands in its opening comment: StrictDoc reads a `scope=file`
marker only from a file's first comment line, which is the banner's.

Failures: a requirement declared twice; one without a WHEN or a THEN; one no test cites; a test
that cites none; a requirement named in a test's comment but not by its marker; a marker, or an
identifier named in a test's comment, that no document declares (StrictDoc reads markers only,
and fails on an identifier it does not know); a marker that stands above no test or has the
wrong scope; an `@reqref{...}`, the link a header or a page makes to a requirement, to an
identifier no document declares; and the retired form, `@req{...}` in catenae's own headers or
sources (include/, src/) or on a contract's page (docs/contracts/*.md), whose requirement
belongs in a document.

The library's requirements (`CAT-LIB-<nnn>`, requirements/library.sdoc) each say how they are
verified, one way a line of their `VERIFIED_BY`, and no other requirement has the field:
`test`, cited by a test as any requirement is (and a library requirement a test cites lists
`test`); `children`, every requirement whose Parent it is cited by a test; `job
<workflow>/<job id>`, a job that workflow defines, run on every pull request; and `inspection
<path>`, a record in the repository that names the requirement. A library requirement is not
otherwise held to a citing test. Each of the four but `children` fails when it does not resolve;
a `children` verification is reported with its count of children until the Parents arrive, and
a Parent that names anything but a library requirement fails.

--trace writes the trace as a Markdown table; --gtest-filter prints the GoogleTest filter that
runs the tests with markers, whose report StrictDoc joins to the requirements
(scripts/build_site.sh).
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

IDENT = r"CAT-[A-Z][A-Z0-9]*(?:-[A-Z][A-Z0-9]*)*-\d{3}"
RETIRED = re.compile(r"@req\{(" + IDENT + r")\}")
CITED = re.compile(r"\b(" + IDENT + r")\b")
MARKER = re.compile(r"@relation\(([^)]*)\)")
REQREF = re.compile(r"@reqref\{(" + IDENT + r")\}")  # a malformed one fails Doxygen's build
TEST = re.compile(r"^\s*(TEST|TEST_F|TEST_P|TYPED_TEST|TYPED_TEST_P)\s*\(\s*(\w+)\s*,\s*(\w+)")
FIELD = re.compile(r"^([A-Z][A-Z_]*):\s*(.*)$")

# Where a test is a whole source file: its opening comment cites, and its name is its stem.
FILE_TESTS = {"tests/compile_fail": "compile_fail", "tests/link": "link"}
PAGES = "docs/contracts"
DOCUMENTS = "requirements"
REQUIRED_FIELDS = ("WHEN", "THEN")
LIBRARY = re.compile(r"CAT-LIB-\d{3}")
WORKFLOWS = ".github/workflows"


def pages(root: pathlib.Path) -> list[pathlib.Path]:
    return sorted((root / PAGES).glob("*.md")) if (root / PAGES).is_dir() else []


def declaring_files(root: pathlib.Path) -> list[pathlib.Path]:
    return common.source_files(root, common.LIBRARY_DIRS) + pages(root)


class Requirement:
    """A requirement as its document declares it: where its UID stands, its `VERIFIED_BY` lines
    (None where it has no such field) and the identifiers its Parent relations name."""

    def __init__(self, where: str, verified_by: list[str] | None, parents: list[str]):
        self.where, self.verified_by, self.parents = where, verified_by, parents


def documents(root: pathlib.Path) -> tuple[dict[str, Requirement], list[str]]:
    """The requirements of the StrictDoc documents, by identifier."""
    declared: dict[str, Requirement] = {}
    failures: list[str] = []
    folder = root / DOCUMENTS
    for path in sorted(folder.glob("*.sdoc")) if folder.is_dir() else []:
        rel = path.relative_to(root).as_posix()
        # Each node: the line that opens it, whether it is a requirement, its fields' lines and
        # values, its UID and the identifiers its Parent relations name.
        nodes: list[dict] = []
        block: list[str] | None = None  # the lines of a multi-line value being read
        for number, line in enumerate(path.read_text().splitlines(), 1):
            if block is not None:
                if line.strip() == "<<<":
                    block = None
                else:
                    block.append(line)
                continue
            if line.startswith("["):
                nodes.append({"opened": number, "requirement": line.strip() == "[REQUIREMENT]", "fields": {},
                              "values": {}, "uid": "", "parents": [], "relation": ""})
                continue
            if not nodes:
                continue
            node = nodes[-1]
            relation = re.match(r"^\s*-\s*TYPE:\s*(\S+)", line)
            if relation:
                node["relation"] = relation.group(1)
                continue
            value = re.match(r"^\s+VALUE:\s*(\S+)", line)
            if value:
                if node["relation"] == "Parent":
                    node["parents"].append(value.group(1))
                continue
            m = FIELD.match(line)
            if m:
                node["fields"][m.group(1)] = number
                if m.group(1) == "UID":
                    node["uid"] = m.group(2).strip()
                if m.group(2).strip() == ">>>":
                    block = node["values"][m.group(1)] = []
                else:
                    node["values"][m.group(1)] = [m.group(2).strip()]
        for node in (n for n in nodes if n["requirement"]):
            ident = node["uid"]
            if not re.fullmatch(IDENT, ident):
                failures.append(f"{rel}:{node['opened']}: a requirement without a UID of the form CAT-<AREA>-<nnn>")
                continue
            where = f"{rel}:{node['fields']['UID']}"
            for name in REQUIRED_FIELDS:
                if name not in node["fields"]:
                    failures.append(f"{where}: {ident} has no {name}")
            if ident in declared:
                failures.append(f"{where}: {ident} is declared again (first at {declared[ident].where})")
                continue
            verified = node["values"].get("VERIFIED_BY")
            if verified is not None:
                verified = [v.strip() for v in verified if v.strip()]
            declared[ident] = Requirement(where, verified, node["parents"])
    return declared, failures


def workflow_jobs(root: pathlib.Path, name: str) -> tuple[bool, set[str]] | None:
    """Whether a workflow runs on a pull request, and the keys of its jobs; None where there is
    no such workflow. Read as the scripts' battery reads the workflows, without a YAML parser."""
    path = root / WORKFLOWS / name
    if not path.is_file():
        return None
    text = path.read_text()
    on = re.search(r"^on:\n((?:[ #].*\n|\n)*)", text, re.M)
    on_pull_request = bool(on and re.search(r"^  pull_request:", on.group(1), re.M))
    at = text.find("\njobs:\n")
    keys = set(re.findall(r"^  ([A-Za-z0-9_-]+):\s*$", text[at:], re.M)) if at >= 0 else set()
    return on_pull_request, keys


def verifications(root: pathlib.Path, declared: dict[str, Requirement],
                  cited_by: dict[str, list[str]]) -> tuple[list[str], list[str]]:
    """Each library requirement's verification resolved, and the field refused on any other
    requirement; and the report of the `children` verifications, which fail from the change that
    brings the Parents."""
    failures, reports = [], []
    children: dict[str, int] = {ident: 0 for ident in declared}
    for ident, req in declared.items():
        for parent in req.parents:
            if not LIBRARY.fullmatch(parent) or parent not in declared:
                failures.append(f"{req.where}: {ident} has a Parent {parent}, which is no library requirement "
                                f"of {DOCUMENTS}/library.sdoc")
            else:
                children[parent] += 1
    for ident, req in sorted(declared.items()):
        if not LIBRARY.fullmatch(ident):
            if req.verified_by is not None:
                failures.append(f"{req.where}: {ident} has a VERIFIED_BY, which only a library requirement "
                                f"(CAT-LIB-<nnn>) has")
            continue
        if not req.verified_by:
            failures.append(f"{req.where}: {ident} is a library requirement and says by what it is verified "
                            f"(VERIFIED_BY: test, children, job <workflow>/<job id> or inspection <path>)")
            continue
        ways = [line.split(None, 1) for line in req.verified_by]
        if cited_by[ident] and ["test"] not in ways:
            failures.append(f"{req.where}: {ident} is cited by {', '.join(cited_by[ident])}, and its "
                            f"VERIFIED_BY does not list test")
        for way in ways:
            kind, arg = way[0], (way[1].strip() if len(way) > 1 else "")
            if kind == "test" and not arg:
                if not cited_by[ident]:
                    failures.append(f"{req.where}: {ident} is verified by test, and no test cites it")
            elif kind == "children" and not arg:
                reports.append(f"{ident}: verified by its children, {children[ident]} until the Parents arrive")
            elif kind == "job" and re.fullmatch(r"[\w.-]+\.ya?ml/[\w-]+", arg):
                workflow, job = arg.split("/")
                found = workflow_jobs(root, workflow)
                if found is None:
                    failures.append(f"{req.where}: {ident} is verified by job {arg}, and {WORKFLOWS}/{workflow} "
                                    f"does not exist")
                elif job not in found[1]:
                    failures.append(f"{req.where}: {ident} is verified by job {arg}, and {workflow} defines no "
                                    f"job {job}")
                elif not found[0]:
                    failures.append(f"{req.where}: {ident} is verified by job {arg}, and {workflow} does not run "
                                    f"on a pull request")
            elif kind == "inspection" and arg:
                record = root / arg
                if not record.is_file():
                    failures.append(f"{req.where}: {ident} is verified by inspection {arg}, which does not exist")
                elif not re.search(r"\b" + re.escape(ident) + r"\b", record.read_text()):
                    failures.append(f"{req.where}: {ident} is verified by inspection {arg}, which does not "
                                    f"name it")
            else:
                failures.append(f"{req.where}: {ident} has a VERIFIED_BY line '{' '.join(way)}', which is none "
                                f"of test, children, job <workflow>/<job id> or inspection <path>")
    return failures, reports


def retired(root: pathlib.Path) -> list[str]:
    """Each @req{...} left in catenae's headers, sources and contract pages."""
    failures = []
    for path in declaring_files(root):
        rel = path.relative_to(root).as_posix()
        for number, line in enumerate(path.read_text().splitlines(), 1):
            for ident in RETIRED.findall(line):
                failures.append(f"{rel}:{number}: @req{{{ident}}} is retired: the requirement belongs in {DOCUMENTS}/*.sdoc, "
                                f"linked with @reqref{{{ident}}}")
    return failures


def parse_marker(text: str) -> tuple[list[str], str]:
    """The identifiers a marker names and its scope ("" when it names none)."""
    parts = [part.strip() for part in text.split(",")]
    scope = next((part.split("=", 1)[1].strip() for part in parts if part.startswith("scope=")), "")
    return [part for part in parts if part and "=" not in part], scope


class Test:
    """A test: where it stands, its GoogleTest name, its macro, and what its comment cites."""

    def __init__(self, where: str, macro: str, suite: str, name: str):
        self.where, self.macro, self.suite, self.name = where, macro, suite, name
        self.prose: list[str] = []         # identifiers named in the comment, markers aside
        self.markers: list[str] = []       # identifiers its markers name
        self.scopes: list[str] = []

    @property
    def label(self) -> str:
        return f"{self.suite}.{self.name}"

    def read(self, line: str) -> None:
        m = MARKER.search(line)
        if m:
            idents, scope = parse_marker(m.group(1))
            self.markers += idents
            self.scopes.append(scope)
            line = line[:m.start()] + line[m.end():]
        self.prose += CITED.findall(line)


def tests(root: pathlib.Path) -> tuple[list[Test], list[str]]:
    """Every test, with what the comment block directly above it cites; and the markers that
    stand above no test."""
    found, stray = [], []
    for path in common.source_files(root, ("tests",), (".cpp", ".h")):
        rel = path.relative_to(root).as_posix()
        lines = path.read_text().splitlines()
        suite = FILE_TESTS.get(path.parent.relative_to(root).as_posix())
        read: set[int] = set()
        if suite and path.suffix == ".cpp":
            test = Test(f"{rel}:1", "FILE", suite, path.stem)
            for i, line in enumerate(lines):
                if not line.strip().startswith("//"):
                    break
                test.read(line)
                read.add(i)
            found.append(test)
        else:
            for i, line in enumerate(lines):
                m = TEST.match(line)
                if not m:
                    continue
                test, j = Test(f"{rel}:{i + 1}", m.group(1), m.group(2), m.group(3)), i - 1
                while j >= 0 and lines[j].strip().startswith("//"):
                    test.read(lines[j])
                    read.add(j)
                    j -= 1
                found.append(test)
        stray += [f"{rel}:{i + 1}" for i, line in enumerate(lines) if MARKER.search(line) and i not in read]
    return found, stray


def gtest_pattern(test: Test) -> str:
    """The filter that matches a test's every instance in a GoogleTest image."""
    if test.macro == "TYPED_TEST":
        return f"{test.suite}/*.{test.name}"
    if test.macro == "TEST_P":
        return f"*/{test.suite}.{test.name}/*"
    if test.macro == "TYPED_TEST_P":
        return f"*/{test.suite}/*.{test.name}"
    return f"{test.suite}.{test.name}"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    ap.add_argument("--trace", type=pathlib.Path, help="write the trace here as a Markdown table")
    ap.add_argument("--gtest-filter", action="store_true",
                    help="print the GoogleTest filter that runs the tests with markers, and check nothing")
    args = ap.parse_args()
    root = args.root.resolve()
    found, stray = tests(root)
    if args.gtest_filter:
        print(":".join(sorted({gtest_pattern(t) for t in found if t.markers and t.macro != "FILE"})))
        return 0
    declared, failures = documents(root)
    failures += retired(root)
    cited_by: dict[str, list[str]] = {ident: [] for ident in declared}
    failures += [f"{where}: an @relation marker that stands above no test" for where in stray]
    for test in found:
        where, name = test.where, test.label
        scope = "line" if test.macro == "FILE" else "function"
        if not test.prose and not test.markers:
            failures.append(f"{where}: {name} cites no requirement (put its marker above it: "
                            f"// @relation(CAT-..., scope={scope}))")
        for wrong in sorted(set(s for s in test.scopes if s != scope)):
            failures.append(f"{where}: {name} has a marker of scope '{wrong}', where its scope is '{scope}'")
        for ident in test.markers:
            if ident not in declared:
                failures.append(f"{where}: {name} has a marker for {ident}, which no {DOCUMENTS}/*.sdoc declares")
            elif name not in cited_by[ident]:
                cited_by[ident].append(name)
        for ident in test.prose:
            if ident not in declared:
                failures.append(f"{where}: {name} names {ident}, which no {DOCUMENTS}/*.sdoc declares")
            elif ident not in test.markers:
                failures.append(f"{where}: {name} names {ident} in its comment but not by a marker: "
                                f"// @relation({ident}, scope={scope})")
    for path in common.source_files(root, common.CODE_DIRS) + pages(root):
        rel = path.relative_to(root).as_posix()
        for number, line in enumerate(path.read_text().splitlines(), 1):
            for ident in REQREF.findall(line):
                if ident not in declared:
                    failures.append(f"{rel}:{number}: @reqref{{{ident}}} links to no requirement of {DOCUMENTS}/*.sdoc")
    for ident, names in sorted(cited_by.items()):
        if not names and not LIBRARY.fullmatch(ident):
            failures.append(f"{declared[ident].where}: {ident} is cited by no test")
    verified, reports = verifications(root, declared, cited_by)
    failures += verified
    if args.trace:
        rows = ["| Requirement | Declared | Verified by | Tests |", "|---|---|---|---|"]
        rows += [f"| {i} | `{declared[i].where}` | {'; '.join(declared[i].verified_by or [])} | "
                 f"{', '.join(f'`{n}`' for n in cited_by[i])} |" for i in sorted(declared)]
        args.trace.write_text("\n".join(rows) + "\n")
    library = sum(1 for i in declared if LIBRARY.fullmatch(i))
    for line in reports:
        print(f"requirements trace: {line}")
    return common.report(failures, f"requirements trace: {len(declared)} requirement(s) in {DOCUMENTS}/, "
                                   f"{len(found)} test(s), each traced; {library} of the library's, each "
                                   f"verification resolved but the {len(reports)} by children, reported above.")


if __name__ == "__main__":
    sys.exit(main())
