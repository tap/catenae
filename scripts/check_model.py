#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The architecture model's checks: models/ held to the tree (the plan's section 5.4).

    scripts/check_model.py --write-requirements
    scripts/check_model.py [--opensysml BIN] [--record FILE] [--views DIR [--plantuml JAR]]
    scripts/check_model.py --snippets [--opensysml BIN]

The model is models/*.sysml and models/families/*.sysml; models/requirements.sysml is written
from requirements/library.sdoc by --write-requirements, one requirement usage for each library
requirement, its UID the short name and its title the name.

Check 1 runs OpenSysML over the model (`-strict`, which makes non-conforming notation an error)
and fails on each error and each warning, with its file and line. OpenSysML then exports the model
in the SysML v2 API's JSON form, and checks 2 to 10 read that export through one reader of the
API's standard properties alone, so another conforming tool's export would give the same facts.
Check 1 also fails an export that is not a list of elements or holds none, and one that does not
hold a root namespace with a package for each model file: the packages the reader walks are the
export's own, so none goes unread and no check runs on nothing.
(The pilot ran the OMG pilot implementation beside it, through the same reader, and the two gave
the same facts; docs/sketches/models-and-design/findings.md has its record, and commit 2307dbe its
runner.)

2. Coverage: no file under include/catenae/, src/, tools/config/ and capi/ owned twice, no path
   named that does not exist, and no part that owns a file and is not reached from
   Catenae::Library through the families' part usages. A part whose detailed design is a design
   notebook says so (`@Detailed { notebook = "design/svf.md"; }`): the notebook exists, and each
   design notebook (design/*.md but its README) is some part's.
3. Dependencies: an include from one part's file to another's in another package, where the
   model declares no dependency between the two packages; a cycle between packages. A quoted
   include is resolved as the build resolves it: the file's own directory, its target's
   directories (capi/'s search examples/ too), then include/, and catenae/config.h as the
   tools/config/config.h.in it is written from; an include that resolves to none is reported.
4. Requirements: each component names its documents, or none with a reason; each satisfies a
   library requirement, or none with a reason; a satisfy names a requirement of the generated
   package and declares none; models/requirements.sysml is its generator's output.
5. Variants: each variation point's variants are the build's, read from CMakeLists.txt, wscript
   and scripts/amalgamate.py, and each option a build gives a set of values is a variation point:
   a CMake cache variable with a STRINGS property, the FFT formats' lists, and a waf or
   amalgamate option with choices. A boolean option, or a CMake string with no STRINGS, is not
   read.
6. The umbrella: a part marked public names a header catenae/catenae.h includes and owns it, and
   a public header a part owns is marked.
7. Parents: a Parent in a document a part names is among that part's satisfied requirements.
8. The seeded defects a tool misses (models/tests/): a cycle of specializations.
9. Lifecycles and threads: each transition's accepted item and each message's item names a member
   function found in the header it gives, and each names requirements a test cites; a message's
   header is one its component owns.
10. Ranges: a part below the depth rule (design/README.md) whose card's Limits row does not name
   each template parameter other than the sample type. Reported, not failed, until the whole model
   gives the seven cards their rows.

Until the whole model (CA's fourth pull request) what the model does not yet hold is reported,
not failed: a file no part owns, an include of one, a document no part names, a library
requirement no part satisfies, and an umbrella header no part marks public. Everything the model
holds is checked.

--snippets runs each seeded defect of models/tests/ through each tool given, and holds its
diagnostics to the snippet's `// Expect <tool>: <regex>` lines; `// Expect <tool>: none` records a
miss, and `// Expect check_model: <regex>` what check 8 reports instead, on that tool's export.
--record writes what the tool did (its time, its diagnostics, its export's size) as JSON.
--detailed-by FILE writes, as JSON, each design notebook the model names with the files its parts
own: design.yml runs a notebook's long sweeps when a change touches one of them.
--views DIR draws the five views of the plan's section 5.6 as SVG, with a page, into DIR: PlantUML
sources written from the facts, drawn by the jar --plantuml names (scripts/fetch_sysml_tools.sh
fetches it, pinned).
"""
import argparse
import ast
import html
import json
import os
import pathlib
import re
import subprocess
import sys
import tempfile
import time

import check_requirements

ROOT = pathlib.Path(__file__).resolve().parent.parent
MODEL_FILES = ("models/*.sysml", "models/families/*.sysml")
SNIPPETS = "models/tests"
REQUIREMENTS_SYSML = "models/requirements.sysml"
LIBRARY = "requirements/library.sdoc"
UNNAMED = {"requirements/library.sdoc", "requirements/measure.sdoc"}
OWNED_ROOTS = ("include/catenae", "src", "tools/config", "capi")
UMBRELLA = "include/catenae/catenae.h"
LIBRARY_PART = "Catenae::Library"
DEPTH = "design/README.md"
REQUIREMENTS_PACKAGE = "CatenaeLibraryRequirements"
WHOLE = False  # CA's fourth pull request: what the model does not yet hold fails from then on


# --- The tools --------------------------------------------------------------------------------

class Diagnostic:
    def __init__(self, tool: str, path: str, line: int, column: int, severity: str, message: str):
        self.tool, self.path, self.line, self.column = tool, path, line, column
        self.severity, self.message = severity, message

    def __str__(self) -> str:
        return f"{self.path}:{self.line}:{self.column}: {self.severity}: {self.message} [{self.tool}]"


class Run:
    """What one tool did with the model: its diagnostics, its export and its time."""

    def __init__(self, tool: str):
        self.tool = tool
        self.diagnostics: list[Diagnostic] = []
        self.elements: list[dict] = []
        self.validate_seconds = 0.0
        self.export_seconds = 0.0
        self.export_bytes = 0
        self.failure = ""


def model_files(root: pathlib.Path) -> list[str]:
    files: list[str] = []
    for pattern in MODEL_FILES:
        files += sorted(p.relative_to(root).as_posix() for p in root.glob(pattern))
    return files


def run_opensysml(binary: str, root: pathlib.Path, files: list[str], export: bool = True) -> Run:
    run = Run("opensysml")
    start = time.monotonic()
    r = subprocess.run([binary, "-strict", "-format", "json", "-validate", *files], cwd=root,
                       capture_output=True, text=True)
    run.validate_seconds = time.monotonic() - start
    try:
        report = json.loads(r.stdout)
    except json.JSONDecodeError:
        run.failure = f"opensysml printed no report (exit {r.returncode}): {r.stderr.strip()[:300]}"
        return run
    for d in report.get("diagnostics") or []:
        run.diagnostics.append(Diagnostic("opensysml", d.get("file", "?"), d.get("line", 0), d.get("column", 0),
                                          d.get("severity", "error"), d.get("message", "")))
    if r.returncode != 0 and not run.diagnostics:
        run.failure = f"opensysml exited {r.returncode} with no diagnostic"
    if not export or any(d.severity == "error" for d in run.diagnostics):
        return run
    with tempfile.TemporaryDirectory() as tmp:
        out = pathlib.Path(tmp) / "model.json"
        start = time.monotonic()
        r = subprocess.run([binary, "-convert", "api-json", "-o", str(out), *files], cwd=root,
                           capture_output=True, text=True)
        run.export_seconds = time.monotonic() - start
        if r.returncode != 0 or not out.exists():
            run.failure = f"opensysml's export failed (exit {r.returncode}): {r.stderr.strip()[:300]}"
            return run
        run.export_bytes = out.stat().st_size
        elements = json.loads(out.read_text())
    # An export that holds no element would leave checks 2 to 10 nothing to read: it fails here.
    if not isinstance(elements, list):
        run.failure = f"opensysml's export is not a list of elements (it is a {type(elements).__name__})"
    elif not elements:
        run.failure = "opensysml's export holds no element"
    else:
        run.elements = elements
    return run


# --- The reader -------------------------------------------------------------------------------

def ident(x) -> str | None:
    return x.get("@id") if isinstance(x, dict) else x


PACKAGES = ("Package", "LibraryPackage")


class Model:
    """The facts checks 2 to 10 read, from an export of the SysML v2 API's JSON form, through its
    standard properties alone. The packages it walks are the export's own: those each file's root
    namespace owns, whatever their notation, so no package goes unread for being spelled in a way
    a reader of the text does not expect."""

    def __init__(self, elements: list[dict]):
        self.by_id = {e["@id"]: e for e in elements if e.get("@id")}
        self.parent: dict[str, str] = {}
        self.qname: dict[str, str] = {}
        # A file's root namespace is the one element no relationship owns; each holds the file's
        # packages, and one that holds none is a file whose package was not exported.
        self.files = [e for e in self.by_id.values() if e.get("@type") == "Namespace" and not e.get("owningRelationship")]
        roots, self.empty_files = [], 0
        for namespace in self.files:
            packages = [c for _, c in self.children(namespace["@id"]) if c.get("@type") in PACKAGES]
            roots += packages
            self.empty_files += not packages
        self.packages = sorted(self.name(p) or "?" for p in roots)
        for package in sorted(roots, key=lambda p: self.name(p) or ""):
            self._walk(package["@id"], self.name(package) or "?")

    # The tree, walked from each of the model's packages through owning relationships.
    def _walk(self, i: str, qualified: str) -> None:
        if i in self.qname:
            return
        self.qname[i] = qualified
        for _, child in self.children(i):
            name = self.name(child)
            if name is not None and child["@id"] not in self.qname:
                self.parent[child["@id"]] = i
                self._walk(child["@id"], f"{qualified}::{name}")
            elif child["@id"] not in self.qname:
                self.parent[child["@id"]] = i
                self._walk(child["@id"], f"{qualified}::@")

    def children(self, i: str):
        e = self.by_id.get(i, {})
        for r in e.get("ownedRelationship") or []:
            rel = self.by_id.get(ident(r))
            if rel is None:
                continue
            for c in rel.get("ownedRelatedElement") or []:
                child = self.by_id.get(ident(c))
                if child is not None:
                    yield rel, child

    def relationships(self, i: str):
        e = self.by_id.get(i, {})
        for r in e.get("ownedRelationship") or []:
            rel = self.by_id.get(ident(r))
            if rel is not None:
                yield rel

    @staticmethod
    def name(e: dict) -> str | None:
        return e.get("declaredName") or e.get("name")

    def of(self, kind: str) -> list[dict]:
        return [e for e in self.by_id.values() if e.get("@type") == kind and e["@id"] in self.qname]

    def q(self, i: str | None) -> str:
        if i is None:
            return "?"
        if i in self.qname:
            return self.qname[i]
        e = self.by_id.get(i, {})
        return e.get("qualifiedName") or self.name(e) or i

    def package_of(self, i: str) -> str:
        return self.q(i).split("::")[0]

    def typing(self, i: str) -> str | None:
        for rel in self.relationships(i):
            if rel.get("@type") in ("FeatureTyping", "ConjugatedPortTyping"):
                return ident(rel.get("type"))
        return None

    def generals(self, i: str) -> list[str]:
        return [ident(rel.get("superclassifier") or rel.get("general"))
                for rel in self.relationships(i) if rel.get("@type") == "Subclassification"]

    def referenced(self, i: str) -> str | None:
        for rel in self.relationships(i):
            if rel.get("@type") == "ReferenceSubsetting":
                return ident(rel.get("referencedFeature"))
        return None

    def values(self, i: str) -> list | None:
        """The values of an expression: a literal's, or each of a list's in order."""
        e = self.by_id.get(i)
        if e is None:
            return None
        kind = e.get("@type", "")
        if kind.startswith("Literal") and "value" in e:
            return [e["value"]]
        if kind == "OperatorExpression" and e.get("operator") == ",":
            found: list = []
            for rel, child in self.children(i):
                if rel.get("@type") != "ParameterMembership":
                    continue
                for vrel, value in self.children(child["@id"]):
                    if vrel.get("@type") == "FeatureValue":
                        inner = self.values(value["@id"])
                        if inner is None:
                            return None
                        found += inner
            return found
        return None

    def metadata(self, i: str) -> dict[str, dict[str, list]]:
        """The metadata annotating an element, by definition's name: each attribute's values."""
        found: dict[str, dict[str, list]] = {}
        for _, child in self.children(i):
            if child.get("@type") != "MetadataUsage":
                continue
            definition = self.by_id.get(self.typing(child["@id"]) or "", {})
            name = self.name(definition) or self.q(self.typing(child["@id"])).split("::")[-1]
            attributes: dict[str, list] = {}
            for _, feature in self.children(child["@id"]):
                if feature.get("@type") not in ("ReferenceUsage", "AttributeUsage"):
                    continue
                for vrel, value in self.children(feature["@id"]):
                    if vrel.get("@type") == "FeatureValue":
                        attributes[self.name(feature) or "?"] = self.values(value["@id"])
            found[name] = attributes
        return found


class Facts:
    """What the model says, as plain data."""

    def __init__(self, model: Model):
        self.parts: dict[str, dict] = {}
        self.families: dict[str, dict[str, str]] = {}  # family definition: usage -> part
        self.satisfy: list[dict] = []
        self.requirements: dict[str, str] = {}  # UID -> name
        self.dependencies: list[tuple[str, str]] = []
        self.items: dict[str, dict] = {}
        self.transitions: list[dict] = []
        self.messages: list[dict] = []
        self.variants: dict[str, dict] = {}
        self.specializations: list[tuple[str, str]] = []
        self.concepts: dict[str, dict] = {}  # a definition no component is: its ports
        self.states: dict[str, dict] = {}  # a state definition: its states, the first one entered,
        # and the state definitions it specializes
        m = model
        for e in m.of("RequirementUsage"):
            if m.package_of(e["@id"]) == REQUIREMENTS_PACKAGE and e.get("declaredShortName"):
                self.requirements[e["declaredShortName"]] = m.name(e) or ""
        for e in m.of("PartDefinition"):
            i, meta = e["@id"], m.metadata(e["@id"])
            for g in m.generals(i):
                self.specializations.append((m.q(i), m.q(g)))
            if "Owns" in meta:
                self.parts[m.q(i)] = {
                    "package": m.package_of(i),
                    "kinds": sorted(m.q(g) for g in m.generals(i)),
                    "owns": meta["Owns"].get("paths") or [],
                    "public": (meta.get("Public", {}).get("header") or [None])[0] if "Public" in meta else None,
                    "documents": meta.get("Specified", {}).get("documents") if "Specified" in meta else None,
                    "notebook": (meta["Detailed"].get("notebook") or [None])[0] if "Detailed" in meta else None,
                    "unspecified": (meta["Unspecified"].get("reason") or [""])[0] if "Unspecified" in meta else None,
                    "satisfies_none": (meta["SatisfiesNone"].get("reason") or [""])[0] if "SatisfiesNone" in meta else None,
                    "attributes": sorted(m.name(c) for _, c in m.children(i)
                                         if c.get("@type") == "AttributeUsage" and m.name(c)),
                    "sample_attributes": sorted(m.name(c) for _, c in m.children(i)
                                                if c.get("@type") == "AttributeUsage"
                                                and m.q(m.typing(c["@id"])).endswith("::Format")),
                }
            else:
                self.concepts[m.q(i)] = {"ports": sorted(f"{m.name(c)} : {m.q(m.typing(c['@id'])).split('::')[-1]}"
                                                         for _, c in m.children(i) if c.get("@type") == "PortUsage")}
            usages = {m.name(c): m.q(m.typing(c["@id"])) for _, c in m.children(i)
                      if c.get("@type") == "PartUsage" and m.name(c)}
            if usages:
                self.families[m.q(i)] = usages
        for e in m.of("StateDefinition"):
            states, initial = [], None
            for _, c in m.children(e["@id"]):
                if c.get("@type") == "StateUsage":
                    states.append(m.name(c))
                elif c.get("@type") == "SuccessionAsUsage":
                    targets = c.get("target") or []
                    target = ident(targets[0] if isinstance(targets, list) and targets else targets)
                    initial = m.name(m.by_id.get(target or "", {})) or initial
            self.states[m.q(e["@id"])] = {"states": states, "initial": initial,
                                          "generals": [m.q(g) for g in m.generals(e["@id"])]}
        for s in m.of("SatisfyRequirementUsage"):
            req = m.referenced(s["@id"])
            subject = None
            for rel, child in m.children(s["@id"]):
                if rel.get("@type") != "SubjectMembership":
                    continue
                for vrel, value in m.children(child["@id"]):
                    if vrel.get("@type") == "FeatureValue":
                        subject = ident(value.get("referent"))
                        if subject is None:
                            for r in m.relationships(value["@id"]):
                                if r.get("@type") == "Membership":
                                    subject = ident(r.get("memberElement"))
            req_e = m.by_id.get(req or "", {})
            self.satisfy.append({
                "where": m.q(m.parent.get(s["@id"])),
                "declares": bool(m.name(s)) or req is None,
                "requirement": req_e.get("declaredShortName") or m.q(req),
                "package": m.package_of(req) if req in m.qname else m.q(req).split("::")[0],
                "by": m.name(m.by_id.get(subject or "", {})) or m.q(subject),
            })
        for d in m.of("Dependency"):
            for c in d.get("client") or []:
                for s in d.get("supplier") or []:
                    self.dependencies.append((m.q(ident(c)), m.q(ident(s))))
        for e in m.of("ItemDefinition"):
            op = m.metadata(e["@id"]).get("Operation")
            if op is not None:
                self.items[m.q(e["@id"])] = {"member": (op.get("member") or [None])[0],
                                             "header": (op.get("header") or [None])[0]}
        for t in m.of("TransitionUsage"):
            item = None
            for trigger in t.get("triggerAction") or []:
                for rel, child in m.children(ident(trigger)):
                    if rel.get("@type") == "ParameterMembership":
                        item = m.q(m.typing(child["@id"])) if m.typing(child["@id"]) else item
            pinned = m.metadata(t["@id"]).get("Pinned", {}).get("requirements")
            self.transitions.append({"name": m.q(t["@id"]), "source": m.name(m.by_id.get(ident(t.get("source")), {})),
                                     "target": m.name(m.by_id.get(ident(t.get("target")), {})),
                                     "item": item, "pinned": pinned})
        for f in m.of("FlowUsage"):
            item, ends = None, []
            for rel, child in m.children(f["@id"]):
                if child.get("@type") == "PayloadFeature":
                    item = m.q(m.typing(child["@id"]))
                elif rel.get("@type") == "ParameterMembership" and child.get("@type") == "EventOccurrenceUsage":
                    ends.append(m.referenced(child["@id"]))
            parts = [m.q(m.typing(e)) if e and m.typing(e) else None for e in ends]
            self.messages.append({"name": m.q(f["@id"]), "item": item,
                                  "from": m.name(m.by_id.get(ends[0], {})) if ends else None,
                                  "to": m.name(m.by_id.get(ends[1], {})) if len(ends) > 1 else None,
                                  "parts": parts, "pinned": m.metadata(f["@id"]).get("Pinned", {}).get("requirements")})
        for e in m.of("EnumerationDefinition"):
            option = m.metadata(e["@id"]).get("BuildOption")
            literals = [m.name(c) for rel, c in m.children(e["@id"]) if rel.get("@type") == "VariantMembership"]
            self.variants[m.q(e["@id"])] = {"literals": literals,
                                            "option": {k: (v or [None])[0] for k, v in option.items()} if option else None}


# --- The tree ---------------------------------------------------------------------------------

def design_notebooks(root: pathlib.Path) -> list[str]:
    """The design notebooks' Markdown, design/<name>.md, its README aside."""
    return sorted(p.relative_to(root).as_posix() for p in (root / "design").glob("*.md") if p.name != "README.md")


def detailed_by(facts: "Facts") -> dict[str, list[str]]:
    """Each design notebook the model names, with the files of the parts whose detailed design it is."""
    owned: dict[str, set[str]] = {}
    for part in facts.parts.values():
        if part["notebook"]:
            owned.setdefault(part["notebook"], set()).update(part["owns"])
    return {notebook: sorted(paths) for notebook, paths in sorted(owned.items())}


def library_requirements(root: pathlib.Path) -> list[tuple[str, str]]:
    found = []
    text = (root / LIBRARY).read_text()
    for block in text.split("[REQUIREMENT]")[1:]:
        uid = re.search(r"^UID:\s*(\S+)", block, re.M)
        title = re.search(r"^TITLE:\s*(.+)$", block, re.M)
        if uid and title:
            found.append((uid.group(1), title.group(1).strip()))
    return found


def requirements_sysml(root: pathlib.Path) -> str:
    lines = ["// Copyright 2026 Timothy Place",
             "// Written by scripts/check_model.py --write-requirements from requirements/library.sdoc.",
             "", f"package {REQUIREMENTS_PACKAGE} {{",
             "    doc /* The library's requirements, each by its UID and its title; the text is the document's. */",
             ""]
    for uid, title in library_requirements(root):
        name = title.replace("\\", "\\\\").replace("'", "\\'")
        lines.append(f"    requirement <'{uid}'> '{name}';")
    lines.append("}")
    return "\n".join(lines) + "\n"


def tree_files(root: pathlib.Path) -> list[str]:
    found = []
    for top in OWNED_ROOTS:
        base = root / top
        if base.is_dir():
            found += [p.relative_to(root).as_posix() for p in sorted(base.rglob("*"))
                      if p.is_file() and "__pycache__" not in p.parts]
    return found


INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.M)
# The directories each root's targets search beyond include/, as its CMakeLists.txt gives them.
SEARCHED = {"capi": ("capi", "examples")}
# A header the build writes, and the file of the tree it is written from.
GENERATED = {"catenae/config.h": "tools/config/config.h.in"}


def includes(root: pathlib.Path, path: str) -> tuple[list[str], list[str]]:
    """The files of the tree a file's quoted includes name, resolved as the build resolves them
    (the including file's directory first, then its target's directories, include/ last, and a
    generated header as the file it is written from), and the names that resolve to none."""
    found, unresolved = [], []
    source = root / path
    if source.suffix not in (".h", ".cpp", ".in"):
        return found, unresolved
    searched = [source.parent] + [root / d for d in SEARCHED.get(path.split("/")[0], ())] + [root / "include"]
    for name in INCLUDE.findall(source.read_text()):
        candidates = [root / GENERATED[name]] if name in GENERATED else [d / name for d in searched]
        hit = next((c for c in candidates if c.is_file()), None)
        if hit is None:
            unresolved.append(name)
        else:
            found.append(pathlib.Path(os.path.normpath(hit)).relative_to(root).as_posix())
    return found, unresolved


def umbrella_headers(root: pathlib.Path) -> set[str]:
    return {f"include/{n}" for n in INCLUDE.findall((root / UMBRELLA).read_text())}


def code_of(path: pathlib.Path) -> str:
    """A header's code, its comments and string literals blanked."""
    text = path.read_text()
    text = re.sub(r"//[^\n]*", "", text)
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    return re.sub(r'"(?:\\.|[^"\\])*"', '""', text)


def build_choices(root: pathlib.Path) -> dict[str, dict[str, list[str]]]:
    """Each build's options and their choices: cmake by cache variable, waf and amalgamate by
    option."""
    cmake: dict[str, list[str]] = {}
    text = (root / "CMakeLists.txt").read_text()
    for name, values in re.findall(r"set_property\(CACHE\s+(\w+)\s+PROPERTY\s+STRINGS\s+([^)]*)\)", text):
        cmake[name] = values.split()
    for fmt, values in re.findall(r'"(F32|F64|Q15|Q31);([a-z|]+)"', text):
        cmake[f"CATENAE_FFT_{fmt}"] = values.split("|")

    def python_options(path: pathlib.Path, call: str) -> dict[str, list[str]]:
        source = path.read_text()
        found: dict[str, list[str]] = {}
        tree = ast.parse(source)
        fft: dict[str, list[str]] = {}
        for node in ast.walk(tree):
            if isinstance(node, ast.Assign) and any(isinstance(t, ast.Name) and t.id == "FFT_CHOICES" for t in node.targets):
                fft = ast.literal_eval(node.value)
            if isinstance(node, ast.Call) and getattr(node.func, "attr", "") == call and node.args:
                first = node.args[0]
                if isinstance(first, ast.Constant) and isinstance(first.value, str):
                    for kw in node.keywords:
                        if kw.arg == "choices":
                            try:
                                found[first.value] = [str(v) for v in ast.literal_eval(kw.value)]
                            except ValueError:
                                pass
        for name, values in fft.items():
            found[f"--fft-{name}"] = list(values)
        return found

    return {"cmake": cmake, "waf": python_options(root / "wscript", "add_option"),
            "amalgamate": python_options(root / "scripts" / "amalgamate.py", "add_argument")}


def depth_headers(root: pathlib.Path) -> set[str]:
    """The public headers design/README.md's notebooks cover, from its table's Headers column:
    those that meet the depth rule."""
    text = (root / DEPTH).read_text()
    section = text.split("## The notebooks", 1)[-1].split("\n## ", 1)[0]
    found = set()
    for row in section.splitlines():
        if row.startswith("| `"):
            found |= {f"include/catenae/{name}" for name in re.findall(r"`([\w/]+\.h)`", row.split("|")[2])}
    return found


def card_limits(path: pathlib.Path) -> str | None:
    for line in path.read_text().splitlines():
        if not line.startswith("///"):
            if line.strip() and not line.startswith("//"):
                break
            continue
        m = re.match(r"///\s*\|\s*Limits\s*\|(.*)\|\s*$", line)
        if m:
            return m.group(1).strip()
    return None


# --- The checks -------------------------------------------------------------------------------

class Report:
    def __init__(self):
        self.failures: list[str] = []
        self.reported: list[str] = []

    def fail(self, check: int, text: str) -> None:
        self.failures.append(f"check {check}: {text}")

    def missing(self, check: int, text: str) -> None:
        (self.failures if WHOLE else self.reported).append(f"check {check}: {text}")


def locate(root: pathlib.Path, files: list[str], qualified: str) -> str:
    """Where a definition stands in the model's files, by its last name."""
    name = qualified.split("::")[-1]
    pattern = re.compile(r"\b(?:def|part|transition|message|state|requirement)\s+" + re.escape(name) + r"\b")
    for f in files:
        for n, line in enumerate((root / f).read_text().splitlines(), 1):
            if pattern.search(line):
                return f"{f}:{n}"
    return qualified


def specialization_cycles(pairs: list[tuple[str, str]]) -> list[list[str]]:
    graph: dict[str, list[str]] = {}
    for specific, general in pairs:
        graph.setdefault(specific, []).append(general)
    cycles, state = [], {}

    def visit(node: str, path: list[str]) -> None:
        state[node] = 1
        for nxt in graph.get(node, []):
            if state.get(nxt) == 1:
                cycles.append(path[path.index(nxt):] + [nxt] if nxt in path else [node, nxt])
            elif state.get(nxt) is None:
                visit(nxt, path + [nxt])
        state[node] = 2

    for node in sorted(graph):
        if state.get(node) is None:
            visit(node, [node])
    return cycles


def package_cycles(deps: list[tuple[str, str]]) -> list[list[str]]:
    return specialization_cycles([(a.split("::")[0], b.split("::")[0]) for a, b in deps])


def check(root: pathlib.Path, facts: Facts, report: Report, files: list[str]) -> None:
    parts = facts.parts
    owners: dict[str, list[str]] = {}
    for name, part in parts.items():
        for path in part["owns"]:
            owners.setdefault(path, []).append(name)

    # 2. Coverage.
    for path, names in sorted(owners.items()):
        if len(names) > 1:
            report.fail(2, f"{path} is owned by {', '.join(names)}")
        if not (root / path).is_file():
            report.fail(2, f"{locate(root, files, names[0])}: {names[0]} owns {path}, which does not exist")
    unowned = [p for p in tree_files(root) if p not in owners]
    for path in unowned:
        report.missing(2, f"{path} is owned by no part")
    reached, todo = set(), [LIBRARY_PART]
    while todo:
        definition = todo.pop()
        if definition not in reached:
            reached.add(definition)
            todo += facts.families.get(definition, {}).values()
    if LIBRARY_PART not in facts.families:
        report.fail(2, f"the model has no {LIBRARY_PART} that holds the families")
    for name in sorted(parts):
        if name not in reached:
            report.fail(2, f"{locate(root, files, name)}: {name} owns files and is not reached from {LIBRARY_PART}")
    detailed = {part["notebook"] for part in parts.values() if part["notebook"]}
    for name, part in sorted(parts.items()):
        notebook = part["notebook"]
        if notebook is not None and not (re.fullmatch(r"design/[\w-]+\.md", notebook) and (root / notebook).is_file()):
            report.fail(2, f"{locate(root, files, name)}: {name}'s detailed design is {notebook}, which is no design "
                           f"notebook of the tree (design/<name>.md)")
    for notebook in design_notebooks(root):
        if notebook not in detailed:
            report.fail(2, f"{notebook} is the detailed design of no part (@Detailed {{ notebook = \"{notebook}\"; }})")

    # 3. Dependencies.
    allowed = {(a.split("::")[0], b.split("::")[0]) for a, b in facts.dependencies}
    for name, part in sorted(parts.items()):
        if part["package"] == "Catenae":  # the umbrella, above every family
            continue
        for path in part["owns"]:
            if not (root / path).is_file():
                continue
            found, unresolved = includes(root, path)
            for name in unresolved:
                report.missing(3, f'{path} includes "{name}", which resolves to no file of the tree')
            for target in found:
                if target not in owners:
                    report.missing(3, f"{path} includes {target}, which no part owns")
                    continue
                other = parts[owners[target][0]]["package"]
                if other != part["package"] and (part["package"], other) not in allowed:
                    report.fail(3, f"{path} ({name}) includes {target} ({owners[target][0]}), but "
                                   f"{part['package']} declares no dependency on {other}")
    for cycle in package_cycles(facts.dependencies):
        report.fail(3, f"the packages' dependencies form a cycle: {' -> '.join(cycle)}")

    # 4. Requirements.
    for name, part in sorted(parts.items()):
        where = locate(root, files, name)
        if part["documents"] is None and part["unspecified"] is None:
            report.fail(4, f"{where}: {name} names no document and gives no reason (Specified or Unspecified)")
        if part["documents"] is not None and part["unspecified"] is not None:
            report.fail(4, f"{where}: {name} names documents and says it has none")
        for doc in part["documents"] or []:
            if not (root / doc).is_file():
                report.fail(4, f"{where}: {name} names {doc}, which does not exist")
        if part["unspecified"] == "" or part["satisfies_none"] == "":
            report.fail(4, f"{where}: {name} gives an empty reason")
    named = {d for part in parts.values() for d in part["documents"] or []}
    for doc in sorted(p.relative_to(root).as_posix() for p in (root / "requirements").glob("*.sdoc")):
        if doc not in named and doc not in UNNAMED:
            report.missing(4, f"{doc} is named by no part")
    satisfied_by: dict[str, set[str]] = {}
    for s in facts.satisfy:
        if s["declares"]:
            report.fail(4, f"a satisfy in {s['where']} declares a requirement instead of naming one")
            continue
        if s["package"] != REQUIREMENTS_PACKAGE:
            report.fail(4, f"a satisfy in {s['where']} names {s['requirement']}, outside {REQUIREMENTS_PACKAGE}")
            continue
        part = facts.families.get(s["where"], {}).get(s["by"])  # the usage of the satisfy's own family
        if part is None or part not in parts:
            report.fail(4, f"a satisfy in {s['where']} is by {s['by']}, which is no component's usage")
            continue
        satisfied_by.setdefault(part, set()).add(s["requirement"])
    for name, part in sorted(parts.items()):
        has = bool(satisfied_by.get(name))
        if not has and part["satisfies_none"] is None:
            report.fail(4, f"{locate(root, files, name)}: {name} satisfies no library requirement and gives no reason")
        if has and part["satisfies_none"] is not None:
            report.fail(4, f"{locate(root, files, name)}: {name} satisfies requirements and says it satisfies none")
    declared = dict(library_requirements(root))
    for uid in sorted(declared):
        if uid not in facts.requirements:
            report.fail(4, f"{uid} is not in {REQUIREMENTS_SYSML}")
        elif not any(uid in reqs for reqs in satisfied_by.values()):
            report.missing(4, f"{uid} is satisfied by no part")
    if (root / REQUIREMENTS_SYSML).read_text() != requirements_sysml(root):
        report.fail(4, f"{REQUIREMENTS_SYSML} is not its generator's output: run scripts/check_model.py --write-requirements")

    # 5. Variants.
    builds = build_choices(root)
    modelled: dict[str, set[str]] = {b: set() for b in builds}
    for name, variant in sorted(facts.variants.items()):
        option = variant["option"]
        if option is None:
            continue
        literals = [v.strip("'") for v in variant["literals"]]
        for build, choices in builds.items():
            key = option.get(build)
            if key is None:
                continue
            modelled[build].add(key)
            if key not in choices:
                report.fail(5, f"{locate(root, files, name)}: {name} names {build}'s {key}, which it does not define")
            elif sorted(choices[key]) != sorted(literals):
                report.fail(5, f"{locate(root, files, name)}: {name} is {literals}, {build}'s {key} is {choices[key]}")
    for build, choices in builds.items():
        for key in sorted(choices):
            if key not in modelled[build]:
                report.fail(5, f"{build}'s {key} is no variation point of the model")

    # 6. The umbrella.
    umbrella = umbrella_headers(root)
    marked = set()
    for name, part in sorted(parts.items()):
        header = part["public"]
        for path in part["owns"]:
            if path in umbrella and path != header:
                report.fail(6, f"{locate(root, files, name)}: {name} owns {path}, a public header, and is not public by it")
        if header is None:
            continue
        marked.add(header)
        if header not in part["owns"]:
            report.fail(6, f"{locate(root, files, name)}: {name} is public by {header}, which it does not own")
        if header not in umbrella:
            report.fail(6, f"{locate(root, files, name)}: {name} is public by {header}, which {UMBRELLA} does not include")
    for header in sorted(umbrella - marked):
        report.missing(6, f"{header} is in the umbrella, and no part is public by it")

    # 7. Parents.
    documents, _ = check_requirements.documents(root)
    for name, part in sorted(parts.items()):
        for doc in part["documents"] or []:
            for uid, req in documents.items():
                if not req.where.startswith(doc + ":"):
                    continue
                for parent in req.parents:
                    if parent not in satisfied_by.get(name, set()):
                        report.fail(7, f"{req.where}: {uid}'s Parent {parent} is not satisfied by {name}")

    # 8. What a tool misses.
    for cycle in specialization_cycles(facts.specializations):
        report.fail(8, f"a cycle of specializations: {' :> '.join(cycle)}")

    # 9. Lifecycles and threads.
    tests, _ = check_requirements.tests(root)
    cited = {m for t in tests for m in t.markers}

    def operation(kind: str, name: str, item: str | None, pinned: list | None) -> str | None:
        where = locate(root, files, name)
        if item is None or item not in facts.items:
            report.fail(9, f"{where}: {kind} {name} carries no item with an Operation")
            return None
        member, header = facts.items[item]["member"], facts.items[item]["header"]
        if not header or not (root / header).is_file():
            report.fail(9, f"{where}: {item}'s header {header} does not exist")
        elif not member or not re.search(r"\b" + re.escape(member) + r"\s*\(", code_of(root / header)):
            report.fail(9, f"{where}: {item}'s member function {member} is not in {header}")
        if not pinned:
            report.fail(9, f"{where}: {kind} {name} names no requirement that pins it")
        for uid in pinned or []:
            if uid not in documents:
                report.fail(9, f"{where}: {kind} {name} names {uid}, which no document declares")
            elif uid not in cited:
                report.fail(9, f"{where}: {kind} {name} names {uid}, which no test cites")
        return header

    for t in facts.transitions:
        operation("transition", t["name"], t["item"], t["pinned"])
    for msg in facts.messages:
        header = operation("message", msg["name"], msg["item"], msg["pinned"])
        if header and not any(p in parts and header in parts[p]["owns"] for p in msg["parts"]):
            report.fail(9, f"{locate(root, files, msg['name'])}: message {msg['name']} calls into {header}, "
                           f"which neither of its ends' components owns")

    # 10. Ranges.
    deep = depth_headers(root)
    for name, part in sorted(parts.items()):
        header = part["public"]
        params = [a for a in part["attributes"] if a not in part["sample_attributes"]]
        if header is None or header in deep or not params:
            continue
        limits = card_limits(root / header)
        if limits is not None and limits.lower().startswith("none"):
            continue
        absent = [a for a in params if limits is None or f"`{a}`" not in limits]
        if absent:
            report.reported.append(f"check 10: {header}'s card does not range {', '.join(absent)} in its Limits row"
                                   + (" (it has none)" if limits is None else ""))


# --- The views --------------------------------------------------------------------------------

VIEWS = (
    ("families", "The families", "Each family's components, and the dependencies the model allows "
     "between families: an include from one family's file into another's is allowed only along an arrow."),
    ("contracts", "The contract layer", "The concepts a component is, with their ports, and the components "
     "that are more than a component: a stage or a junction."),
    ("lifecycles", "The lifecycles", "Each state machine of a contract: its states, the operation each "
     "transition accepts and the requirements that pin it."),
    ("threads", "A junction's two threads", "Each message between a thread and the junction: the member "
     "function it is and the requirements that pin it."),
    ("variants", "The variation points", "Each option to which the three builds give a set of values, "
     "with those values and its name in CMake, waf and the amalgamation."),
)
SITE_REQUIREMENTS = "../requirements/requirements/"


def puml_name(name: str) -> str:
    """A qualified name as a PlantUML alias."""
    return name.replace("::", "_")


def document_page(doc: str, uid: str = "") -> str:
    return SITE_REQUIREMENTS + pathlib.Path(doc).name + ".html" + (f"#{uid}" if uid else "")


# Each view is laid out by PlantUML's own port of dot (smetana), so its drawing is a function of
# the pinned jar alone, and not of a graphviz the host has.
PUML_HEAD = ("@startuml\n!pragma layout smetana\n!theme plain\nskinparam defaultFontName Helvetica\n"
             "skinparam shadowing false\nhide empty members\n")


def view_sources(root: pathlib.Path, facts: Facts) -> dict[str, str]:
    """The five views as PlantUML sources, from the facts alone."""
    documents, _ = check_requirements.documents(root)
    where = {uid: req.where.split(":")[0] for uid, req in documents.items()}
    out: dict[str, str] = {}

    def part_link(name: str) -> str:
        docs = facts.parts[name]["documents"] or []
        return f" [[{document_page(docs[0])}]]" if docs else ""

    def pin_link(pins: list | None, text: str) -> str:
        pins = pins or []
        if pins and pins[0] in where:
            return f"[[{document_page(where[pins[0]], pins[0])} {text}]]"
        return text

    # The families and the dependencies between them.
    packages: dict[str, list[str]] = {}
    for name, part in sorted(facts.parts.items()):
        packages.setdefault(part["package"], []).append(name)
    lines = [PUML_HEAD, "left to right direction\n"]
    for package, names in sorted(packages.items()):
        lines.append(f"package {package} {{\n")
        lines += [f'  component "{n.split("::")[-1]}" as {puml_name(n)}{part_link(n)}\n' for n in names]
        lines.append("}\n")
    for client, supplier in sorted(set((a.split("::")[0], b.split("::")[0]) for a, b in facts.dependencies)):
        lines.append(f"{client} ..> {supplier} : may include\n")
    out["families"] = "".join(lines) + "@enduml\n"

    # The contract layer.
    lines = [PUML_HEAD, "left to right direction\n"]
    concepts = {n: c for n, c in facts.concepts.items() if n.startswith("CatenaeContracts::")}
    for name, concept in sorted(concepts.items()):
        ports = "".join(f"  port {p}\n" for p in concept["ports"])
        lines.append(f'class "{name.split("::")[-1]}" as {puml_name(name)} <<part def>> {{\n{ports}}}\n')
    for name, part in sorted(facts.parts.items()):
        for kind in part["kinds"]:
            if kind in concepts and not kind.endswith("::Component"):
                lines.append(f'class "{name}" as {puml_name(name)}{part_link(name)}\n')
                lines.append(f"{puml_name(name)} --|> {puml_name(kind)} : is a\n")
    out["contracts"] = "".join(lines) + "@enduml\n"

    # The lifecycles.
    # The plain theme draws the initial state as an open circle; UML's is filled.
    lines = [PUML_HEAD, "hide empty description\n<style>\nstateDiagram {\n  circle { BackGroundColor black }\n}\n</style>\n"]
    def lineage(machine: str) -> list[str]:
        """The machine and those it specializes, the most general first."""
        chain: list[str] = []
        while machine in facts.states and machine not in chain:
            chain.insert(0, machine)
            machine = (facts.states[machine]["generals"] or [""])[0]
        return chain

    # A machine that specializes another is drawn whole, what it inherits and then its own, after
    # the machine it specializes.
    for machine, info in sorted(facts.states.items(), key=lambda kv: (len(lineage(kv[0])), kv[0])):
        machines = lineage(machine)
        states = [s for m_ in machines for s in facts.states[m_]["states"]]
        initial = next((facts.states[m_]["initial"] for m_ in reversed(machines) if facts.states[m_]["initial"]),
                       None)
        key = puml_name(machine)
        title = machine + "".join(f" :> {g.split('::')[-1]}" for g in info["generals"])
        lines.append(f'state "{title}" as {key} {{\n')
        lines += [f"  state \"{state}\" as {key}_{state}\n" for state in states]
        if initial:
            lines.append(f"  [*] --> {key}_{initial}\n")
        for t in facts.transitions:
            if not any(t["name"].startswith(m_ + "::") for m_ in machines):
                continue
            item = (t["item"] or "?").split("::")[-1]
            member = facts.items.get(t["item"] or "", {}).get("member") or "?"
            label = "\\n".join([f"accept {item}", pin_link(t["pinned"], f"{member}()"), *(t["pinned"] or [])])
            lines.append(f"  {key}_{t['source']} --> {key}_{t['target']} : {label}\n")
        lines.append("}\n")
    out["lifecycles"] = "".join(lines) + "@enduml\n"

    # A junction's two threads, as a sequence: each thread and the junction a lifeline, in the
    # order the model's messages first name them, so the junction stands between its two threads.
    lines = [PUML_HEAD]
    ends: dict[str, str] = {}
    for msg in facts.messages:
        occurrence = msg["name"].rsplit("::", 1)[0]
        for end, part in zip((msg["from"], msg["to"]), msg["parts"]):
            ends.setdefault(f"{occurrence}::{end}", part or "?")
    for end, part in ends.items():
        lines.append(f'participant "{end.split("::")[-1]} : {part.split("::")[-1]}" as {puml_name(end)}\n')
    for msg in facts.messages:
        occurrence = msg["name"].rsplit("::", 1)[0]
        member = facts.items.get(msg["item"] or "", {}).get("member") or "?"
        label = "\\n".join([pin_link(msg["pinned"], f"{member}()"), *(msg["pinned"] or [])])
        lines.append(f"{puml_name(occurrence + '::' + str(msg['from']))} -> "
                     f"{puml_name(occurrence + '::' + str(msg['to']))} : {label}\n")
    out["threads"] = "".join(lines) + "@enduml\n"

    # The variation points.
    lines = [PUML_HEAD]
    for name, variant in sorted(facts.variants.items()):
        option = variant["option"]
        if option is None:
            continue
        values = "".join(f"  {v.strip(chr(39))}\n" for v in variant["literals"])
        builds = "".join(f"  {b}: {option.get(b) or 'none'}\n" for b in ("cmake", "waf", "amalgamate"))
        lines.append(f'enum "{name.split("::")[-1]}" as {puml_name(name)} {{\n{values}  --\n{builds}}}\n')
    out["variants"] = "".join(lines) + "@enduml\n"
    return out


def write_views(root: pathlib.Path, facts: Facts, out: pathlib.Path, plantuml: str) -> None:
    """The views as SVG with PlantUML, and a page that shows them."""
    out.mkdir(parents=True, exist_ok=True)
    sources = view_sources(root, facts)
    sections = []
    for key, title, words in VIEWS:
        (out / f"{key}.puml").write_text(sources[key])
        sections.append(f'<h2 id="{key}">{html.escape(title)}</h2>\n<p>{html.escape(words)}</p>\n'
                        f'<p><a href="{key}.svg"><img src="{key}.svg" alt="{html.escape(title)}"></a></p>\n')
    # One run of the JVM for the five; a diagram PlantUML cannot draw is an error, not an image of one.
    r = subprocess.run(["java", "-Djava.awt.headless=true", "-jar", plantuml, "-tsvg", "-failfast2",
                        *(str(out / f"{key}.puml") for key, _, _ in VIEWS)], capture_output=True, text=True)
    missing = [key for key, _, _ in VIEWS if not (out / f"{key}.svg").is_file()]
    if r.returncode != 0 or missing:
        raise SystemExit(f"check_model: PlantUML drew no {', '.join(missing) or 'view'} (exit {r.returncode}): "
                         f"{(r.stdout + r.stderr).strip()[-600:]}")
    (out / "index.html").write_text(
        '<!doctype html>\n<html lang="en"><head><meta charset="utf-8"><title>catenae: the architecture</title>\n'
        '<style>body{font-family:sans-serif;max-width:72em;margin:2em auto;padding:0 1em}img{max-width:100%}</style>'
        '</head><body>\n<h1>The architecture</h1>\n'
        '<p>Drawn from the model in <code>models/</code>, read through OpenSysML\'s export by '
        '<code>scripts/check_model.py --views</code>, and laid out by PlantUML. A component links to its '
        'requirements, and an operation to the requirement that pins it.</p>\n'
        + "".join(sections) + "</body></html>\n")


# --- The snippets -----------------------------------------------------------------------------

EXPECT = re.compile(r"^//\s*Expect\s+([\w_]+):\s*(.*)$", re.M)


def snippets(root: pathlib.Path, args) -> int:
    paths = sorted((root / SNIPPETS).glob("*.sysml"))
    failures, rows = [], []
    for path in paths:
        rel = path.relative_to(root).as_posix()
        text = path.read_text()
        expected = {tool: pattern.strip() for tool, pattern in EXPECT.findall(text)}
        found: dict[str, list[str]] = {}
        exports: dict[str, list[dict]] = {}
        if args.opensysml:
            run = run_opensysml(args.opensysml, root, [rel], export=False)
            found["opensysml"] = [f"{d.severity}: {d.message}" for d in run.diagnostics]
            if not run.diagnostics:
                exports["opensysml"] = run_opensysml(args.opensysml, root, [rel]).elements
        for tool, lines in found.items():
            pattern = expected.get(tool)
            if pattern is None:
                failures.append(f"{rel}: no `// Expect {tool}:` line")
                rows.append((rel, tool, "; ".join(lines) or "nothing"))
                continue
            if pattern == "none":
                if any(line.startswith(("error", "warning")) for line in lines):
                    failures.append(f"{rel}: {tool} reports {lines}, where the snippet records a miss")
                own = expected.get("check_model")
                facts = Facts(Model(exports.get(tool, [])))
                report = Report()
                for cycle in specialization_cycles(facts.specializations):
                    report.fail(8, f"a cycle of specializations: {' :> '.join(cycle)}")
                if own is None or not any(re.search(own, f) for f in report.failures):
                    failures.append(f"{rel}: {tool} misses it and check 8 does not report it on {tool}'s export "
                                    f"(it reports {report.failures})")
                rows.append((rel, tool, "missed; " + "; ".join(report.failures)))
            elif not any(re.search(pattern, line) for line in lines):
                failures.append(f"{rel}: {tool} reports {lines}, which does not match {pattern!r}")
                rows.append((rel, tool, "; ".join(lines) or "nothing"))
            else:
                rows.append((rel, tool, "; ".join(lines)))
    for rel, tool, what in rows:
        print(f"{rel} [{tool}]: {what}")
    for f in failures:
        print(f"FAIL {f}")
    print(f"check_model --snippets: {len(paths)} snippets, {len(failures)} failures")
    return 1 if failures else 0


# --- Main -------------------------------------------------------------------------------------

def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--root", default=str(ROOT))
    ap.add_argument("--write-requirements", action="store_true")
    ap.add_argument("--opensysml", metavar="BIN", default=os.environ.get("CATENAE_OPENSYSML"))
    ap.add_argument("--snippets", action="store_true")
    ap.add_argument("--record", metavar="FILE")
    ap.add_argument("--views", metavar="DIR", help="write the views as SVG, with a page, into DIR")
    ap.add_argument("--plantuml", metavar="JAR", default=os.environ.get("CATENAE_PLANTUML"))
    ap.add_argument("--detailed-by", metavar="FILE",
                    help="write each design notebook's components' files as JSON (design.yml reads it)")
    args = ap.parse_args()
    root = pathlib.Path(args.root).resolve()

    if args.write_requirements:
        (root / REQUIREMENTS_SYSML).write_text(requirements_sysml(root))
        print(f"wrote {REQUIREMENTS_SYSML}")
        return 0
    if not args.opensysml:
        print("check_model: give OpenSysML's validator, --opensysml BIN "
              "(scripts/fetch_sysml_tools.sh fetches it)", file=sys.stderr)
        return 2
    if args.views and not args.plantuml:
        print("check_model: --views needs PlantUML's jar, --plantuml JAR "
              "(scripts/fetch_sysml_tools.sh fetches it)", file=sys.stderr)
        return 2
    if args.snippets:
        return snippets(root, args)

    files = model_files(root)
    runs = [run_opensysml(args.opensysml, root, files)]
    report = Report()
    data = {}
    for run in runs:
        for d in run.diagnostics:
            report.fail(1, str(d))
        if run.failure:
            report.fail(1, f"{run.tool}: {run.failure}")
        if run.elements:
            model = Model(run.elements)
            if len(model.files) != len(files) or model.empty_files:
                # Checks 2 to 10 would read part of the model and pass on what they did not read.
                report.fail(1, f"{run.tool}: its export holds {len(model.files)} files' namespaces, "
                               f"{model.empty_files} of them with no package, for {len(files)} model files")
            else:
                data[run.tool] = Facts(model)
    if data:
        facts = next(iter(data.values()))
        check(root, facts, report, files)
        if args.views:
            write_views(root, facts, pathlib.Path(args.views), args.plantuml)
        if args.detailed_by:
            pathlib.Path(args.detailed_by).write_text(json.dumps(detailed_by(facts), indent=1) + "\n")
    if args.record:
        pathlib.Path(args.record).write_text(json.dumps({run.tool: {
            "validate_seconds": round(run.validate_seconds, 2), "export_seconds": round(run.export_seconds, 2),
            "export_bytes": run.export_bytes, "elements": len(run.elements),
            "diagnostics": [str(d) for d in run.diagnostics], "failure": run.failure} for run in runs}, indent=2) + "\n")
    for line in report.reported:
        print(f"reported {line}")
    for line in report.failures:
        print(f"FAIL {line}")
    facts = next(iter(data.values()), None)
    points = sum(1 for v in facts.variants.values() if v["option"]) if facts else 0
    summary = (f"{len(facts.parts)} parts, {len(facts.satisfy)} satisfy, {len(facts.transitions)} transitions, "
               f"{len(facts.messages)} messages, {points} variation points" if facts else "no export")
    tools = ", ".join(f"{r.tool} {r.validate_seconds:.1f} s" for r in runs)
    print(f"check_model: {len(files)} files ({tools}); {summary}; {len(report.reported)} reported, "
          f"{len(report.failures)} failures")
    return 1 if report.failures else 0


if __name__ == "__main__":
    sys.exit(main())
