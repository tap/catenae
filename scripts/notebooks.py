#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Executes the committed notebooks, and checks that they still say what they say.

    scripts/notebooks.py execute [NAME ...]   re-execute in place (after a change they measure),
                                              and write the guide's figures they export again
    scripts/notebooks.py check [NAME ...]     execute a copy of each, and fail if any cell errs,
                                              any text output differs from the committed one, or
                                              any figure it exports is not the committed one

A NAME is a guide notebook's (`dynamics`), and no NAME is every guide notebook. `design/svf`
names a design notebook and `design` every one of them; `--full` runs a design notebook's long
sweeps instead of reading their data files.

The guide's notebooks drive the shipping C++ through the C ABI (notebooks/catenae_py.py), and each
asserts the numbers its guide page quotes. A text output is a cell's printed streams and plain
text results, and each figure's digest, which notebooks/figures.py puts in its output's metadata;
images, execution counts and other metadata are not compared. A figure the guide shows is exported
as guide/src/figures/<notebook>/<name>.svg: each run writes them into a scratch directory, which
`execute` moves into place, replacing the notebook's directory whole, and `check` compares, file by
file and byte for byte. The environment is notebooks/requirements.txt's, with the font the figures
are drawn in, Inter (Ubuntu 24.04's fonts-inter), and the shared target the one CATENAE_C_LIBRARY
names, or build/capi's. Without Inter matplotlib draws in another font, whose text's extents move
every figure's layout, so neither command runs.

A design notebook (design/<name>.md, a MyST Markdown notebook, and design/<name>.ipynb, the same
notebook executed) reaches its units through the design bridge (design/catenae_design_py.py). Its
Markdown is the source: what runs is jupytext's reading of it, never the committed notebook's
cells, and `check` fails, before it executes anything,
- when the committed notebook is not the Markdown's reading (jupytext's own comparison, cell by
  cell, of sources, cell kinds and metadata, cell ids aside), or has another count of code cells;
- when a cell carries a tag that would let it fail or not run (`skip-execution`,
  `raises-exception`).
Its outputs are compared as a guide notebook's are, a cell tagged `where-it-sits` too, whose
outputs are the requirements, tests, cards and views it reads from the tree when it runs: a
reference that no longer resolves fails it, and outputs that differ from the committed ones fail
with a message saying to execute the notebook again, so the site never shows a page older than
the tree (a changed title asks for a new execution: the maintainer's choice of 2026-12-10). Its default path, the sweeps
read from design/data/, is timed, and fails above BUDGET seconds. `execute` carries the committed
notebook's cell ids over to the cells in the same places, so that a run changes what changed.
A design notebook exports no figure of the guide's.

With `--full`, a design notebook's sweeps run and write their data files: `execute --full`
writes them into design/data/<notebook>/, and `check --full` into a scratch directory, which it
compares with the committed files, file for file, each by its results (a JSON file records the
host it was written on beside them, which is not compared). The budget does not apply.
"""
from __future__ import annotations

import argparse
import copy
import dataclasses
import difflib
import filecmp
import json
import os
import pathlib
import shutil
import sys
import tempfile
import time

import nbformat
from nbclient import NotebookClient

ROOT = pathlib.Path(__file__).resolve().parents[1]
NOTEBOOKS = ROOT / "notebooks"
DESIGN = ROOT / "design"
DATA = DESIGN / "data"
FIGURES = ROOT / "guide" / "src" / "figures"
TIMEOUT = 600
BUDGET = 180  # seconds: a design notebook's default path, executed (its long sweeps read as data)
REFUSED_TAGS = ("skip-execution", "raises-exception")
WHERE_IT_SITS = "where-it-sits"
MYST = "md:myst"


@dataclasses.dataclass(frozen=True)
class Notebook:
    """A committed notebook, and for a design notebook the Markdown it is the reading of."""

    path: pathlib.Path
    source: pathlib.Path | None = None

    @property
    def name(self) -> str:
        return f"design/{self.path.stem}" if self.source else self.path.stem

    @property
    def directory(self) -> pathlib.Path:
        return self.path.parent


def notebooks(names: list[str]) -> list[Notebook]:
    """The notebooks the names choose: no name is every guide notebook, `design` every design
    notebook, `design/<name>` one of them, and any other name a guide notebook."""
    if not names:
        return [Notebook(p) for p in sorted(NOTEBOOKS.glob("*.ipynb"))]
    chosen, missing = [], []
    for n in names:
        n = n.removesuffix(".ipynb").removesuffix(".md").rstrip("/")
        if n == "design":
            chosen += [Notebook(p.with_suffix(".ipynb"), p) for p in sorted(DESIGN.glob("*.md"))
                       if p.name != "README.md"]
        elif n.startswith("design/"):
            source = DESIGN / (n.removeprefix("design/") + ".md")
            if not source.exists():
                missing.append(str(source.relative_to(ROOT)))
            chosen.append(Notebook(source.with_suffix(".ipynb"), source))
        else:
            path = NOTEBOOKS / (n + ".ipynb")
            if not path.exists():
                missing.append(str(path.relative_to(ROOT)))
            chosen.append(Notebook(path))
    if missing:
        sys.exit(f"no such notebook: {', '.join(missing)}")
    return chosen


def execute(nb, figures: pathlib.Path, directory: pathlib.Path = NOTEBOOKS, env: dict | None = None,
            timing: bool = True):
    """Executes the notebook in `directory`, with its exported figures written under `figures` and
    `env` set for its kernel; `timing` records each cell's times in its metadata, which a design
    notebook does not, so that executing it again changes what changed."""
    added = {"CATENAE_FIGURES": str(figures), **(env or {})}
    saved = {k: os.environ.get(k) for k in added}
    os.environ.update(added)
    try:
        client = NotebookClient(nb, timeout=TIMEOUT, kernel_name="python3", record_timing=timing,
                                resources={"metadata": {"path": str(directory)}})
        client.execute()
    finally:
        for k, v in saved.items():
            if v is None:
                del os.environ[k]
            else:
                os.environ[k] = v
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


def tags_of(cell) -> list[str]:
    return list(cell.get("metadata", {}).get("tags", []))


def compare(committed, fresh, name: str) -> list[str]:
    """Each code cell's text outputs against the committed ones. A cell tagged `where-it-sits`
    reads the tree, so where its outputs differ the tree has moved under the notebook, and the
    message says to execute it again."""
    problems = []
    old_cells = [c for c in committed.cells if c.cell_type == "code"]
    new_cells = [c for c in fresh.cells if c.cell_type == "code"]
    if len(old_cells) != len(new_cells):
        problems.append(f"{name}: {len(new_cells)} code cells ran where the committed notebook has {len(old_cells)}")
    for i, (old, new) in enumerate(zip(old_cells, new_cells)):
        a, b = text_of(old), text_of(new)
        if any(line.startswith("[error]") for line in b):
            problems.append(f"{name}: code cell {i + 1} raised: {[x for x in b if x.startswith('[error]')]}")
        elif a != b:
            diff = "\n".join(difflib.unified_diff(a, b, f"{name} cell {i + 1} (committed)", f"{name} cell {i + 1} (now)",
                                                  lineterm=""))
            if WHERE_IT_SITS in tags_of(new):
                diff = (f"{name}: where-it-sits cell {i + 1} reads the tree differently now: execute it again "
                        f"(python3 scripts/notebooks.py execute {name})\n{diff}")
            problems.append(diff)
    return problems


def read_source(source: pathlib.Path):
    """A design notebook's Markdown, as jupytext reads it."""
    import jupytext

    return jupytext.read(source, fmt=MYST)


def source_problems(nb, name: str) -> list[str]:
    """What is wrong with a design notebook's Markdown before anything runs: a tag that lets a
    cell fail or not run."""
    problems = []
    code = 0
    for cell in nb.cells:
        if cell.cell_type != "code":
            continue
        code += 1
        refused = [t for t in tags_of(cell) if t in REFUSED_TAGS]
        if refused:
            problems.append(f"{name}: code cell {code} is tagged {', '.join(refused)}, which no design notebook may be")
    return problems


def pair_problems(source_nb, committed, name: str) -> list[str]:
    """Whether the committed notebook is the Markdown's reading: jupytext's comparison of sources,
    cell kinds and metadata, cell ids aside, and the same count of code cells."""
    from jupytext.compare import NotebookDifference, compare_notebooks

    problems = []
    a = sum(c.cell_type == "code" for c in source_nb.cells)
    b = sum(c.cell_type == "code" for c in committed.cells)
    if a != b:
        problems.append(f"{name}: the Markdown has {a} code cells and the committed notebook {b}")
    try:
        compare_notebooks(source_nb, committed, fmt=MYST, compare_ids=False)
    except NotebookDifference as e:
        first = str(e).strip().splitlines()[0] if str(e).strip() else "they differ"
        problems.append(f"{name}: the committed notebook is not the Markdown's reading ({first}); "
                        f"execute it again: scripts/notebooks.py execute {name}")
    return problems


def carry_ids(fresh, committed) -> None:
    """Gives each of `fresh`'s cells the id of the committed cell in the same place, where that cell
    is of the same kind, so that executing again changes what changed and not every id."""
    for new, old in zip(fresh.cells, committed.cells if committed else []):
        if new.cell_type == old.cell_type and "id" in old:
            new["id"] = old["id"]


def results_of(path: pathlib.Path):
    """A data file's results: its `results` where it is JSON, which also records the host it was
    written on (`written_with`, numpy's dispatch) and is compared without it, or its bytes."""
    if path.suffix == ".json":
        return json.loads(path.read_text()).get("results")
    return path.read_bytes()


def compare_data(written: pathlib.Path, committed: pathlib.Path, name: str) -> list[str]:
    """A full run's data files against the notebook's committed ones (design/data/<notebook>/),
    file for file and results for results."""
    a = {p.relative_to(committed) for p in committed.rglob("*") if p.is_file()} if committed.is_dir() else set()
    b = {p.relative_to(written) for p in written.rglob("*") if p.is_file()}
    where = committed.relative_to(ROOT)
    problems = [f"{name}: {where}/{f} is committed and written by no sweep" for f in sorted(a - b)]
    problems += [f"{name}: {where}/{f} is written and not committed" for f in sorted(b - a)]
    problems += [f"{name}: {where}/{f} differs from what its sweep writes"
                 for f in sorted(a & b) if results_of(committed / f) != results_of(written / f)]
    return problems


def run_design(nb: Notebook, command: str, full: bool) -> tuple[list[str], str]:
    """Checks or executes a design notebook; its problems, and a word for its line of the report."""
    name = nb.name
    source_nb = read_source(nb.source)
    problems = source_problems(source_nb, name)
    committed = nbformat.read(nb.path, as_version=4) if nb.path.exists() else None
    if command == "check":
        if committed is None:
            return problems + [f"{name}: {nb.path.relative_to(ROOT)} is not committed"], ""
        problems += pair_problems(source_nb, committed, name)
    if problems:
        return problems, ""
    with tempfile.TemporaryDirectory(prefix="catenae_design_") as scratch:
        scratch = pathlib.Path(scratch)
        figures, data = scratch / "figures", scratch / "data"
        figures.mkdir()
        committed_data = DATA / nb.path.stem
        env = {"CATENAE_DESIGN_DATA": str(data if (full and command == "check") else committed_data),
               "CATENAE_DESIGN_FULL": "1" if full else "0"}
        fresh = copy.deepcopy(source_nb)
        carry_ids(fresh, committed)
        start = time.monotonic()
        try:
            execute(fresh, figures, nb.directory, env, timing=False)
        except Exception as e:  # a cell raised: the notebook no longer says what it said
            text = str(e).strip()
            return [f"{name}: {type(e).__name__}: {text.splitlines()[-1] if text else ''}"], ""
        took = time.monotonic() - start
        problems += [f"{name}: exported a figure of the guide's ({d.name}/), which a design notebook does not"
                     for d in figures.iterdir()]
        if not full and took > BUDGET:
            problems.append(f"{name}: its default path took {took:.0f} s, over the budget of {BUDGET} s: "
                            "move its slowest sweep to the data path")
        if command == "check":
            problems += compare(committed, fresh, name)
            if full:
                problems += compare_data(data, committed_data, name)
        elif not problems:
            nbformat.write(fresh, nb.path)
    return problems, f"{took:.0f} s"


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
    parser.add_argument("--full", action="store_true",
                        help="a design notebook's sweeps run and write their data files")
    args = parser.parse_intermixed_args()  # "check --full NAME" as well as "check NAME --full"
    if not has_inter():
        print("the figures are drawn in Inter, which matplotlib does not find: install it "
              "(on Ubuntu, apt-get install fonts-inter)", file=sys.stderr)
        return 1
    chosen = notebooks(args.names)
    if args.full and any(nb.source is None for nb in chosen):
        sys.exit("--full is a design notebook's: name design or design/<name>")
    failed = []
    for nb in chosen:
        path = nb.path
        if nb.source is not None:
            problems, took = run_design(nb, args.command, args.full)
            word = ("executed" if args.command == "execute" else "ok    ") if not problems else "FAILED"
            print(f"{word} {path.relative_to(ROOT)}" + (f" ({took})" if took else ""))
            failed += problems
            continue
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
