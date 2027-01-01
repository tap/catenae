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

What is read is the macros and the includes, in a file's text, by the reading the checks share
(`includes` and `code` of scripts/checks_common.py). A macro is read wherever it stands
in a file's code: indented, or behind other code on its line; not in a comment, a literal or a
preprocessor directive, so not where it is defined. An include is read by its path, however that
is written (a "." or ".." segment, a doubled slash, a backslash), its "#" the mark or the digraph
for it, as any directive's is: it names the file beside the one that includes it, the one under
the tree's include/ or at its root, or a header of catenae's by any path that ends with that
header's own; where it could name two files of the tree, either holds the includer. Every branch
of a conditional is read, compiled or not.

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


def library(root: pathlib.Path) -> dict[str, str]:
    """The library's files of a tree, by their path in it."""
    return {p.relative_to(root).as_posix(): p.read_text(encoding="utf-8")
            for p in common.source_files(root, dirs=common.LIBRARY_DIRS)}


def opens(text: str, macro: str) -> bool:
    """Whether a file's code names `macro`, wherever on a line."""
    return re.search(rf"\b{re.escape(macro)}\b", common.code(text)) is not None


def names(rel: str, include: str) -> set[str]:
    """What an include of the file `rel` may name, each a normal path: a header another tree is included
    by or a file at the tree's root, the file beside the includer, and a public header. Which of them a
    compiler takes is its include directories' to say, so each is one the includer may reach."""
    return {common.normal(include), common.beside(rel, include), common.normal(f"include/{include}")}


def reached(texts: dict[str, str], seeds: set[str]) -> set[str]:
    """Each of `seeds`, a path of the tree or a header another tree is included by, and every file
    that includes one, itself or through another file, whatever namespace it opens. A seed is
    included by its own path or by a longer one that ends with it."""
    tails = tuple(f"/{seed}" for seed in seeds)
    named = {rel: set().union(*(names(rel, include) for include in common.includes(text)))
             for rel, text in texts.items()}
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
