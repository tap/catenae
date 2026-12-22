# Copyright 2026 Timothy Place
"""Execute the code cells without installing a publishing stack."""
import os, pathlib, re
os.chdir(pathlib.Path(__file__).parent)
os.environ.setdefault("MPLBACKEND","Agg")
cells=re.findall(r"```\{code-cell\} python\n(.*?)\n```",pathlib.Path("study.md").read_text(),re.S)
assert len(cells)==4
scope={}
for i,cell in enumerate(cells):
    exec(compile(cell, f"study.md cell {i+1}", "exec"),scope)
    if i<2:
        scope["fig"].canvas.draw()
