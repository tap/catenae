#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""What a run of ci.yml builds, for its first job.

    scripts/ci_scope.py --event NAME [--like NAME] --code true|false [--committed SECONDS]

A run is one of three kinds (the maintainer's choices of 2026-12-10, and of 2026-12-18 for the
audit level), each kind what its event asks for; a run on demand is the kind its `like` input
names, a pull request's unless it names another:

  pull_request  every leg at C++17 and the boundary level; the audit level on the legs that run
                it on every run (AUDITED, and in ci.yml the ASan and UBSan leg and the
                Cortex-M55), and waf on Linux GCC alone.
  push          a push to main: as a pull request, and waf on every hosted leg, MSVC's at the
                boundary level alone; and Getting started's step that opens a sound card
                (tutorial/live.cpp) compiled on Linux, macOS and Windows (LIVE).
  schedule      the nightly: the hosted legs but macOS at C++20 and 23, each at both levels and
                with waf, MSVC's at the boundary level alone; and the sweep, the audit level
                alone at C++17 on every other leg whose audit no run before it builds (macOS
                here, the rest in ci.yml). It builds when main has a commit from the last RECENT
                seconds, and is skipped otherwise.

It prints, for $GITHUB_OUTPUT: `hosted` and `legs`, whether the hosted job and the other legs
build, and `measures`, whether the notebooks and coverage do (each false when `--code` is, a
change to prose alone); `sweep`, whether the other legs build the audit level alone, the
nightly's; `waf`, whether macOS with vDSP builds with waf too, as every hosted leg does on a push
and in the nightly; and `matrix`, the hosted job's legs as JSON, each with its standard, its
levels, whether it runs waf and waf's levels, and whether it compiles the sound card's step.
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

# The hosted legs that run the audit level on every run, and the one that runs waf on a pull
# request. Each front end has caught what the audit level alone shows; the other hosted leg,
# AppleClang, is Clang's, and its audit level is the nightly's sweep.
AUDITED = ("gcc", "clang", "msvc")
WAF = ("gcc",)

# The hosted legs whose waf builds the boundary level alone where the leg runs both: MSVC, whose
# job took 115 minutes in run 50136047256, waf's audit level some 22 of them. waf's audit level is
# CMake's audit level built again by the same compiler, which the leg runs.
WAF_BOUNDARY = ("msvc",)

# The hosted legs that compile Getting started's step that opens a sound card on a push to main,
# one on each of the three systems.
LIVE = ("gcc", "apple", "msvc")

# How recent a commit to main the nightly builds for: a day, and two hours for a late start.
RECENT = 26 * 3600


def kind(event: str, like: str) -> str:
    """The kind of run an event is: a run on demand is the one it names, a pull request's by
    default; any other event a pull request's."""
    if event == "workflow_dispatch":
        return like if like in KINDS else "pull_request"
    return event if event in KINDS else "pull_request"


def leg_at(leg: dict[str, str], std: str, levels: str, waf: bool, live: bool = False) -> dict[str, object]:
    """A hosted leg at a standard and its levels, whether it runs waf, waf's levels, and whether
    it compiles the sound card's step."""
    waf_levels = "boundary" if leg["compiler"] in WAF_BOUNDARY and "boundary" in levels.split() else levels
    return dict(leg, std=std, levels=levels, waf=waf, waf_levels=waf_levels, live=live)


def scope(event: str, like: str, code: bool, committed: float | None, now: float) -> dict[str, str]:
    """The outputs for a run."""
    k = kind(event, like)
    if k == "schedule":
        fresh = event != "schedule" or (committed is not None and now - committed <= RECENT)
        builds = code and fresh
        matrix = [leg_at(leg, std, "boundary audit", True)
                  for std in ("20", "23") for leg in HOSTED if leg["compiler"] != "apple"]
        matrix += [leg_at(leg, "17", "audit", True) for leg in HOSTED if leg["compiler"] not in AUDITED]
        hosted, others, measures, sweep, waf = builds, builds, False, True, True
    else:
        matrix = [leg_at(leg, "17", "boundary audit" if leg["compiler"] in AUDITED else "boundary",
                         k == "push" or leg["compiler"] in WAF, k == "push" and leg["compiler"] in LIVE)
                  for leg in HOSTED]
        hosted = others = measures = code
        sweep, waf = False, k == "push"

    def flag(value: bool) -> str:
        return "true" if value else "false"

    return {
        "hosted": flag(hosted),
        "legs": flag(others),
        "measures": flag(measures),
        "sweep": flag(sweep),
        "waf": flag(waf),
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
