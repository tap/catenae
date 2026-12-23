# Copyright 2026 Timothy Place
"""Optional trial for the prepared /gain probe. No board or cycle budget."""
import argparse
import csv
from pathlib import Path

SOFT = "thumb-freestanding-eabi"
REQUIRED = {
    (cpu, target, audit)
    for cpu, target in (
        ("cortex_m0", SOFT),
        ("cortex_m0plus", SOFT),
        ("cortex_m4", SOFT),
        ("cortex_m4", SOFT + "hf"),
        ("cortex_m33", SOFT),
    )
    for audit in ("0", "1")
}


def check(rows):
    found = set()
    for row in rows:
        key = row["cpu"], row["target"], row["audit"]
        if key not in REQUIRED or row["work"] != "prepared":
            continue
        if key in found:
            raise ValueError(f"duplicate measurement {key}")
        found.add(key)
        if row["build"] != "zig-0.13.0-Os":
            raise ValueError(f"configuration mismatch {key}")
        if row["writable"] != "0" or row["undefined"] != "0" or row["helpers"] != "":
            raise ValueError(f"writable storage, unresolved symbols or helpers {key}")
        text, alloc = int(row["text"]), int(row["alloc"])
        if not (0 < text <= 64 and text <= alloc <= 96):
            raise ValueError(
                f"linked section size outside trial limits {key} {text} {alloc}"
            )
    if found != REQUIRED:
        raise ValueError(f"missing measurements {sorted(REQUIRED-found)}")


def controls(rows):
    # Every negative control mutates one valid record or removes/duplicates it.
    pos = next(
        i
        for i, row in enumerate(rows)
        if row["work"] == "prepared" and row["cpu"] == "cortex_m0"
    )
    row = rows[pos]
    other = rows[:pos] + rows[pos + 1 :]
    bad = [other, rows + [row]]
    for key, value in (
        ("text", "65"),
        ("alloc", "97"),
        ("helpers", "memset"),
        ("writable", "4"),
        ("undefined", "1"),
        ("build", "different"),
    ):
        bad.append(other + [{**row, key: value}])
    for variant in bad:
        try:
            check(variant)
        except ValueError:
            continue
        raise RuntimeError("negative control accepted")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--trial", type=Path, required=True, help="CSV from measure.py")
    parser.add_argument("--self-test", action="store_true")
    options = parser.parse_args()
    with options.trial.open(newline="", encoding="utf-8") as stream:
        data = list(csv.DictReader(stream))
    try:
        check(data)
        if options.self_test:
            controls(data)
    except (KeyError, ValueError, TypeError) as error:
        raise SystemExit(str(error)) from error
    print("Prepared-message trial passed for all ten builds")
