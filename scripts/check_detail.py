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

How the text is read. This check exists to find a spelling, so it reads each one a compiler takes
and refuses none for how it is written. A source is read whole and not line by line: its continued
lines joined and each comment a space, a block comment as a line comment, so a name written with
a comment or a line's end between its parts is the name. A literal is read for the name and the
macros, since the text a generator writes is code elsewhere, and so is a line of a raw string that
is written as a directive; a directive is read, since a macro's definition is where another name
for one of these is made, and in every branch of a conditional, compiled or not. A page's fenced
code is read the same way, each block by itself, whatever language its fence names.

  - An include is #include, #include_next or #import, its "#" the first thing on its line behind
    blanks and comments (or the digraph for it), on one line or continued. Its path is read by its
    segments (a "." or ".." segment, a doubled slash, a backslash) and without regard to case, as a
    file system that does not tell case finds it; it is under catenae/detail/ where the segments
    `catenae` and `detail` stand together anywhere in it, so by a longer path too, or in the path of
    the file it names beside the one that includes it. A header that is not written out between
    quotes or angle brackets is read from what stands in its place (`#include NAMED(catenae/detail/x.h)`),
    and a #define whose text holds such a header between quotes or angle brackets is refused where
    it stands, since an `#include HEADER` after it shows no path.
  - The name is `catenae`, `::` and `detail`, with any namespaces of catenae's between them
    (`catenae::boundary::detail`), blanks, comments and line ends where a compiler allows them.
  - A macro is its name, wherever it stands outside a comment.

What is not read, since only a compiler can: a name of `detail` that is not written from `catenae`
(after `using namespace catenae`, through a namespace alias, inside `namespace catenae {`); a name
or a path a macro pastes together from parts; a header only a build names (a forced include, an
include directory inside catenae/); `__has_include`, which includes nothing; and a backslash that
blanks part from its line's end, which GCC and Clang join with a warning and MSVC does not.
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

INCLUDE = "includes a header under catenae/detail/"
DEFINE = "defines a macro as a header under catenae/detail/"
NAMES = (
    (re.compile(r"\bcatenae\s*::\s*(?:[A-Za-z_]\w*\s*::\s*)*detail\b"), "names catenae::detail"),
    (re.compile(r"\bCATENAE_(?:BEGIN|END)(?:_[A-Z]+)?_NAMESPACE\b"),
     "opens catenae's namespace with the library's macros"),
)
# What parts a directive's text into the paths it may hold, and a header written out in a macro's text.
BETWEEN = re.compile(r'[\s"<>(),;]+')
WRITTEN = re.compile(r'"([^"\n]*)"|<([^<>\n]*)>')


def under_detail(path: str) -> bool:
    """Whether a path, by its segments and whatever its case, passes through catenae/detail."""
    parts = common.normal(path).casefold().split("/")
    return any(pair == ("catenae", "detail") for pair in zip(parts, parts[1:]))


def check_text(text: str, rel: str, first: int = 1) -> list[str]:
    """A source's text, or a fenced block's whose first line is line `first` of its page."""
    source = common.Source(text)
    found: set[tuple[int, int, str]] = set()
    for directive in source.directives():
        rest = directive.text.split(directive.name, 1)[1] if directive.name else ""
        if directive.name in common.INCLUDING:
            paths = BETWEEN.split(rest) + ([directive.path, common.beside(rel, directive.path)] if directive.path
                                           else [])
            if any(under_detail(path) for path in paths):
                found.add((directive.line, 0, INCLUDE))
        elif directive.name == "define":
            if any(under_detail(quoted or angled) for quoted, angled in WRITTEN.findall(rest)):
                found.add((directive.line, 1, DEFINE))
    for order, (pattern, what) in enumerate(NAMES, 2):
        for match in pattern.finditer(source.uncommented.text):
            found.add((source.uncommented.line(match.start()), order, what))
    return [f"{rel}:{line + first - 1}: {what}; use the public headers and names"
            for line, _order, what in sorted(found)]


def check_source(text: str, rel: str) -> list[str]:
    """A C or C++ source."""
    return check_text(text, rel)


def check_page(text: str, rel: str) -> list[str]:
    """A page of the guide: each block of its fenced code."""
    problems, block, opened = [], [], 0
    for number, raw in enumerate(text.splitlines(), 1):
        if raw.lstrip().startswith("```"):
            if opened:
                problems += check_text("\n".join(block) + "\n", rel, opened + 1)
            block, opened = [], 0 if opened else number
        elif opened:
            block.append(raw)
    if opened:
        problems += check_text("\n".join(block) + "\n", rel, opened + 1)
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
