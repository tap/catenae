#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Which design notebooks design.yml runs, and which of them with their long sweeps.

    scripts/design_scope.py --event NAME [--before SHA] --detailed-by FILE [--full]

Every design notebook (design/*.md but its README) runs on its default path, its sweeps read
from design/data/<notebook>/. A notebook runs its sweeps too (`check --full`) when the change
touches what they compute from: a file the model says the notebook's components own (FILE,
scripts/check_model.py --detailed-by), the notebook's Markdown, its data files, or the bridge
(design/bridge/, design/catenae_design_py.py); so a stale data file is found before the merge. A
change git cannot list runs every sweep; a run on demand runs them with --full alone. The change
is listed as scripts/prose_only.py lists it: a pull request is its merge commit against the
first parent, a push the pushed commit against --before.

It prints `matrix=<JSON>` for $GITHUB_OUTPUT, a list of {"notebook": <name>, "full": <bool>}.
"""
import argparse
import json
import pathlib
import sys

import prose_only

ROOT = pathlib.Path(__file__).resolve().parent.parent
BRIDGE = ("design/bridge/", "design/catenae_design_py.py")


def notebooks(root: pathlib.Path) -> list[str]:
    return sorted(p.stem for p in (root / "design").glob("*.md") if p.name != "README.md")


def touches(name: str, owned: list[str], files: list[str]) -> bool:
    """Whether a change to `files` touches what notebook `name`'s sweeps compute from."""
    mine = set(owned) | {f"design/{name}.md"}
    return any(f in mine or f.startswith(f"design/data/{name}/") or f.startswith(BRIDGE) for f in files)


def scope(root: pathlib.Path, detailed: dict[str, list[str]], event: str, files: list[str] | None,
          full: bool) -> list[dict]:
    rows = []
    for name in notebooks(root):
        if event == "workflow_dispatch":
            sweeps = full
        elif files is None:
            sweeps = True
        else:
            sweeps = full or touches(name, detailed.get(f"design/{name}.md", []), files)
        rows.append({"notebook": name, "full": sweeps})
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--event", required=True)
    ap.add_argument("--before", default="")
    ap.add_argument("--detailed-by", required=True, type=pathlib.Path)
    ap.add_argument("--full", action="store_true", help="run every notebook's sweeps")
    ap.add_argument("--root", type=pathlib.Path, default=ROOT)
    args = ap.parse_args()
    detailed = json.loads(args.detailed_by.read_text())
    files = None if args.event == "workflow_dispatch" else prose_only.changed(args.event, args.before)
    rows = scope(args.root, detailed, args.event, files, args.full)
    for row in rows:
        print(f"design/{row['notebook']}.md: {'its sweeps too' if row['full'] else 'its default path'}",
              file=sys.stderr)
    print(f"matrix={json.dumps(rows, separators=(',', ':'))}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
