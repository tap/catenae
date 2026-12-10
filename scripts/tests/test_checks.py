# Copyright 2026 Timothy Place
"""The check scripts' own battery: each refuses what it exists to refuse, and passes what it
must pass. Every tree is written into a temporary directory, so nothing deliberately wrong
is committed where the real checks, the formatter or clang-tidy would see it.

    python3 -m unittest discover -s scripts/tests -v
"""
import json
import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import textwrap
import unittest

SCRIPTS = pathlib.Path(__file__).resolve().parent.parent
CLANG_QUERY = shutil.which("clang-query-18") or shutil.which("clang-query")
CLANGXX = shutil.which("clang++-18") or shutil.which("clang++")
# On CI a missing tool is a failure, never a skip: a skipped gate is not a passed gate.
HAVE_CLANG = bool(CLANG_QUERY and CLANGXX) or bool(os.environ.get("CI"))


def write(root: pathlib.Path, files: dict[str, str]) -> None:
    for rel, text in files.items():
        path = root / rel
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(textwrap.dedent(text).lstrip("\n"))


def run(script: str, *args: str) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, str(SCRIPTS / script), *args], capture_output=True, text=True)


class Tree(unittest.TestCase):
    def setUp(self):
        self._dir = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self._dir.name)

    def tearDown(self):
        self._dir.cleanup()

    def compile_db(self, *sources: str) -> None:
        entries = [{"directory": str(self.root), "file": str(self.root / s),
                    "command": f"{CLANGXX} -std=c++17 -I{self.root / 'include'} -c {self.root / s}"} for s in sources]
        (self.root / "compile_commands.json").write_text(json.dumps(entries))

    def assertRefuses(self, proc, *needles):
        self.assertEqual(proc.returncode, 1, proc.stdout + proc.stderr)
        for needle in needles:
            self.assertIn(needle, proc.stdout)

    def assertPasses(self, proc):
        self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)


class Guards(Tree):
    GOOD = """
        /// @file good.h
        // Copyright 2026 Timothy Place
        #ifndef CATENAE_DETAIL_GOOD_H
        #define CATENAE_DETAIL_GOOD_H
        int f();
        #endif // CATENAE_DETAIL_GOOD_H
        """

    def test_a_guard_spelled_from_the_path_passes(self):
        write(self.root, {"include/catenae/detail/good.h": self.GOOD,
                          "tools/probe/meter.h": "#ifndef CATENAE_TOOLS_PROBE_METER_H\n#define CATENAE_TOOLS_PROBE_METER_H\n#endif // CATENAE_TOOLS_PROBE_METER_H\n"})
        self.assertPasses(run("check_guards.py", "--root", str(self.root)))

    def test_pragma_once_a_misspelt_guard_and_a_bare_endif_are_refused(self):
        write(self.root, {
            "include/catenae/once.h": "#pragma once\nint f();\n",
            "include/catenae/wrong.h": "#ifndef CATENAE_RIGHT_H\n#define CATENAE_RIGHT_H\n#endif // CATENAE_RIGHT_H\n",
            "include/catenae/bare.h": "#ifndef CATENAE_BARE_H\n#define CATENAE_BARE_H\n#endif\n",
            "include/catenae/late.h": "#include <x>\n#ifndef CATENAE_LATE_H\n#define CATENAE_LATE_H\n#endif // CATENAE_LATE_H\n",
        })
        self.assertRefuses(run("check_guards.py", "--root", str(self.root)),
                           "once.h: uses #pragma once", "wrong.h: does not open with #ifndef CATENAE_WRONG_H",
                           "bare.h: does not close with #endif // CATENAE_BARE_H", "late.h: does not open")


@unittest.skipUnless(HAVE_CLANG, "needs clang-query and clang++")
class Naming(Tree):
    def test_d30_prefixes_follow_access(self):
        write(self.root, {"include/catenae/n.h": """
            #ifndef CATENAE_N_H
            #define CATENAE_N_H
            namespace catenae {
                inline constexpr int k_public_bad = 1;
                inline constexpr int public_ok = 2;
                namespace detail {
                    inline constexpr int unprefixed_bad = 3;
                    inline constexpr int k_detail_ok = 4;
                }
                struct s {
                    static constexpr int rate_ok = 1;
                    static constexpr int k_member_bad = 2;
                  private:
                    static constexpr int k_private_ok = 3;
                    static constexpr int private_bad = 4;
                };
                inline int f() { static constexpr int k_local_ok = 5; constexpr int local_ok = 6; return k_local_ok + local_ok; }
            }
            #endif // CATENAE_N_H
            """, "src/n.cpp": '#include "catenae/n.h"\nint g() { return catenae::f(); }\n'})
        self.compile_db("src/n.cpp")
        proc = run("check_naming.py", "-p", str(self.root), "--root", str(self.root))
        self.assertRefuses(proc, "k_public_bad", "unprefixed_bad", "k_member_bad", "private_bad")
        for fine in ("public_ok", "k_detail_ok", "rate_ok", "k_private_ok", "k_local_ok", "local_ok = 6"):
            self.assertNotIn(fine, proc.stdout)
        self.assertIn("4 finding(s)", proc.stdout)


@unittest.skipUnless(HAVE_CLANG, "needs clang-query and clang++")
class Shifts(Tree):
    def test_signed_shifts_are_refused_after_promotion_and_instantiation(self):
        write(self.root, {"include/catenae/s.h": """
            #ifndef CATENAE_S_H
            #define CATENAE_S_H
            #include <cstdint>
            namespace catenae {
                inline int a(std::int16_t x) { return x << 2; }
                inline std::uint32_t b(std::uint32_t x) { return x >> 3; }
                inline int c(std::uint16_t x) { return x << 1; }
                template <typename T> T d(T x) { return x >> 1; }
                inline void e(int& x) { x <<= 1; }
            }
            #endif // CATENAE_S_H
            """, "src/s.cpp": '#include "catenae/s.h"\nunsigned f() { return catenae::d(4u) + catenae::b(8u); }\n'
                              'int g() { return catenae::d(4); }\n'})
        self.compile_db("src/s.cpp")
        proc = run("check_shifts.py", "-p", str(self.root), "--root", str(self.root))
        self.assertRefuses(proc, "s.h:5:", "s.h:7:", "s.h:8:", "s.h:9:", "4 finding(s)")
        self.assertNotIn("s.h:6:", proc.stdout)


class Suppressions(Tree):
    def test_an_uncited_pragma_nolint_and_flag_are_refused(self):
        write(self.root, {
            "src/a.cpp": '#pragma GCC diagnostic ignored "-Wconversion"\nint x; // NOLINT\n',
            "tests/b.cpp": "// NOLINTNEXTLINE(readability-identifier-naming)\nint Y;\n// NOLINTEND\n",
            "cmake/t.cmake": 'set(CMAKE_CXX_FLAGS_INIT "-Wno-psabi")\n',
            "tools/warnings/gcc.txt": "-Wno-padded\n",
        })
        proc = run("check_suppressions.py", "--root", str(self.root))
        self.assertRefuses(proc, "src/a.cpp:1:", "src/a.cpp:2:", "tests/b.cpp:1:", "cmake/t.cmake:1:", "4 finding(s)")
        self.assertNotIn("gcc.txt", proc.stdout)

    def test_citations_are_counted_against_the_log(self):
        write(self.root, {
            "src/a.cpp": "// DEV-001: the reason is in the log\n#pragma clang diagnostic ignored \"-Wpadded\"\n"
                         "int x; // NOLINT(readability-x) DEV-001\n",
            "docs/deviations.md": "| Entry | What | Uses |\n|---|---|---|\n| DEV-001 | padding | 2 |\n| DEV-002 | spare | 0 |\n",
        })
        self.assertPasses(run("check_suppressions.py", "--root", str(self.root)))
        (self.root / "docs/deviations.md").write_text("| Entry | What | Uses |\n|---|---|---|\n| DEV-001 | padding | 3 |\n")
        self.assertRefuses(run("check_suppressions.py", "--root", str(self.root)), "DEV-001: cited 2 time(s), and the deviation log says 3")
        (self.root / "docs/deviations.md").write_text(
            "| Entry | What | Uses |\n|---|---|---|\n| DEV-001 | padding | \u2014 |\n| DEV-002 | a construct | \u2014 |\n")
        self.assertRefuses(run("check_suppressions.py", "--root", str(self.root)),
                           "DEV-001: cited by 2 suppression(s), and the deviation log says it is not one", "1 finding(s)")
        (self.root / "docs/deviations.md").unlink()
        self.assertRefuses(run("check_suppressions.py", "--root", str(self.root)), "has no such entry")


class Requirements(Tree):
    SDOC = """
        [DOCUMENT]
        TITLE: area

        [TEXT]
        STATEMENT: >>>
        [REQUIREMENT] in a text block is not a requirement.
        <<<

        [REQUIREMENT]
        UID: CAT-DOC-001
        TITLE: One
        KIND: Promise
        WHEN: Always.
        THEN: >>>
        It holds.
        <<<

        [REQUIREMENT]
        UID: CAT-DOC-002
        TITLE: Two
        KIND: Limit
        WHEN: Sometimes.
        THEN: It does not.
        """

    def test_a_complete_trace_passes(self):
        write(self.root, {"requirements/area.sdoc": self.SDOC,
                          "include/catenae/r.h": "/// Its requirements, @reqref{CAT-DOC-001} and @reqref{CAT-DOC-002}.\n"
                                                 "int f();\n",
                          "docs/contracts/area.md": "# Area\n\nOne holds (@reqref{CAT-DOC-001}).\n",
                          "tests/t.cpp": "// Two lines of prose, which name CAT-DOC-001.\n"
                                         "// @relation(CAT-DOC-001, CAT-DOC-002, scope=function)\n"
                                         "TYPED_TEST(r, Both) {}\n",
                          "tests/compile_fail/two.cpp": "// A case.\n// @relation(CAT-DOC-002, scope=line)\n"
                                                        "// Expect: no\n#include \"x.h\"\n",
                          "tests/compile_fail/cf.h": "// A template, not a case.\n",
                          "tests/link/probe.cpp": "// A probe.\n// @relation(CAT-DOC-002, scope=line)\nint main() {}\n"})
        self.assertPasses(run("check_requirements.py", "--root", str(self.root)))
        proc = run("check_requirements.py", "--root", str(self.root), "--gtest-filter")
        self.assertPasses(proc)
        self.assertEqual(proc.stdout.strip(), "r/*.Both")

    def test_every_break_in_the_trace_is_refused(self):
        write(self.root, {"requirements/area.sdoc": self.SDOC.replace("        THEN: It does not.\n", "")
                          + "\n        [REQUIREMENT]\n        UID: CAT-DOC-001\n        WHEN: x.\n        THEN: y.\n"
                          + "\n        [REQUIREMENT]\n        UID: CAT-DOC-003\n        WHEN: x.\n        THEN: y.\n",
                          "include/catenae/r.h": "/// @reqref{CAT-DOC-009}\n///\n/// @req{CAT-AREA-001} one.\nint f();\n",
                          "docs/contracts/area.md": "# Area\n\n@req{CAT-AREA-002} two.\n",
                          "tests/t.cpp": "// Verifies CAT-DOC-001.\nTEST(r, Prose) {}\n"
                                         "// @relation(CAT-DOC-007, scope=line)\nTEST(r, Unknown) {}\n"
                                         "TEST(r, None) {}\n"
                                         "// Verifies CAT-AREA-009.\nTYPED_TEST(r, Dangling) {}\n"
                                         "void g() {\n    // @relation(CAT-DOC-001, scope=function)\n    h();\n}\n",
                          "tests/link/probe.cpp": "// A probe.\nint main() {}\n// @relation(CAT-DOC-001, scope=line)\n",
                          "tests/compile_fail/old.cpp": "// A case.\n// @relation(CAT-DOC-001, scope=file)\n"})
        self.assertRefuses(run("check_requirements.py", "--root", str(self.root)),
                           "CAT-DOC-002 has no THEN", "CAT-DOC-001 is declared again",
                           "r.Prose names CAT-DOC-001 in its comment but not by a marker",
                           "r.Unknown has a marker of scope 'line', where its scope is 'function'",
                           "r.Unknown has a marker for CAT-DOC-007, which no requirements/*.sdoc declares",
                           "r.None cites no requirement",
                           "r.Dangling names CAT-AREA-009, which no requirements/*.sdoc declares",
                           "link.probe cites no requirement",
                           "compile_fail.old has a marker of scope 'file', where its scope is 'line'",
                           "tests/t.cpp:9: an @relation or @design marker that stands above no test",
                           "tests/link/probe.cpp:3: an @relation or @design marker that stands above no test",
                           "@reqref{CAT-DOC-009} links to no requirement of requirements/*.sdoc",
                           "include/catenae/r.h:3: @req{CAT-AREA-001} is retired",
                           "docs/contracts/area.md:3: @req{CAT-AREA-002} is retired",
                           "CAT-DOC-003 is cited by no test")

    LIBRARY = """
        [DOCUMENT]
        TITLE: library

        [REQUIREMENT]
        UID: CAT-LIB-001
        TITLE: By test
        KIND: Promise
        WHEN: Always.
        THEN: It holds.
        VERIFIED_BY: test

        [REQUIREMENT]
        UID: CAT-LIB-002
        TITLE: By children and a job
        KIND: Promise
        WHEN: Always.
        THEN: It holds.
        VERIFIED_BY: >>>
        children
        job ci.yml/hosted
        <<<

        [REQUIREMENT]
        UID: CAT-LIB-003
        TITLE: By inspection
        KIND: Constraint
        WHEN: It is built.
        THEN: It is so.
        VERIFIED_BY: inspection docs/inspections/build.md
        """
    COMPONENT = """
        [DOCUMENT]
        TITLE: area

        [REQUIREMENT]
        UID: CAT-DOC-001
        TITLE: One
        KIND: Promise
        WHEN: Always.
        THEN: It holds.
        RELATIONS:
        - TYPE: Parent
          VALUE: CAT-LIB-002
        """
    WORKFLOW = """
        name: CI
        on:
          pull_request:
          push:
            branches: [main]
        jobs:
          hosted:
            runs-on: ubuntu-24.04
          gate:
            runs-on: ubuntu-24.04
        """

    def test_each_way_a_library_requirement_is_verified_resolves(self):
        write(self.root, {"requirements/library.sdoc": self.LIBRARY, "requirements/area.sdoc": self.COMPONENT,
                          ".github/workflows/ci.yml": self.WORKFLOW,
                          "docs/inspections/build.md": "# Inspected\n\nCAT-LIB-003 holds.\n",
                          "tests/t.cpp": "// @relation(CAT-DOC-001, scope=function)\nTEST(r, One) {}\n",
                          "tests/link/probe.cpp": "// A probe.\n// @relation(CAT-LIB-001, scope=line)\nint main() {}\n"})
        proc = run("check_requirements.py", "--root", str(self.root))
        self.assertPasses(proc)
        self.assertIn("CAT-LIB-002: verified by its children, 1 until the Parents arrive", proc.stdout)
        self.assertIn("3 of the library's", proc.stdout)

    def test_every_unresolved_verification_is_refused(self):
        library = (self.LIBRARY.replace("VERIFIED_BY: test\n", "")
                   .replace("job ci.yml/hosted", "job ci.yml/hosted\n        job ci.yml/absent\n"
                            "        job bench.yml/ratchet\n        job docs.yml/build\n        by eye")
                   + "\n        [REQUIREMENT]\n        UID: CAT-LIB-004\n        TITLE: Untested\n        KIND: Promise\n"
                   + "        WHEN: x.\n        THEN: y.\n        VERIFIED_BY: test\n"
                   + "\n        [REQUIREMENT]\n        UID: CAT-LIB-005\n        TITLE: Unrecorded\n        KIND: Constraint\n"
                   + "        WHEN: x.\n        THEN: y.\n        VERIFIED_BY: inspection docs/inspections/none.md\n")
        component = (self.COMPONENT.replace("CAT-LIB-002", "CAT-LIB-009")
                     + "\n        [REQUIREMENT]\n        UID: CAT-DOC-002\n        TITLE: Two\n        KIND: Promise\n"
                     + "        WHEN: x.\n        THEN: y.\n        VERIFIED_BY: test\n"
                     + "        RELATIONS:\n        - TYPE: Parent\n          VALUE: CAT-DOC-001\n")
        write(self.root, {"requirements/library.sdoc": library, "requirements/area.sdoc": component,
                          ".github/workflows/ci.yml": self.WORKFLOW,
                          ".github/workflows/docs.yml": "name: Docs\non:\n  push:\n    branches: [main]\njobs:\n  build:\n"
                                                        "    runs-on: ubuntu-24.04\n",
                          "docs/inspections/build.md": "# Inspected\n\nNothing named.\n",
                          "tests/t.cpp": "// @relation(CAT-DOC-001, CAT-DOC-002, CAT-LIB-001, scope=function)\n"
                                         "TEST(r, One) {}\n"})
        self.assertRefuses(run("check_requirements.py", "--root", str(self.root)),
                           "CAT-LIB-001 is a library requirement and says by what it is verified",
                           "CAT-LIB-002 has a VERIFIED_BY line 'by eye', which is none of test, children",
                           "CAT-LIB-002 is verified by job ci.yml/absent, and ci.yml defines no job absent",
                           "CAT-LIB-002 is verified by job bench.yml/ratchet, and .github/workflows/bench.yml "
                           "does not exist",
                           "CAT-LIB-002 is verified by job docs.yml/build, and docs.yml does not run on a pull request",
                           "CAT-LIB-003 is verified by inspection docs/inspections/build.md, which does not name it",
                           "CAT-LIB-004 is verified by test, and no test cites it",
                           "CAT-LIB-005 is verified by inspection docs/inspections/none.md, which does not exist",
                           "CAT-DOC-001 has a Parent CAT-LIB-009, which is no library requirement",
                           "CAT-DOC-002 has a Parent CAT-DOC-001, which is no library requirement",
                           "CAT-DOC-002 has a VERIFIED_BY, which only a library requirement")

    NOTEBOOK = """\
        <!-- Copyright 2026 Timothy Place -->
        # A component

        ## Its units

        <a id="CAT-DOC-U01"></a>
        ### The kernel

        Where: `include/catenae/detail/k.h`, `kernel_step`, `kernel_state`; `src/k.cpp`, `designer::make`

        #### A detail of the kernel, still its section

        <a id="CAT-DOC-U02"></a>
        ### The table

        Where: `include/catenae/detail/k.h`, `table`

        ```{code-cell} ipython3
        :tags: [assert]
        # @design(CAT-DOC-U01, CAT-DOC-U02)
        assert True
        ```

        ```{code-cell} ipython3
        ---
        tags: [where-it-sits, assert]
        ---
        # @design(CAT-DOC-U02)
        ```

        ## What is open
        """
    UNIT_SOURCES = {"include/catenae/detail/k.h": "template <typename S>\nvoid kernel_step(S& s);\n"
                                                  "struct kernel_state {};\ninline constexpr int table[] = {1};\n",
                    "src/k.cpp": "struct designer {\n    static int make();\n};\n"}

    def test_units_cited_by_tests_pass_and_reach_the_filter(self):
        write(self.root, {"requirements/area.sdoc": self.SDOC, "design/k.md": self.NOTEBOOK,
                          "design/README.md": "# Design\n\n<a id=\"CAT-DOC-U01\"></a>\nNot a notebook.\n",
                          **self.UNIT_SOURCES,
                          "tests/t.cpp": "// @design(CAT-DOC-U01)\n// @relation(CAT-DOC-001, CAT-DOC-002, scope=function)\n"
                                         "TEST(r, Both) {}\n"
                                         "// @design(CAT-DOC-U01, CAT-DOC-U02)\nTEST(r, UnitsOnly) {}\n"})
        proc = run("check_requirements.py", "--root", str(self.root))
        self.assertPasses(proc)
        self.assertIn("2 unit(s) in design/", proc.stdout)
        proc = run("check_requirements.py", "--root", str(self.root), "--gtest-filter")
        self.assertEqual(proc.stdout.strip(), "r.Both:r.UnitsOnly")
        trace = self.root / "trace.md"
        self.assertPasses(run("check_requirements.py", "--root", str(self.root), "--trace", str(trace)))
        self.assertIn("| CAT-DOC-U02 | `design/k.md:13` | unit | `r.UnitsOnly` |", trace.read_text())

    def test_every_break_in_a_unit_s_trace_is_refused(self):
        notebook = (textwrap.dedent(self.NOTEBOOK)
                    .replace("`kernel_state`", "`kernel_gone`")
                    .replace("Where: `include/catenae/detail/k.h`, `table`", "Where: `table`")
                    .replace("## What is open", "<a id=\"CAT-DOC-U01\"></a>\n### Again\n\nWhere: `src/k.cpp`\n\n"
                             "<a id=\"CAT-DOC-U03\"></a>\nNo heading.\n\nWhere: `src/gone.cpp`, `f`\n\n"
                             "<a id=\"CAT-DOC-U04\"></a>\n## Nowhere\n\n"
                             "```{code-cell} ipython3\nprint(1)  # @design(CAT-DOC-U04)\n```\n\n"
                             "```{code-cell} ipython3\n:tags: [assert]\n# @design(CAT-DOC-U09)\n```\n\n"
                             "Prose that cites @design(CAT-DOC-U04).\n"))
        write(self.root, {"requirements/area.sdoc": self.SDOC, "design/k.md": notebook, **self.UNIT_SOURCES,
                          "include/catenae/detail/x.h": "// @design(CAT-DOC-U01)\nint x();\n",
                          "tests/t.cpp": "// @relation(CAT-DOC-001, CAT-DOC-002, scope=function)\n"
                                         "// @design(CAT-DOC-U01, CAT-DOC-U08)\nTEST(r, One) {}\n"
                                         "// Checks CAT-DOC-U03 by eye.\n// @design(CAT-DOC-U04)\nTEST(r, Prose) {}\n"
                                         "TEST(r, None) {}\n"
                                         "void g() {\n    // @design(CAT-DOC-U01)\n    h();\n}\n"})
        self.assertRefuses(run("check_requirements.py", "--root", str(self.root)),
                           "CAT-DOC-U01 is kernel_gone in include/catenae/detail/k.h, which declares no kernel_gone",
                           "a Where line that names `table` before any file",
                           "CAT-DOC-U02 does not say where it is",
                           "CAT-DOC-U01 is declared again (first at design/k.md:6)",
                           "the anchor of CAT-DOC-U03 is not on the line before a heading",
                           "CAT-DOC-U03 is in src/gone.cpp, which does not exist",
                           "cites CAT-DOC-U04 outside an assert cell",
                           "cites CAT-DOC-U09, which no design notebook (design/*.md) declares",
                           "an @design marker outside a code cell",
                           "r.One has an @design marker for CAT-DOC-U08, which no design notebook",
                           "r.Prose names CAT-DOC-U03 in its comment but not by a marker: // @design(CAT-DOC-U03)",
                           "r.None cites no requirement or unit",
                           "tests/t.cpp:9: an @relation or @design marker that stands above no test",
                           "include/catenae/detail/x.h:1: an @design marker outside the battery",
                           "tests/t.cpp:1: an @relation marker that is not the line directly above its test",
                           "CAT-DOC-U02 is cited by no test of the battery",
                           "CAT-DOC-U03 is cited by no test of the battery")


class Allocators(Tree):
    """link_gate.py --allocators, its reader stood in for by a script that prints what each
    "object" (a text file here) lists, as nm -u or MSVC's link /dump /symbols prints it."""
    REFUSED = ["malloc", "_malloc", "calloc", "realloc", "free", "aligned_alloc", "_Znwm", "_Znam", "_ZdlPv",
               "_ZdlPvm", "_ZdaPv", "_ZnwmSt11align_val_t", "__Znwm", "??2@YAPEAX_K@Z", "??3@YAXPEAX@Z",
               "??_U@YAPEAX_K@Z", "??_V@YAXPEAX@Z"]
    PASSED = ["_ZnwmPv", "_ZnamPv", "_ZdlPvS_", "_ZdaPvS_", "??2@YAPEAX_KPEAX@Z", "??3@YAXPEAX0@Z", "freeze",
              "memcpy", "mallocx", "_ZN7catenae3newE", "__cxa_guard_acquire"]

    def reader(self, name: str, text: str) -> str:
        path = self.root / name
        path.write_text(f"#!{sys.executable}\nimport sys\nprint(open(sys.argv[-1]).read(), end='')\n")
        path.chmod(0o755)
        return str(path)

    @unittest.skipIf(os.name == "nt", "the stand-in reader is a script with a #! line")
    def test_each_allocator_is_refused_and_placement_new_is_not(self):
        nm = self.reader("nm", "")
        write(self.root, {"refused.o": "".join(f"                 U {s}\n" for s in self.REFUSED),
                          "passed.a": "member.o:\n" + "".join(f"                 U {s}\n" for s in self.PASSED)})
        refused, passed = str(self.root / "refused.o"), str(self.root / "passed.a")
        proc = run("link_gate.py", "--allocators", "--nm", nm, refused, passed)
        self.assertRefuses(proc, f"{refused}: REFUSED, {len(self.REFUSED)} allocator(s) referenced",
                           f"{passed}: passes, no allocator referenced")
        self.assertPasses(run("link_gate.py", "--allocators", "--nm", nm, passed))
        self.assertPasses(run("link_gate.py", "--allocators", "--expect-refusal", "--nm", nm, refused))
        self.assertRefuses(run("link_gate.py", "--allocators", "--expect-refusal", "--nm", nm, refused, passed))

    @unittest.skipIf(os.name == "nt", "the stand-in reader is a script with a #! line")
    def test_msvc_symbols_are_read_from_its_undefined_externals(self):
        linker = self.reader("link", "")
        write(self.root, {"x.obj": "008 00000000 UNDEF  notype ()    External     | ??2@YAPEAX_K@Z (void * __cdecl "
                                   "operator new(unsigned __int64))\n"
                                   "009 00000000 SECT3  notype ()    External     | ?f@@YAPEAHXZ (int * __cdecl f(void))\n"
                                   "00A 00000000 UNDEF  notype       Static       | malloc\n",
                          "y.obj": "00B 00000000 SECT3  notype ()    External     | ??2@YAPEAX_K@Z (void * __cdecl "
                                   "operator new(unsigned __int64))\n"
                                   "00C 00000000 UNDEF  notype ()    External     | ??2@YAPEAX_KPEAX@Z (placement)\n"})
        x, y = str(self.root / "x.obj"), str(self.root / "y.obj")
        self.assertRefuses(run("link_gate.py", "--allocators", "--dumpbin", linker, x, y),
                           f"{x}: REFUSED, 1 allocator(s) referenced: ??2@YAPEAX_K@Z", f"{y}: passes")


class Links(Tree):
    def test_strictdoc_line_ranges_are_checked_by_their_reqid(self):
        write(self.root, {"site/src.html": '<div id="top" data-reqid="suite.Test"></div>\n',
                          "site/index.html": '<a href="src.html#top">a</a> <a href="src.html#suite.Test#3#9">b</a> '
                                             '<a href="src.html##3#9">c</a>\n'})
        self.assertPasses(run("check_links.py", str(self.root / "site")))
        write(self.root, {"site/index.html": '<a href="src.html#suite.Other#3#9">a</a> <a href="src.html#suite.Test">b</a>\n'})
        self.assertRefuses(run("check_links.py", str(self.root / "site")),
                           "src.html#suite.Other#3#9 (no anchor #suite.Other#3#9)",
                           "src.html#suite.Test (no anchor #suite.Test)", "2 broken")

    def test_a_drawing_s_links_are_checked(self):
        svg = ('<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink">'
               '<a xlink:href="../req/a.html#CAT-A-001"><text>a</text></a></svg>\n')
        write(self.root, {"site/arch/view.svg": svg, "site/arch/index.html": '<img src="view.svg">\n',
                          "site/req/a.html": '<p id="CAT-A-001">a</p>\n'})
        self.assertPasses(run("check_links.py", str(self.root / "site")))
        write(self.root, {"site/arch/view.svg": svg.replace("CAT-A-001", "CAT-A-002"),
                          "site/arch/index.html": '<img src="other.svg">\n'})
        self.assertRefuses(run("check_links.py", str(self.root / "site")),
                           "arch/view.svg: ../req/a.html#CAT-A-002 (no anchor #CAT-A-002)",
                           "arch/index.html: other.svg (no such file in the site)", "2 broken")


class Budgets(Tree):
    def test_each_budget_is_enforced(self):
        write(self.root, {"README.md": "word " * 1000,
                          "guide/src/SUMMARY.md": "word " * 5000,
                          "guide/src/page.md": "word " * 1700 + "\n{{#include ../../examples/x.cpp}}\n```cpp\n" + "code " * 900 + "\n```\n",
                          "include/catenae/h.h": "/// line\n" * 30 + "///\n" * 5 + "/// line\n" * 30})
        self.assertPasses(run("check_budgets.py", "--root", str(self.root)))
        write(self.root, {"README.md": "word " * 1001, "guide/src/page.md": "word " * 1701,
                          "include/catenae/h.h": "/// line\n" * 61})
        self.assertRefuses(run("check_budgets.py", "--root", str(self.root)),
                           "README.md: 1001 words", "guide/src/page.md: 1701 words", "include/catenae/h.h:1: a header comment of 61 lines")


class Layout(Tree):
    GOOD = """
        /// @file good.h
        /// @brief A header as STYLE.md section 2 lays it out.
        ///
        /// A paragraph of words.
        ///
        /// Its requirements, @reqref{CAT-GOOD-001} and @reqref{CAT-GOOD-002}, are in a document.
        //
        // Copyright 2026 Timothy Place

        #ifndef CATENAE_GOOD_H
        #define CATENAE_GOOD_H

        #include "catenae/namespace.h"

        CATENAE_BEGIN_NAMESPACE


        namespace detail {

            /// One.
            inline constexpr int k_one = 1;

            /// Two.
            inline constexpr int k_two = 2;

        } // namespace detail


        /// A thing. It holds a number.
        struct thing {
            int number; ///< the number

            /// The number.
            constexpr int get() const noexcept {
                return number;
            }
        };


        template <typename T>
        struct is_thing : std::false_type {};

        template <>
        struct is_thing<thing> : std::true_type {};


        CATENAE_END_NAMESPACE

        #endif // CATENAE_GOOD_H
        """
    BAD = """
        /// @file bad.h
        /// @brief Every rule broken once.
        /// A paragraph that needs no bare line above it.
        // Copyright 2026 Timothy Place and others
        #ifndef CATENAE_BAD_H
        #define CATENAE_BAD_H

        CATENAE_BEGIN_NAMESPACE

        namespace detail {
            /// One.
            inline constexpr int k_one = 1;
            /// Two.
            inline constexpr int k_two = 2;
        } // namespace detail

        /// @brief A thing.
        struct thing {
            int number;
        };
        template <typename T>
        struct is_thing : std::false_type {};


        template <>
        struct is_thing<thing> : std::true_type {};

        CATENAE_END_NAMESPACE

        #endif // CATENAE_BAD_H
        """
    GENERATOR = """
        /// @file generator.cpp
        /// @brief What a generator writes is its own text.
        //
        // Copyright 2026 Timothy Place

        const char* const k_head = R"(/// @file made.h
        /// @brief A header.
        /// As the generator writes it.
        // Copyright 2026 Timothy Place
        namespace detail {
        /// @brief A constant.
        }
        )";
        """

    def test_a_file_laid_out_passes_and_a_raw_string_is_not_read(self):
        write(self.root, {"include/catenae/good.h": self.GOOD, "tools/tablegen/generator.cpp": self.GENERATOR,
                          "tests/compile_fail/case.cpp": "// Copyright 2026 Timothy Place\n//\n// A case.\n// Expect: x\n\nint x;\n"})
        self.assertPasses(run("check_layout.py", "--root", str(self.root)))

    def test_each_rule_is_refused_and_fix_makes_the_layout(self):
        write(self.root, {"include/catenae/bad.h": self.BAD})
        self.assertRefuses(run("check_layout.py", "--root", str(self.root)),
                           "bad.h:4: the banner",
                           "bad.h:17: @brief is written under @file only",
                           "bad.h:13: a blank line stands above a `///` comment",
                           "bad.h:11: a blank line follows a namespace's opening brace",
                           "bad.h:10: two blank lines around a definition", "bad.h:24: two blank lines around")
        self.assertPasses(run("check_layout.py", "--root", str(self.root), "--fix"))
        self.assertPasses(run("check_layout.py", "--root", str(self.root)))
        fixed = (self.root / "include/catenae/bad.h").read_text()
        self.assertIn("//\n// Copyright 2026 Timothy Place\n\n#ifndef", fixed)
        self.assertIn("CATENAE_BEGIN_NAMESPACE\n\n\nnamespace detail {\n\n", fixed)
        self.assertIn("};\n\n\ntemplate <typename T>\nstruct is_thing : std::false_type {};\n\ntemplate <>", fixed)
        self.assertIn("/// A thing.\nstruct thing {", fixed)


class Slots(Tree):
    def test_an_assignment_into_a_slot_is_refused(self):
        write(self.root, {"include/catenae/box.h":
                          "::new (static_cast<void*>(m_slots[m_poster].bytes)) T(value);\n"
                          "apply(*std::launder(static_cast<const T*>(static_cast<const void*>(m_slots[i].bytes))));\n"
                          "// m_slots[0] = v;  a comment is not code\n"
                          "if (m_slots[0].bytes[0] == 1) {}\n"})
        self.assertPasses(run("check_slots.py", "--root", str(self.root)))
        write(self.root, {"include/catenae/box.h": "m_slots[m_poster] = value;\n"
                                                   "std::memcpy(m_slots[1].bytes, &value, sizeof value);\n"})
        self.assertRefuses(run("check_slots.py", "--root", str(self.root)),
                           "box.h:1: an assignment into a mailbox slot", "box.h:2: a copy into a mailbox slot")


class Umbrella(Tree):
    def test_an_umbrella_of_every_public_header_passes(self):
        write(self.root, {"include/catenae/a.h": "int a();\n", "include/catenae/b.h": "int b();\n",
                          "include/catenae/detail/c.h": "int c();\n",
                          "include/catenae/catenae.h": '#include "catenae/a.h"\n#include "catenae/b.h"\n'})
        self.assertPasses(run("check_umbrella.py", "--root", str(self.root)))

    def test_a_header_left_out_one_that_is_not_there_and_one_named_twice_are_refused(self):
        write(self.root, {"include/catenae/a.h": "int a();\n", "include/catenae/b.h": "int b();\n",
                          "include/catenae/catenae.h": '#include "catenae/a.h"\n#include "catenae/a.h"\n'
                                                       '#include "catenae/gone.h"\n#include <vector>\n'})
        self.assertRefuses(run("check_umbrella.py", "--root", str(self.root)),
                           "does not include catenae/b.h", "includes catenae/gone.h, which is not in",
                           "includes catenae/a.h 2 times", "not a public header: #include <vector>")


class Detail(Tree):
    def test_public_headers_and_names_pass_and_a_comment_may_name_a_detail_header(self):
        write(self.root, {"examples/mine.h": '#include "catenae/stage.h"\n'
                                             "// measures the search of catenae/detail/tail.h\n"
                                             "namespace catenae {\n"
                                             "    template <> struct is_stage<mine> : std::true_type {};\n"
                                             "} // namespace catenae\n"
                                             "auto x = mine_detail::step(); // catenae::detail::narrow would not do\n",
                          "guide/src/page.md": "The level is in `include/catenae/namespace.h`, behind CATENAE_BEGIN_NAMESPACE.\n"
                                               "```cpp\n#include \"catenae/gain.h\"\n```\n",
                          "tests/test_x.cpp": '#include "catenae/detail/shift.h"\n'
                                              "auto y = catenae::detail::narrow<int>(1L);\n"})
        self.assertPasses(run("check_detail.py", "--root", str(self.root)))

    def test_a_detail_include_a_detail_name_and_the_inline_namespace_are_refused(self):
        write(self.root, {"bench/icount/a_main.cpp": '#include "catenae/detail/shift.h"\n'
                                                     "auto v = catenae::detail::narrow<short>(1);\n",
                          "trial/kernel.h": "#include \"catenae/stage.h\"\nCATENAE_BEGIN_NAMESPACE\nCATENAE_END_NAMESPACE\n",
                          "guide/src/page.md": "Prose.\n```cpp\nusing namespace catenae::detail;\n```\n"})
        self.assertRefuses(run("check_detail.py", "--root", str(self.root)),
                           "bench/icount/a_main.cpp:1: includes a header under catenae/detail/",
                           "bench/icount/a_main.cpp:2: names catenae::detail",
                           "trial/kernel.h:2: opens catenae's namespace with the library's macros",
                           "trial/kernel.h:3: opens catenae's namespace with the library's macros",
                           "guide/src/page.md:3: names catenae::detail", "5 finding(s).")


class FftNamespace(Tree):
    FFT = '#include "catenae/namespace.h"\nCATENAE_BEGIN_NAMESPACE\nCATENAE_BEGIN_FFT_NAMESPACE\nclass fft_plan;\n' \
          "CATENAE_END_FFT_NAMESPACE\nCATENAE_END_NAMESPACE\n"

    def test_a_header_that_holds_a_transform_in_the_fft_namespace_passes(self):
        write(self.root, {"include/catenae/fft.h": self.FFT,
                          "include/catenae/stft.h": '#include "catenae/fft.h"\n' + self.FFT,
                          "include/catenae/gain.h": "CATENAE_BEGIN_NAMESPACE\nclass gain;\nCATENAE_END_NAMESPACE\n",
                          "include/catenae/catenae.h": '#include "catenae/fft.h"\n#include "catenae/stft.h"\n',
                          "src/fft.cpp": '#include "fft_plan.h"\n' + self.FFT, "src/fft_plan.h": self.FFT})
        self.assertPasses(run("check_fft_namespace.py", "--root", str(self.root)))

    def test_one_that_holds_a_transform_outside_it_is_refused_and_so_is_what_includes_it(self):
        outside = "CATENAE_BEGIN_NAMESPACE\nclass denoise;\nCATENAE_END_NAMESPACE\n"
        write(self.root, {"include/catenae/fft.h": self.FFT,
                          "include/catenae/stft.h": '#include "catenae/fft.h"\n' + outside,
                          "src/denoise.cpp": '#include "catenae/stft.h"\n' + outside})
        self.assertRefuses(run("check_fft_namespace.py", "--root", str(self.root)),
                           "include/catenae/stft.h: holds a transform", "src/denoise.cpp: holds a transform",
                           "2 finding(s).")


class SteadyFigure(unittest.TestCase):
    TRACE = ("call,frames_in,bare_out,fifo_held,steady_out\n"
             "1,64,0,63,64\n2,64,128,127,64\n"
             "CATENAE_EXAMPLE_DONE ok=1\n")

    def test_draws_a_lane_a_column_and_a_bar_a_call(self):
        with tempfile.TemporaryDirectory() as tmp:
            trace = pathlib.Path(tmp) / "trace.txt"
            trace.write_text(self.TRACE)
            done = run("figure_steady.py", str(trace))
            self.assertEqual(done.returncode, 0, done.stderr)
            svg = done.stdout
            self.assertEqual(svg.count('class="title"'), 4)
            self.assertEqual(svg.count("call 1:"), 4)  # one bar, or a mark for none, in each lane
            self.assertEqual(svg.count('class="axis"'), 2)
            self.assertIn("holds 63 or 127 frames", svg)
            self.assertIn("@media (prefers-color-scheme: dark)", svg)

    def test_is_the_same_drawing_every_time(self):
        with tempfile.TemporaryDirectory() as tmp:
            trace = pathlib.Path(tmp) / "trace.txt"
            trace.write_text(self.TRACE)
            self.assertEqual(run("figure_steady.py", str(trace)).stdout, run("figure_steady.py", str(trace)).stdout)


class PretendArgs(unittest.TestCase):
    """GCC's static frame on Arm leaves out the area a prologue reserves before its register
    save; the stack bound adds it back from the disassembly."""
    DISASSEMBLY = textwrap.dedent("""
        10000000 <split_span>:
        10000000:	sub	sp, #8
        10000002:	stmdb	sp!, {r4, r5, r6, lr}
        10000006:	sub	sp, #20
        10000100 <variadic>:
        10000100:	push	{r1, r2, r3}
        10000102:	push	{r4, lr}
        10000200 <plain>:
        10000200:	push	{r4, lr}
        10000202:	sub	sp, #16
        10000300 <leaf>:
        10000300:	sub	sp, #8
        10000302:	add	sp, #8
        10000304:	bx	lr
    """)

    def test_the_area_before_the_save_is_counted_and_nothing_else(self):
        sys.path.insert(0, str(SCRIPTS))
        import ceilings
        from unittest import mock
        done = subprocess.CompletedProcess([], 0, stdout=self.DISASSEMBLY, stderr="")
        with mock.patch.object(ceilings.subprocess, "run", return_value=done):
            area = ceilings.pretend_args("image")
        self.assertEqual(area, {"split_span": 8, "variadic": 12})



class Repository(Tree):
    """A tree that is a git repository, for the scripts that list a change with git."""

    def git(self, *args: str) -> str:
        done = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=self.root,
                              capture_output=True, text=True, check=True)
        return done.stdout.strip()

    def commit(self, files: dict[str, str]) -> str:
        write(self.root, files)
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "x")
        return self.git("rev-parse", "HEAD")


class ProseOnly(Repository):
    """ci.yml's first job: a change to prose alone is skipped, anything else runs, and a change
    git cannot list runs."""

    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(SCRIPTS))
        import prose_only
        self.prose = prose_only

    def decide(self, *args: str) -> str:
        done = subprocess.run([sys.executable, str(SCRIPTS / "prose_only.py"), *args], cwd=self.root,
                              capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.strip()

    def test_the_list_matches_as_github_s_filters_do(self):
        prose = ["PLAN.md", "CLAUDE.md", "NOTICE.md", "STYLE.md", "docs/plan.md", "docs/a/b/c.svg",
                 "guide/src/chain.md", "guide/src/a/b.md", "models/catenae.sysml", "models/tests/1_a.sysml",
                 "design/svf.md", "design/svf.ipynb", "design/data/svf/tails.json", "design/bridge/svf.cpp"]
        code = ["README.md", "guide/src/figures/steady.svg", "guide/book.toml", "src/wire.cpp",
                "docs", "include/catenae/PLAN.md", "bench/README.md", "PLAN.md.orig", "scripts/check_model.py",
                "design", "scripts/design_scope.py", "notebooks/requirements.txt"]
        for f in prose:
            self.assertTrue(self.prose.is_prose([f]), f)
        for f in code:
            self.assertFalse(self.prose.is_prose([f]), f)
        self.assertFalse(self.prose.is_prose([]))
        self.assertFalse(self.prose.is_prose(["PLAN.md", "src/wire.cpp"]))

    def test_a_pull_request_is_its_merge_commit_against_the_first_parent(self):
        self.git("init", "-q", "-b", "main")
        self.commit({"src/a.cpp": "int a;\n", "PLAN.md": "plan\n"})
        self.commit({"PLAN.md": "plan, revised\n", "docs/x.md": "x\n"})
        self.assertEqual(self.decide("--event", "pull_request"), "code=false")
        self.commit({"PLAN.md": "plan, again\n", "src/a.cpp": "int b;\n"})
        self.assertEqual(self.decide("--event", "pull_request"), "code=true")

    def test_a_push_is_against_the_commit_it_follows(self):
        self.git("init", "-q", "-b", "main")
        first = self.commit({"src/a.cpp": "int a;\n"})
        self.commit({"src/a.cpp": "int b;\n"})
        self.commit({"guide/src/chain.md": "chain\n"})
        self.git("remote", "add", "origin", self.root.as_uri())
        self.assertEqual(self.decide("--event", "push", "--before", first), "code=true")
        self.assertEqual(self.decide("--event", "push", "--before", self.git("rev-parse", "HEAD^")),
                         "code=false")

    def test_what_git_cannot_list_is_code(self):
        self.git("init", "-q", "-b", "main")
        self.commit({"PLAN.md": "plan\n"})
        self.commit({"PLAN.md": "plan, revised\n"})
        self.assertEqual(self.decide("--event", "workflow_dispatch"), "code=true")
        self.assertEqual(self.decide("--event", "push", "--before", "0" * 40), "code=true")
        self.assertEqual(self.decide("--event", "push", "--before", ""), "code=true")
        self.assertEqual(self.decide("--event", "push", "--before", "1" * 40), "code=true")
        self.assertEqual(self.decide("--event", "pull_request"), "code=false")


class DesignScope(Repository):
    """design.yml's first job: every design notebook runs its default path, and its sweeps too
    when the change touches a file its components own, its Markdown, its data or the bridge."""
    DETAILED = {"design/svf.md": ["include/catenae/svf.h", "src/svf_design.cpp"],
                "design/threads.md": ["include/catenae/handoff.h"]}

    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(SCRIPTS))
        import design_scope
        self.scope = design_scope
        write(self.root, {"design/README.md": "verdicts\n", "design/svf.md": "svf\n", "design/threads.md": "threads\n"})

    def full(self, event: str, files: list[str] | None, full: bool = False) -> list[str]:
        rows = self.scope.scope(self.root, self.DETAILED, event, files, full)
        self.assertEqual([r["notebook"] for r in rows], ["svf", "threads"])
        return [r["notebook"] for r in rows if r["full"]]

    def test_a_notebook_runs_its_sweeps_when_the_change_touches_what_they_compute_from(self):
        for files, expected in ((["include/catenae/svf.h"], ["svf"]),
                                (["src/svf_design.cpp", "PLAN.md"], ["svf"]),
                                (["include/catenae/handoff.h"], ["threads"]),
                                (["design/svf.md"], ["svf"]),
                                (["design/svf.ipynb"], []),
                                (["design/data/svf/tails.json"], ["svf"]),
                                (["design/data/svf_old/tails.json"], []),
                                (["design/bridge/svf.cpp"], ["svf", "threads"]),
                                (["design/catenae_design_py.py"], ["svf", "threads"]),
                                (["include/catenae/gain.h", "src/wire.cpp"], []),
                                ([], [])):
            with self.subTest(files=files):
                self.assertEqual(self.full("pull_request", files), expected)

    def test_what_git_cannot_list_runs_every_sweep_and_a_run_on_demand_runs_them_when_asked(self):
        self.assertEqual(self.full("push", None), ["svf", "threads"])
        self.assertEqual(self.full("workflow_dispatch", None), [])
        self.assertEqual(self.full("workflow_dispatch", None, full=True), ["svf", "threads"])
        self.assertEqual(self.full("pull_request", ["src/wire.cpp"], full=True), ["svf", "threads"])

    def test_the_script_lists_the_change_with_git_and_prints_the_matrix(self):
        self.git("init", "-q", "-b", "main")
        self.commit({"include/catenae/svf.h": "a\n"})
        self.commit({"include/catenae/svf.h": "b\n"})
        detailed = self.root / "detailed.json"
        detailed.write_text(json.dumps(self.DETAILED))
        done = subprocess.run([sys.executable, str(SCRIPTS / "design_scope.py"), "--event", "pull_request",
                               "--detailed-by", str(detailed), "--root", str(self.root)], cwd=self.root,
                              capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        self.assertEqual(done.stdout, 'matrix=[{"notebook":"svf","full":true},{"notebook":"threads","full":false}]\n')
        self.assertIn("design/svf.md: its sweeps too", done.stderr)


class Workflows(unittest.TestCase):
    """The gates `main` requires: each needs every other job of its workflow, ci.yml skips by its
    first job and not by a path filter, and bench.yml's filter is prose_only.py's list."""
    WORKFLOWS = SCRIPTS.parent / ".github" / "workflows"

    def jobs(self, name: str) -> dict[str, str]:
        """Each job's text, by its key, from a workflow's `jobs:` block."""
        text = (self.WORKFLOWS / name).read_text()
        body = text[text.index("\njobs:\n"):]
        keys = list(re.finditer(r"^  ([A-Za-z0-9_-]+):\n", body, re.M))
        return {m.group(1): body[m.end():(keys[i + 1].start() if i + 1 < len(keys) else len(body))]
                for i, m in enumerate(keys)}

    def needs(self, job: str) -> list[str]:
        m = re.search(r"^    needs: (\[[^\]]*\]|\S+)", job, re.M)
        if not m:
            return []
        return [n.strip() for n in m.group(1).strip("[]").split(",")]

    def test_each_gate_needs_every_other_job_and_always_runs(self):
        for name, title in (("ci.yml", "CI gate"), ("style.yml", "Style gate"), ("docs.yml", "Docs gate"),
                            ("design.yml", "Design gate")):
            with self.subTest(workflow=name):
                jobs = self.jobs(name)
                self.assertIn("gate", jobs)
                gate = jobs.pop("gate")
                self.assertIn(f"    name: {title}\n", gate)
                self.assertIn("    if: always()\n", gate)
                self.assertEqual(sorted(self.needs(gate)), sorted(jobs))

    def test_ci_skips_by_its_first_job_and_never_by_a_path_filter(self):
        text = (self.WORKFLOWS / "ci.yml").read_text()
        self.assertNotIn("paths-ignore", text)
        self.assertNotIn("paths:", text)
        jobs = self.jobs("ci.yml")
        changes = jobs.pop("changes")
        self.assertIn("scripts/prose_only.py", changes)
        self.assertIn("scripts/ci_scope.py", changes)
        jobs.pop("gate")
        for key, job in jobs.items():
            with self.subTest(job=key):
                self.assertEqual(self.needs(job), ["changes"])
                which = "hosted" if key == "hosted" else "legs"
                self.assertIn(f"    if: needs.changes.outputs.{which} == 'true'\n", job)
        self.assertIn("include: ${{ fromJSON(needs.changes.outputs.matrix) }}", jobs["hosted"])

    def test_bench_filters_by_the_same_list(self):
        sys.path.insert(0, str(SCRIPTS))
        import prose_only
        text = (SCRIPTS.parent / ".github" / "workflows" / "bench.yml").read_text()
        on = text[text.index("\non:\n"):text.index("\npermissions:")]
        blocks = re.findall(r"^    paths-ignore:\n((?:      - .*\n)+)", on, re.M)
        self.assertEqual(len(blocks), 2)  # the push's and the pull request's
        for block in blocks:
            self.assertEqual(tuple(re.findall(r"^      - (.*)$", block, re.M)), prose_only.PROSE)

    def test_design_runs_on_what_ci_and_bench_leave_to_it(self):
        sys.path.insert(0, str(SCRIPTS))
        import prose_only
        text = (self.WORKFLOWS / "design.yml").read_text()
        on = text[text.index("\non:\n"):text.index("\npermissions:")]
        blocks = re.findall(r"^    paths:\n((?:      - .*\n)+)", on, re.M)
        self.assertEqual(len(blocks), 2)  # the push's and the pull request's
        self.assertEqual(blocks[0], blocks[1])
        paths = re.findall(r"^      - (.*)$", blocks[0], re.M)
        for skipped in ("design/**", "models/**"):
            self.assertIn(skipped, prose_only.PROSE)
            self.assertIn(skipped, paths)
        self.assertIn(".github/workflows/design.yml", paths)


class Model(Tree):
    """check_model.py: what it reads from the tree without a tool, and, with OpenSysML, that the
    model as committed passes and each seeded defect fails its check."""

    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(SCRIPTS))
        import check_model
        self.cm = check_model

    def test_the_requirements_file_is_written_from_the_library_document(self):
        write(self.root, {"requirements/library.sdoc": """
            [DOCUMENT]
            TITLE: library

            [REQUIREMENT]
            UID: CAT-LIB-001
            TITLE: Frame for frame
            STATEMENT: x

            [REQUIREMENT]
            UID: CAT-LIB-002
            TITLE: A stage's own time
            STATEMENT: y
            """})
        text = self.cm.requirements_sysml(self.root)
        self.assertIn("    requirement <'CAT-LIB-001'> 'Frame for frame';\n", text)
        self.assertIn("    requirement <'CAT-LIB-002'> 'A stage\\'s own time';\n", text)
        self.assertTrue(text.startswith("// Copyright 2026 Timothy Place\n"))

    def test_a_cycle_of_specializations_is_found_and_a_chain_is_not(self):
        cycles = self.cm.specialization_cycles([("P::Stage", "P::Svf"), ("P::Svf", "P::Stage"), ("P::Biquad", "P::Stage")])
        self.assertEqual(len(cycles), 1)
        self.assertEqual(set(cycles[0]), {"P::Stage", "P::Svf"})
        self.assertEqual(self.cm.specialization_cycles([("A", "B"), ("B", "C"), ("A", "C")]), [])

    def test_the_build_s_options_are_read_from_its_three_definitions(self):
        builds = self.cm.build_choices(SCRIPTS.parent)
        self.assertEqual(builds["cmake"]["CATENAE_FFT_F32"], ["own", "cmsis", "vdsp", "none"])
        self.assertEqual(builds["cmake"]["CATENAE_CHECKS"], ["boundary", "audit"])
        self.assertEqual(builds["waf"]["--fft-q15"], ["own", "cmsis", "none"])
        self.assertEqual(sorted(builds["waf"]["--std"]), ["17", "20", "23"])
        self.assertEqual(builds["amalgamate"]["--fft-f64"], ["own", "vdsp", "none"])
        self.assertNotIn("--std", builds["amalgamate"])

    def test_a_card_s_limits_row_is_read(self):
        write(self.root, {"a.h": "//\n// Copyright\n\n/// Words.\n///\n/// | Promise | x |\n/// | Limits | `N` at most 8 |\n"
                                 "int f();\n/// | Limits | not the card |\n",
                          "b.h": "/// | Promise | x |\nint g();\n"})
        self.assertEqual(self.cm.card_limits(self.root / "a.h"), "`N` at most 8")
        self.assertIsNone(self.cm.card_limits(self.root / "b.h"))

    def test_an_include_resolves_as_the_build_resolves_it(self):
        write(self.root, {"include/catenae/a.h": "x", "include/catenae/b.h": "x", "src/catenae/a.h": "x",
                          "examples/strip.h": "x", "tools/config/config.h.in": "x",
                          "src/catenae/user.cpp": '#include "a.h"\n#include "catenae/b.h"\n#include "catenae/config.h"\n',
                          "capi/strip.cpp": '#include "strip.h"\n#include "nowhere.h"\n'})
        # The including file's directory before include/, and the generated header as its source.
        self.assertEqual(self.cm.includes(self.root, "src/catenae/user.cpp"),
                         (["src/catenae/a.h", "include/catenae/b.h", "tools/config/config.h.in"], []))
        # capi/'s targets search examples/ too; a name that resolves to no file is given back.
        self.assertEqual(self.cm.includes(self.root, "capi/strip.cpp"), (["examples/strip.h"], ["nowhere.h"]))

    def test_the_reader_walks_the_export_s_own_packages(self):
        def membership(i, child):
            return {"@id": i, "@type": "OwningMembership", "ownedRelatedElement": [{"@id": child}]}
        elements = [
            {"@id": "n1", "@type": "Namespace", "owningRelationship": None, "ownedRelationship": [{"@id": "m1"}]},
            membership("m1", "p1"),
            {"@id": "p1", "@type": "Package", "declaredName": "Quoted Name", "owningRelationship": {"@id": "m1"},
             "ownedRelationship": [{"@id": "m2"}]},
            membership("m2", "d1"),
            {"@id": "d1", "@type": "PartDefinition", "declaredName": "Part", "owningRelationship": {"@id": "m2"}},
            {"@id": "n2", "@type": "Namespace", "owningRelationship": None},
        ]
        model = self.cm.Model(elements)
        self.assertEqual(model.packages, ["Quoted Name"])
        self.assertEqual((len(model.files), model.empty_files), (2, 1))
        self.assertEqual(model.q("d1"), "Quoted Name::Part")

    def test_an_export_that_holds_no_model_fails_check_1(self):
        write(self.root, {"models/a.sysml": "package A {}\n", "models/b.sysml": "package B {}\n"})
        stand_in = self.root / "sysml"
        cases = {
            "[]": "check 1: opensysml: opensysml's export holds no element",
            "{}": "check 1: opensysml: opensysml's export is not a list of elements (it is a dict)",
            json.dumps([{"@id": "n1", "@type": "Namespace", "owningRelationship": None},
                        {"@id": "n2", "@type": "Namespace", "owningRelationship": None}]):
                "check 1: opensysml: its export holds 2 files' namespaces, 2 of them with no package, for 2 model files",
        }
        for export, needle in cases.items():
            with self.subTest(export=export[:20]):
                # A validator that reports nothing and exports what the case gives.
                stand_in.write_text("#!" + sys.executable + "\nimport sys\nargs = sys.argv[1:]\n"
                                    "if '-convert' in args:\n"
                                    f"    open(args[args.index('-o') + 1], 'w').write({export!r})\n"
                                    "else:\n    print('{\"diagnostics\": []}')\n")
                stand_in.chmod(0o755)
                r = run("check_model.py", "--root", str(self.root), "--opensysml", str(stand_in))
                self.assertRefuses(r, needle)
                self.assertIn("no export; 0 reported, 1 failures", r.stdout)


OPENSYSML = os.environ.get("CATENAE_OPENSYSML")
PLANTUML = os.environ.get("CATENAE_PLANTUML")


@unittest.skipUnless(OPENSYSML or os.environ.get("CI"), "OpenSysML and PlantUML (scripts/fetch_sysml_tools.sh)")
class ModelWithOpenSysML(Tree):
    """The model as committed passes; each check fails on its seeded defect. The tree is the real
    one, linked, but for models/, which is copied and then broken."""

    def setUp(self):
        super().setUp()
        self.assertTrue(OPENSYSML, "CATENAE_OPENSYSML names no binary")
        for entry in SCRIPTS.parent.iterdir():
            if entry.name not in ("models", ".git", "build", "build-docs"):
                (self.root / entry.name).symlink_to(entry)
        shutil.copytree(SCRIPTS.parent / "models", self.root / "models")

    def check(self, *extra: str) -> subprocess.CompletedProcess:
        return subprocess.run([sys.executable, str(SCRIPTS / "check_model.py"), "--root", str(self.root),
                               "--opensysml", OPENSYSML, *extra], capture_output=True, text=True)

    def edit(self, rel: str, old: str, new: str) -> None:
        path = self.root / rel
        text = path.read_text()
        self.assertIn(old, text, rel)
        path.write_text(text.replace(old, new, 1))

    def test_the_model_as_committed_passes(self):
        self.assertPasses(self.check())

    def test_the_reader_holds_what_the_text_does_not_say(self):
        # A package indented, and a usage's name that another family also has: both read as meant.
        self.edit("models/threads.sysml", "\npackage CatenaeThreads {", "\n    package CatenaeThreads {")
        path = self.root / "models/families/recursive_filters.sysml"
        path.write_text(path.read_text().replace("biquadKernel", "chain"))
        r = self.check()
        self.assertPasses(r)
        self.assertIn("7 transitions, 4 messages, 7 variation points; 267 reported, 0 failures", r.stdout)

    def test_a_part_s_notebook_is_checked_and_its_files_written(self):
        rf = "models/families/recursive_filters.sysml"
        (self.root / "design").unlink()
        shutil.copytree(SCRIPTS.parent / "design", self.root / "design", ignore=shutil.ignore_patterns("data"))
        (self.root / "design/filters.md").write_text("# A notebook\n")
        (self.root / "design/orphan.md").write_text("# Another\n")
        for document in ("biquad_kernel", "iir_fixed"):
            self.edit(rf, f'@Specified {{ documents = "requirements/{document}.sdoc"; }}',
                      f'@Specified {{ documents = "requirements/{document}.sdoc"; }}\n'
                      '        @Detailed { notebook = "design/filters.md"; }')
        self.edit(rf, '@Specified { documents = "requirements/biquad.sdoc"; }',
                  '@Specified { documents = "requirements/biquad.sdoc"; }\n        @Detailed { notebook = "design/gone.md"; }')
        out = self.root / "detailed.json"
        r = self.check("--detailed-by", str(out))
        self.assertRefuses(r, "Biquad's detailed design is design/gone.md, which is no design notebook of the tree",
                           "FAIL check 2: design/orphan.md is the detailed design of no part", "2 failures")
        self.assertEqual(json.loads(out.read_text()), {
            "design/filters.md": ["include/catenae/detail/biquad_kernel.h", "include/catenae/detail/iir_fixed.h"],
            "design/gone.md": ["include/catenae/biquad.h"],
            "design/svf.md": ["include/catenae/detail/svf_kernel.h", "include/catenae/svf.h",
                              "include/catenae/svf_design.h", "src/svf_design.cpp"],
            "design/threads.md": ["include/catenae/fed_by.h", "include/catenae/feeding.h", "include/catenae/handoff.h",
                                  "include/catenae/mailbox.h"]})

    def test_the_views_are_drawn_by_plantuml_alone(self):
        self.assertTrue(PLANTUML, "CATENAE_PLANTUML names no jar")
        views = self.root / "views"
        # No graphviz: each view is laid out by the jar's own engine.
        r = subprocess.run([sys.executable, str(SCRIPTS / "check_model.py"), "--root", str(self.root),
                            "--opensysml", OPENSYSML, "--plantuml", PLANTUML, "--views", str(views)],
                           capture_output=True, text=True, env={**os.environ, "GRAPHVIZ_DOT": "/nonexistent"})
        self.assertPasses(r)
        for key in ("families", "contracts", "lifecycles", "threads", "variants"):
            self.assertIn("!pragma layout smetana", (views / f"{key}.puml").read_text(), key)
            self.assertIn("<svg", (views / f"{key}.svg").read_text(), key)
            self.assertIn(f'href="{key}.svg"', (views / "index.html").read_text())
        threads = (views / "threads.svg").read_text()
        self.assertIn("../requirements/requirements/handoff.sdoc.html#CAT-HANDOFF-005", threads)
        self.assertIn("producer : Thread", threads)
        self.assertIn("../requirements/requirements/biquad.sdoc.html", (views / "families.svg").read_text())
        # A machine that specializes another is drawn whole, after the one it specializes.
        lifecycles = (views / "lifecycles.puml").read_text()
        chain = lifecycles.index('state "CatenaeLifecycle::ChainLifecycle :> StageLifecycle"')
        self.assertLess(lifecycles.index('state "CatenaeLifecycle::StageLifecycle"'), chain)
        self.assertIn("[*] --> CatenaeLifecycle_ChainLifecycle_notReset", lifecycles[chain:])
        self.assertIn("CatenaeLifecycle_ChainLifecycle_flushing --> CatenaeLifecycle_ChainLifecycle_ready : "
                      "accept Process", lifecycles[chain:])

    def test_each_check_fails_on_its_defect(self):
        rf = "models/families/recursive_filters.sysml"
        self.edit(rf, '@Owns { paths = "include/catenae/biquad.h"; }',
                  '@Owns { paths = ("include/catenae/biquad.h", "include/catenae/nothing.h", "include/catenae/svf.h"); }')
        self.edit(rf, "dependency from RecursiveFilters to Contracts;", "")
        self.edit(rf, '@Specified { documents = "requirements/biquad.sdoc"; }',
                  '@Specified { documents = ("requirements/biquad.sdoc", "requirements/nothing.sdoc"); }')
        self.edit(rf, '@Public { header = "include/catenae/biquad.h"; }',
                  '@Public { header = "include/catenae/fir.h"; }')
        self.edit("models/families/threads_and_clocks.sysml", "satisfy 'CAT-LIB-023' by handoff;",
                  "satisfy 'CAT-LIB-023' by handoff;\n        satisfy requirement extra by handoff;")
        self.edit("models/catenae.sysml", "        own;\n        vdsp;\n        none;\n", "        own;\n        none;\n")
        self.edit("models/lifecycle.sysml", 'member = "flush";', 'member = "dispose";')
        self.edit("models/threads.sysml", '"CAT-HANDOFF-005", "CAT-HANDOFF-016"', '"CAT-HANDOFF-005", "CAT-HANDOFF-999"')
        self.edit("models/requirements.sysml", "'Frame for frame'", "'Frame by frame'")
        self.edit("models/catenae.sysml", "        part threadsAndClocks : ThreadsAndClocks::ThreadsAndClocksFamily;\n", "")
        wscript = (self.root / "wscript").read_text()
        (self.root / "wscript").unlink()
        (self.root / "wscript").write_text(wscript.replace(
            '    group.add_option("--std"',
            '    group.add_option("--extra", action="store", default="a", choices=["a", "b"], help="x")\n'
            '    group.add_option("--std"', 1))
        self.assertRefuses(
            self.check(),
            "check 2: models/families/threads_and_clocks.sysml:16: ThreadsAndClocks::Handoff owns files and is not "
            "reached from Catenae::Library",
            "check 2: models/families/threads_and_clocks.sysml:49: ThreadsAndClocks::FedBy owns files and is not "
            "reached from Catenae::Library",
            "check 2: include/catenae/svf.h is owned by RecursiveFilters::Biquad, RecursiveFilters::Svf",
            "RecursiveFilters::Biquad owns include/catenae/nothing.h, which does not exist",
            "check 3: include/catenae/biquad.h (RecursiveFilters::Biquad) includes include/catenae/stage.h "
            "(Contracts::StageHeader), but RecursiveFilters declares no dependency on Contracts",
            "check 4: models/families/recursive_filters.sysml:22: RecursiveFilters::Biquad names requirements/nothing.sdoc",
            "check 4: a satisfy in ThreadsAndClocks::ThreadsAndClocksFamily declares a requirement instead of naming one",
            "check 4: models/requirements.sysml is not its generator's output",
            "check 5: models/catenae.sysml:49: Catenae::FftF64 is ['own', 'none'], cmake's CATENAE_FFT_F64 is",
            "check 5: waf's --extra is no variation point of the model",
            "check 6: models/families/recursive_filters.sysml:22: RecursiveFilters::Biquad is public by "
            "include/catenae/fir.h, which it does not own",
            "check 6: models/families/recursive_filters.sysml:22: RecursiveFilters::Biquad owns include/catenae/biquad.h, "
            "a public header, and is not public by it",
            "check 9: models/lifecycle.sysml:65: CatenaeLifecycle::Flush's member function dispose is not in include/catenae/chain.h",
            "check 9: models/threads.sysml:42: message CatenaeThreads::HandoffThreads::push names CAT-HANDOFF-999, "
            "which no document declares")


class CiScope(unittest.TestCase):
    """What a run of ci.yml builds: a pull request's legs at C++17 with the audit level and waf on
    a few, a push to main's at C++17 with everything, the nightly's hosted legs at C++20 and 23,
    and a run on demand the kind it names."""

    def setUp(self):
        sys.path.insert(0, str(SCRIPTS))
        import ci_scope
        self.scope = ci_scope

    def run_(self, event: str, like: str = "", code: bool = True, age: float = 3600.0) -> dict:
        out = self.scope.scope(event, like, code, 1_000_000.0 - age, 1_000_000.0)
        return dict(out, matrix=json.loads(out["matrix"]))

    def legs(self, out: dict) -> list[tuple[str, str, bool, bool]]:
        return [(leg["compiler"], leg["std"], leg["audit"], leg["waf"]) for leg in out["matrix"]]

    def test_a_pull_request_builds_cxx17_with_audit_and_waf_on_a_few(self):
        out = self.run_("pull_request")
        self.assertEqual((out["hosted"], out["legs"], out["full"]), ("true", "true", "false"))
        self.assertEqual(self.legs(out), [("gcc", "17", True, True), ("clang", "17", True, False),
                                          ("apple", "17", False, False), ("msvc", "17", False, False)])

    def test_a_push_to_main_builds_cxx17_with_everything(self):
        out = self.run_("push")
        self.assertEqual((out["hosted"], out["legs"], out["full"]), ("true", "true", "true"))
        self.assertEqual(self.legs(out), [(c, "17", True, True) for c in ("gcc", "clang", "apple", "msvc")])

    def test_the_nightly_builds_the_later_standards_on_the_hosted_legs_alone(self):
        out = self.run_("schedule")
        self.assertEqual((out["hosted"], out["legs"], out["full"]), ("true", "false", "true"))
        self.assertEqual(self.legs(out), [(c, s, True, True) for s in ("20", "23")
                                          for c in ("gcc", "clang", "msvc")])

    def test_the_nightly_is_skipped_when_main_has_not_moved_for_a_day(self):
        self.assertEqual(self.run_("schedule", age=25 * 3600)["hosted"], "true")
        self.assertEqual(self.run_("schedule", age=27 * 3600)["hosted"], "false")
        out = self.scope.scope("schedule", "", True, None, 1_000_000.0)
        self.assertEqual(out["hosted"], "false")
        self.assertEqual(self.run_("workflow_dispatch", "schedule", age=30 * 86400)["hosted"], "true")

    def test_a_run_on_demand_is_a_pull_request_s_unless_it_names_another(self):
        for like, kind in (("", "pull_request"), ("pull_request", "pull_request"), ("push", "push"),
                           ("schedule", "schedule"), ("nonsense", "pull_request")):
            with self.subTest(like=like):
                self.assertEqual(self.run_("workflow_dispatch", like), self.run_(kind))

    def test_a_change_to_prose_alone_builds_nothing(self):
        for event in ("pull_request", "push", "schedule"):
            with self.subTest(event=event):
                out = self.run_(event, code=False)
                self.assertEqual((out["hosted"], out["legs"]), ("false", "false"))

    def test_it_prints_each_output_for_github(self):
        done = subprocess.run([sys.executable, str(SCRIPTS / "ci_scope.py"), "--event", "push",
                               "--code", "true"], capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        keys = [line.split("=", 1)[0] for line in done.stdout.splitlines()]
        self.assertEqual(keys, ["hosted", "legs", "full", "matrix"])


if __name__ == "__main__":
    unittest.main()
