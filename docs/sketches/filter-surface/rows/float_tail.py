#!/usr/bin/env python3
# Copyright 2026 Timothy Place
#
# float_tail.py TREE OUT: the library's tail search (include/catenae/detail/recursive_tail.h) written again
# with every double a float, into OUT/float_tail.h, in a namespace of its own, floated_tail. It is what a
# float path of biquad's designer would run where the double path runs the search: the same steps, their
# matrices in float, the scale still a logarithm. Nothing of it is the library's.
import re
import sys

tree, out = sys.argv[1], sys.argv[2]
text = open(tree + "/include/catenae/detail/recursive_tail.h").read()
body = text[text.index("namespace detail {") + len("namespace detail {"):text.rindex("} // namespace detail")]
body = re.sub(r"\bdouble\b", "float", body)
body = re.sub(r"(?<![\w.])(\d+\.\d+(?:e[-+]?\d+)?|\d+e[-+]?\d+)(?![\w.])", r"\1f", body)
open(out + "/float_tail.h", "w").write(
    "// Copyright 2026 Timothy Place\n//\n// Written by float_tail.py from the library's recursive_tail.h: not edited.\n"
    "#ifndef SKETCH_FLOAT_TAIL_H\n#define SKETCH_FLOAT_TAIL_H\n\n#include <array>\n#include <cmath>\n#include <cstddef>\n"
    "#include <limits>\n\n#include \"catenae/biquad_design.h\"\n\nnamespace floated_tail {\nusing namespace catenae;\nusing namespace catenae::detail;\n"
    + body + "} // namespace floated_tail\n\n#endif\n")
