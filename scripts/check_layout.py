#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The layout clang-format cannot hold (STYLE.md section 2), checked and, with --fix, made.

    scripts/check_layout.py [--root DIR] [--fix]

  banner     the copyright line reads `// Copyright 2026 Timothy Place`; a bare `//` stands
             between it and the comment above it and between it and any note below it, and a
             blank line follows the comment it is in
  req        a bare `///` stands above every `/// @req{...}`
  brief      `@brief` is written under `@file` only: a declaration's comment opens with its
             summary sentence, which Doxygen takes as the brief (JAVADOC_AUTOBRIEF)
  comment    a blank line stands above a `///` comment, unless the comment opens its block
  namespace  a blank line follows a namespace's opening brace and stands above its closing one
  blocks     at the left margin, two blank lines stand on each side of a definition that
             closes with a brace on a line of its own, after a macro that opens catenae's
             namespace and before the one that closes it; other declarations there are one
             blank line apart at most

A raw string literal is never changed: what a generator writes is its own text.
"""
import argparse
import difflib
import pathlib
import re
import sys

import checks_common as common

LAYOUT_DIRS = common.CODE_DIRS + ("capi", "fit", "trial")
COPYRIGHT = "// Copyright 2026 Timothy Place"

RAW_OPEN = re.compile(r'R"([A-Za-z_]*)\(')
NAMESPACE_OPEN = re.compile(r"^\s*(inline\s+)?namespace(\s+[\w:]+)?\s*\{$")
NAMESPACE_CLOSE = re.compile(r"^\s*\}\s*// namespace\b")
MARKER = re.compile(r'^(CATENAE_(BEGIN|END)(_[A-Z]+)?_NAMESPACE|extern "C" \{)$')
ACCESS = ("public:", "protected:", "private:")


CHAR = re.compile(r"'(\\.[^']*|[^\\'])'")


def scan(lines: list[str]) -> tuple[list[bool], list[str]]:
    """For each line, whether it begins inside a raw string literal, and its code: the line
    without its comments and its string and character literals."""
    opaque, code, raw, block = [], [], "", False
    for line in lines:
        opaque.append(bool(raw))
        kept, at = [], 0
        while at < len(line):
            if raw:
                close = line.find(raw, at)
                if close < 0:
                    break
                at, raw = close + len(raw), ""
            elif block:
                close = line.find("*/", at)
                if close < 0:
                    break
                at, block = close + 2, False
            elif line.startswith("//", at):
                break
            elif line.startswith("/*", at):
                at, block = at + 2, True
            elif (opened := RAW_OPEN.match(line, at)):
                at, raw = opened.end(), ")" + opened.group(1) + '"'
            elif line[at] == '"':
                at += 1
                while at < len(line) and line[at] != '"':
                    at += 2 if line[at] == "\\" else 1
                at += 1
            elif line[at] == "'" and (char := CHAR.match(line, at)):
                at = char.end()
            else:
                kept.append(line[at])
                at += 1
        code.append("".join(kept))
    return opaque, code


def opaque_lines(lines: list[str]) -> list[bool]:
    return scan(lines)[0]


def is_doc(line: str) -> bool:
    text = line.lstrip()
    return text.startswith("///") and not text.startswith("///<")


def banner(lines: list[str], opaque: list[bool]) -> list[str]:
    at = next((i for i, line in enumerate(lines) if line.startswith("// Copyright") and not opaque[i]), None)
    if at is None:
        return lines
    out = lines[:at]
    if at > 0 and lines[at - 1].startswith("//") and lines[at - 1] != "//":
        out.append("//")
    out.append(COPYRIGHT)
    rest = lines[at + 1:]
    if rest and rest[0].startswith("//") and rest[0] != "//":
        out.append("//")
    end = 0
    while end < len(rest) and rest[end].startswith("//"):
        end += 1
    out += rest[:end]
    if end < len(rest) and rest[end].strip():
        out.append("")
    return out + rest[end:]


def req(lines: list[str], opaque: list[bool]) -> list[str]:
    out = []
    for i, line in enumerate(lines):
        if line.lstrip().startswith("/// @req{") and not opaque[i] and i > 0 and is_doc(lines[i - 1]) \
                and lines[i - 1].strip() != "///":
            out.append(line[:len(line) - len(line.lstrip())] + "///")
        out.append(line)
    return out


def brief(lines: list[str], opaque: list[bool]) -> list[str]:
    out = []
    for i, line in enumerate(lines):
        if "/// @brief " in line and not opaque[i] and not (i > 0 and "@file" in lines[i - 1]):
            line = line.replace("/// @brief ", "/// ", 1)
        out.append(line)
    return out


def comment(lines: list[str], opaque: list[bool]) -> list[str]:
    out = []
    for i, line in enumerate(lines):
        if is_doc(line) and not opaque[i] and i > 0 and not is_doc(lines[i - 1]):
            above = lines[i - 1].strip()
            opens = above.endswith(("{", "(", "[")) or above in ACCESS or above.startswith(("#", "//"))
            if above and not opens:
                out.append("")
        out.append(line)
    return out


def namespace(lines: list[str], opaque: list[bool]) -> list[str]:
    out = []
    for i, line in enumerate(lines):
        if not opaque[i] and NAMESPACE_CLOSE.match(line) and out and out[-1].strip() \
                and not NAMESPACE_OPEN.match(out[-1]):
            out.append("")
        out.append(line)
        if not opaque[i] and NAMESPACE_OPEN.match(line) and i + 1 < len(lines) and lines[i + 1].strip() \
                and not NAMESPACE_CLOSE.match(lines[i + 1]):
            out.append("")
    return out


def entities(lines: list[str], opaque: list[bool]) -> list[tuple[int, int, str]] | None:
    """(first line, last line, kind) of each thing at the left margin, in order: a "marker"
    (a namespace macro), a "block" (it closes with a brace on a line of its own), a "comment"
    (nothing but comment), a "line" (any other declaration, or a run of them) or "other" (a
    preprocessor directive or one of `extern "C"`'s braces, which the rule does not weigh:
    clang-format keeps no blank line above a closing brace). None when the file's braces do
    not pair as written, as under a conditional that opens one twice."""
    code, n = scan(lines)[1], len(lines)
    depth, level, externs = [], 0, 0
    for i, text in enumerate(code):
        if MARKER.match(lines[i]) and lines[i].startswith("extern"):
            externs += 1
            depth.append(0)
            continue
        if level == 0 and externs and lines[i].startswith("}"):
            externs -= 1
            depth.append(0)
            continue
        depth.append(level)
        level += text.count("{") - text.count("}")
        if level < 0:
            return None
    if level != 0 or externs != 0:
        return None

    def directive(k: int) -> bool:
        return lines[k].startswith("#") or (k > 0 and lines[k - 1].endswith("\\") and directive(k - 1))

    found, i = [], 0
    while i < n:
        line = lines[i]
        if not line.strip():
            i += 1
        elif depth[i] > 0 or opaque[i] or directive(i) or line.startswith(("extern", "}")):
            found.append((i, i, "other"))
            i += 1
        elif MARKER.match(line):
            found.append((i, i, "marker"))
            i += 1
        else:
            end = i
            while end + 1 < n:
                nxt = end + 1
                if depth[nxt] == 0:
                    closed = end > i and lines[end].startswith("}")
                    if closed or not lines[nxt].strip() or directive(nxt) or MARKER.match(lines[nxt]):
                        break
                end = nxt
            if end > i and lines[end].startswith("}"):
                kind = "block"
            elif all(lines[k].startswith("//") for k in range(i, end + 1)):
                kind = "comment"
            else:
                kind = "line"
            found.append((i, end, kind))
            i = end + 1
    return found


def blocks(lines: list[str], opaque: list[bool]) -> list[str]:
    found = entities(lines, opaque)
    if found is None:
        return lines
    out, cursor = [], 0
    for index, (first, last, kind) in enumerate(found):
        if index > 0:
            before_first, before_last, before = found[index - 1]
            between = lines[before_last + 1:first]
            if before != "other" and kind != "other" and not any(text.strip() for text in between):
                after = kind
                if kind == "comment" and index + 1 < len(found):
                    after = found[index + 1][2]
                if before == "comment":
                    want = min(len(between), 1)
                elif "marker" in (before, kind) or "block" in (before, after):
                    want = 2
                else:
                    want = min(len(between), 1)
                out += lines[cursor:before_last + 1] + [""] * want
                cursor = first
    return out + lines[cursor:]


RULES = (
    (banner, "the banner: `// Copyright 2026 Timothy Place`, a bare `//` above it and above a note, a blank line after"),
    (req, "a bare `///` stands above each @req"),
    (brief, "@brief is written under @file only"),
    (comment, "a blank line stands above a `///` comment that does not open its block"),
    (namespace, "a blank line follows a namespace's opening brace and stands above its closing one"),
    (blocks, "two blank lines around a definition at the left margin and inside the namespace macros, one at most "
             "between other declarations there"),
)


def apply(rule, lines: list[str]) -> list[str]:
    return rule(lines, opaque_lines(lines))


def fixed(text: str) -> str:
    lines = text.split("\n")
    for _ in range(8):
        before = lines
        for rule, _message in RULES:
            lines = apply(rule, lines)
        if lines == before:
            break
    return "\n".join(lines)


def check(text: str, rel: str) -> list[str]:
    lines, problems = text.split("\n"), []
    for rule, message in RULES:
        after = apply(rule, lines)
        if after != lines:
            for tag, start, _end, _j1, _j2 in difflib.SequenceMatcher(None, lines, after, autojunk=False).get_opcodes():
                if tag != "equal":
                    problems.append(f"{rel}:{start + 1}: {message}")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    ap.add_argument("--fix", action="store_true", help="rewrite each file to the layout")
    args = ap.parse_args()
    root = args.root.resolve()
    files = common.source_files(root, dirs=LAYOUT_DIRS, suffixes=(".h", ".cpp"))
    failures, rewritten = [], 0
    for path in files:
        text = path.read_text()
        if args.fix:
            new = fixed(text)
            if new != text:
                path.write_text(new)
                rewritten += 1
        else:
            failures += check(text, path.relative_to(root).as_posix())
    if args.fix:
        print(f"layout: {rewritten} of {len(files)} file(s) rewritten; run clang-format after it.")
        return 0
    return common.report(failures, f"layout: {len(files)} file(s), each as STYLE.md section 2 lays it out.")


if __name__ == "__main__":
    sys.exit(main())
