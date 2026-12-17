#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The umbrella header is everything: catenae/catenae.h includes each public header, once.

    scripts/check_umbrella.py [--root DIR]

Every header directly under include/catenae/, the umbrella itself apart, is included by
include/catenae/catenae.h as "catenae/<name>.h"; the umbrella includes nothing else, and
nothing twice. So a header added to the library is added to the umbrella in the same change.
The directory and the umbrella are the tree's workshop.toml's.
"""
import argparse
import collections
import pathlib
import re
import sys

import checks_common as common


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
    lines = [line.strip() for line in umbrella.read_text().splitlines() if line.strip().startswith("#include")]
    named = collections.Counter()
    failures = []
    for line in lines:
        match = re.fullmatch(rf'#include "{re.escape(inc)}/([A-Za-z0-9_]+\.h)"', line)
        if not match:
            failures.append(f"{where}: includes something that is not a public header: {line}")
        else:
            named[match.group(1)] += 1
    failures += [f"{where}: does not include {inc}/{name}" for name in sorted(public - set(named))]
    failures += [f"{where}: includes {inc}/{name}, which is not in {tree.include_dir}/"
                 for name in sorted(set(named) - public)]
    failures += [f"{where}: includes {inc}/{name} {count} times" for name, count in sorted(named.items())
                 if count > 1]
    return common.report(failures, f"The umbrella includes each of the {len(public)} public header(s), once.")


if __name__ == "__main__":
    sys.exit(main())
