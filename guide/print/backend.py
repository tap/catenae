#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""An mdBook renderer that writes the guide as one Markdown file for the print edition.

    guide/print/build.sh runs it: this file, then pandoc, then Typst.

mdBook runs a renderer after its preprocessors, so every `{{#include path:anchor}}` is already
expanded: the PDF's code is the same compiled examples the site shows, from the same tree. What
this renderer changes is only what paper needs:

- each chapter's headings go down a level, so a chapter is a level-2 heading and starts a page
  (the template's), and its sections are level 3 and below;
- an external link becomes its text and a footnote with the address; a link to another chapter,
  a heading, the reference or a notebook becomes its text alone;
- the figures are copied beside the output, each SVG with its colours resolved: the notebooks'
  figures colour by `var(--name, #fallback)` so that the site's themes can restyle them, and
  Typst does not read CSS variables, so each is replaced by its fallback, the light theme's.

The print edition is the guide's. Getting started, a document of its own that shares the book
(`getting_started/` in SUMMARY.md), is left out, and a link to one of its pages becomes its text
as any other chapter's does.

mdBook runs it as `[output.print] command`, with the render context (`root`, `config`,
`destination` and the book) as JSON on its standard input.
"""
from __future__ import annotations

import json
import pathlib
import re
import shutil
import sys

HEADING = re.compile(r"^(#{1,6})(?=\s)", re.MULTILINE)
FENCE = re.compile(r"^(```|~~~)")
# [text](target) that is not an image; the text may run over several lines, so these run over
# whole stretches of prose, never line by line.
LINK = re.compile(r"(?<!\!)\[([^\]]+)\]\(([^)\s]+)\)")
# Getting started's pages: in the book, a document of their own, and not in the print edition.
NOT_PRINTED = pathlib.PurePath("getting_started")
CSS_VARIABLE = re.compile(r"var\(--[A-Za-z0-9-]+,\s*(#[0-9A-Fa-f]{3,8})\s*\)")


def print_prose(text: str) -> str:
    """Headings a level down, external links to footnotes, the others to their text."""

    def link(m: re.Match) -> str:
        words, target = m.group(1), m.group(2)
        if target.startswith(("http://", "https://")):
            return f"{words}^[<{target}>]"
        return words

    return LINK.sub(link, HEADING.sub(r"#\1", text))


def chapter_markdown(content: str) -> str:
    """The chapter with print_prose applied outside its code fences."""
    out: list[str] = []
    prose: list[str] = []
    in_fence = None
    for line in content.splitlines():
        fence = FENCE.match(line)
        if in_fence is None and fence:
            out.append(print_prose("\n".join(prose)))
            prose = []
            in_fence = fence.group(1)
            out.append(line)
        elif in_fence is not None:
            out.append(line)
            if line.startswith(in_fence) and line.strip() == in_fence:
                in_fence = None
        else:
            prose.append(line)
    out.append(print_prose("\n".join(prose)))
    return "\n".join(out) + "\n"


def copy_figures(source: pathlib.Path, dest: pathlib.Path) -> int:
    """The figures beside the output, each SVG's CSS variables resolved; the count resolved."""
    if not source.is_dir():
        return 0
    shutil.copytree(source, dest, dirs_exist_ok=True)
    resolved = 0
    for svg in dest.rglob("*.svg"):
        text = svg.read_text(encoding="utf-8")
        flat, count = CSS_VARIABLE.subn(r"\1", text)
        if "var(--" in flat:
            sys.exit(f"print backend: {svg.relative_to(dest)} has a CSS variable with no fallback")
        if count:
            svg.write_text(flat, encoding="utf-8")
            resolved += 1
    return resolved


def main() -> None:
    context = json.load(sys.stdin)
    root = pathlib.Path(context["root"])
    src = root / context["config"]["book"].get("src", "src")
    dest = pathlib.Path(context["destination"])
    dest.mkdir(parents=True, exist_ok=True)
    resolved = copy_figures(src / "figures", dest / "figures")

    parts = []
    left_out = 0
    for item in context["book"]["sections"]:
        if item == "Separator" or "PartTitle" in item:
            continue
        chapter = item["Chapter"]
        if chapter.get("path") is None:
            continue
        if pathlib.PurePath(chapter["path"]).parent == NOT_PRINTED:
            left_out += 1
            continue
        if pathlib.PurePath(chapter["path"]).parent != pathlib.PurePath("."):
            sys.exit(f"print backend: {chapter['path']} is not beside SUMMARY.md, as figures/ assumes")
        if chapter.get("sub_items"):
            sys.exit("print backend: the guide has no nested chapters, and this renderer prints none")
        parts.append(chapter_markdown(chapter["content"]))

    (dest / "book.md").write_text("\n".join(parts), encoding="utf-8")
    print(f"print backend: {len(parts)} chapters, {left_out} of Getting started's left out, "
          f"{resolved} figures' colours resolved, into {dest / 'book.md'}", file=sys.stderr)


if __name__ == "__main__":
    main()
