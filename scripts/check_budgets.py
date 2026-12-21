#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The length budgets (PLAN.md section 11.2, rule 4), enforced like the size ceilings.

    scripts/check_budgets.py [--root DIR]

  README.md                       at most 1,000 words
  a guide page (guide/src/*.md)   at most 1,700 words, not counting its included listings
                                  ({{#include ...}} and the other mdBook directives) or any
                                  fenced code; SUMMARY.md, the table of contents, is not a page
  a page of Getting started       at most 600 words, counted as a guide page's: its pages are
    (guide/src/getting_started/)  the guide's book's first part (D70)
  a header comment                at most 72 lines: each run of consecutive `///` lines in a
                                  header of include/ (a card and its requirements, or a
                                  member's comment), not counting a bare `///`, which is spacing

A word is a whitespace-separated token with a letter or a digit in it.
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

README_WORDS = 1000
PAGE_WORDS = 1700
GETTING_STARTED = "guide/src/getting_started/"
GETTING_STARTED_WORDS = 600
COMMENT_LINES = 72


def words(text: str) -> int:
    return sum(1 for token in text.split() if re.search(r"[A-Za-z0-9]", token))


def prose(markdown: str) -> str:
    """The page without its fenced code and its mdBook directives."""
    kept, fenced = [], False
    for line in markdown.splitlines():
        if line.lstrip().startswith(("```", "~~~")):
            fenced = not fenced
            continue
        if not fenced:
            kept.append(re.sub(r"\{\{#[^}]*\}\}", "", line))
    return "\n".join(kept)


def comment_runs(text: str) -> list[tuple[int, int]]:
    """(first line, length) of each run of consecutive /// lines; a bare /// is not counted."""
    runs, start, length = [], None, 0
    for number, line in enumerate(text.splitlines() + [""], 1):
        if line.lstrip().startswith("///"):
            if start is None:
                start, length = number, 0
            length += line.strip() != "///"
        elif start is not None:
            runs.append((start, length))
            start = None
    return runs


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    args = ap.parse_args()
    root = args.root.resolve()
    failures, measured = [], []

    readme = root / "README.md"
    n = words(readme.read_text())
    measured.append(f"README.md: {n} of {README_WORDS} words")
    if n > README_WORDS:
        failures.append(f"README.md: {n} words, above its budget of {README_WORDS}")

    for page in sorted((root / "guide" / "src").rglob("*.md")):
        if page.name == "SUMMARY.md":
            continue
        rel = page.relative_to(root).as_posix()
        n = words(prose(page.read_text()))
        budget, kind = PAGE_WORDS, "a guide page's"
        if rel.startswith(GETTING_STARTED):
            budget, kind = GETTING_STARTED_WORDS, "a page of Getting started's"
        measured.append(f"{rel}: {n} of {budget} words")
        if n > budget:
            failures.append(f"{rel}: {n} words, above {kind} budget of {budget}")

    longest = (0, "")
    for header in common.source_files(root, ("include",), (".h",)):
        rel = header.relative_to(root).as_posix()
        for start, length in comment_runs(header.read_text()):
            longest = max(longest, (length, f"{rel}:{start}"))
            if length > COMMENT_LINES:
                failures.append(f"{rel}:{start}: a header comment of {length} lines, above its budget of {COMMENT_LINES}")
    if longest[0]:
        measured.append(f"longest header comment: {longest[0]} of {COMMENT_LINES} lines ({longest[1]})")

    for line in measured:
        print(line)
    return common.report(failures, "Every document is within its budget.")


if __name__ == "__main__":
    sys.exit(main())
