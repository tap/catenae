#!/usr/bin/env python3
# Copyright 2026 Timothy Place and the catenae contributors
"""What holds a transform carries the FFT back ends in its name (CAT-ABI-002, PLAN.md 3.4).

    scripts/check_fft_namespace.py [--root DIR]

Only the transforms and the classes that hold one differ by FFT back end, so only they are
declared in the second inline namespace (CATENAE_BEGIN_FFT_NAMESPACE, catenae/namespace.h). A
class that held a transform outside it would have one name under every back end, and a file
built for one would link against a core built for another. So: include/catenae/fft.h opens
that namespace, and so does every file of include/ and src/ that opens catenae's namespace
and includes a header that does. The umbrella opens no namespace and is not held to it.
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

SEED = "include/catenae/fft.h"
INCLUDE = re.compile(r'^\s*#\s*include\s*"([^"]+)"', re.MULTILINE)
OPENS = re.compile(r"^CATENAE_BEGIN_NAMESPACE\b", re.MULTILINE)
OPENS_FFT = re.compile(r"^\s*CATENAE_BEGIN_FFT_NAMESPACE\b", re.MULTILINE)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    args = ap.parse_args()
    root = args.root.resolve()
    texts = {p.relative_to(root).as_posix(): p.read_text(encoding="utf-8")
             for p in common.source_files(root, dirs=common.LIBRARY_DIRS)}
    if SEED not in texts:
        return common.report([f"{SEED}: missing"], "")

    def named(rel: str, include: str) -> str:
        """The file of the tree an include names: a public header, or one beside the includer."""
        beside = (pathlib.PurePosixPath(rel).parent / include).as_posix()
        return f"include/{include}" if f"include/{include}" in texts else beside

    held = {SEED}
    grew = True
    while grew:
        grew = False
        for rel, text in texts.items():
            if rel not in held and OPENS.search(text) and any(named(rel, i) in held for i in INCLUDE.findall(text)):
                held.add(rel)
                grew = True
    failures = [f"{rel}: holds a transform (it includes a header of the FFT namespace) and does not open "
                "CATENAE_BEGIN_FFT_NAMESPACE" for rel in sorted(held) if not OPENS_FFT.search(texts[rel])]
    return common.report(failures, f"CAT-ABI-002: {len(held)} file(s) hold a transform, each in the FFT namespace.")


if __name__ == "__main__":
    sys.exit(main())
