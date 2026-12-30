#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The triple buffer's lifetime rule, a mailbox's and an exchange's (CAT-MAILBOX-003, DEV-013, PLAN.md 7.3).

    scripts/check_slots.py [--root DIR]

A post begins its value's lifetime with placement new in the poster's slot; an assignment into
a slot would not begin it for a T with no trivial default constructor, which a design is, and no
sanitizer sees the difference. So every header of include/ is read for the slots (`m_slots`), and an
assignment into one, or a memcpy, memmove or std::copy into one, fails. So does a tree that has the
buffer's header (include/catenae/detail/triple_buffer.h) and no `m_slots` in it: renamed, the slots
would pass unread.
"""
import argparse
import pathlib
import re
import sys

import checks_common as common

BUFFER = "include/catenae/detail/triple_buffer.h"

# An assignment to a slot, an element of one, or a member of one: `m_slots[i] = v`,
# `m_slots[i].bytes[0] = b`, `m_slots = other`; not a comparison.
ASSIGN = re.compile(r"\bm_slots\s*(?:\[[^\]]*\]\s*)?(?:\.\s*\w+\s*)?(?:\[[^\]]*\]\s*)?(?:[-+*/|&^]?=)(?!=)")
# A copy into a slot by a library routine.
COPY = re.compile(r"\b(?:std::)?(?:memcpy|memmove|copy|copy_n)\s*\([^;]*\bm_slots\b")


def check(text: str, rel: str) -> list[str]:
    problems = []
    for number, raw in enumerate(text.splitlines(), 1):
        line = raw.split("//", 1)[0]
        if "m_slots" not in line:
            continue
        if ASSIGN.search(line):
            problems.append(f"{rel}:{number}: an assignment into a mailbox slot; a post constructs with placement new")
        elif COPY.search(line):
            problems.append(f"{rel}:{number}: a copy into a mailbox slot; a post constructs with placement new")
    return problems


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", type=pathlib.Path, default=common.REPO)
    args = ap.parse_args()
    root = args.root.resolve()
    headers = [p for p in common.source_files(root, suffixes=(".h",))
               if p.relative_to(root).as_posix().startswith("include/")]
    failures: list[str] = []
    slots = 0
    in_buffer = None
    for path in headers:
        text = path.read_text(encoding="utf-8")
        rel = path.relative_to(root).as_posix()
        slots += text.count("m_slots")
        if rel == BUFFER:
            in_buffer = "m_slots" in text
        failures += check(text, rel)
    if in_buffer is False:
        failures.append(f"{BUFFER}: names no m_slots, so its slots are not read: follow the member's new name here")
    return common.report(failures, f"CAT-MAILBOX-003: {slots} use(s) of the triple buffer's slots, none an assignment.")


if __name__ == "__main__":
    sys.exit(main())
