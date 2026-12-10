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

A design notebook (design/<name>.md, MyST Markdown) declares its software units, each
`CAT-<AREA>-U<nn>`, by an anchor on the line before its heading, `<a id="CAT-SVF-U03"></a>`,
and says where the unit is on a line of its section, `Where:` then the file and its functions,
each in backquotes (`include/catenae/detail/svf_kernel.h`, `svf_frame`; a second file follows its
own functions). A test that verifies a unit cites it with `// @design(CAT-SVF-U03)` in the comment
above it, above any `@relation`, which stands on the line directly above the test where StrictDoc
reads it, and a notebook's code cell tagged `assert` cites the units it
checks with the same marker in a comment. The trace fails on a unit declared twice; an anchor
that is not followed by a heading; a unit that does not say where it is, or whose file or
function does not exist; a unit no test of the battery cites (a notebook runs on one host, so its
assertions add to a test and never stand for one); an `@design` marker that stands above no test,
or names a unit no notebook declares, or stands in a notebook outside an `assert` cell, or in
catenae's code outside the battery; and a unit named in a test's comment but not by its marker.
Every test cites a requirement or a unit.

--trace writes the trace as a Markdown table, the units after the requirements; --gtest-filter
prints the GoogleTest filter that runs the tests with markers of either kind, whose report
StrictDoc joins to the requirements (scripts/build_site.sh).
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

UNIT = r"CAT-[A-Z][A-Z0-9]*(?:-[A-Z][A-Z0-9]*)*-U\d{2}"
UNIT_NAMED = re.compile(r"\b(" + UNIT + r")\b")
DESIGN_MARKER = re.compile(r"@design\(([^)]*)\)")
ANCHOR = re.compile(r'^<a id="(' + UNIT + r')"></a>\s*$')
HEADING = re.compile(r"^(#{1,6})\s+\S")
WHERE = re.compile(r"^Where:\s*(.*)$")
CODE_CELL = re.compile(r"^(`{3,})\{code-cell\}")
FENCE = re.compile(r"^(`{3,}|~{3,})")
NOTEBOOKS = "design"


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


class Unit:
    """A software unit as its design notebook declares it: where its anchor stands, and the files
    and functions its `Where:` line names, with the line that names them."""

    def __init__(self, where: str):
        self.where = where
        self.locations: list[tuple[str, list[str], str]] = []


def design_notebooks(root: pathlib.Path) -> list[pathlib.Path]:
    folder = root / NOTEBOOKS
    return sorted(p for p in folder.glob("*.md") if p.name != "README.md") if folder.is_dir() else []


def cell_tags(lines: list[str], start: int) -> list[str]:
    """The tags of the MyST code cell whose fence opens at `start`: its `:tags: [...]` option, or
    `tags: [...]` in a `---` block."""
    i, tags = start + 1, []
    in_block = i < len(lines) and lines[i].strip() == "---"
    if in_block:
        i += 1
    while i < len(lines):
        line = lines[i].strip()
        if in_block and line == "---":
            break
        m = re.match(r"^:?tags:\s*\[(.*)\]\s*$", line)
        if m:
            tags += [tag.strip().strip("'\"") for tag in m.group(1).split(",") if tag.strip()]
        elif not in_block and not line.startswith(":"):
            break
        i += 1
    return tags


def where_line(text: str) -> tuple[list[tuple[str, list[str]]], str]:
    """The files and functions a `Where:` line names, each file with the functions after it, and
    what is wrong with its form."""
    locations: list[tuple[str, list[str]]] = []
    for item in re.findall(r"`([^`]+)`", text):
        if "/" in item or re.search(r"\.(h|cpp|c|py)$", item):
            locations.append((item, []))
        elif not locations:
            return [], f"names `{item}` before any file"
        else:
            locations[-1][1].append(item)
    if not locations:
        return [], "names no file"
    return locations, ""


def defines(text: str, name: str) -> bool:
    """Whether a source declares `name` (`a::b` reads as each part): a function, a type, a
    template or a constant of that name."""
    parts = [part for part in name.split("::") if part]
    if not parts or not all(re.search(r"\b" + re.escape(part) + r"\b", text) for part in parts):
        return False
    last = re.escape(parts[-1])
    return bool(re.search(r"\b(?:struct|class|enum|using)\s+" + last + r"\b", text)
                or re.search(r"\b" + last + r"\s*(?:\(|<|\{|=|\[)", text))


def units(root: pathlib.Path) -> tuple[dict[str, Unit], list[tuple[str, str]], list[str]]:
    """The units the design notebooks declare, by identifier; each citation an `assert` cell makes
    (where, unit); and what is wrong with the notebooks' anchors, `Where:` lines and markers."""
    declared: dict[str, Unit] = {}
    cited: list[tuple[str, str]] = []
    failures: list[str] = []
    for path in design_notebooks(root):
        rel = path.relative_to(root).as_posix()
        lines = path.read_text().splitlines()
        fence, tags = "", []          # the open fence, and the open code cell's tags
        unit, level = None, 0         # the unit whose section is being read, and its heading's level
        for i, line in enumerate(lines):
            where = f"{rel}:{i + 1}"
            if fence:
                if line.strip() == fence:
                    fence = ""
                    continue
                for m in DESIGN_MARKER.finditer(line):
                    for ident in [p.strip() for p in m.group(1).split(",") if p.strip()]:
                        if "assert" in tags:
                            cited.append((where, ident))
                        else:
                            failures.append(f"{where}: cites {ident} outside an assert cell (tag the cell "
                                            f"assert, or cite the unit from one)")
                continue
            m = CODE_CELL.match(line) or FENCE.match(line)
            if m:
                fence, tags = m.group(1), (cell_tags(lines, i) if CODE_CELL.match(line) else [])
                continue
            for m in DESIGN_MARKER.finditer(line):
                failures.append(f"{where}: an @design marker outside a code cell (cite a unit from an assert cell)")
            heading = HEADING.match(line)
            if heading and unit is not None and len(heading.group(1)) <= level and \
                    not (i > 0 and ANCHOR.match(lines[i - 1].strip())):
                unit = None
            anchor = ANCHOR.match(line.strip())
            if anchor:
                ident = anchor.group(1)
                following = next((x for x in lines[i + 1:] if x.strip()), "")
                below = HEADING.match(following)
                if not below:
                    failures.append(f"{where}: the anchor of {ident} is not on the line before a heading")
                if ident in declared:
                    failures.append(f"{where}: {ident} is declared again (first at {declared[ident].where})")
                    unit = None
                    continue
                unit, level = Unit(where), (len(below.group(1)) if below else 7)
                declared[ident] = unit
                continue
            said = WHERE.match(line)
            if said and unit is not None:
                found, wrong = where_line(said.group(1))
                if wrong:
                    failures.append(f"{where}: a Where line that {wrong}")
                unit.locations += [(file, names, where) for file, names in found]
    for ident, unit in sorted(declared.items()):
        if not unit.locations:
            failures.append(f"{unit.where}: {ident} does not say where it is (a line `Where:` with its file and "
                            f"functions in backquotes)")
        for file, names, where in unit.locations:
            source = root / file
            if not source.is_file():
                failures.append(f"{where}: {ident} is in {file}, which does not exist")
                continue
            text = source.read_text()
            for name in names:
                if not defines(text, name):
                    failures.append(f"{where}: {ident} is {name} in {file}, which declares no {name}")
    return declared, cited, failures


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
        self.units: list[str] = []         # the units its @design markers name
        self.unit_prose: list[str] = []    # units named in the comment, markers aside
        self.apart: list[str] = []         # its @relation markers not on the line directly above it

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
        for m in list(DESIGN_MARKER.finditer(line))[::-1]:
            self.units += [part.strip() for part in m.group(1).split(",") if part.strip()]
            line = line[:m.start()] + line[m.end():]
        self.prose += CITED.findall(line)
        self.unit_prose += UNIT_NAMED.findall(line)


def tests(root: pathlib.Path) -> tuple[list[Test], list[str]]:
    """Every test, with what the comment block directly above it cites (and where an @relation
    marker of it stands apart from it: StrictDoc's reader of C++ looks for a marker of scope
    function on the line directly above the function); and the markers that stand above no test."""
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
                    if MARKER.search(lines[j]) and j != i - 1:
                        test.apart.append(f"{rel}:{j + 1}")
                    j -= 1
                found.append(test)
        stray += [f"{rel}:{i + 1}" for i, line in enumerate(lines)
                  if (MARKER.search(line) or DESIGN_MARKER.search(line)) and i not in read]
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
        print(":".join(sorted({gtest_pattern(t) for t in found if (t.markers or t.units) and t.macro != "FILE"})))
        return 0
    declared, failures = documents(root)
    failures += retired(root)
    cited_by: dict[str, list[str]] = {ident: [] for ident in declared}
    failures += [f"{where}: an @relation or @design marker that stands above no test" for where in stray]
    failures += [f"{where}: an @relation marker that is not the line directly above its test, where StrictDoc "
                 "reads it (an @design marker stands above it)"
                 for test in found for where in test.apart]
    unit_declared, notebook_cited, unit_failures = units(root)
    failures += unit_failures
    tested: dict[str, list[str]] = {ident: [] for ident in unit_declared}
    for where, ident in notebook_cited:
        if ident not in unit_declared:
            failures.append(f"{where}: cites {ident}, which no design notebook ({NOTEBOOKS}/*.md) declares")
    for test in found:
        where, name = test.where, test.label
        scope = "line" if test.macro == "FILE" else "function"
        if not test.prose and not test.markers and not test.units:
            failures.append(f"{where}: {name} cites no requirement or unit (put its marker above it: "
                            f"// @relation(CAT-..., scope={scope}))")
        for ident in test.units:
            if ident not in unit_declared:
                failures.append(f"{where}: {name} has an @design marker for {ident}, which no design notebook "
                                f"({NOTEBOOKS}/*.md) declares")
            elif name not in tested[ident]:
                tested[ident].append(name)
        for ident in test.unit_prose:
            if ident not in test.units:
                failures.append(f"{where}: {name} names {ident} in its comment but not by a marker: "
                                f"// @design({ident})")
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
            if DESIGN_MARKER.search(line) and path.suffix != ".md" and not rel.startswith("tests/"):
                failures.append(f"{rel}:{number}: an @design marker outside the battery (a unit is cited by "
                                f"its tests, under tests/)")
            for ident in REQREF.findall(line):
                if ident not in declared:
                    failures.append(f"{rel}:{number}: @reqref{{{ident}}} links to no requirement of {DOCUMENTS}/*.sdoc")
    for ident, names in sorted(cited_by.items()):
        if not names and not LIBRARY.fullmatch(ident):
            failures.append(f"{declared[ident].where}: {ident} is cited by no test")
    for ident, names in sorted(tested.items()):
        if not names:
            failures.append(f"{unit_declared[ident].where}: {ident} is cited by no test of the battery "
                            f"(// @design({ident}) above one; a notebook's assertion does not stand for one)")
    verified, reports = verifications(root, declared, cited_by)
    failures += verified
    if args.trace:
        rows = ["| Requirement | Declared | Verified by | Tests |", "|---|---|---|---|"]
        rows += [f"| {i} | `{declared[i].where}` | {'; '.join(declared[i].verified_by or [])} | "
                 f"{', '.join(f'`{n}`' for n in cited_by[i])} |" for i in sorted(declared)]
        rows += [f"| {i} | `{unit_declared[i].where}` | unit | {', '.join(f'`{n}`' for n in tested[i])} |"
                 for i in sorted(unit_declared)]
        args.trace.write_text("\n".join(rows) + "\n")
    library = sum(1 for i in declared if LIBRARY.fullmatch(i))
    for line in reports:
        print(f"requirements trace: {line}")
    return common.report(failures, f"requirements trace: {len(declared)} requirement(s) in {DOCUMENTS}/, "
                                   f"{len(unit_declared)} unit(s) in {NOTEBOOKS}/, "
                                   f"{len(found)} test(s), each traced; {library} of the library's, each "
                                   f"verification resolved but the {len(reports)} by children, reported above.")


if __name__ == "__main__":
    sys.exit(main())
