#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Executes the committed notebooks, and checks that they still say what they say.

    scripts/notebooks.py execute [NAME ...]   re-execute in place (after a change they measure),
                                              and write the guide's figures they export again
    scripts/notebooks.py check [NAME ...]     execute a copy of each, and fail if any cell errs,
                                              any text output differs from the committed one, or
                                              any figure it exports is not the committed one

The notebooks drive the shipping C++ through the C ABI (notebooks/catenae_py.py), and each
asserts the numbers its guide page quotes. A text output is a cell's printed streams and plain
text results, and each figure's digest, which notebooks/figures.py puts in its output's metadata;
images, execution counts and other metadata are not compared. A figure the guide shows is exported
as guide/src/figures/<notebook>/<name>.svg: each run writes them into a scratch directory, which
`execute` moves into place, replacing the notebook's directory whole, and `check` compares, file by
file and byte for byte. The environment is notebooks/requirements.txt's, with the font the figures
are drawn in, Inter (Ubuntu 24.04's fonts-inter), and the shared target the one CATENAE_C_LIBRARY
names, or build/capi's. Without Inter matplotlib draws in another font, whose text's extents move
every figure's layout, so neither command runs.

With --root DIR the notebooks are another tree's, DIR/notebooks, and its figures DIR/guide/src/figures:
a library whose C ABI catenae's definitions make under a prefix of its own, its notebooks importing
catenae_py and figures from this tree's notebooks/, which the kernel's path is given, and loading
their library by its path and prefix (catenae_py.load).
"""
from __future__ import annotations

import argparse
import copy
import difflib
import filecmp
import os
import pathlib
import shutil
import sys
import tempfile

import nbformat
from nbclient import NotebookClient

REPO = pathlib.Path(__file__).resolve().parents[1]
TIMEOUT = 600

# The tree whose notebooks run: this one, or the one --root names (set in main).
ROOT = REPO
NOTEBOOKS = ROOT / "notebooks"
FIGURES = ROOT / "guide" / "src" / "figures"


def notebooks(names: list[str]) -> list[pathlib.Path]:
    every = sorted(NOTEBOOKS.glob("*.ipynb"))
    if not names:
        return every
    chosen = [NOTEBOOKS / (n if n.endswith(".ipynb") else n + ".ipynb") for n in names]
    missing = [str(p) for p in chosen if not p.exists()]
    if missing:
        sys.exit(f"no such notebook: {', '.join(missing)}")
    return chosen


def execute(nb, figures: pathlib.Path):
    """Executes the notebook with its exported figures written under `figures`, the bridge and the
    figures' module on its path."""
    saved = os.environ.get("PYTHONPATH")
    os.environ["CATENAE_FIGURES"] = str(figures)
    os.environ["PYTHONPATH"] = os.pathsep.join([str(REPO / "notebooks")] + ([saved] if saved else []))
    try:
        client = NotebookClient(nb, timeout=TIMEOUT, kernel_name="python3",
                                resources={"metadata": {"path": str(NOTEBOOKS)}})
        client.execute()
    finally:
        del os.environ["CATENAE_FIGURES"]
        if saved is None:
            del os.environ["PYTHONPATH"]
        else:
            os.environ["PYTHONPATH"] = saved
    return nb


def exported(figures: pathlib.Path, name: str) -> tuple[pathlib.Path, list[str]]:
    """The directory a notebook's run wrote its figures to, and what is wrong with the run's tree."""
    problems = [f"{name}: exported figures under {d.name}/, not {name}/ (figures.install names the notebook)"
                for d in figures.iterdir() if d.name != name]
    return figures / name, problems


def compare_figures(written: pathlib.Path, name: str) -> list[str]:
    """The run's figures against the committed ones, file by file and byte for byte."""
    committed = FIGURES / name
    a = {p.name for p in committed.glob("*.svg")} if committed.is_dir() else set()
    b = {p.name for p in written.glob("*.svg")} if written.is_dir() else set()
    problems = [f"{name}: guide/src/figures/{name}/{f} is committed and not exported" for f in sorted(a - b)]
    problems += [f"{name}: guide/src/figures/{name}/{f} is exported and not committed" for f in sorted(b - a)]
    problems += [f"{name}: guide/src/figures/{name}/{f} differs from what the notebook draws"
                 for f in sorted(a & b) if not filecmp.cmp(committed / f, written / f, shallow=False)]
    return problems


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
            if "image/png" in output.get("data", {}):
                drawn = output.get("metadata", {}).get("catenae", {}).get("digest")
                lines += [f"[figure] {drawn}"] if drawn else []
            elif text is not None:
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


def has_inter() -> bool:
    """Whether matplotlib finds Inter itself, not a fallback for it."""
    from matplotlib import font_manager

    try:
        font_manager.findfont(font_manager.FontProperties(family="Inter"), fallback_to_default=False)
    except ValueError:
        return False
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=("execute", "check"))
    parser.add_argument("names", nargs="*")
    parser.add_argument("--root", type=pathlib.Path, default=REPO,
                        help="the tree whose notebooks run (default: this one)")
    args = parser.parse_args()
    global ROOT, NOTEBOOKS, FIGURES
    ROOT = args.root.resolve()
    NOTEBOOKS = ROOT / "notebooks"
    FIGURES = ROOT / "guide" / "src" / "figures"
    if not has_inter():
        print("the figures are drawn in Inter, which matplotlib does not find: install it "
              "(on Ubuntu, apt-get install fonts-inter)", file=sys.stderr)
        return 1
    failed = []
    for path in notebooks(args.names):
        committed = nbformat.read(path, as_version=4)
        with tempfile.TemporaryDirectory(prefix="catenae_figures_") as scratch:
            figures = pathlib.Path(scratch)
            if args.command == "execute":
                fresh = execute(copy.deepcopy(committed), figures)
                written, problems = exported(figures, path.stem)
                if problems:
                    failed += problems
                    print(f"FAILED {path.relative_to(ROOT)}")
                    continue
                nbformat.write(fresh, path)
                shutil.rmtree(FIGURES / path.stem, ignore_errors=True)
                if written.is_dir():
                    shutil.copytree(written, FIGURES / path.stem)
                print(f"executed {path.relative_to(ROOT)}")
                continue
            try:
                fresh = execute(copy.deepcopy(committed), figures)
            except Exception as e:  # a cell raised: the notebook no longer says what it said
                failed.append(f"{path.name}: {type(e).__name__}: {str(e).splitlines()[-1] if str(e) else ''}")
                print(f"FAILED {path.relative_to(ROOT)}")
                continue
            written, problems = exported(figures, path.stem)
            problems += compare(committed, fresh, path.name) + compare_figures(written, path.stem)
        print(f"{'FAILED' if problems else 'ok    '} {path.relative_to(ROOT)}")
        failed += problems
    for problem in failed:
        print(problem, file=sys.stderr)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
