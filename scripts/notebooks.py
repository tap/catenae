#!/usr/bin/env python3
# Copyright 2026 Timothy Place and the catenae contributors
"""Executes the committed notebooks, and checks that they still say what they say.

    scripts/notebooks.py execute [NAME ...]   re-execute in place (after a change they measure)
    scripts/notebooks.py check [NAME ...]     execute a copy of each, and fail if any cell errs
                                              or any text output differs from the committed one

The notebooks drive the shipping C++ through the C ABI (notebooks/catenae_py.py), and each
asserts the numbers its guide page quotes. A text output is a cell's printed streams and plain
text results, figures included through their printed digests (notebooks/figures.py); images,
execution counts and metadata are not compared. The environment is notebooks/requirements.txt's,
and the shared target the one CATENAE_C_LIBRARY names, or build/capi's.
"""
from __future__ import annotations

import argparse
import copy
import difflib
import pathlib
import sys

import nbformat
from nbclient import NotebookClient

ROOT = pathlib.Path(__file__).resolve().parents[1]
NOTEBOOKS = ROOT / "notebooks"
TIMEOUT = 600


def notebooks(names: list[str]) -> list[pathlib.Path]:
    every = sorted(NOTEBOOKS.glob("*.ipynb"))
    if not names:
        return every
    chosen = [NOTEBOOKS / (n if n.endswith(".ipynb") else n + ".ipynb") for n in names]
    missing = [str(p) for p in chosen if not p.exists()]
    if missing:
        sys.exit(f"no such notebook: {', '.join(missing)}")
    return chosen


def execute(nb):
    client = NotebookClient(nb, timeout=TIMEOUT, kernel_name="python3", resources={"metadata": {"path": str(NOTEBOOKS)}})
    client.execute()
    return nb


def text_of(cell) -> list[str]:
    """A code cell's text outputs, line by line. Consecutive stream outputs of one name are one text:
    the kernel may send a print's text and its newline as two messages, which is no difference."""
    lines = []
    stream, pending = None, ""

    def end_stream():
        nonlocal stream, pending
        if stream is not None:
            lines.extend(f"[{stream}] {line}" for line in pending.splitlines())
        stream, pending = None, ""

    for output in cell.get("outputs", []):
        kind = output.get("output_type")
        if kind == "stream":
            if output.get("name") != stream:
                end_stream()
                stream = output.get("name")
            text = output.get("text", "")
            pending += "".join(text) if isinstance(text, list) else text
            continue
        end_stream()
        if kind in ("execute_result", "display_data"):
            text = output.get("data", {}).get("text/plain")
            if text is not None and "image/png" not in output.get("data", {}):
                lines += [f"[result] {line}" for line in "".join(text).splitlines()]
        elif kind == "error":
            lines += [f"[error] {output.get('ename')}: {output.get('evalue')}"]
    end_stream()
    return lines


def compare(committed, fresh, name: str) -> list[str]:
    problems = []
    old_cells = [c for c in committed.cells if c.cell_type == "code"]
    new_cells = [c for c in fresh.cells if c.cell_type == "code"]
    for i, (old, new) in enumerate(zip(old_cells, new_cells)):
        a, b = text_of(old), text_of(new)
        if any(line.startswith("[error]") for line in b):
            problems.append(f"{name}: code cell {i + 1} raised: {[x for x in b if x.startswith('[error]')]}")
        elif a != b:
            diff = difflib.unified_diff(a, b, f"{name} cell {i + 1} (committed)", f"{name} cell {i + 1} (now)", lineterm="")
            problems.append("\n".join(diff))
    return problems


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("execute", "check"))
    parser.add_argument("names", nargs="*")
    args = parser.parse_args()
    failed = []
    for path in notebooks(args.names):
        committed = nbformat.read(path, as_version=4)
        if args.command == "execute":
            fresh = execute(copy.deepcopy(committed))
            nbformat.write(fresh, path)
            print(f"executed {path.relative_to(ROOT)}")
            continue
        try:
            fresh = execute(copy.deepcopy(committed))
        except Exception as e:  # a cell raised: the notebook no longer says what it said
            failed.append(f"{path.name}: {type(e).__name__}: {str(e).splitlines()[-1] if str(e) else ''}")
            print(f"FAILED {path.relative_to(ROOT)}")
            continue
        problems = compare(committed, fresh, path.name)
        print(f"{'FAILED' if problems else 'ok    '} {path.relative_to(ROOT)}")
        failed += problems
    for problem in failed:
        print(problem, file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
