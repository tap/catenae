#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What a reader copies stays on the public surface: no `detail` outside the library.

    scripts/check_detail.py [--root DIR]

The examples, the guide and the bench are code a consumer reads as a model, so each
is written as a consumer writes: against the public headers and the public names alone. In the
C and C++ sources under examples/, bench/, tests/consumer/ (the project that
consumes catenae as a library built on it would) and tutorial/ (Getting started's programs), and in
the fenced code of the guide's pages, this fails on

  - an #include of a header under catenae/detail/,
  - a name in catenae::detail,
  - the macros the library opens its namespace with (catenae/namespace.h): a trait is
    specialised in plain `namespace catenae`.

A comment may name a detail header (a probe says what it measures), and so may the guide's
prose. The battery and the tools are not read here: a test may reach an internal to pin it, and
the table generators write the library's own headers.

The directories and the guide are the tree's workshop.toml's, so a library built on catenae
can hold all its code to catenae's public surface: its library, its tests, its examples and its
bench, which is stricter than catenae holds its own. The rules are catenae's surface whatever
the tree.
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

RULES = (
    (re.compile(r'#\s*include\s*[<"]catenae/detail/'), "includes a header under catenae/detail/"),
    (re.compile(r"\bcatenae\s*::\s*detail\b"), "names catenae::detail"),
    (re.compile(r"\bCATENAE_(?:BEGIN|END)(?:_[A-Z]+)?_NAMESPACE\b"),
     "opens catenae's namespace with the library's macros"),
)


def check_line(line: str, where: str) -> list[str]:
    return [f"{where}: {what}; use the public headers and names" for pattern, what in RULES if pattern.search(line)]


def check_source(text: str, rel: str) -> list[str]:
    """A C or C++ source: every line, less what follows `//`."""
    problems = []
    for number, raw in enumerate(text.splitlines(), 1):
        problems += check_line(raw.split("//", 1)[0], f"{rel}:{number}")
    return problems


def check_page(text: str, rel: str) -> list[str]:
    """A page of the guide: the lines inside its fenced code."""
    problems, fenced = [], False
    for number, raw in enumerate(text.splitlines(), 1):
        if raw.lstrip().startswith("```"):
            fenced = not fenced
        elif fenced:
            problems += check_line(raw.split("//", 1)[0], f"{rel}:{number}")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    args = ap.parse_args()
    root = args.root.resolve()
    tree = common.Tree(root)
    failures: list[str] = []
    sources = common.source_files(root, dirs=tree.public_dirs)
    for path in sources:
        failures += check_source(path.read_text(encoding="utf-8"), path.relative_to(root).as_posix())
    guide = root / tree.guide if tree.guide else None
    pages = sorted(guide.rglob("*.md")) if guide and guide.is_dir() else []
    for path in pages:
        failures += check_page(path.read_text(encoding="utf-8"), path.relative_to(root).as_posix())
    return common.report(failures, f"{len(sources)} source(s) and {len(pages)} page(s) of the guide: none reaches "
                                   "into catenae::detail.")


if __name__ == "__main__":
    sys.exit(main())
