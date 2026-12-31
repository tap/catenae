#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What holds a transform carries the FFT back ends in its name (CAT-ABI-002, PLAN.md 3.4).

    scripts/check_fft_namespace.py [--root DIR]

Only the transforms and the classes that hold one differ by FFT back end, so only they are
declared in the second inline namespace (CATENAE_BEGIN_FFT_NAMESPACE, catenae/namespace.h). A
class that held a transform outside it would have one name under every back end, and a file
built for one would link against a core built for another. So: include/catenae/fft.h opens
that namespace, and so does every file of include/ and src/ that opens catenae's namespace
and includes a header that does, itself or through another. The umbrella opens no namespace and
is not held to it.

A second tree's names are its workshop.toml's. There a file holds a transform where it includes a
header of catenae's through which fft.h is included, or one of its own that does, and it opens its
own macro, <namespace_prefix>BEGIN_FFT_NAMESPACE, which spells CATENAE_FFT_NAMESPACE. Which of
catenae's headers those are is read from the catenae this script is in: the headers of its FFT
namespace by the rule above, and the umbrella, catenae/catenae.h, which includes them all. So a
file of a second tree that includes the umbrella is held to the rule whatever it uses of it; one
that holds no transform includes the headers it uses.

What is read is the macros and the includes, in a file's text. A macro is read wherever it stands
in a file's code: indented, or behind other code on its line; not in a comment, a literal or a
preprocessor directive, so not where it is defined. An include is read by its path, however that
is written (a "." or ".." segment, a doubled slash, a backslash): it names the file beside the one
that includes it, the one under the tree's include/ or at its root, or a header of catenae's by
any path that ends with that header's own; where it could name two files of the tree, either
holds the includer. Every branch of a conditional is read, compiled or not.

Which declarations stand between the two FFT macros is not read: a file that opens the second
namespace around one function and keeps a class that holds a transform beside it passes. And a
namespace opened by hand is not read, nor one opened through a macro of another name: a file
that writes `namespace x {` where the tree's macro would stand is not taken to open the tree's
namespace, so it is held to nothing, and one that writes `inline namespace CATENAE_FFT_NAMESPACE
{` behind the tree's first macro is refused, since its own second macro is not there. An include
is not followed where only a build's other include directory resolves it, nor where its header is
named by a macro (`#include HEADER`).
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

SEED = "include/catenae/fft.h"
# A continued line's break, and what may stand before a directive's "#" and between its tokens.
SPLICE = re.compile(r"\\\r?\n")
GAP = r"(?:[ \t\f\v]|/\*(?:[^*]|\*(?!/))*\*/)*"
INCLUDE = re.compile(rf'^{GAP}#{GAP}include{GAP}["<]([^">\n]+)[">]', re.MULTILINE)
# What is not code: a comment, and each literal a comment's opening or a macro's name may stand in (a
# raw string, a string, a character, which a digit separator does not open), then a directive's line.
NOT_CODE = re.compile(r'//[^\n]*|/\*.*?\*/|(?<![A-Za-z0-9_])(?:u8|[uUL])?R"([^()\\\s]{0,16})\(.*?\)\1"'
                      r'|"(?:\\.|[^"\\\n])*"'
                      r"|(?:(?<![0-9A-Fa-f])|(?<=u8))'(?:\\.|[^'\\\n])*'", re.DOTALL)
DIRECTIVE = re.compile(r"^[ \t\f\v]*#[^\n]*", re.MULTILINE)


def library(root: pathlib.Path) -> dict[str, str]:
    """The library's files of a tree, by their path in it."""
    return {p.relative_to(root).as_posix(): p.read_text(encoding="utf-8")
            for p in common.source_files(root, dirs=common.LIBRARY_DIRS)}


def normal(path: str) -> str:
    """A path by its segments alone, as a file is found by it: a backslash a slash, no empty or "."
    segment, and each ".." taken with the segment before it. One that climbs out of where it starts
    keeps its leading "..", and one from the file system's root is read from the tree's."""
    parts: list[str] = []
    for part in path.replace("\\", "/").split("/"):
        if part == ".." and parts and parts[-1] != "..":
            parts.pop()
        elif part not in ("", "."):
            parts.append(part)
    return "/".join(parts)


def includes(text: str) -> list[str]:
    """The path of each include of a file, as it is written, its continued lines joined."""
    return INCLUDE.findall(SPLICE.sub("", text))


def code(text: str) -> str:
    """A file's text where a macro written in it is expanded: its continued lines joined, then without
    its comments and literals, then without its preprocessor directives."""
    return DIRECTIVE.sub("", NOT_CODE.sub(" ", SPLICE.sub("", text)))


def opens(text: str, macro: str) -> bool:
    """Whether a file's code names `macro`, wherever on a line."""
    return re.search(rf"\b{re.escape(macro)}\b", code(text)) is not None


def names(rel: str, include: str) -> set[str]:
    """What an include of the file `rel` may name, each a normal path: a header another tree is included
    by or a file at the tree's root, the file beside the includer, and a public header. Which of them a
    compiler takes is its include directories' to say, so each is one the includer may reach."""
    beside = f"{pathlib.PurePosixPath(rel).parent.as_posix()}/{include}"
    return {normal(include), normal(beside), normal(f"include/{include}")}


def reached(texts: dict[str, str], seeds: set[str]) -> set[str]:
    """Each of `seeds`, a path of the tree or a header another tree is included by, and every file
    that includes one, itself or through another file, whatever namespace it opens. A seed is
    included by its own path or by a longer one that ends with it."""
    tails = tuple(f"/{seed}" for seed in seeds)
    named = {rel: set().union(*(names(rel, include) for include in includes(text))) for rel, text in texts.items()}
    reach = {rel for rel, paths in named.items() if any(path.endswith(tails) for path in paths)} | seeds
    grew = True
    while grew:
        grew = False
        for rel, paths in named.items():
            if rel not in reach and not paths.isdisjoint(reach):
                reach.add(rel)
                grew = True
    return reach


def holders(texts: dict[str, str], prefix: str, seeds: set[str]) -> set[str]:
    """Each of `seeds`, and every file that opens the namespace of `prefix` and includes one, itself
    or through another file."""
    macro = f"{prefix}BEGIN_NAMESPACE"
    return {rel for rel in reached(texts, seeds) if rel in seeds or opens(texts[rel], macro)}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    args = ap.parse_args()
    root = args.root.resolve()
    tree, catenae = common.Tree(root), common.Tree(common.REPO)
    prefix = tree.namespace_prefix
    texts = library(root)
    if tree.include_dir == catenae.include_dir:
        if SEED not in texts:
            return common.report([f"{SEED}: missing"], "")
        held = holders(texts, prefix, {SEED})
    else:
        # catenae's headers through which fft.h is included, by the path a file includes each by:
        # those of its FFT namespace, and the umbrella, which opens no namespace and includes them.
        theirs = {rel.removeprefix("include/") for rel in reached(library(common.REPO), {SEED})
                  if rel.startswith("include/")}
        held = holders(texts, prefix, theirs) - theirs
    macro = f"{prefix}BEGIN_FFT_NAMESPACE"
    failures = [f"{rel}: holds a transform (it includes a header of the FFT namespace) and does not open {macro}"
                for rel in sorted(held) if not opens(texts[rel], macro)]
    return common.report(failures, f"CAT-ABI-002: {len(held)} file(s) hold a transform, each in the FFT namespace.")


if __name__ == "__main__":
    sys.exit(main())
