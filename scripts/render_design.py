#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Renders the committed design notebooks into the site's /design/, without executing them.

    scripts/render_design.py OUT

Run in notebooks/requirements.txt's environment, whose nbconvert it uses. Each design notebook,
design/<name>.ipynb beside its Markdown, becomes OUT/<name>.html through design/site/, JupyterLab's
template with its blocks that load require.js, MathJax and Mermaid from a CDN emptied: the site
serves every script it loads. A cell tagged `remove-input` shows its outputs alone. OUT/index.html
lists the notebooks by their titles. It fails on a warning nbconvert logs or Python raises while
rendering, on a notebook whose Markdown has no committed .ipynb, and on a page that would load a
script or a stylesheet from another host. scripts/build_site.sh runs it, and scripts/check_links.py
then checks every link of the section, a unit's anchor (`<a id="CAT-SVF-U03"></a>`) among them.
"""
import argparse
import html
import logging
import pathlib
import re
import sys
import warnings

ROOT = pathlib.Path(__file__).resolve().parent.parent
DESIGN = ROOT / "design"
TEMPLATE = "site"
EXTERNAL = re.compile(r"<(?:script|link)\b[^>]*\b(?:src|href)\s*=\s*[\"']?(?:https?:)?//", re.I)


class Collect(logging.Handler):
    def __init__(self):
        super().__init__(logging.WARNING)
        self.records: list[str] = []

    def emit(self, record):
        self.records.append(f"{record.name}: {record.getMessage()}")


def title_of(source: pathlib.Path) -> str:
    """A notebook's title: its Markdown's first heading of level one."""
    for line in source.read_text().splitlines():
        if line.startswith("# "):
            return line[2:].strip()
    return source.stem


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("out", type=pathlib.Path)
    ap.add_argument("--root", type=pathlib.Path, default=ROOT)
    args = ap.parse_args()
    design = args.root.resolve() / "design"

    import nbformat
    from nbconvert import HTMLExporter
    from nbconvert.preprocessors import TagRemovePreprocessor

    collected = Collect()
    logging.getLogger().addHandler(collected)
    failures: list[str] = []
    sources = sorted(p for p in design.glob("*.md") if p.name != "README.md")
    args.out.mkdir(parents=True, exist_ok=True)
    rows = []
    for source in sources:
        notebook = source.with_suffix(".ipynb")
        if not notebook.is_file():
            failures.append(f"{notebook.relative_to(args.root.resolve())} is not committed beside its Markdown")
            continue
        exporter = HTMLExporter(template_name=TEMPLATE, extra_template_basedirs=[str(design)])
        remove = TagRemovePreprocessor(remove_input_tags={"remove-input"}, enabled=True)
        exporter.register_preprocessor(remove, enabled=True)
        exporter.log.addHandler(collected)
        with warnings.catch_warnings(record=True) as raised:
            warnings.simplefilter("always")
            body, _ = exporter.from_notebook_node(nbformat.read(notebook, as_version=4),
                                                  resources={"metadata": {"name": title_of(source)}})
        failures += [f"{source.name}: {w.category.__name__}: {w.message}" for w in raised]
        for m in EXTERNAL.finditer(body):
            failures.append(f"{source.name}: its page loads from another host: {m.group(0)}")
        (args.out / f"{source.stem}.html").write_text(body)
        rows.append(f'<li><a href="{source.stem}.html">{html.escape(title_of(source))}</a> '
                    f'(<code>design/{source.name}</code>)</li>')
    failures += [f"nbconvert logged {r}" for r in collected.records]
    (args.out / "index.html").write_text(
        "<!DOCTYPE html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\" />\n"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1.0\">\n"
        "<title>The design notebooks</title>\n</head>\n<body>\n<p><a href=\"../index.html\">catenae</a></p>\n"
        "<h1>The design notebooks</h1>\n<p>Each component that meets the depth rule keeps its detailed design "
        "here: where it sits, its units, the design and why, the code against it, how it behaves in time, "
        "its limits, its constraints and what is open, executed against the shipping C++.</p>\n"
        "<ul>\n" + "\n".join(rows) + "\n</ul>\n</body>\n</html>\n")
    for failure in failures:
        print(f"render_design: {failure}", file=sys.stderr)
    print(f"render_design: {len(rows)} notebook(s) into {args.out}")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
