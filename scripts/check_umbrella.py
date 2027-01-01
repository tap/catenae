#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The umbrella header is everything: catenae/catenae.h includes each public header, once.

    scripts/check_umbrella.py [--root DIR]

Every header directly under include/catenae/, the umbrella itself apart, is included by
include/catenae/catenae.h as "catenae/<name>.h"; the umbrella includes nothing else, and
nothing twice. So a header added to the library is added to the umbrella in the same change.
The directory and the umbrella are the tree's workshop.toml's.

How the umbrella is read. Every directive that includes is found, however it is written: blanks
or a comment before its "#" or between its parts, the digraph for the "#", a continued line, and
#include_next and #import beside #include; one in a comment or a raw string is none. What is
found is then held to the one form, since the umbrella is a list a reader and this check both
take at its word:

  - `#include "catenae/<name>.h"` counts as that header, with any blanks or comment around its
    parts and after it: how a directive is spaced is clang-format's to say, and it includes
    what it names.
  - A path that reaches a public header by another spelling (a "." or ".." segment, a doubled
    slash, a backslash) counts as that header, so a second include of it is seen, and is refused:
    the list names each header one way.
  - Anything else that includes is refused as something that is not a public header: angle
    brackets, #include_next, #import, a header a macro names, a path elsewhere.
  - An include under a conditional of the umbrella's own, its include guard apart, is refused:
    this check reads every branch and cannot tell which a build compiles, so `#if 0` around an
    include would count it.

What is not read: what the umbrella holds that is no directive, and a conditional opened in a
header it includes.
"""
import argparse
import collections
import pathlib
import re
import sys

import checks_common as common

MACRO = re.compile(r"\s*#\s*\w+\s+(\w+)")


def macro(directive: common.Directive) -> str:
    """The macro an #ifndef asks for or a #define makes."""
    named = MACRO.match(directive.text)
    return named.group(1) if named else ""


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    args = ap.parse_args()
    root = args.root.resolve()
    tree = common.Tree(root)
    where, inc = tree.umbrella, tree.include_path
    umbrella = root / where
    if not umbrella.is_file():
        return common.report([f"{where}: missing"], "")
    public = {p.name for p in (root / tree.include_dir).glob("*.h")} - {umbrella.name}
    directives = [d for d in common.Source(umbrella.read_text(encoding="utf-8")).directives() if not d.in_literal]
    named = collections.Counter()
    failures = []
    conditionals: list[bool] = []   # each one open, True for the include guard
    for index, directive in enumerate(directives):
        if directive.name in ("if", "ifdef", "ifndef"):
            follows = directives[index + 1] if index + 1 < len(directives) else None
            conditionals.append(directive.name == "ifndef" and not conditionals and follows is not None
                                and follows.name == "define" and macro(follows) == macro(directive) != "")
        elif directive.name == "endif" and conditionals:
            conditionals.pop()
        if directive.name not in common.INCLUDING:
            continue
        written = directive.text.strip()
        plain = common.normal(directive.path) if directive.path else ""
        match = re.fullmatch(rf"{re.escape(inc)}/([A-Za-z0-9_]+\.h)", plain)
        if directive.name != "include" or not directive.quoted or not match:
            failures.append(f"{where}: includes something that is not a public header: {written}")
            continue
        named[match.group(1)] += 1
        if directive.path != plain:
            failures.append(f"{where}: includes {plain} by another spelling: {written}")
        if not all(conditionals):
            failures.append(f"{where}: includes {plain} under a conditional, where which build includes it is not "
                            f"read: {written}")
    failures += [f"{where}: does not include {inc}/{name}" for name in sorted(public - set(named))]
    failures += [f"{where}: includes {inc}/{name}, which is not in {tree.include_dir}/"
                 for name in sorted(set(named) - public)]
    failures += [f"{where}: includes {inc}/{name} {count} times" for name, count in sorted(named.items())
                 if count > 1]
    return common.report(failures, f"The umbrella includes each of the {len(public)} public header(s), once.")


if __name__ == "__main__":
    sys.exit(main())
