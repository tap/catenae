#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The layout clang-format cannot hold (STYLE.md section 2), checked and, with --fix, made.

    scripts/check_layout.py [--root DIR] [--fix]

  banner     the copyright line reads `// Copyright 2026 Timothy Place`; a bare `//` stands
             between it and the comment above it and between it and any note below it, and a
             blank line follows the comment it is in
  brief      `@brief` is written under `@file` only: a declaration's comment opens with its
             summary sentence, which Doxygen takes as the brief (JAVADOC_AUTOBRIEF)
  comment    a blank line stands above a `///` comment, unless the comment opens its block
  namespace  a blank line follows a namespace's opening brace and stands above its closing one
  macros     a macro that opens or closes catenae's namespace stands alone on its line, and
             at the left margin where no brace is open around it
  blocks     at the left margin, two blank lines stand on each side of a definition that
             closes with a brace on a line of its own, after a macro that opens catenae's
             namespace and before the one that closes it; other declarations there are one
             blank line apart at most

The namespace macros are named by the tree's workshop.toml (CATENAE_BEGIN_NAMESPACE and the
like, under its prefix CATENAE_). A raw string literal is never changed: what a generator writes
is its own text. One opens where the checks' shared reading says (scripts/checks_common.py): with
any delimiter, and not at an R that ends an identifier (`ERR"("`).

How a namespace macro is read. `blocks` weighs a macro that is its whole line, which is the one
place the layout has for it; so one written any other way is not read past but refused, by
`macros`, and --fix puts it there. A macro is found as scripts/check_fft_namespace.py finds
one, wherever it stands in a file's code: indented, behind a comment or other code on its line,
before either, with blanks after it, or written across a continued line; not in a comment, a
literal or a preprocessor directive (its "#" the mark or the digraph for it), so not where it is
defined, and --fix leaves such a line as it is written. --fix joins one written across
a continued line, parts its line before and after it, and takes its indent away where no brace is
open; inside a namespace's braces, where the FFT namespace's macros stand in `detail`, its indent
is the code's and clang-format's to say. In a file whose braces do not pair as written (a
conditional that opens one twice), where `blocks` reads nothing, a macro is still held to its own
line and its indent is not weighed.

What is not read: `extern "C" {`, which `blocks` passes over only at the left margin and on a
line of its own; a namespace opened by hand or through a macro of another name, which is no
macro of the tree's; and, by the rules that count braces, which read a line by a scan of their
own, a character literal of more than one character (`'/*'`), taken for no literal.
"""
import argparse
import bisect
import difflib
import functools
import pathlib
import re
import sys

import checks_common as common

LAYOUT_DIRS = common.CODE_DIRS + ("capi",)
COPYRIGHT = "// Copyright 2026 Timothy Place"

RAW_OPEN = re.compile(rf'{common.RAW_HEAD}({common.RAW_DELIMITER})\(')
NAMESPACE_OPEN = re.compile(r"^\s*(inline\s+)?namespace(\s+[\w:]+)?\s*\{$")
NAMESPACE_CLOSE = re.compile(r"^\s*\}\s*// namespace\b")


def marker(prefix: str) -> re.Pattern:
    """A namespace macro of the tree's prefix, or extern "C"'s opening."""
    return re.compile(rf'^({re.escape(prefix)}(BEGIN|END)(_[A-Z]+)?_NAMESPACE|extern "C" \{{)$')


def macro(prefix: str) -> re.Pattern:
    """A namespace macro of the tree's prefix, as a name in a file's code."""
    return re.compile(rf"\b{re.escape(prefix)}(?:BEGIN|END)(?:_[A-Z]+)?_NAMESPACE\b")


MARKER = marker(common.Tree(common.REPO).namespace_prefix)  # catenae's, until main() reads the tree's
MACRO = macro(common.Tree(common.REPO).namespace_prefix)
ACCESS = ("public:", "protected:", "private:")


CHAR = re.compile(r"'(\\.[^']*|[^\\'])'")


def scan(lines: list[str]) -> tuple[list[bool], list[str]]:
    """For each line, whether it begins inside a raw string literal, and its code: the line
    without its comments and its string and character literals."""
    return scanned(tuple(lines))


@functools.lru_cache(maxsize=2)
def scanned(lines: tuple[str, ...]) -> tuple[list[bool], list[str]]:
    """`scan`, kept for the lines it last read: each rule asks it of the same file."""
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


def depths(lines: list[str]) -> list[int] | None:
    """For each line, how many braces are open where it begins, `extern "C"`'s not counted. None
    when the file's braces do not pair as written, as under a conditional that opens one twice."""
    code = scan(lines)[1]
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
    return depth


def macros(lines: list[str], opaque: list[bool]) -> list[str]:
    source = common.Source("\n".join(lines))
    starts = [0]
    for line in lines:
        starts.append(starts[-1] + len(line) + 1)

    def written(read: common.Traced) -> list[tuple[str, int, int, int, int]]:
        """Each macro named in a reading of the file: its name, and the line and column of the file its
        first and its last character stand at."""
        found = []
        for match in MACRO.finditer(read.text):
            first, last = read.origin(match.start()), read.origin(match.end() - 1)
            i, j = bisect.bisect_right(starts, first) - 1, bisect.bisect_right(starts, last) - 1
            found.append((match.group(0), i, first - starts[i], j, last - starts[j]))
        return found

    # A macro of the file's code is one of its text with the continued lines joined, which is quick to
    # read: where each of those is its whole line, so is each of the code's.
    if all(i == j and lines[i] == name for name, i, _c, j, _d in written(source.joined)):
        return lines
    # One macro of a line at a time, the first: the next when the file is read again.
    parted, first = set(), []
    for found in written(source.code):
        _name, i, _c, j, _d = found
        if lines[i] != found[0] and parted.isdisjoint(range(i, j + 1)):
            parted.update(range(i, j + 1))
            first.append(found)
    depth, out = None, list(lines)
    # From the last to the first, so that a line parted leaves the lines above it where they were.
    for name, i, c, j, d in reversed(first):
        before, after = lines[i][:c], lines[j][d + 1:]
        if i != j or lines[i][c:d + 1] != name:
            out[i:j + 1] = [before + name + after]   # written across a continued line: joined, then read again
            continue
        depth = depth or depths(lines) or []
        outside = bool(depth) and depth[i] == 0
        if before.strip() or after.strip():
            indent = "" if outside else before[:len(before) - len(before.lstrip())]
            out[i:i + 1] = ([before.rstrip()] if before.strip() else []) + [indent + name] \
                + ([indent + after.lstrip()] if after.strip() else [])
        elif after or outside:
            out[i] = ("" if outside else before) + name
    return out


def entities(lines: list[str], opaque: list[bool]) -> list[tuple[int, int, str]] | None:
    """(first line, last line, kind) of each thing at the left margin, in order: a "marker"
    (a namespace macro), a "block" (it closes with a brace on a line of its own), a "comment"
    (nothing but comment), a "line" (any other declaration, or a run of them) or "other" (a
    preprocessor directive or one of `extern "C"`'s braces, which the rule does not weigh:
    clang-format keeps no blank line above a closing brace). None when the file's braces do
    not pair as written, as under a conditional that opens one twice."""
    depth, n = depths(lines), len(lines)
    if depth is None:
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
    (brief, "@brief is written under @file only"),
    (comment, "a blank line stands above a `///` comment that does not open its block"),
    (namespace, "a blank line follows a namespace's opening brace and stands above its closing one"),
    (macros, "a namespace macro stands alone on its line, at the left margin where no brace is open around "
             "it"),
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
    global MARKER, MACRO
    MARKER, MACRO = marker(common.Tree(root).namespace_prefix), macro(common.Tree(root).namespace_prefix)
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
