# Copyright 2026 Timothy Place
"""Break one contract at a time. Require the named assertion to trip."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parent
cases = [
    ("wire.h", "capacity < bytes", "capacity <= bytes", "frequency.write"),
    ("wire.h", "if (v.p[j])", "if (false)", "!validate({p,28}"),
    ("wire.h", "++count > 32", "++count > 33", "i<32"),
    ("wire.h", "t < w.stack", "t <= w.stack", "i<4"),
    ("delivery.h", " + 0xffffffffULL", "", "convert(100,101"),
    ("delivery.h", "due > g.due", "due >= g.due", "c.route"),
    ("delivery.h", "offset >= frames", "offset > frames", "off=="),
    ("surface.h", "hits == 1", "hits >= 1", "!surface"),
]
with tempfile.TemporaryDirectory() as tmp:
    for name, before, after, expected in cases:
        for header in root.glob("*.h"):
            shutil.copy(header, tmp)
        path = Path(tmp) / name
        text = path.read_text()
        assert text.count(before) == 1
        path.write_text(text.replace(before, after))
        source = "flow.cpp" if name == "surface.h" else "checks.cpp"
        shutil.copy(root / source, tmp)
        subprocess.run([os.getenv("CXX", "g++"), "-std=c++17", source], cwd=tmp, check=True)
        result = subprocess.run(["./a.out"], cwd=tmp, capture_output=True, text=True)
        if not result.returncode or expected not in result.stderr:
            raise RuntimeError((before, result.stderr))
        print(name, before, "detected")
