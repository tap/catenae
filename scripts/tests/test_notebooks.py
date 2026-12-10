# Copyright 2026 Timothy Place
"""scripts/notebooks.py's design path, against a design notebook written into a temporary tree:
each failure it exists to report is reported, and a notebook that says what it said passes.

    python3 -m unittest scripts.tests.test_notebooks -v      # in notebooks/requirements.txt's environment

It runs a kernel, so it needs jupytext, nbclient and ipykernel, which the scripts' other checks do
not: where they are missing it is skipped, unless CATENAE_NOTEBOOK_TESTS is set, as the design
workflow sets it, and then a missing package is a failure.
"""
import importlib
import json
import os
import pathlib
import sys
import tempfile
import textwrap
import unittest

SCRIPTS = pathlib.Path(__file__).resolve().parent.parent
REQUIRED = bool(os.environ.get("CATENAE_NOTEBOOK_TESTS"))
HAVE = all(importlib.util.find_spec(m) is not None for m in ("jupytext", "nbclient", "ipykernel"))

# A design notebook in MyST Markdown: a where-it-sits cell that reads a file of the tree, an
# assert cell, and a sweep on the data path that the fixture's own helper reads or writes (the
# library's sweep() is design/catenae_design_py.py's, tested on its own below).
SOURCE = """\
<!-- Copyright 2026 Timothy Place -->
# A fixture

```{code-cell} ipython3
:tags: [where-it-sits]
print(open("title.txt").read().strip())
```

The unit.

```{code-cell} ipython3
:tags: [assert]
# @design(CAT-DEMO-U01)
value = 2 + 2
assert value == 4
print("value", value)
```

```{code-cell} ipython3
import json, os, pathlib
data = pathlib.Path(os.environ["CATENAE_DESIGN_DATA"])
if os.environ["CATENAE_DESIGN_FULL"] == "1":
    data.mkdir(parents=True, exist_ok=True)
    (data / "sweep.json").write_text(json.dumps({"results": [1, 2, 3], "written_with": {"host": "here"}}))
print("sweep", json.loads((data / "sweep.json").read_text())["results"])
```
"""


@unittest.skipUnless(HAVE or REQUIRED, "jupytext, nbclient and ipykernel (notebooks/requirements.txt)")
class DesignNotebook(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sys.path.insert(0, str(SCRIPTS))
        cls.nb = importlib.import_module("notebooks")

    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._dir.name)
        self.design = self.root / "design"
        self.design.mkdir()
        (self.design / "demo.md").write_text(SOURCE)
        (self.design / "title.txt").write_text("the first title\n")
        self.data = self.design / "data" / "demo"
        self.data.mkdir(parents=True)
        (self.data / "sweep.json").write_text(json.dumps({"results": [1, 2, 3], "written_with": {"host": "there"}}))
        self.saved = {k: getattr(self.nb, k) for k in ("ROOT", "DESIGN", "DATA", "BUDGET")}
        self.nb.ROOT, self.nb.DESIGN, self.nb.DATA = self.root, self.design, self.design / "data"

    def tearDown(self):
        for k, v in self.saved.items():
            setattr(self.nb, k, v)
        self._dir.cleanup()

    def notebook(self):
        return self.nb.Notebook(self.design / "demo.ipynb", self.design / "demo.md")

    def run_(self, command, full=False):
        problems, _ = self.nb.run_design(self.notebook(), command, full)
        return problems

    def edit(self, old, new):
        path = self.design / "demo.md"
        text = path.read_text()
        self.assertIn(old, text)
        path.write_text(text.replace(old, new))

    def test_executed_notebook_checks_clean(self):
        self.assertEqual(self.run_("execute"), [])
        self.assertTrue((self.design / "demo.ipynb").exists())
        self.assertEqual(self.run_("check"), [])

    def test_uncommitted_notebook_fails(self):
        problems = self.run_("check")
        self.assertTrue(any("is not committed" in p for p in problems), problems)

    def test_markdown_changed_without_executing_fails_before_running(self):
        self.run_("execute")
        self.edit("value = 2 + 2", "value = 3 + 1")
        problems = self.run_("check")
        self.assertTrue(any("not the Markdown's reading" in p for p in problems), problems)

    def test_code_cell_count_differs(self):
        self.run_("execute")
        self.edit("The unit.\n", "The unit.\n\n```{code-cell} ipython3\nprint('more')\n```\n")
        problems = self.run_("check")
        self.assertTrue(any("code cells" in p for p in problems), problems)

    def test_assert_cell_turned_to_markdown_fails(self):
        self.run_("execute")
        self.edit("```{code-cell} ipython3\n:tags: [assert]", "```python\n:tags: [assert]")
        problems = self.run_("check")
        self.assertTrue(problems)

    def test_refused_tags(self):
        for tag in ("skip-execution", "raises-exception"):
            with self.subTest(tag=tag):
                (self.design / "demo.md").write_text(SOURCE.replace(":tags: [assert]", f":tags: [assert, {tag}]"))
                problems = self.run_("execute")
                self.assertTrue(any(tag in p for p in problems), problems)
                self.assertFalse((self.design / "demo.ipynb").exists())

    def test_changed_output_fails(self):
        self.run_("execute")
        path = self.design / "demo.ipynb"
        path.write_text(path.read_text().replace("value 4", "value 5"))
        problems = self.run_("check")
        self.assertTrue(any("cell 2" in p for p in problems), problems)

    def test_where_it_sits_output_is_compared_and_must_run(self):
        self.run_("execute")
        (self.design / "title.txt").write_text("a later title\n")
        problems = self.run_("check")
        self.assertTrue(any("where-it-sits cell 1" in p and "execute it again" in p and "a later title" in p
                            for p in problems), problems)
        self.assertEqual(self.run_("execute"), [])
        self.assertEqual(self.run_("check"), [], "executed again, the notebook reads the tree as it is")
        (self.design / "title.txt").unlink()
        problems = self.run_("check")
        self.assertTrue(any("FileNotFoundError" in p for p in problems), problems)

    def test_raising_cell_fails(self):
        self.edit("assert value == 4", "assert value == 5")
        problems = self.run_("execute")
        self.assertTrue(any("AssertionError" in p for p in problems), problems)
        self.assertFalse((self.design / "demo.ipynb").exists())

    def test_budget(self):
        self.run_("execute")
        self.nb.BUDGET = 0
        problems = self.run_("check")
        self.assertTrue(any("over the budget" in p for p in problems), problems)
        self.assertEqual(self.run_("check", full=True), [], "--full is not held to the budget")

    def test_exported_figure_fails(self):
        self.edit('print("sweep"', '(pathlib.Path(os.environ["CATENAE_FIGURES"]) / "demo").mkdir()\nprint("sweep"')
        problems = self.run_("execute")
        self.assertTrue(any("exported a figure" in p for p in problems), problems)
        self.assertFalse((self.design / "demo.ipynb").exists())

    def test_execute_keeps_cell_ids(self):
        self.run_("execute")
        first = json.loads((self.design / "demo.ipynb").read_text())
        self.edit("print(\"value\", value)", "print(\"the value\", value)")
        self.run_("execute")
        second = json.loads((self.design / "demo.ipynb").read_text())
        self.assertEqual([c["id"] for c in first["cells"]], [c["id"] for c in second["cells"]])

    def test_full_check_compares_data_by_results(self):
        self.run_("execute")
        # The committed file records another host: only the results are compared.
        self.assertEqual(self.run_("check", full=True), [])
        (self.data / "sweep.json").write_text(json.dumps({"results": [1, 2, 4], "written_with": {"host": "here"}}))
        problems = self.run_("check", full=True)
        self.assertTrue(any("differs from what its sweep writes" in p for p in problems), problems)
        (self.data / "sweep.json").unlink()
        (self.data / "stale.json").write_text("{}")
        problems = self.run_("check", full=True)
        self.assertTrue(any("sweep.json is written and not committed" in p for p in problems), problems)
        self.assertTrue(any("stale.json is committed and written by no sweep" in p for p in problems), problems)

    def test_full_execute_writes_the_committed_data(self):
        self.run_("execute", full=True)
        written = json.loads((self.data / "sweep.json").read_text())
        self.assertEqual(written["written_with"], {"host": "here"})


@unittest.skipUnless(HAVE or REQUIRED, "notebooks/requirements.txt's environment")
class Sweep(unittest.TestCase):
    """design/catenae_design_py.py's data path: a full run writes the results with numpy's dispatch,
    and any other run reads them, the same values either way."""

    @classmethod
    def setUpClass(cls):
        sys.path.insert(0, str(SCRIPTS.parent / "design"))
        cls.design = importlib.import_module("catenae_design_py")

    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        self.saved = {k: os.environ.get(k) for k in ("CATENAE_DESIGN_DATA", "CATENAE_DESIGN_FULL")}
        os.environ["CATENAE_DESIGN_DATA"] = self._dir.name

    def tearDown(self):
        for k, v in self.saved.items():
            if v is None:
                os.environ.pop(k, None)
            else:
                os.environ[k] = v
        self._dir.cleanup()

    def test_full_writes_and_default_reads(self):
        os.environ["CATENAE_DESIGN_FULL"] = "1"
        wrote = self.design.sweep("demo", lambda: {"a": [0.1, 1e-300], "b": 3})
        record = json.loads((pathlib.Path(self._dir.name) / "demo.json").read_text())
        self.assertEqual(set(record), {"results", "written_with"})
        self.assertIn("numpy", record["written_with"])
        os.environ["CATENAE_DESIGN_FULL"] = "0"
        self.assertEqual(self.design.sweep("demo", lambda: self.fail("a default run computes nothing")), wrote)

    def test_default_without_the_file_names_the_command(self):
        os.environ["CATENAE_DESIGN_FULL"] = "0"
        with self.assertRaisesRegex(FileNotFoundError, "execute --full"):
            self.design.sweep("absent", lambda: None)

    def test_unset_directory_refuses(self):
        os.environ.pop("CATENAE_DESIGN_DATA")
        with self.assertRaisesRegex(RuntimeError, "CATENAE_DESIGN_DATA"):
            self.design.data_directory()


if __name__ == "__main__":
    unittest.main()
