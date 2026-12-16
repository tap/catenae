#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""One-time tool: carries catenae's dynamics into catedyn's tree, in namespace catedyn.

    port.py CATENAE_ROOT CATEDYN_ROOT NAMES_FILE

NAMES_FILE lists, one a line, `catenae NAME` (a public name of catenae the code uses unqualified,
to be written catenae::NAME) and `catedyn NAME` (a name the moved headers declare, which a test or
an example wrote catenae::NAME). The lists are found by compiling: see carry.sh --discover.
"""
import pathlib
import re
import sys

LIB = ["agc", "agc_design", "compressor", "limiter", "expander", "dynamics_design", "detect"]
MOVED = {f"include/catenae/{n}.h": f"include/catedyn/{n}.h" for n in LIB}
MOVED["include/catenae/detail/dynamics_kernel.h"] = "include/catedyn/detail/dynamics_kernel.h"
MOVED["src/dynamics_design.cpp"] = "src/dynamics_design.cpp"
USERS = {f"examples/{n}": f"examples/{n}" for n in
         ["dynamics.cpp", "dynamics_tables.h", "leveling.cpp", "leveling.h", "leveling_tables.h"]}
USERS.update({f"tests/{n}": f"tests/{n}" for n in
              ["test_agc.cpp", "test_agc_design.cpp", "test_agc_fixed.cpp", "test_detect.cpp", "test_dynamics.cpp",
               "test_dynamics_design.cpp", "test_dynamics_fixed.cpp", "test_keyed_dynamics.cpp", "detect_support.h"]})

TOKEN = re.compile(r'''
    (?P<line_comment>//[^\n]*)
  | (?P<block_comment>/\*.*?\*/)
  | (?P<string>"(?:\\.|[^"\\\n])*")
  | (?P<char>'(?:\\.|[^'\\\n])')
  | (?P<directive>^[ \t]*\#[^\n]*)
  | (?P<ident>[A-Za-z_][A-Za-z_0-9]*)
  | (?P<other>.)
''', re.S | re.M | re.X)

IDENT = re.compile(r"[A-Za-z_][A-Za-z_0-9]*")
NOT_A_TYPE = {"return", "constexpr", "static", "const", "typename", "using", "struct", "class", "public", "private",
              "protected", "else", "case", "template", "inline", "explicit", "friend", "noexcept", "volatile", "new",
              "sizeof", "decltype", "operator", "throw", "goto", "mutable", "virtual", "extern", "do", "CATENAE_ALWAYS_INLINE",
              "CATENAE_NOINLINE", "CATENAE_CONSTINIT"}
ONLY_AS_TEMPLATE = {"made"}
INCLUDE = re.compile(r'"catenae/((?:%s)\.h|detail/dynamics_kernel\.h)"' % "|".join(LIB))
TRAITS = re.compile(r"^struct (is_stage|holds_view|is_chain)<")


def qualify(text: str, names: set[str], prefix: str) -> str:
    """Each identifier of `names` that stands unqualified, written prefix::name."""
    out, last, before = [], "", ""  # last: the code before this token, less spaces; before: the token before
    for m in TOKEN.finditer(text):
        kind, tok = m.lastgroup, m.group()
        # `double ratio`, `float check`: a name after a type is a member or a variable being declared.
        declared = bool(IDENT.fullmatch(before)) and before not in NOT_A_TYPE
        # `made` is the helper only where it takes template arguments; elsewhere it is a local of that name.
        local = tok in ONLY_AS_TEMPLATE and not text[m.end():m.end() + 1] == "<"
        if kind == "ident" and tok in names and not last.endswith(("::", ".", "->")) and not declared and not local:
            out.append(f"{prefix}::{tok}")
        else:
            out.append(tok)
        if kind in ("ident", "other", "string", "char") and not tok.isspace():
            last = (last + tok)[-4:]
            before = tok
    return "".join(out)


def requalify(text: str, names: set[str]) -> str:
    """catenae::NAME, for a NAME that is catedyn's, written catedyn::NAME (comments apart)."""
    if not names:
        return text
    pattern = re.compile(r"\bcatenae::(?:detail::)?(%s)\b" % "|".join(sorted(map(re.escape, names), key=len, reverse=True)))
    # Comments name the stages too (`catenae::compressor`): swapped everywhere.
    return pattern.sub(lambda m: m.group().replace("catenae::", "catedyn::", 1), text)


def library(text: str, catenae_names: set[str], rel: str) -> str:
    text = INCLUDE.sub(lambda m: f'"catedyn/{m.group(1)}"', text)
    text = text.replace("CATENAE_DETAIL_DYNAMICS_KERNEL_H", "CATEDYN_DETAIL_DYNAMICS_KERNEL_H")
    for n in LIB:
        text = text.replace(f"CATENAE_{n.upper()}_H", f"CATEDYN_{n.upper()}_H")
    text = text.replace('"catenae: ', '"catedyn: ')
    # The traits are catenae's: specialised in its namespace, after catedyn's closes.
    lines, body, traits = text.splitlines(keepends=True), [], []
    for line in lines:
        if TRAITS.match(line):
            template = body.pop()
            while body and body[-1].strip() == "":
                body.pop()
            traits.append((template, line))
        else:
            body.append(line)
    text = "".join(body)
    text = qualify(text, catenae_names, "catenae")
    if rel.endswith(".h"):
        text = text.replace("CATENAE_BEGIN_NAMESPACE", "CATEDYN_BEGIN_NAMESPACE")
        end = "CATEDYN_END_NAMESPACE\n"
        if traits:
            own = sorted({n for n in LIB if n in ("agc", "compressor", "limiter", "expander")}, key=len, reverse=True)
            spec = []
            for template, line in traits:
                line = re.sub(r"\b(%s)<" % "|".join(own), r"catedyn::\1<", line)
                line = line.replace("detail::", "catedyn::detail::")
                spec.append(template + line)
            end += "\n\nnamespace catenae {\n\n" + "\n".join(spec) + "\n} // namespace catenae\n"
        text = re.sub(r"\n*CATENAE_END_NAMESPACE\n", "\n\n\n" + end, text)
        # catedyn/namespace.h, where the first catenae include stood.
        if '"catedyn/namespace.h"' not in text:
            text = text.replace("\nCATEDYN_BEGIN_NAMESPACE", '\n#include "catedyn/namespace.h"\n\nCATEDYN_BEGIN_NAMESPACE', 1)
    else:
        text = text.replace("CATENAE_BEGIN_NAMESPACE", "CATEDYN_BEGIN_NAMESPACE")
        text = text.replace("CATENAE_END_NAMESPACE", "CATEDYN_END_NAMESPACE")
        if '"catedyn/namespace.h"' not in text:
            text = text.replace("\nCATEDYN_BEGIN_NAMESPACE", '\n#include "catedyn/namespace.h"\n\nCATEDYN_BEGIN_NAMESPACE', 1)
    return text


def user(text: str, catedyn_names: set[str]) -> str:
    text = INCLUDE.sub(lambda m: f'"catedyn/{m.group(1)}"', text)
    return requalify(text, catedyn_names)


def main() -> int:
    src, dst, names_file = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), pathlib.Path(sys.argv[3])
    names = {"catenae": set(), "catedyn": set()}
    if names_file.exists():
        for line in names_file.read_text().split("\n"):
            if line.strip():
                where, name = line.split()
                names[where].add(name)
    for rel, to in MOVED.items():
        out = dst / to
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(library((src / rel).read_text(), names["catenae"], rel))
    for rel, to in USERS.items():
        out = dst / to
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(user((src / rel).read_text(), names["catedyn"]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
