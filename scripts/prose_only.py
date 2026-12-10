#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Whether a change is to prose alone, for ci.yml's first job.

    scripts/prose_only.py --event NAME [--before SHA]

A change to prose alone builds and tests nothing (the maintainer's choice of 2026-12-05): when
every file a push or a pull request changes matches one of PROSE, ci.yml's jobs are skipped and
its gate passes. ci.yml decides it here rather than by a path filter on the workflow, because a
check whose workflow a path filter skips stays pending, and `main` requires ci.yml's gate.
bench.yml keeps the filter, the same list (the scripts' battery holds the two equal).

It lists the change with git and prints `code=true` or `code=false` for $GITHUB_OUTPUT. A pull
request is its merge commit against the first parent; a push, the pushed commit against
`--before`; a run on demand, or any change git cannot list, is code. So is an empty change.
"""
import argparse
import re
import subprocess
import sys

# The paths a change to prose alone touches, the architecture model's, which style.yml checks and
# nothing here builds, and the design notebooks' with their bridge, which design.yml builds and
# executes and nothing here reads: GitHub's glob syntax, as bench.yml's filter has it.
PROSE = (
    "PLAN.md",
    "CLAUDE.md",
    "NOTICE.md",
    "STYLE.md",
    "docs/**",
    "guide/src/**/*.md",
    "models/**",
    "design/**",
)


def regex_of(pattern: str) -> re.Pattern:
    """A glob as GitHub's filters read it: `**/` is any number of directories, `**` anything,
    `*` and `?` stop at a slash."""
    out, i = [], 0
    while i < len(pattern):
        if pattern.startswith("**/", i):
            out.append("(?:.*/)?")
            i += 3
        elif pattern.startswith("**", i):
            out.append(".*")
            i += 2
        elif pattern[i] == "*":
            out.append("[^/]*")
            i += 1
        elif pattern[i] == "?":
            out.append("[^/]")
            i += 1
        else:
            out.append(re.escape(pattern[i]))
            i += 1
    return re.compile("".join(out) + r"\Z")


PROSE_RE = tuple(regex_of(p) for p in PROSE)


def is_prose(files: list[str]) -> bool:
    """True when there is at least one file and every one is prose."""
    return bool(files) and all(any(r.match(f) for r in PROSE_RE) for f in files)


def changed(event: str, before: str) -> list[str] | None:
    """The files the change touches, or None when git cannot say."""
    if event == "pull_request":
        base, head = "HEAD^1", "HEAD"
    elif event == "push" and before and set(before) != {"0"}:
        fetch = subprocess.run(["git", "fetch", "--quiet", "--depth=1", "origin", before],
                               capture_output=True, text=True)
        if fetch.returncode != 0:
            print(fetch.stderr, file=sys.stderr)
            return None
        base, head = before, "HEAD"
    else:
        return None
    diff = subprocess.run(["git", "diff", "--name-only", base, head],
                          capture_output=True, text=True)
    if diff.returncode != 0:
        print(diff.stderr, file=sys.stderr)
        return None
    return [line for line in diff.stdout.splitlines() if line]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--event", required=True)
    ap.add_argument("--before", default="")
    args = ap.parse_args()
    files = changed(args.event, args.before)
    if files is None:
        print("the change could not be listed: it is code", file=sys.stderr)
    else:
        print(f"{len(files)} file(s) changed:", *files, sep="\n  ", file=sys.stderr)
    print(f"code={'false' if files is not None and is_prose(files) else 'true'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
