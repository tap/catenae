#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The requirements trace (PLAN.md sections 8 and 11.2): every requirement is cited by a test,
and every test cites one.

    scripts/check_requirements.py [--root DIR] [--checkout PREFIX=DIR] [--trace FILE]
    scripts/check_requirements.py [--root DIR] --gtest-filter

A requirement is a `[REQUIREMENT]` of a StrictDoc document (requirements/*.sdoc), with its
`UID: CAT-<AREA>-<nnn>`, a WHEN and a THEN. A test cites it with a marker in the comment
directly above it, `// @relation(CAT-GAIN-001, scope=function)`, which StrictDoc reads. A test
is any GoogleTest TEST, TEST_F, TEST_P, TYPED_TEST or TYPED_TEST_P under tests/, and each source
of the compile-fail battery and the link tests (tests/compile_fail/*.cpp, tests/link/*.cpp, and
the outside project's, tests/consumer/compile_fail/*.cpp and tests/consumer/link/*.cpp),
whose marker, of `scope=line`, stands in its opening comment: StrictDoc reads a `scope=file`
marker only from a file's first comment line, which is the banner's.

Failures: a requirement declared twice; one without a WHEN or a THEN; one no test cites; a test
that cites none; a requirement named in a test's comment but not by its marker; a marker, or an
identifier named in a test's comment, that no document declares (StrictDoc reads markers only,
and fails on an identifier it does not know); a marker that stands above no test or has the
wrong scope; a test defined twice, as a build's two branches might define it (StrictDoc joins a
test's report to its one definition, and fails on two: a test whose body differs by build calls
a helper each branch defines); an `@reqref{...}`, the link a header or a page makes to a
requirement, to an identifier no document declares; and the retired form, `@req{...}` in
catenae's own headers or sources (include/, src/) or on a contract's page (docs/contracts/*.md),
whose requirement belongs in a document. --trace writes the trace as a Markdown table;
--gtest-filter prints the GoogleTest filter that runs the tests with markers, whose report
StrictDoc joins to the requirements (scripts/build_site.sh).

The prefix, CAT for catenae, is the tree's workshop.toml's. A library written on catenae has a
prefix of its own, and its tests may cite catenae's requirements too (a test through the generic
harness cites the stage contract's): its file lists each other prefix with the checkout whose
documents declare it, and --checkout names another. A requirement of another checkout must be
declared there; whether a test of its own cites it is that checkout's trace's to say.
"""
import argparse
import pathlib
import re
import sys

import checks_common as common


def ident_pattern(prefixes: list[str]) -> str:
    """An identifier of one of the prefixes: CAT-<AREA>-<nnn>, its area of one or more words."""
    return "(?:" + "|".join(re.escape(p) for p in prefixes) + r")-[A-Z][A-Z0-9]*(?:-[A-Z][A-Z0-9]*)*-\d{3}"


MARKER = re.compile(r"@relation\(([^)]*)\)")
TEST = re.compile(r"^\s*(TEST|TEST_F|TEST_P|TYPED_TEST|TYPED_TEST_P)\s*\(\s*(\w+)\s*,\s*(\w+)")
FIELD = re.compile(r"^([A-Z][A-Z_]*):\s*(.*)$")

# Where a test is a whole source file: its opening comment cites, and its name is its stem.
FILE_TESTS = {"tests/compile_fail": "compile_fail", "tests/link": "link",
              "tests/consumer/compile_fail": "compile_fail", "tests/consumer/link": "link"}
PAGES = "docs/contracts"
DOCUMENTS = "requirements"
REQUIRED_FIELDS = ("WHEN", "THEN")


def pages(root: pathlib.Path) -> list[pathlib.Path]:
    return sorted((root / PAGES).glob("*.md")) if (root / PAGES).is_dir() else []


def declaring_files(root: pathlib.Path) -> list[pathlib.Path]:
    return common.source_files(root, common.LIBRARY_DIRS) + pages(root)


def documents(root: pathlib.Path, prefix: str) -> tuple[dict[str, str], list[str]]:
    """The requirements of the StrictDoc documents: identifier to where its UID stands."""
    declared, failures = {}, []
    folder = root / DOCUMENTS
    for path in sorted(folder.glob("*.sdoc")) if folder.is_dir() else []:
        rel = path.relative_to(root).as_posix()
        # Each node: the line that opens it, whether it is a requirement, its fields' lines and its UID.
        nodes: list[dict] = []
        in_text = False
        for number, line in enumerate(path.read_text().splitlines(), 1):
            if in_text:
                in_text = line.strip() != "<<<"
                continue
            if line.startswith("["):
                nodes.append({"opened": number, "requirement": line.strip() == "[REQUIREMENT]", "fields": {}, "uid": ""})
                continue
            m = FIELD.match(line)
            if m and nodes:
                nodes[-1]["fields"][m.group(1)] = number
                if m.group(1) == "UID":
                    nodes[-1]["uid"] = m.group(2).strip()
                in_text = m.group(2).strip() == ">>>"
        for node in (n for n in nodes if n["requirement"]):
            ident = node["uid"]
            if not re.fullmatch(ident_pattern([prefix]), ident):
                failures.append(f"{rel}:{node['opened']}: a requirement without a UID of the form {prefix}-<AREA>-<nnn>")
                continue
            where = f"{rel}:{node['fields']['UID']}"
            for name in REQUIRED_FIELDS:
                if name not in node["fields"]:
                    failures.append(f"{where}: {ident} has no {name}")
            if ident in declared:
                failures.append(f"{where}: {ident} is declared again (first at {declared[ident]})")
            else:
                declared[ident] = where
    return declared, failures


def retired(root: pathlib.Path, prefixes: list[str]) -> list[str]:
    """Each @req{...} left in the tree's headers, sources and contract pages."""
    failures, pattern = [], re.compile(r"@req\{(" + ident_pattern(prefixes) + r")\}")
    for path in declaring_files(root):
        rel = path.relative_to(root).as_posix()
        for number, line in enumerate(path.read_text().splitlines(), 1):
            for ident in pattern.findall(line):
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

    CITED = re.compile("")  # an identifier of any prefix the tree knows, set by main()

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
        self.prose += Test.CITED.findall(line)


def tests(root: pathlib.Path) -> tuple[list[Test], list[str], list[str]]:
    """Every test, with what the comment block directly above it cites; the markers that stand
    above no test; and the tests whose markers StrictDoc would not read, since it reads a test's
    one marker on the comment line directly above it and skips any other."""
    found, stray, unread = [], [], []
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
                marked = [k for k in range(j + 1, i) if MARKER.search(lines[k])]
                if marked and marked != [i - 1]:
                    unread.append(f"{rel}:{i + 1}")
                found.append(test)
        stray += [f"{rel}:{i + 1}" for i, line in enumerate(lines) if MARKER.search(line) and i not in read]
    return found, stray, unread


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
    ap.add_argument("--checkout", action="append", default=[], metavar="PREFIX=DIR",
                    help="the checkout whose documents declare another prefix a test cites")
    ap.add_argument("--trace", type=pathlib.Path, help="write the trace here as a Markdown table")
    ap.add_argument("--gtest-filter", action="store_true",
                    help="print the GoogleTest filter that runs the tests with markers, and check nothing")
    args = ap.parse_args()
    root = args.root.resolve()
    checkouts = {}
    for given in args.checkout:
        prefix, _, where = given.partition("=")
        if not prefix or not where:
            raise SystemExit(f"--checkout {given}: give PREFIX=DIR")
        checkouts[prefix] = pathlib.Path(where)
    tree = common.Tree(root, checkouts)
    prefixes = [tree.requirement_prefix, *sorted(tree.cited)]
    Test.CITED = re.compile(r"\b(" + ident_pattern(prefixes) + r")\b")
    found, stray, unread = tests(root)
    if args.gtest_filter:
        print(":".join(sorted({gtest_pattern(t) for t in found if t.markers and t.macro != "FILE"})))
        return 0
    declared, failures = documents(root, tree.requirement_prefix)
    failures += retired(root, prefixes)
    # Another checkout's requirements, which a test here may cite and need not.
    elsewhere: dict[str, str] = {}
    for prefix, checkout in sorted(tree.cited.items()):
        if not (checkout / DOCUMENTS).is_dir():
            failures.append(f"{checkout}: no {DOCUMENTS}/ to declare {prefix}- (name the checkout with --checkout {prefix}=DIR)")
            continue
        theirs, _ = documents(checkout, prefix)
        elsewhere.update(theirs)
    cited_by: dict[str, list[str]] = {ident: [] for ident in declared}
    failures += [f"{where}: an @relation marker that stands above no test" for where in stray]
    defined: dict[tuple[str, str, str], str] = {}
    for test in found:
        if test.macro != "FILE":
            first = defined.setdefault((test.macro, test.suite, test.name), test.where)
            if first != test.where:
                failures.append(f"{test.where}: {test.label} is defined again (first at {first}); StrictDoc "
                                f"joins a report to one definition, so define it once and call a helper each "
                                f"build defines")
    failures += [f"{where}: StrictDoc reads one marker, on the line directly above a test: name every "
                 f"identifier in it, // @relation({tree.requirement_prefix}-A, {tree.requirement_prefix}-B, scope=function)"
                 for where in unread]
    for test in found:
        where, name = test.where, test.label
        scope = "line" if test.macro == "FILE" else "function"
        if not test.prose and not test.markers:
            failures.append(f"{where}: {name} cites no requirement (put its marker above it: "
                            f"// @relation({tree.requirement_prefix}-..., scope={scope}))")
        for wrong in sorted(set(s for s in test.scopes if s != scope)):
            failures.append(f"{where}: {name} has a marker of scope '{wrong}', where its scope is '{scope}'")
        for ident in test.markers:
            if ident in elsewhere:
                continue
            if ident not in declared:
                failures.append(f"{where}: {name} has a marker for {ident}, which no {DOCUMENTS}/*.sdoc declares")
            elif name not in cited_by[ident]:
                cited_by[ident].append(name)
        for ident in test.prose:
            if ident not in declared and ident not in elsewhere:
                failures.append(f"{where}: {name} names {ident}, which no {DOCUMENTS}/*.sdoc declares")
            elif ident not in test.markers:
                failures.append(f"{where}: {name} names {ident} in its comment but not by a marker: "
                                f"// @relation({ident}, scope={scope})")
    reqref = re.compile(r"@reqref\{(" + ident_pattern(prefixes) + r")\}")  # a malformed one fails Doxygen's build
    for path in common.source_files(root, common.CODE_DIRS) + pages(root):
        rel = path.relative_to(root).as_posix()
        for number, line in enumerate(path.read_text().splitlines(), 1):
            for ident in reqref.findall(line):
                if ident not in declared and ident not in elsewhere:
                    failures.append(f"{rel}:{number}: @reqref{{{ident}}} links to no requirement of {DOCUMENTS}/*.sdoc")
    for ident, names in sorted(cited_by.items()):
        if not names:
            failures.append(f"{declared[ident]}: {ident} is cited by no test")
    if args.trace:
        rows = ["| Requirement | Declared | Tests |", "|---|---|---|"]
        rows += [f"| {i} | `{declared[i]}` | {', '.join(f'`{n}`' for n in cited_by[i])} |" for i in sorted(declared)]
        args.trace.write_text("\n".join(rows) + "\n")
    return common.report(failures, f"requirements trace: {len(declared)} requirement(s) in {DOCUMENTS}/, "
                                   f"{len(found)} test(s), each traced.")


if __name__ == "__main__":
    sys.exit(main())
