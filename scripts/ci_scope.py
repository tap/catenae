#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What a run of ci.yml builds, for its first job.

    scripts/ci_scope.py --event NAME [--like NAME] --code true|false [--committed SECONDS]

A run is one of three kinds (the maintainer's choices of 2026-12-10), each kind what its event
asks for; a run on demand is the kind its `like` input names, a pull request's unless it names
another:

  pull_request  every leg at C++17 and the boundary level; the audit level on the legs AUDITED
                names, and waf on Linux GCC alone.
  push          a push to main: every leg at C++17, each at both levels, every hosted leg with
                waf too, MSVC's at the boundary level alone.
  schedule      the nightly: the hosted legs but macOS at C++20 and 23, each at both levels and
                with waf, MSVC's at the boundary level alone, and nothing else. It builds when
                main has a commit from the last RECENT seconds, and is skipped otherwise.

It prints, for $GITHUB_OUTPUT: `hosted` and `legs`, whether the hosted job and the other jobs
build (each false when `--code` is, a change to prose alone); `full`, whether every leg runs the
audit level; and `matrix`, the hosted job's legs as JSON, each with its standard and whether it
runs the audit level, waf, and waf's audit level.
"""
import argparse
import json
import sys
import time

KINDS = ("pull_request", "push", "schedule")

# The hosted legs, in the order their jobs are listed.
HOSTED = (
    {"compiler": "gcc", "name": "Linux GCC 13", "os": "ubuntu-24.04", "cxx": "g++-13"},
    {"compiler": "clang", "name": "Linux Clang 18", "os": "ubuntu-24.04", "cxx": "clang++-18"},
    {"compiler": "apple", "name": "macOS AppleClang", "os": "macos-latest", "cxx": "clang++"},
    {"compiler": "msvc", "name": "Windows MSVC", "os": "windows-latest", "cxx": ""},
)

# The hosted legs that run the audit level on a pull request, and the one that runs waf. The
# other jobs name theirs in ci.yml, as a matrix's `audit` (the ASan and UBSan leg and the
# Cortex-M55).
AUDITED = ("gcc", "clang")
WAF = ("gcc",)

# The hosted legs whose waf builds the boundary level alone where the leg runs both: MSVC, whose
# job took 115 minutes in run 50136047256, waf's audit level some 22 of them. waf's audit level is
# CMake's audit level built again by the same compiler, which the other legs run.
WAF_BOUNDARY = ("msvc",)

# How recent a commit to main the nightly builds for: a day, and two hours for a late start.
RECENT = 26 * 3600


def kind(event: str, like: str) -> str:
    """The kind of run an event is: a run on demand is the one it names, a pull request's by
    default; any other event a pull request's."""
    if event == "workflow_dispatch":
        return like if like in KINDS else "pull_request"
    return event if event in KINDS else "pull_request"


def hosted_leg(leg: dict[str, str], std: str, full: bool) -> dict[str, object]:
    """A hosted leg at a standard: whether it runs the audit level, waf, and waf's audit level."""
    audit = full or leg["compiler"] in AUDITED
    waf = full or leg["compiler"] in WAF
    return dict(leg, std=std, audit=audit, waf=waf,
                waf_audit=audit and waf and leg["compiler"] not in WAF_BOUNDARY)


def scope(event: str, like: str, code: bool, committed: float | None, now: float) -> dict[str, str]:
    """The outputs for a run."""
    k = kind(event, like)
    full = k != "pull_request"
    if k == "schedule":
        legs = [leg for leg in HOSTED if leg["compiler"] != "apple"]
        standards = ("20", "23")
        fresh = event != "schedule" or (committed is not None and now - committed <= RECENT)
        hosted, others = code and fresh, False
    else:
        legs, standards = list(HOSTED), ("17",)
        hosted = others = code
    matrix = [hosted_leg(leg, std, full) for std in standards for leg in legs]
    return {
        "hosted": "true" if hosted else "false",
        "legs": "true" if others else "false",
        "full": "true" if full else "false",
        "matrix": json.dumps(matrix, separators=(",", ":")),
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--event", required=True)
    ap.add_argument("--like", default="")
    ap.add_argument("--code", required=True, choices=("true", "false"))
    ap.add_argument("--committed", type=float, default=None,
                    help="the commit's time, seconds since the epoch (git log -1 --format=%%ct)")
    args = ap.parse_args()
    out = scope(args.event, args.like, args.code == "true", args.committed, time.time())
    print(f"a {kind(args.event, args.like)} run:", *(f"{k}={v}" for k, v in out.items()),
          sep="\n  ", file=sys.stderr)
    for k, v in out.items():
        print(f"{k}={v}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
