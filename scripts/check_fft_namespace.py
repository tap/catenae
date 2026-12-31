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
header of catenae's that is in the FFT namespace, or one of its own that does, and it opens its own
macro, <namespace_prefix>BEGIN_FFT_NAMESPACE, which spells CATENAE_FFT_NAMESPACE. Which of
catenae's headers those are is read from the catenae this script is in, by the rule above. A file
that includes catenae/catenae.h is not held to it by that: the umbrella is everything, and says
nothing of what a file uses.
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

SEED = "include/catenae/fft.h"
INCLUDE = re.compile(r'^\s*#\s*include\s*["<]([^">]+)[">]', re.MULTILINE)


def library(root: pathlib.Path) -> dict[str, str]:
    """The library's files of a tree, by their path in it."""
    return {p.relative_to(root).as_posix(): p.read_text(encoding="utf-8")
            for p in common.source_files(root, dirs=common.LIBRARY_DIRS)}


def holders(texts: dict[str, str], prefix: str, seeds: set[str]) -> set[str]:
    """Each of `seeds`, a path of the tree or a header another tree is included by, and every file
    that opens the namespace of `prefix` and includes one, itself or through another file."""
    opens = re.compile(rf"^{re.escape(prefix)}BEGIN_NAMESPACE\b", re.MULTILINE)

    def named(rel: str, include: str) -> str:
        """What an include names: another tree's header, a public header, or one beside the includer."""
        if include in seeds:
            return include
        beside = (pathlib.PurePosixPath(rel).parent / include).as_posix()
        return f"include/{include}" if f"include/{include}" in texts else beside

    reach = set(seeds)
    grew = True
    while grew:
        grew = False
        for rel, text in texts.items():
            if rel not in reach and any(named(rel, i) in reach for i in INCLUDE.findall(text)):
                reach.add(rel)
                grew = True
    return {rel for rel in reach if rel in seeds or opens.search(texts[rel])}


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
        theirs = {rel.removeprefix("include/") for rel in holders(library(common.REPO), catenae.namespace_prefix, {SEED})
                  if rel.startswith("include/")}
        held = holders(texts, prefix, theirs) - theirs
    macro = f"{prefix}BEGIN_FFT_NAMESPACE"
    opens_fft = re.compile(rf"^\s*{re.escape(macro)}\b", re.MULTILINE)
    failures = [f"{rel}: holds a transform (it includes a header of the FFT namespace) and does not open {macro}"
                for rel in sorted(held) if not opens_fft.search(texts[rel])]
    return common.report(failures, f"CAT-ABI-002: {len(held)} file(s) hold a transform, each in the FFT namespace.")


if __name__ == "__main__":
    sys.exit(main())
