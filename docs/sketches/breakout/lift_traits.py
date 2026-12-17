# Copyright 2026 Timothy Place
"""Moves each trait specialisation of a lifted file into namespace catenae, and has the file
include the seam (lift.sh)."""
import pathlib
import re
import sys

SHIM = '#include "catedyn/detail/seam.h"\n'
OPEN = "namespace catedyn { namespace detail {} using namespace catenae;"

for p in map(pathlib.Path, sys.argv[1:]):
    out = []
    for line in p.read_text().splitlines(keepends=True):
        if re.match(r"struct (is_stage|holds_view|is_chain)<", line):
            template = out.pop()
            line = line.replace("detail::", "catedyn::detail::")
            out += ["} namespace catenae { using namespace catedyn;\n", template, line,
                    "} namespace catedyn { using namespace catenae;\n"]
        else:
            out.append(line)
    text = "".join(out)
    if "seam.h" not in text:
        text = text.replace(OPEN, SHIM + OPEN, 1)
    p.write_text(text)
