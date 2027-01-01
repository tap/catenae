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
                                         "void g() {\n    // @relation(CAT-DOC-001, scope=function)\n    h();\n}\n"
                                         "// @relation(CAT-DOC-001, scope=function)\n"
                                         "// @relation(CAT-DOC-002, scope=function)\nTEST(r, Stacked) {}\n"
                                         "// @relation(CAT-DOC-001, scope=function)\n// Prose under it.\n"
                                         "TEST(r, Under) {}\n"
                                         "#if A\n// @relation(CAT-DOC-001, scope=function)\nTEST(r, Twice) {}\n"
                                         "#else\n// @relation(CAT-DOC-001, scope=function)\nTEST(r, Twice) {}\n#endif\n",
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
                           "tests/t.cpp:9: an @relation marker that stands above no test",
                           "tests/t.cpp:14: StrictDoc reads one marker, on the line directly above a test",
                           "tests/t.cpp:17: StrictDoc reads one marker, on the line directly above a test",
                           "tests/t.cpp:23: r.Twice is defined again (first at tests/t.cpp:20)",
                           "tests/link/probe.cpp:3: an @relation marker that stands above no test",
                           "@reqref{CAT-DOC-009} links to no requirement of requirements/*.sdoc",
                           "include/catenae/r.h:3: @req{CAT-AREA-001} is retired",
                           "docs/contracts/area.md:3: @req{CAT-AREA-002} is retired",
                           "CAT-DOC-003 is cited by no test")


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
    def test_the_maths_library_is_refused_in_either_precision_and_software_double_is_not(self):
        nm = self.reader("nm", "")
        maths = ["pow", "powf", "tan", "sqrtf", "sincosf", "__ieee754_expf", "__kernel_tan"]
        write(self.root, {"maths.elf": "".join(f"00000000 T {s}\n" for s in maths),
                          "double.elf": "".join(f"00000000 T {s}\n" for s in ("__aeabi_dmul", "__adddf3", "memcpy"))})
        refused, passed = str(self.root / "maths.elf"), str(self.root / "double.elf")
        self.assertRefuses(run("link_gate.py", "--maths", "--nm", nm, refused, passed),
                           f"{refused}: REFUSED, {len(maths)} maths-library symbol(s)",
                           f"{passed}: passes, no maths-library symbol")
        self.assertPasses(run("link_gate.py", "--maths", "--nm", nm, passed))
        self.assertRefuses(run("link_gate.py", "--nm", nm, passed), "software-double")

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


class Icount(Tree):
    """The ratchet over a second prefix, its counts given by a valgrind that stands in."""

    def setUp(self):
        super().setUp()
        tools = self.root / "tools"
        write(tools, {"valgrind": "#!/bin/sh\necho 'CATENAE_ICOUNT_DONE ok=1 checksum=c0ffee'\necho 'Collected : 1000' >&2\n"})
        (tools / "valgrind").chmod(0o755)
        for name in ("catedyn_icount_duck", "catenae_icount_gain"):
            write(self.root, {f"build/{name}": "#!/bin/sh\n"})
            (self.root / "build" / name).chmod(0o755)
        self.env = dict(os.environ, PATH=f"{tools}{os.pathsep}{os.environ['PATH']}")

    def icount(self, baselines: dict) -> subprocess.CompletedProcess:
        (self.root / "baselines.json").write_text(json.dumps(baselines))
        return subprocess.run([sys.executable, str(SCRIPTS / "icount.py"), "--key", "host", "--build-dir",
                               str(self.root / "build"), "--prefix", "catedyn_icount_", "--baselines",
                               str(self.root / "baselines.json")], capture_output=True, text=True, env=self.env)

    def test_another_prefix_is_gated_against_its_baselines(self):
        proc = self.icount({"host": {"duck": 1000}})
        self.assertPasses(proc)
        self.assertIn("duck", proc.stdout)
        self.assertNotIn("gain", proc.stdout)
        proc = self.icount({"host": {"duck": 2000}})
        self.assertEqual(proc.returncode, 1, proc.stdout + proc.stderr)
        self.assertIn("duck", proc.stdout)


class SecondTree(Tree):
    """A library built on catenae: its names are its workshop.toml's, and each source check
    reads them."""

    FILE = """
        [headers]
        guard_prefix = "CATEDYN_"
        include_dir = "include/catedyn"
        umbrella = "include/catedyn/catedyn.h"
        namespace_prefix = "CATEDYN_"

        [public_surface]
        dirs = ["include", "tests", "examples"]

        [requirements]
        prefix = "CDY"
        cited = [{ prefix = "CAT", checkout = "../catenae" }]
        """
    SDOC = """
        [DOCUMENT]
        TITLE: area

        [REQUIREMENT]
        UID: {uid}
        TITLE: One
        WHEN: Always.
        THEN: It holds.
        """

    def setUp(self):
        super().setUp()
        self.catenae = self.root / "catenae"
        self.tree = self.root / "catedyn"
        write(self.catenae, {"requirements/stage.sdoc": self.SDOC.replace("{uid}", "CAT-STAGE-009")})
        write(self.tree, {"workshop.toml": self.FILE,
                          "requirements/duck.sdoc": self.SDOC.replace("{uid}", "CDY-DUCK-001"),
                          "include/catedyn/catedyn.h": "#ifndef CATEDYN_CATEDYN_H\n#define CATEDYN_CATEDYN_H\n"
                                                       '#include "catedyn/duck.h"\n#endif // CATEDYN_CATEDYN_H\n',
                          "include/catedyn/duck.h": "#ifndef CATEDYN_DUCK_H\n#define CATEDYN_DUCK_H\n"
                                                    '#include "catenae/stage.h"\n'
                                                    "/// Its requirement, @reqref{CDY-DUCK-001}, and the stage's, "
                                                    "@reqref{CAT-STAGE-009}.\n"
                                                    "CATEDYN_BEGIN_NAMESPACE\n\n\nint duck();\n\n\n"
                                                    "CATEDYN_END_NAMESPACE\n#endif // CATEDYN_DUCK_H\n",
                          "tests/test_duck.cpp": "// @relation(CDY-DUCK-001, CAT-STAGE-009, scope=function)\n"
                                                 "TEST(duck, Ducks) {}\n"})

    def checks(self, *names: str) -> None:
        for name in names:
            self.assertPasses(run(f"check_{name}.py", "--root", str(self.tree)))

    def test_a_second_tree_passes_by_its_own_names(self):
        self.checks("guards", "umbrella", "layout", "detail", "requirements")

    def test_its_guards_umbrella_and_macros_are_its_own(self):
        write(self.tree, {"include/catedyn/wrong.h": "#ifndef CATENAE_WRONG_H\n#define CATENAE_WRONG_H\n"
                                                     "#endif // CATENAE_WRONG_H\n",
                          "include/catedyn/spaced.h": "#ifndef CATEDYN_SPACED_H\n#define CATEDYN_SPACED_H\n"
                                                      "CATEDYN_BEGIN_NAMESPACE\nint f() {\n    return 0;\n}\n"
                                                      "CATEDYN_END_NAMESPACE\n#endif // CATEDYN_SPACED_H\n"})
        self.assertRefuses(run("check_guards.py", "--root", str(self.tree)),
                           "include/catedyn/wrong.h: does not open with #ifndef CATEDYN_WRONG_H")
        self.assertRefuses(run("check_umbrella.py", "--root", str(self.tree)),
                           "include/catedyn/catedyn.h: does not include catedyn/spaced.h",
                           "does not include catedyn/wrong.h")
        self.assertRefuses(run("check_layout.py", "--root", str(self.tree)), "include/catedyn/spaced.h:4")

    def test_its_library_and_tests_are_held_to_catenaes_public_surface(self):
        write(self.tree, {"tests/test_duck.cpp": '#include "catenae/detail/bits.h"\n'
                                                 "// @relation(CDY-DUCK-001, scope=function)\nTEST(duck, Ducks) {}\n",
                          "include/catedyn/open.h": "CATENAE_BEGIN_NAMESPACE\nCATENAE_END_NAMESPACE\n"})
        self.assertRefuses(run("check_detail.py", "--root", str(self.tree)),
                           "tests/test_duck.cpp:1: includes a header under catenae/detail/",
                           "include/catedyn/open.h:1: opens catenae's namespace with the library's macros")

    def test_its_macros_are_held_to_their_own_line_and_its_umbrella_is_read_however_written(self):
        write(self.tree, {"include/catedyn/spaced.h": "#ifndef CATEDYN_SPACED_H\n#define CATEDYN_SPACED_H\n"
                                                      "int first;\n  CATEDYN_BEGIN_NAMESPACE\n\n\nint f();\n\n\n"
                                                      "CATEDYN_END_NAMESPACE // done\n#endif // CATEDYN_SPACED_H\n",
                          "include/catedyn/catedyn.h": "#ifndef CATEDYN_CATEDYN_H\n#define CATEDYN_CATEDYN_H\n"
                                                       '#include "catedyn/duck.h"\n#  include "catedyn/spaced.h"\n'
                                                       '# include "catenae/stage.h"\n#endif // CATEDYN_CATEDYN_H\n'})
        self.assertRefuses(run("check_layout.py", "--root", str(self.tree)),
                           "include/catedyn/spaced.h:4: a namespace macro stands alone on its line",
                           "include/catedyn/spaced.h:10: a namespace macro stands alone on its line")
        self.assertRefuses(run("check_umbrella.py", "--root", str(self.tree)),
                           'includes something that is not a public header: # include "catenae/stage.h"', "1 finding(s).")
        # A macro of catenae's is not this tree's to lay out: the detail check refuses it wherever it stands.
        write(self.tree, {"include/catedyn/spaced.h": "#ifndef CATEDYN_SPACED_H\n#define CATEDYN_SPACED_H\n"
                                                      "  CATENAE_BEGIN_\\\nNAMESPACE\n#endif // CATEDYN_SPACED_H\n"})
        self.assertPasses(run("check_layout.py", "--root", str(self.tree)))
        self.assertRefuses(run("check_detail.py", "--root", str(self.tree)),
                           "include/catedyn/spaced.h:3: opens catenae's namespace with the library's macros")

    def test_a_requirement_of_catenaes_is_found_in_its_checkout(self):
        write(self.tree, {"tests/test_duck.cpp": "// @relation(CDY-DUCK-001, CAT-STAGE-010, scope=function)\n"
                                                 "TEST(duck, Ducks) {}\n"})
        self.assertRefuses(run("check_requirements.py", "--root", str(self.tree)),
                           "duck.Ducks has a marker for CAT-STAGE-010, which no requirements/*.sdoc declares")
        moved = self.root / "elsewhere"
        self.catenae.rename(moved)
        self.assertRefuses(run("check_requirements.py", "--root", str(self.tree)), "no requirements/ to declare CAT-")
        write(moved, {"requirements/more.sdoc": self.SDOC.replace("{uid}", "CAT-STAGE-010")})
        self.assertPasses(run("check_requirements.py", "--root", str(self.tree), "--checkout", f"CAT={moved}"))

    def test_what_holds_a_transform_opens_its_own_fft_namespace(self):
        opened = "CATEDYN_BEGIN_NAMESPACE\nCATEDYN_BEGIN_FFT_NAMESPACE\nint f();\nCATEDYN_END_FFT_NAMESPACE\n" \
                 "CATEDYN_END_NAMESPACE\n"
        plain = "CATEDYN_BEGIN_NAMESPACE\nint f();\nCATEDYN_END_NAMESPACE\n"
        check = ("check_fft_namespace.py", "--root", str(self.tree))
        done = run(*check)  # duck.h, which includes catenae/stage.h, holds none
        self.assertPasses(done)
        self.assertIn("0 file(s) hold a transform", done.stdout)
        # catenae's own headers say which are in its FFT namespace, stft.h among them.
        write(self.tree, {"include/catedyn/tone.h": '#include "catenae/fft.h"\n' + opened,
                          "include/catedyn/all.h": '#include "catedyn/tone.h"\n',
                          "src/tone.cpp": '#include "catedyn/all.h"\n' + opened,
                          "src/loud.cpp": "#include <catenae/stft.h>\n" + opened,
                          "src/duck.cpp": '#include "catedyn/duck.h"\n' + plain})
        done = run(*check)
        self.assertPasses(done)
        self.assertIn("3 file(s) hold a transform", done.stdout)
        write(self.tree, {"include/catedyn/tone.h": '#include "catenae/fft.h"\n' + plain,
                          "src/tone.cpp": '#include "catedyn/all.h"\n' + plain,
                          "src/loud.cpp": "#include <catenae/stft.h>\n" + opened.replace("CATEDYN_BEGIN_FFT", "CATENAE_BEGIN_FFT")})
        self.assertRefuses(run(*check), "include/catedyn/tone.h: holds a transform (it includes a header of the FFT "
                           "namespace) and does not open CATEDYN_BEGIN_FFT_NAMESPACE",
                           "src/tone.cpp: holds a transform", "src/loud.cpp: holds a transform", "3 finding(s).")

    def test_the_umbrella_of_catenae_holds_every_transform(self):
        opened = "CATEDYN_BEGIN_NAMESPACE\nCATEDYN_BEGIN_FFT_NAMESPACE\nint f();\nCATEDYN_END_FFT_NAMESPACE\n" \
                 "CATEDYN_END_NAMESPACE\n"
        plain = "CATEDYN_BEGIN_NAMESPACE\nint f();\nCATEDYN_END_NAMESPACE\n"
        check = ("check_fft_namespace.py", "--root", str(self.tree))
        # A file that includes the umbrella alone includes fft.h, so it is held, and so is what includes it.
        write(self.tree, {"include/catedyn/whole.h": '#include "catenae/catenae.h"\n' + plain,
                          "src/whole.cpp": '#include "catedyn/whole.h"\n' + plain,
                          "src/angle.cpp": "#include <catenae/catenae.h>\n" + opened})
        self.assertRefuses(run(*check), "include/catedyn/whole.h: holds a transform (it includes a header of the FFT "
                           "namespace) and does not open CATEDYN_BEGIN_FFT_NAMESPACE",
                           "src/whole.cpp: holds a transform", "2 finding(s).")
        write(self.tree, {"include/catedyn/whole.h": '#include "catenae/catenae.h"\n' + opened,
                          "src/whole.cpp": '#include "catedyn/whole.h"\n' + opened})
        done = run(*check)
        self.assertPasses(done)
        self.assertIn("3 file(s) hold a transform", done.stdout)

    def test_the_macros_are_read_and_not_what_stands_between_them_or_a_namespace_opened_by_hand(self):
        check = ("check_fft_namespace.py", "--root", str(self.tree))
        # The second namespace opened around nothing, a class that holds a transform beside it: passes.
        # A namespace opened by hand is not the tree's macro: the file is held to nothing.
        write(self.tree, {"src/beside.cpp": '#include "catenae/fft.h"\nCATEDYN_BEGIN_NAMESPACE\n'
                                            "CATEDYN_BEGIN_FFT_NAMESPACE\nCATEDYN_END_FFT_NAMESPACE\n"
                                            "struct holds { catenae::fft_plan<float> plan; };\nCATEDYN_END_NAMESPACE\n",
                          "src/by_hand.cpp": '#include "catenae/fft.h"\nnamespace catedyn {\n'
                                             "struct holds { catenae::fft_plan<float> plan; };\n}\n"})
        done = run(*check)
        self.assertPasses(done)
        self.assertIn("1 file(s) hold a transform", done.stdout)
        # The second namespace opened by hand behind the tree's first macro: its own macro is not there.
        write(self.tree, {"src/half.cpp": '#include "catenae/fft.h"\nCATEDYN_BEGIN_NAMESPACE\n'
                                          "inline namespace CATENAE_FFT_NAMESPACE {\nint f();\n}\n"
                                          "CATEDYN_END_NAMESPACE\n"})
        self.assertRefuses(run(*check), "src/half.cpp: holds a transform", "1 finding(s).")

    def test_an_include_is_followed_however_its_path_is_written(self):
        check = ("check_fft_namespace.py", "--root", str(self.tree))
        plain = "CATEDYN_BEGIN_NAMESPACE\nstruct processor { catenae::fft_plan<float> plan; };\nCATEDYN_END_NAMESPACE\n"
        refused = "include/catedyn/detail/processor.h: holds a transform (it includes a header of the FFT " \
                  "namespace) and does not open CATEDYN_BEGIN_FFT_NAMESPACE\n1 finding(s).\n"
        # A header of the tree's own that includes fft.h and opens nothing, reached from a directory below it.
        ours = ('"catedyn/transform.h"', '"../transform.h"', '"./../transform.h"', '"..//transform.h"',
                '"..\\transform.h"', '"../../catedyn/transform.h"', '"../detail/../transform.h"',
                "<catedyn/./transform.h>", "<catedyn//transform.h>", "<catedyn/detail/../transform.h>",
                '"include/catedyn/transform.h"')
        write(self.tree, {"include/catedyn/transform.h": "#include <catenae/fft.h>\n"})
        for include in ours:
            with self.subTest(include=include):
                write(self.tree, {"include/catedyn/detail/processor.h": f"#include {include}\n" + plain})
                done = run(*check)
                self.assertEqual((done.returncode, done.stdout), (1, refused), done.stderr)
        # A header of catenae's, by its own path however written and by a longer path to it.
        theirs = ('"catenae/fft.h"', '"catenae/./fft.h"', '"catenae//fft.h"', '"catenae\\fft.h"',
                  "<catenae/detail/../fft.h>", '"../../../../catenae/include/catenae/fft.h"',
                  '"/opt/catenae/include/catenae/fft.h"')
        for include in theirs:
            with self.subTest(include=include):
                write(self.tree, {"include/catedyn/detail/processor.h": f"#include {include}\n" + plain})
                done = run(*check)
                self.assertEqual((done.returncode, done.stdout), (1, refused), done.stderr)
        # A directive on a continued line, and one behind a comment, are directives.
        for directive in ('#include \\\n    "../transform.h"', '/* its plan */ # /* of */ include "../transform.h"',
                          '\f#include "../transform.h"', '\v# \finclude "../transform.h"'):
            with self.subTest(directive=directive):
                write(self.tree, {"include/catedyn/detail/processor.h": directive + "\n" + plain})
                done = run(*check)
                self.assertEqual((done.returncode, done.stdout), (1, refused), done.stderr)
        # A path that leads elsewhere holds nothing, nor does a header outside the namespace. And what is not
        # read: a file that only another include directory of the build would find, and a header a macro names.
        for include in ('"../../transform.h"', '"catenae/detail/../stage.h"', '"catenae/fft.hpp"', '"transform.h"',
                        'HEADER\n#define HEADER "catenae/fft.h"'):
            with self.subTest(include=include):
                write(self.tree, {"include/catedyn/detail/processor.h": f"#include {include}\n" + plain})
                done = run(*check)
                self.assertPasses(done)
                self.assertIn("0 file(s) hold a transform", done.stdout)

    def test_a_macro_is_read_wherever_it_stands_in_the_code(self):
        check = ("check_fft_namespace.py", "--root", str(self.tree))
        rest = "\nstruct processor { catenae::fft_plan<float> plan; };\nCATEDYN_END_NAMESPACE\n"
        refused = "src/processor.cpp: holds a transform (it includes a header of the FFT namespace) and does not " \
                  "open CATEDYN_BEGIN_FFT_NAMESPACE\n1 finding(s).\n"
        # The first macro at the margin, indented, and behind a comment or other code on its line.
        for opening in ("CATEDYN_BEGIN_NAMESPACE", "  CATEDYN_BEGIN_NAMESPACE", "\tCATEDYN_BEGIN_NAMESPACE",
                        "/* its names */ CATEDYN_BEGIN_NAMESPACE", "struct before; CATEDYN_BEGIN_NAMESPACE",
                        'extern "C++" { CATEDYN_BEGIN_NAMESPACE', "CATEDYN_BEGIN_NAMESPACE struct after;",
                        "    CATEDYN_BEGIN_NAMESPACE // and CATEDYN_BEGIN_FFT_NAMESPACE is not opened",
                        'CATEDYN_BEGIN_NAMESPACE\nconst char* said = "CATEDYN_BEGIN_FFT_NAMESPACE";',
                        "CATEDYN_BEGIN_NAMESPACE\n/*\nCATEDYN_BEGIN_FFT_NAMESPACE\n*/",
                        "CATEDYN_BEGIN_NAMESPACE\n#define SECOND \\\n    CATEDYN_BEGIN_FFT_NAMESPACE",
                        "CATEDYN_BEGIN_NAMESPACE\nCATEDYN_BEGIN_FFT_NAMESPACE_OF_ANOTHER_NAME",
                        'CATEDYN_BEGIN_NAMESPACE\nconst char* said = R"x(\nCATEDYN_BEGIN_FFT_NAMESPACE\n)x";',
                        "const int thousand = 1'000; CATEDYN_BEGIN_NAMESPACE const int more = 2'000;",
                        '#define ERR "e"\nconst char* a = ERR"(";\nCATEDYN_BEGIN_NAMESPACE\nconst char* b = ERR")";'):
            with self.subTest(opening=opening):
                write(self.tree, {"src/processor.cpp": '#include "catenae/fft.h"\n' + opening + rest})
                done = run(*check)
                self.assertEqual((done.returncode, done.stdout), (1, refused), done.stderr)
        # The second macro wherever it stands in turn.
        for opening in ("CATEDYN_BEGIN_NAMESPACE\nCATEDYN_BEGIN_FFT_NAMESPACE",
                        "  CATEDYN_BEGIN_NAMESPACE\n    CATEDYN_BEGIN_FFT_NAMESPACE",
                        "CATEDYN_BEGIN_NAMESPACE CATEDYN_BEGIN_FFT_NAMESPACE",
                        "CATEDYN_BEGIN_NAMESPACE\nnamespace detail { CATEDYN_BEGIN_FFT_NAMESPACE }"):
            with self.subTest(opening=opening):
                write(self.tree, {"src/processor.cpp": '#include "catenae/fft.h"\n' + opening + rest})
                done = run(*check)
                self.assertPasses(done)
                self.assertIn("1 file(s) hold a transform", done.stdout)
        # Where the first macro is no code the file opens no namespace of the tree's and is held to nothing.
        for opening in ("// CATEDYN_BEGIN_NAMESPACE", "/* CATEDYN_BEGIN_NAMESPACE\n*/",
                        'const char* said = "CATEDYN_BEGIN_NAMESPACE";',
                        "#define CATEDYN_BEGIN_NAMESPACE namespace catedyn {",
                        "#define OPEN \\\n    CATEDYN_BEGIN_NAMESPACE\nOPEN", "CATEDYN_BEGIN_NAMESPACE_OF_ANOTHER_NAME"):
            with self.subTest(opening=opening):
                write(self.tree, {"src/processor.cpp": '#include "catenae/fft.h"\n' + opening + rest})
                done = run(*check)
                self.assertPasses(done)
                self.assertIn("0 file(s) hold a transform", done.stdout)

    def test_the_consumers_layout_is_held_by_each_spelling(self):
        consumer = SCRIPTS.parent / "tests" / "consumer"
        tree = self.root / "outside"
        write(tree, {"workshop.toml": (consumer / "workshop.toml").read_text(),
                     "include/outside/namespace.h": (consumer / "include/outside/namespace.h").read_text(),
                     "include/outside/transform.h": "#include <catenae/fft.h>\n"})
        refused = "include/outside/detail/processor.h: holds a transform (it includes a header of the FFT " \
                  "namespace) and does not open OUTSIDE_BEGIN_FFT_NAMESPACE\n1 finding(s).\n"
        for include, margin in (("outside/transform.h", ""), ("../transform.h", ""), ("outside/transform.h", "  "),
                                ("../transform.h", "  ")):
            with self.subTest(include=include, margin=margin):
                write(tree, {"include/outside/detail/processor.h":
                             f'#include "outside/namespace.h"\n#include "{include}"\n{margin}OUTSIDE_BEGIN_NAMESPACE\n'
                             "struct processor { catenae::fft_plan<float> plan; };\nOUTSIDE_END_NAMESPACE\n"})
                done = run("check_fft_namespace.py", "--root", str(tree))
                self.assertEqual((done.returncode, done.stdout), (1, refused), done.stderr)

    def test_the_consumers_project_is_a_second_tree(self):
        self.assertPasses(run("check_fft_namespace.py", "--root", str(SCRIPTS.parent / "tests" / "consumer")))

    def test_a_name_a_check_reads_and_the_file_does_not_hold_is_asked_for(self):
        write(self.tree, {"workshop.toml": '[headers]\nnamespace_prefix = "CATEDYN_"\n'})
        done = run("check_guards.py", "--root", str(self.tree))
        self.assertNotEqual(done.returncode, 0)
        self.assertIn("no include_dir under [headers], which this check reads", done.stderr)

    def test_its_own_requirements_must_be_cited_and_catenaes_need_not_be(self):
        write(self.tree, {"tests/test_duck.cpp": "// @relation(CAT-STAGE-009, scope=function)\nTEST(duck, Ducks) {}\n"})
        self.assertRefuses(run("check_requirements.py", "--root", str(self.tree)), "CDY-DUCK-001 is cited by no test")


class Budgets(Tree):
    def test_each_budget_is_enforced(self):
        write(self.root, {"README.md": "word " * 1000,
                          "guide/src/SUMMARY.md": "word " * 5000,
                          "guide/src/page.md": "word " * 1700 + "\n{{#include ../../examples/x.cpp}}\n```cpp\n" + "code " * 900 + "\n```\n",
                          "include/catenae/h.h": "/// line\n" * 36 + "///\n" * 5 + "/// line\n" * 36})
        self.assertPasses(run("check_budgets.py", "--root", str(self.root)))
        write(self.root, {"README.md": "word " * 1001, "guide/src/page.md": "word " * 1701,
                          "include/catenae/h.h": "/// line\n" * 73})
        self.assertRefuses(run("check_budgets.py", "--root", str(self.root)),
                           "README.md: 1001 words", "guide/src/page.md: 1701 words", "include/catenae/h.h:1: a header comment of 73 lines")

    def test_a_page_of_getting_started_has_600_words(self):
        write(self.root, {"README.md": "word",
                          "guide/src/getting_started/step.md": "word " * 600 + "\n{{#include ../../../tutorial/x.cpp}}\n"})
        self.assertPasses(run("check_budgets.py", "--root", str(self.root)))
        write(self.root, {"guide/src/getting_started/step.md": "word " * 601})
        self.assertRefuses(run("check_budgets.py", "--root", str(self.root)),
                           "guide/src/getting_started/step.md: 601 words, above a page of Getting started's budget of 600")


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


    OPENED = "// Copyright 2026 Timothy Place\n\n{opening}\n\n\nint f();\n\n\nCATENAE_END_NAMESPACE\n"

    def test_a_namespace_macro_that_is_not_its_whole_line_is_refused_and_fix_puts_it_there(self):
        check = ("check_layout.py", "--root", str(self.root))
        refused = "include/catenae/x.h:{line}: a namespace macro stands alone on its line, at the left margin where " \
                  "no brace is open around it"
        # One blank line under each, where two stand under a macro: what the check read of each on main.
        for opening in ("  CATENAE_BEGIN_NAMESPACE", "\tCATENAE_BEGIN_NAMESPACE", "CATENAE_BEGIN_NAMESPACE ",
                        "CATENAE_BEGIN_NAMESPACE\t", "/* its names */ CATENAE_BEGIN_NAMESPACE",
                        "CATENAE_BEGIN_NAMESPACE // its names", "CATENAE_BEGIN_NAMESPACE /* its names */",
                        "struct before; CATENAE_BEGIN_NAMESPACE", "CATENAE_BEGIN_NAMESPACE struct after;",
                        "CATENAE_BEGIN_\\\nNAMESPACE", "  CATENAE_\\\nBEGIN_NAMESPACE // its names",
                        "CATENAE_BEGIN_NAMESPACE CATENAE_BEGIN_FFT_NAMESPACE",
                        "int a; CATENAE_BEGIN_NAMESPACE int b; CATENAE_BEGIN_FFT_NAMESPACE int c;",
                        "    CATENAE_BEGIN_\\\nNAMESPACE CATENAE_BEGIN_FFT_\\\nNAMESPACE",
                        'const char* const k_a = R"(\n  x )"; CATENAE_BEGIN_NAMESPACE const char* const k_b = R"(y  \n)";',
                        "const int thousand = 1'000; CATENAE_BEGIN_NAMESPACE",
                        "int size = sizeof'\"'; CATENAE_BEGIN_NAMESPACE int other = sizeof'\"';",
                        "int value = 0xbad'c0de; CATENAE_BEGIN_NAMESPACE char quote = '\"';",
                        "char first = u8'a'; CATENAE_BEGIN_NAMESPACE char second = u8'b';"):
            with self.subTest(opening=opening):
                (self.root / "include/catenae").mkdir(parents=True, exist_ok=True)
                (self.root / "include/catenae/x.h").write_text(self.OPENED.replace("{opening}", opening))
                self.assertRefuses(run(*check), refused.replace(
                    "{line}", str(3 + opening[:opening.index("CATENAE_")].count("\n"))))
                self.assertPasses(run(*check, "--fix"))
                self.assertPasses(run(*check))
                fixed = (self.root / "include/catenae/x.h").read_text()
                self.assertIn("\nCATENAE_BEGIN_NAMESPACE\n\n\n", fixed)
                # The fix moves blanks and joins a continued name: every other character is where it was.
                was = self.OPENED.replace("{opening}", opening).replace("\\\n", "")
                self.assertEqual("".join(fixed.split()), "".join(was.split()))
                for kept in ('R"(\n  x )"', 'R"(y  \n)"'):
                    self.assertEqual(kept in opening, kept in fixed, fixed)

    def test_a_macro_inside_a_namespaces_braces_is_indented_with_the_code_and_still_its_own_line(self):
        check = ("check_layout.py", "--root", str(self.root))
        inside = "// Copyright 2026 Timothy Place\n\nCATENAE_BEGIN_NAMESPACE\n\n\nnamespace detail {\n\n{lines}\n\n" \
                 "} // namespace detail\n\n\nCATENAE_END_NAMESPACE\n"
        own = "    CATENAE_BEGIN_FFT_NAMESPACE\n\n    int f();\n\n    CATENAE_END_FFT_NAMESPACE"
        (self.root / "include/catenae").mkdir(parents=True)
        (self.root / "include/catenae/x.h").write_text(inside.replace("{lines}", own))
        self.assertPasses(run(*check))
        (self.root / "include/catenae/x.h").write_text(inside.replace(
            "{lines}", "    CATENAE_BEGIN_FFT_NAMESPACE int f(); CATENAE_END_FFT_NAMESPACE"))
        self.assertRefuses(run(*check), "include/catenae/x.h:8: a namespace macro stands alone on its line",
                           "1 finding(s).")
        self.assertPasses(run(*check, "--fix"))
        self.assertIn("    CATENAE_BEGIN_FFT_NAMESPACE\n    int f();\n    CATENAE_END_FFT_NAMESPACE\n",
                      (self.root / "include/catenae/x.h").read_text())
        # A blank behind one is no part of its line, inside braces as outside; its indent stays.
        (self.root / "include/catenae/x.h").write_text(inside.replace("{lines}", own.replace("SPACE\n", "SPACE \n", 1)))
        self.assertRefuses(run(*check), "include/catenae/x.h:8: a namespace macro stands alone on its line",
                           "1 finding(s).")
        self.assertPasses(run(*check, "--fix"))
        self.assertEqual((self.root / "include/catenae/x.h").read_text(), inside.replace("{lines}", own))

    def test_fix_parts_each_line_that_holds_a_macro_and_leaves_the_rest_as_it_was(self):
        check = ("check_layout.py", "--root", str(self.root))
        (self.root / "src").mkdir()
        (self.root / "src/x.cpp").write_text("// Copyright 2026 Timothy Place\n\nstruct a; CATENAE_BEGIN_NAMESPACE\n\n\n"
                                             "int f();\n\n\nCATENAE_END_NAMESPACE // done\n")
        self.assertRefuses(run(*check), "src/x.cpp:3: a namespace macro stands alone on its line",
                           "src/x.cpp:9: a namespace macro stands alone on its line")
        self.assertPasses(run(*check, "--fix"))
        self.assertEqual((self.root / "src/x.cpp").read_text(),
                         "// Copyright 2026 Timothy Place\n\nstruct a;\n\n\nCATENAE_BEGIN_NAMESPACE\n\n\nint f();\n\n\n"
                         "CATENAE_END_NAMESPACE\n\n\n// done\n")
        self.assertPasses(run(*check))

    def test_a_macro_is_held_to_its_line_where_the_braces_do_not_pair(self):
        # A conditional opens a brace twice, so the blocks are not read; the macro's own line still is, and
        # its indent, which the braces would say, is not weighed.
        twice = "#if defined(ONE)\nvoid one() {\n#else\nvoid other() {\n#endif\n{macro}\n}\n"
        (self.root / "src").mkdir()
        for macro, refused in (("CATENAE_BEGIN_NAMESPACE", False), ("    CATENAE_BEGIN_NAMESPACE", False),
                               ("CATENAE_BEGIN_NAMESPACE // its names", True),
                               ("int f(); CATENAE_BEGIN_NAMESPACE", True)):
            with self.subTest(macro=macro):
                (self.root / "src/x.cpp").write_text(twice.replace("{macro}", macro))
                done = run("check_layout.py", "--root", str(self.root))
                if refused:
                    self.assertRefuses(done, "src/x.cpp:6: a namespace macro stands alone on its line", "1 finding(s).")
                else:
                    self.assertPasses(done)

    def test_a_macro_that_is_no_code_is_not_read_and_a_file_laid_out_still_passes(self):
        # A comment, a literal and a directive may name a macro however they like; what a generator writes in
        # a raw string is its own text, whatever its delimiter.
        for named in ("// CATENAE_BEGIN_NAMESPACE opens it", "int f(); // and CATENAE_END_NAMESPACE closes it",
                      "/* CATENAE_BEGIN_NAMESPACE */", 'const char* said = "  CATENAE_BEGIN_NAMESPACE";',
                      "#define OPEN CATENAE_BEGIN_NAMESPACE", "#define OPEN \\\n    CATENAE_BEGIN_NAMESPACE",
                      "#  define OPEN CATENAE_BEGIN_NAMESPACE", "CATENAE_BEGIN_NAMESPACE_OF_ANOTHER_NAME",
                      "%:define OPEN CATENAE_BEGIN_NAMESPACE", "  %: define OPEN CATENAE_BEGIN_NAMESPACE",
                      "%:define OPEN \\\n    CATENAE_BEGIN_NAMESPACE", "/* its names */ %:define OPEN CATENAE_BEGIN_NAMESPACE",
                      "const char* said = sizeof'x' ? \"CATENAE_BEGIN_NAMESPACE\" : \"\";",
                      'const char* const k_head = R"(\n  CATENAE_BEGIN_NAMESPACE // as written\n)";',
                      'const char* const k_head = R"x1(\n/// @brief A constant.\n  CATENAE_BEGIN_NAMESPACE\n)x1";',
                      'const char* const k_head = u8R"--(\n/// @brief A constant.\n)--";'):
            with self.subTest(named=named):
                (self.root / "src").mkdir(exist_ok=True)
                (self.root / "src/x.cpp").write_text(f"// Copyright 2026 Timothy Place\n\n{named}\n")
                self.assertPasses(run("check_layout.py", "--root", str(self.root)))
                # And --fix, which parts a macro's line, leaves one that is no code as it was written.
                self.assertPasses(run("check_layout.py", "--root", str(self.root), "--fix"))
                self.assertEqual((self.root / "src/x.cpp").read_text(), f"// Copyright 2026 Timothy Place\n\n{named}\n")

    def test_an_identifiers_r_opens_no_raw_string(self):
        # ERR"(" is a macro and a string: the lines under it are code, and are read.
        write(self.root, {"src/x.cpp": """
            // Copyright 2026 Timothy Place

            #define ERR "e"
            const char* const k_a = ERR"(";

            /// @brief A thing.
            struct thing {};

            const char* const k_b = ERR")";
            """})
        self.assertRefuses(run("check_layout.py", "--root", str(self.root)),
                           "src/x.cpp:6: @brief is written under @file only", "1 finding(s).")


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

    def test_a_buffer_whose_slots_have_another_name_is_refused(self):
        write(self.root, {"include/catenae/detail/triple_buffer.h": "m_places[m_poster] = value;\n"})
        self.assertRefuses(run("check_slots.py", "--root", str(self.root)), "triple_buffer.h: names no m_slots")
        write(self.root, {"include/catenae/detail/triple_buffer.h": "slot m_slots[3]{};\n"})
        self.assertPasses(run("check_slots.py", "--root", str(self.root)))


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

    def umbrella(self, text: str) -> subprocess.CompletedProcess:
        tree = {"include/catenae/a.h": "int a();\n", "include/catenae/b.h": "int b();\n",
                "include/catenae/detail/c.h": "int c();\n"}
        write(self.root, tree)
        (self.root / "include/catenae/catenae.h").write_text(text)
        return run("check_umbrella.py", "--root", str(self.root))

    def test_whatever_includes_is_found_however_it_is_written(self):
        both = '#include "catenae/a.h"\n#include "catenae/b.h"\n'
        for extra in ("#include <vector>", "#  include <vector>", "# include <vector>", "#\tinclude <vector>",
                      " #include <vector>", "/* more */ #include <vector>", "/* more */ # /* yet */ include <vector>",
                      "#include\\\n    <vector>", "#\\\ninclude <vector>", "#include<vector>", "%:include <vector>",
                      "#include_next <vector>", "#import <vector>", "#include VECTOR", '#  include "catenae/detail/c.h"',
                      '# include "catenae/detail/../detail/c.h"', '#  include "vector"', "# include <catenae/a.h>",
                      '#  include "../catenae/a.h"', '# include "include/catenae/a.h"', '#include "catenae/a.h>'):
            with self.subTest(extra=extra):
                self.assertRefuses(self.umbrella(both + extra + "\n"), "includes something that is not a public header: ",
                                   "1 finding(s).")

    def test_a_header_is_counted_by_each_spelling_of_its_include(self):
        b = '#include "catenae/b.h"\n'
        # Named twice, the second time where the check did not look.
        for second in ('#  include "catenae/a.h"', '# include "catenae/a.h"', '/* again */ #include "catenae/a.h"',
                       '#include \\\n    "catenae/a.h"'):
            with self.subTest(second=second):
                self.assertRefuses(self.umbrella('#include "catenae/a.h"\n' + second + "\n" + b),
                                   "includes catenae/a.h 2 times", "1 finding(s).")
        # By another spelling of its path: counted as the header, and refused for the spelling.
        for spelt in ('#include "catenae/./a.h"', '#include "catenae//a.h"', '#include "catenae\\a.h"',
                      '#include "catenae/detail/../a.h"', '%:include "catenae/a.h"', '  %: include "catenae/a.h"'):
            with self.subTest(spelt=spelt):
                self.assertRefuses(self.umbrella(f"{spelt}\n" + b),
                                   f"includes catenae/a.h by another spelling: {spelt.strip()}", "1 finding(s).")
                self.assertRefuses(self.umbrella(f'#include "catenae/a.h"\n{spelt}\n' + b),
                                   "by another spelling", "includes catenae/a.h 2 times", "2 finding(s).")
        # With more than a comment after it on its line: counted as the header, and refused for what follows.
        for more in ('#include "catenae/a.h" junk', '#include "catenae/a.h";', '#include "catenae/a.h" "catenae/b.h"',
                     '#include "catenae/a.h" /* the first */ and more'):
            with self.subTest(more=more):
                self.assertRefuses(self.umbrella(more + "\n" + b), "includes catenae/a.h with more after it on its line: "
                                   + more.replace("/* the first */", " "), "1 finding(s).")
        # By a directive that is not #include, or between angle brackets: no public header is counted for it.
        for other in ('#import "catenae/a.h"', '#include_next "catenae/a.h"', "#include <catenae/a.h>"):
            with self.subTest(other=other):
                self.assertRefuses(self.umbrella(other + "\n" + b), f"not a public header: {other}",
                                   "does not include catenae/a.h", "2 finding(s).")
        # Not included at all: in a comment, in a raw string, or under a conditional that no build may take.
        for absent, why in (('/*\n#include "catenae/a.h"\n*/', "does not include catenae/a.h"),
                            ('const char* const k_text = R"(\n#include "catenae/a.h"\n)";', "does not include catenae/a.h"),
                            ('#if 0\n#include "catenae/a.h"\n#endif', "includes catenae/a.h under a conditional"),
                            ('#ifdef NEVER\n#  include "catenae/a.h"\n#endif', "includes catenae/a.h under a conditional"),
                            ('#ifndef ONCE\n#define ONCE\n#if 0\n#include "catenae/a.h"\n#endif\n#endif',
                             "includes catenae/a.h under a conditional")):
            with self.subTest(absent=absent):
                self.assertRefuses(self.umbrella(absent + "\n" + b), why, "1 finding(s).")

    def test_only_the_files_first_conditional_is_its_include_guard(self):
        a, b = '#include "catenae/a.h"\n', '#include "catenae/b.h"\n'
        guard = "#ifndef CATENAE_CATENAE_H\n#define CATENAE_CATENAE_H\n"
        under = "includes catenae/b.h under a conditional"
        # Another branch of the guard, which a build that has read the file once takes: what stands in it, and
        # after it, is conditional.
        for branch in ("#else", "#elif 0", "#elif defined(NEVER)", "#elifdef NEVER", "#elifndef CATENAE_CATENAE_H",
                       "#  else", "%:else"):
            with self.subTest(branch=branch):
                self.assertRefuses(self.umbrella(guard + a + branch + "\n" + b + "#endif\n"), under, "1 finding(s).")
        # A conditional that is not the guard, whatever its shape: the guard is the first directive, an #ifndef,
        # and the #define of the same macro is the next.
        for text in (guard + a + "#endif\n#define NEVER\n#ifndef NEVER\n#define NEVER\n" + b + "#endif\n",
                     guard + a + "#ifndef NEVER\n#define NEVER\n" + b + "#endif\n#endif\n",
                     "#define NEVER\n" + a + "#ifndef NEVER\n#define NEVER\n" + b + "#endif\n",
                     a + "#ifndef NEVER\n#define OTHER\n" + b + "#endif\n", a + "#ifndef NEVER\n" + b + "#endif\n",
                     a + "#ifndef NEVER\n#undef NEVER\n" + b + "#endif\n",
                     a + "#ifndef\n#define\n" + b + "#endif\n", a + "#ifdef NEVER\n#define NEVER\n" + b + "#endif\n",
                     a + "#if !defined(NEVER)\n#define NEVER\n" + b + "#endif\n"):
            with self.subTest(text=text):
                self.assertRefuses(self.umbrella(text), under, "1 finding(s).")
        for text in ("#ifndef NEVER\n#define OTHER\n" + a + b + "#endif\n", "#ifndef NEVER\n" + a + b + "#endif\n",
                     "#define CATENAE_CATENAE_H\n" + guard + a + b + "#endif\n",
                     "#ifndef NEVER\n#undef NEVER\n" + a + b + "#endif\n", "#ifndef\n#define\n" + a + b + "#endif\n",
                     "#ifdef NEVER\n#define NEVER\n" + a + b + "#endif\n",
                     "#if !defined(NEVER)\n#define NEVER\n" + a + b + "#endif\n"):
            with self.subTest(text=text):
                self.assertRefuses(self.umbrella(text), "includes catenae/a.h under a conditional", under, "2 finding(s).")
        # What stands after the guard's #endif is under no conditional, and the guard may be spaced and commented.
        for text in (guard + a + "#endif\n" + b, "/* once */ #  ifndef CATENAE_CATENAE_H // the guard\n"
                     "#  define CATENAE_CATENAE_H 1\n" + a + b + "#endif\n",
                     "%:ifndef CATENAE_CATENAE_H\n%:define CATENAE_CATENAE_H\n" + a + b + "%:endif\n",
                     guard + "#if 0\n#else\n#endif\n" + a + b + "#endif\n",
                     guard + a + "static const int k_size = sizeof'\"';\n" + b + "static const char k_quote = '\"';\n#endif\n"):
            with self.subTest(text=text):
                self.assertPasses(self.umbrella(text))

    def test_an_include_spaced_commented_or_guarded_still_counts(self):
        for a in ('#include "catenae/a.h"', '#  include "catenae/a.h"', '#\tinclude\t"catenae/a.h"',
                  '#include "catenae/a.h" // the first', '#include "catenae/a.h" /* the first */',
                  '/* the first */ #include "catenae/a.h"', '#include \\\n    "catenae/a.h"', '#include"catenae/a.h"',
                  '#include "catenae/a.h"\n// #include <vector>', '#include "catenae/a.h"\n/*\n#include <vector>\n*/',
                  '#include "catenae/a.h"\n#define INCLUDES "#include <vector>"',
                  '#include "catenae/a.h"\nconst char* const k_text = R"(\n#include <vector>\n)";'):
            with self.subTest(a=a):
                self.assertPasses(self.umbrella(a + '\n#include "catenae/b.h"\n'))
                self.assertPasses(self.umbrella("#ifndef CATENAE_CATENAE_H\n#define CATENAE_CATENAE_H\n\n" + a
                                                + '\n#include "catenae/b.h"\n\n#endif // CATENAE_CATENAE_H\n'))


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
                          "tests/test_x.cpp": '#include "catenae/detail/bits.h"\n'
                                              "auto y = catenae::detail::narrow<int>(1L);\n"})
        self.assertPasses(run("check_detail.py", "--root", str(self.root)))

    def test_a_detail_include_a_detail_name_and_the_inline_namespace_are_refused(self):
        write(self.root, {"bench/icount/a_main.cpp": '#include "catenae/detail/bits.h"\n'
                                                     "auto v = catenae::detail::narrow<short>(1);\n",
                          "examples/kernel.h": "#include \"catenae/stage.h\"\nCATENAE_BEGIN_NAMESPACE\nCATENAE_END_NAMESPACE\n",
                          "guide/src/page.md": "Prose.\n```cpp\nusing namespace catenae::detail;\n```\n"})
        self.assertRefuses(run("check_detail.py", "--root", str(self.root)),
                           "bench/icount/a_main.cpp:1: includes a header under catenae/detail/",
                           "bench/icount/a_main.cpp:2: names catenae::detail",
                           "examples/kernel.h:2: opens catenae's namespace with the library's macros",
                           "examples/kernel.h:3: opens catenae's namespace with the library's macros",
                           "guide/src/page.md:3: names catenae::detail", "5 finding(s).")

    def source(self, text: str, rel: str = "examples/mine.cpp") -> subprocess.CompletedProcess:
        (self.root / rel).parent.mkdir(parents=True, exist_ok=True)
        (self.root / rel).write_text("int first;\n" + text + "\n")
        return run("check_detail.py", "--root", str(self.root))

    def test_an_include_of_a_detail_header_is_read_however_it_is_written(self):
        refused = "examples/mine.cpp:2: includes a header under catenae/detail/; use the public headers and names\n" \
                  "1 finding(s).\n"
        for include in ('#include "catenae/detail/x.h"', '#include "catenae/./detail/x.h"',
                        '#include "catenae//detail/x.h"', '#include "catenae\\detail\\x.h"',
                        '#include "catenae\\detail/x.h"', '#include "catenae/gain/../detail/x.h"',
                        "#include <catenae/./detail/x.h>", "#include <catenae//detail/x.h>",
                        '#include "../catenae/include/catenae/detail/x.h"',
                        '#include "/opt/catenae/include/catenae/detail/x.h"',
                        '#include "../include/catenae/detail/../detail/x.h"',
                        '#include \\\n    "catenae/detail/x.h"', '#\\\ninclude "catenae/detail/x.h"',
                        '#include "catenae/det\\\nail/x.h"', '#  include "catenae/./detail/x.h"',
                        '/* a probe */ # /* of */ include "catenae/detail/x.h"',
                        '#include/* its kernel */"catenae/detail/x.h"', '%:include "catenae/detail/x.h"',
                        "#include_next <catenae/detail/x.h>", '#import "catenae/detail/x.h"',
                        '#include "Catenae/Detail/x.h"', "#include NAMED(catenae/detail/x.h)",
                        '/*\n*/ #include "catenae/./detail/x.h"', '/*\n\n*/ /*\n\n*/ #include "catenae/detail/x.h"',
                        '#\finclude\v"catenae/detail/x.h"',
                        '\f#\vinclude\f<catenae/detail/x.h>', '  %: include "catenae/detail/x.h"',
                        "#include <catenae/a b/../detail/x.h>", '#include "my headers/catenae/detail/x.h"',
                        "#include <my headers/catenae/detail/x.h>"):
            with self.subTest(include=include):
                done = self.source(include)
                self.assertEqual((done.returncode, done.stdout), (1, refused), done.stderr)
        # Each is reported on its line of the file, whatever was joined or taken away above it.
        for above in ("#define LONG \\\n    1", "/* two\n   lines */", "// one \\\n   line"):
            with self.subTest(above=above):
                done = self.source(above + '\n#include "catenae/./detail/x.h"')
                self.assertEqual((done.returncode, done.stdout), (1, refused.replace(":2:", ":4:")), done.stderr)
        # A header a macro names is read where the macro is defined, written out or bare.
        for define in ('#define HEADER "catenae/detail/x.h"\n#include HEADER',
                       "#define HEADER <catenae/./detail/x.h>\n#include HEADER",
                       "#define HEADER catenae/detail/x.h\n#define TEXT(x) #x\n#define NAMED(x) TEXT(x)\n#include NAMED(HEADER)",
                       "%:define HEADER catenae\\detail\\x.h", "#define HEADER(x) <x> catenae/./detail/x.h"):
            with self.subTest(define=define):
                self.assertRefuses(self.source(define), "examples/mine.cpp:2: defines a macro as a header under "
                                   "catenae/detail/; use the public headers and names", "1 finding(s).")
        # A line of a raw string written as a directive is read as one: what a generator writes is code elsewhere.
        for line in ('#include "catenae/./detail/x.h"', '  %: include "catenae/detail/x.h"', "#import <catenae/detail/x.h>"):
            with self.subTest(line=line):
                self.assertRefuses(self.source(f'const char* const k_text = R"(\n{line}\n)";'),
                                   "examples/mine.cpp:3: includes a header under catenae/detail/", "1 finding(s).")
        # And the file it names beside the one that includes it.
        self.assertPasses(self.source("int nothing;"))
        self.assertRefuses(self.source('#include "detail/x.h"', "bench/catenae/probe.cpp"),
                           "bench/catenae/probe.cpp:2: includes a header under catenae/detail/", "1 finding(s).")

    def only(self, rel: str, text: str) -> subprocess.CompletedProcess:
        """The check over a tree of one source."""
        for held in ("examples", "bench"):
            shutil.rmtree(self.root / held, ignore_errors=True)
        return self.source(text, rel)

    def test_the_file_beside_the_includer_is_under_detail_by_the_includes_own_words(self):
        for rel, include in (("bench/catenae/probe.cpp", '#include "detail/x.h"'),
                             ("bench/catenae/probe.cpp", '#include "./detail//x.h"'),
                             ("bench/catenae/probe.cpp", '#include "detail\\x.h"'),
                             ("bench/Catenae/probe.cpp", '#include "Detail/x.h"'),
                             ("bench/catenae/sub/probe.cpp", '#include "../detail/x.h"'),
                             ("bench/catenae/detail/probe.cpp", '#include "../detail/x.h"'),
                             ("bench/catenae/detail/probe.cpp", '#include "catenae/detail/x.h"'),
                             ("examples/sub/mine.cpp", '#import "../catenae/detail/x.h"')):
            with self.subTest(rel=rel, include=include):
                self.assertRefuses(self.only(rel, include), f"{rel}:2: includes a header under catenae/detail/",
                                   "1 finding(s).")
        # A file that is itself under a directory catenae/detail/ includes what it likes, and no file is looked
        # for beside the includer where the header stands between angle brackets.
        for rel, include in (("examples/catenae/detail/mine.cpp", "#include <array>"),
                             ("examples/catenae/detail/mine.cpp", '#include "catenae/gain.h"'),
                             ("examples/catenae/detail/mine.cpp", '#include "mine.h"'),
                             ("examples/catenae/detail/mine.cpp", '#include "sub/../mine.h"'),
                             ("examples/catenae/detail/sub/mine.cpp", '#include "../mine.h"'),
                             ("bench/catenae/probe.cpp", "#include <detail/x.h>"),
                             ("bench/catenae/probe.cpp", "#include_next <detail/x.h>"),
                             ("bench/catenae/probe.cpp", '#include "details/x.h"'),
                             ("bench/my_catenae/probe.cpp", '#include "detail/x.h"')):
            with self.subTest(rel=rel, include=include):
                self.assertPasses(self.only(rel, include))

    def test_an_include_that_is_no_directive_of_the_file_is_read_too(self):
        refused = "examples/mine.cpp:{line}: includes a header under catenae/detail/; use the public headers and names\n" \
                  "1 finding(s).\n"
        # What a generator writes, and what a macro is given or holds: an include in a literal, in an argument,
        # in a definition, or behind code on its line.
        for written, line in (('void w(std::FILE* f) { std::fputs("#include <catenae/detail/x.h>\\n", f); }', 2),
                              ('void w(std::FILE* f) { std::fputs("#include \\"catenae/detail/x.h\\"\\n", f); }', 2),
                              ('"#include <catenae/detail/x.h>\\n"', 2),
                              ('const char* const k_text = R"(#include "catenae/detail/x.h")";', 2),
                              ('const char* const k_text = R"(\n// written\n    x #include <catenae/detail/x.h>\n)";', 4),
                              ("#define TEXT(x) #x\nconst char* const k_text = TEXT(#include <catenae/detail/x.h>);", 3),
                              ("int a; #include <catenae/detail/x.h>", 2),
                              ('#define LINE "#include <catenae/detail/x.h>"', 2),
                              ('const char* const k_text = "#  include <catenae/./detail/x.h>";', 2),
                              ('const char* const k_text = "#include \\"catenae\\\\detail\\\\x.h\\"";', 2),
                              ('const char* const k_text = "%:include <catenae/detail/x.h>";', 2),
                              ('const char* const k_text = "#include_next <Catenae/Detail/x.h>";', 2),
                              ('const char* const k_text = "#import \\"../include/catenae/detail/x.h\\"";', 2),
                              ('const char* const k_text = "#include NAMED(catenae/detail/x.h)";', 2),
                              ('const char* const k_text = "#include<catenae/detail/x.h>";', 2),
                              ('const char* const k_text = "#include <my headers/catenae/detail/x.h>";', 2),
                              ('const char* const k_text = R"(#include "my headers/catenae/detail/x.h")";', 2),
                              ('const char* const k_text = "#include \\"my headers/catenae/detail/x.h\\"\\n";', 2),
                              ("int a; /* then */ # /* the */ include /* kernel */ <catenae/detail/x.h>", 2),
                              ("int size = sizeof'\"'; const char* const k_text = \"#include <catenae/detail/x.h>\";", 2)):
            with self.subTest(written=written):
                done = self.source(written)
                self.assertEqual((done.returncode, done.stdout), (1, refused.replace("{line}", str(line))), done.stderr)
        for legal in ('const char* const k_text = "#include <catenae/gain.h>\\n";',
                      'const char* const k_text = "#include <catenae/gain.h> and not catenae/detail/gain.h";',
                      'const char* const k_text = "#include \\"catenae/gain.h\\" // not catenae/detail/gain.h";',
                      'const char* const k_text = "the includes of catenae/detail/x.h";',
                      'const char* const k_text = "#included <catenae/detail/x.h>";',
                      'const char* const k_text = "#included<catenae/detail/x.h>";',
                      'const char* const k_text = "catenae/detail/x.h is # include d by the kernel";',
                      "int a; // #include <catenae/detail/x.h>", "int a; /* #include <catenae/detail/x.h> */ int b;"):
            with self.subTest(legal=legal):
                self.assertPasses(self.source(legal))

    def test_the_name_and_the_macros_are_read_however_they_are_written(self):
        for name, line in (("auto v = catenae::detail::narrow<short>(1);", 2),
                           ("auto v = catenae:: /* c */ detail::narrow<short>(1);", 2),
                           ("auto v = catenae /* c */ :: /* c */ detail::narrow<short>(1);", 2),
                           ("auto v = catenae ::\n    detail::narrow<short>(1);", 2),
                           ("auto v =\n    catenae\n    ::\n    detail\n    ::narrow<short>(1);", 3),
                           ("auto v = catenae::\\\ndetail::narrow<short>(1);", 2),
                           ("auto v = cat\\\nenae::detail::narrow<short>(1);", 2),
                           ("auto v = catenae:\\\n:detail::narrow<short>(1);", 2),
                           ("auto v = catenae:: // its internals\n    detail::narrow<short>(1);", 2),
                           ("auto v = catenae::/*\n*/detail::narrow<short>(1);", 2),
                           ("auto v = catenae::boundary::detail::narrow<short>(1);", 2),
                           ("auto v = ::catenae :: audit :: detail::narrow<short>(1);", 2),
                           ("auto v = catenae::CATENAE_CHECKS_NAMESPACE::detail::narrow<short>(1);", 2),
                           ("int size = sizeof'/*'; auto v = catenae::detail::narrow<short>(1); int other = sizeof'*/';", 2),
                           ("int size = sizeof'\"'; auto v = catenae::detail::narrow<short>(sizeof'\"');", 2),
                           ("int f(char c) { switch (c) { case'\"': return catenae::detail::k_one; } return 0; } // \"", 2),
                           ("int value = 0xbad'c0de; auto v = catenae::detail::narrow<short>(1); char quote = '\"';", 2),
                           ("auto v = catenae::thing::detail;", 2),
                           ("using namespace catenae::detail;", 2), ("#define NARROW catenae::detail::narrow", 2),
                           ("#define LONG \\\n    1\nauto v = catenae::detail::narrow<short>(1);", 4),
                           ("/* two\n   lines */\nauto v = catenae:: /* c */ detail::narrow<short>(1);", 4),
                           ('const char* const k_text = R"(\nusing catenae::detail::narrow;\n)";', 3)):
            with self.subTest(name=name):
                self.assertRefuses(self.source(name), f"examples/mine.cpp:{line}: names catenae::detail; use the public "
                                   "headers and names", "1 finding(s).")
        for macro in ("CATENAE_BEGIN_NAMESPACE", "  CATENAE_END_NAMESPACE", "CATENAE_BEGIN_\\\nNAMESPACE",
                      "CATENAE_\\\nBEGIN_FFT_NAMESPACE", "#define OPEN CATENAE_BEGIN_NAMESPACE",
                      "/* its names */ CATENAE_BEGIN_NAMESPACE // opened"):
            with self.subTest(macro=macro):
                self.assertRefuses(self.source(macro), "examples/mine.cpp:2: opens catenae's namespace with the "
                                   "library's macros", "1 finding(s).")

    def test_a_comment_and_a_name_that_is_not_catenaes_still_pass(self):
        for legal in ('// #include "catenae/detail/x.h"', "// catenae::detail::narrow would not do",
                      '/* #include "catenae/detail/x.h" is the kernel */', "/* catenae::detail::narrow would not do */",
                      '/*\n#include "catenae/detail/x.h"\n   and catenae::detail::narrow\n   CATENAE_BEGIN_NAMESPACE\n*/',
                      '// a comment that a backslash continues \\\n#include "catenae/detail/x.h"',
                      '#include "catenae/gain.h" // not catenae/detail/gain.h',
                      '#include "catenae/gain.h" /* not\n"catenae/detail/gain.h" */',
                      '#include "catenae/detail.h"', '#include "catenae/details/x.h"', '#include "my_catenae/detail/x.h"',
                      '#include "catenae/detailed/../gain.h"', '#include "catenae/detail/../gain.h"',
                      '#define OPENED CATENAE_BEGIN_NAMESPACE\\\nS_OF_ANOTHER_NAME',
                      '#include "detail/x.h"', '#include "outside/detail/x.h"',
                      '#include "../detail/x.h"', "#include <catenae/x/../../detail/x.h>",
                      '#define HEADER "catenae/gain.h"', "#define LESS(a, b) ((a) < (b) && (b) > catenae / detail)",
                      '#define SAID "the search of catenae/detail/tail.h"', "#define HEADER catenae/gain.h",
                      "#define RATIO(catenae, detail) ((catenae) /detail)",
                      "int value = 0xdead'beef; /* catenae::detail::narrow would not do */ int other = 0xF'F;",
                      "int value = 1'000; // catenae::detail\nint other = 1.5e+3'0; /* catenae::detail */",
                      "double big = 1.e5'0; /* catenae::detail */ double other = 2.e5'0;",
                      "char first = u8'a'; /* catenae::detail */ char second = u8'b';",
                      '#if __has_include("catenae/detail/x.h")\n#endif',
                      'const char* const k_said = "the search of catenae/detail/tail.h";',
                      "auto v = catenae_test::detail::step();", "auto v = mine::detail::step();",
                      "auto v = catenae::detailed::step();", "auto v = my_catenae::detail::step();",
                      "catenae::span<const outside::detail::item> items;",
                      "auto v = catenae::narrow<short>(detail::length);",
                      "CATENAE_BEGIN_NAMESPACE_OF_ANOTHER_NAME", "CATENAE_FFT_NAMESPACE", "MY_CATENAE_BEGIN_NAMESPACE"):
            with self.subTest(legal=legal):
                self.assertPasses(self.source(legal))

    def test_a_pages_fenced_code_is_read_as_a_source_is_and_its_prose_is_not(self):
        write(self.root, {"guide/src/page.md": """
            Prose may name catenae::detail::narrow, and `#include "catenae/detail/bits.h"`.

            ```cpp
            #include "catenae/gain.h" /* and not
            catenae::detail */
            auto v = catenae::narrow<short>(1);
            ```

            More prose: catenae:: and detail.

            ```cpp
            #include "catenae/./detail/bits.h"
            auto v = catenae ::
                detail::narrow<short>(1);
            ```

            ```sh
            # a comment of the shell's
            cmake -S . -B build
            ```
            """})
        self.assertRefuses(run("check_detail.py", "--root", str(self.root)),
                           "guide/src/page.md:12: includes a header under catenae/detail/",
                           "guide/src/page.md:13: names catenae::detail", "2 finding(s).")

    def page(self, text: str) -> subprocess.CompletedProcess:
        (self.root / "guide/src").mkdir(parents=True, exist_ok=True)
        (self.root / "guide/src/page.md").write_text(text)
        return run("check_detail.py", "--root", str(self.root))

    def test_a_fence_of_another_language_is_read_a_line_at_a_time(self):
        fence = "```"
        # A glob's "/*" opens no comment in a shell's fence, nor an apostrophe a literal in a text's: each line is
        # read by itself, as it was before a source was read whole.
        for language, lines, found in (
                ("sh", "ls include/*.h\ng++ -DX=catenae::detail::f x.cpp\nls tests/*/x", "4: names catenae::detail"),
                ("cmake", "file(GLOB a include/*.h)\nCATENAE_BEGIN_NAMESPACE\nfile(GLOB b tests/*/x)",
                 "4: opens catenae's namespace with the library's macros"),
                ("text", "it's here\ncatenae::detail::f\nand it's there", "4: names catenae::detail"),
                ("text", 'a "quote\n#include "catenae/./detail/x.h"\nclosed"', "4: includes a header under catenae/detail/"),
                ("sh", 'echo \'#include <catenae/detail/x.h>\' > x.cpp', "3: includes a header under catenae/detail/"),
                ("sh", "ls \\\n  catenae::detail", "4: names catenae::detail"),
                ("SH", "ls include/*.h\ncatenae::detail\nls tests/*/x", "4: names catenae::detail"),
                (" sh", "ls include/*.h\ncatenae::detail\nls tests/*/x", "4: names catenae::detail"),
                ("sh title", "ls include/*.h\ncatenae::detail\nls tests/*/x", "4: names catenae::detail")):
            with self.subTest(language=language, lines=lines):
                self.assertRefuses(self.page(f"Prose.\n{fence}{language}\n{lines}\n{fence}\n"),
                                   f"guide/src/page.md:{found}; use the public headers and names", "1 finding(s).")
        for language, lines in (("sh", "# a comment of the shell's\ncmake -S . -B build"),
                                ("sh", "ls include/catenae/detail/  # catenae/detail/x.h"),
                                ("text", "catenae ::\n    detail"), ("sh", "curl https://example.org/catenae::detail"),
                                ("cmake", "target_include_directories(mine PRIVATE include/catenae/detail)")):
            with self.subTest(language=language, lines=lines):
                self.assertPasses(self.page(f"Prose.\n{fence}{language}\n{lines}\n{fence}\n"))

    def test_a_fence_of_c_or_cpp_or_of_no_language_is_read_whole(self):
        fence = "```"
        across = "auto v = catenae ::\n    detail::narrow<short>(1);"
        for language in ("", "cpp", "c++", "c", "h", "hpp", "cc", "cxx", "CPP", "cpp,ignore", "cpp ignore", " cpp",
                         "cpp{.numberLines}"):
            with self.subTest(language=language):
                self.assertRefuses(self.page(f"Prose.\n{fence}{language}\n{across}\n{fence}\n"),
                                   "guide/src/page.md:3: names catenae::detail", "1 finding(s).")
                self.assertPasses(self.page(f"Prose.\n{fence}{language}\n/* catenae::detail::narrow\n   would not do */\n"
                                            f"int a;\n{fence}\n"))
        # A page that ends inside a fence: what it holds is read, each line by its number.
        for language, found in (("cpp", "4: names catenae::detail"), ("sh", "4: names catenae::detail")):
            with self.subTest(unclosed=language):
                self.assertRefuses(self.page(f"Prose.\n{fence}{language}\nint a;\ncatenae::detail::f();\n"),
                                   f"guide/src/page.md:{found}", "1 finding(s).")
        self.assertRefuses(self.page(f"Prose.\n{fence}cpp\nint a;\n{fence}\nProse.\n{fence}cpp\nint b;\n"
                                     '#include "catenae/./detail/x.h"\n'),
                           "guide/src/page.md:8: includes a header under catenae/detail/", "1 finding(s).")


class Reading(unittest.TestCase):
    """The reading the checks share (scripts/checks_common.py), asked directly."""

    def setUp(self):
        sys.path.insert(0, str(SCRIPTS))
        import checks_common
        self.common = checks_common

    def test_code_is_a_files_text_without_its_comments_literals_and_directives(self):
        for text, code in (("int a = 1'000; // one\n", "int a = 1'000;  \n"),
                           ("double b = 1.e5'0 + 0xF'F; /* two */\n", "double b = 1.e5'0 + 0xF'F;  \n"),
                           ("char c = '\"'; int d = sizeof'\"';\n", "char c =  ; int d = sizeof ;\n"),
                           ("char e = u8'a'; const char* f = \"/*\";\n", "char e = u8 ; const char* f =  ;\n"),
                           ("#define OPEN x\n  %: define OPEN y\nint g;\n", "\n\nint g;\n"),
                           ("int h = a %\n    b;\nint i = j ? k %:: l;\n", "int h = a %\n    b;\nint i = j ? k %:: l;\n"),
                           ("int m = 1 + \\\n    2;\n", "int m = 1 +     2;\n"),
                           ('const char* n = R"x(\n#define\n)x";\n', "const char* n =  ;\n")):
            with self.subTest(text=text):
                self.assertEqual(self.common.code(text), code)
                self.assertEqual(self.common.Source(text).code.text, code)

    def test_an_include_is_read_behind_the_mark_or_the_digraph_and_a_path_by_its_segments(self):
        text = '#include "a.h"\n  %: include <b/./c.h>\n/* d */ # /* e */ include "f\\g.h"\n#include \\\n    "h.h"\n' \
               '// #include "i.h"\n#include_next <j.h>\nconst char* k = R"(\n#include "l.h"\n)";\n#include "m.h" n\n'
        self.assertEqual(self.common.includes(text), ["a.h", "b/./c.h", "f\\g.h", "h.h", "l.h", "m.h"])
        found = [(d.line, d.name, d.path, d.quoted, d.after.strip(), d.digraph, d.in_literal)
                 for d in self.common.Source(text).directives()]
        self.assertEqual(found, [(1, "include", "a.h", True, "", False, False), (2, "include", "b/./c.h", False, "", True, False),
                                 (3, "include", "f\\g.h", True, "", False, False), (4, "include", "h.h", True, "", False, False),
                                 (7, "include_next", "j.h", False, "", False, False), (9, "include", "l.h", True, "", False, True),
                                 (11, "include", "m.h", True, "n", False, False)])
        for written, plain in (("a/./b//c.h", "a/b/c.h"), ("a\\b/../c.h", "a/c.h"), ("../a/../../b.h", "../../b.h"), ("/a/b.h", "a/b.h")):
            with self.subTest(written=written):
                self.assertEqual(self.common.normal(written), plain)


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

    def test_a_path_with_a_segment_to_take_back_and_an_indented_macro_are_read(self):
        outside = "  CATENAE_BEGIN_NAMESPACE\nclass denoise;\n  CATENAE_END_NAMESPACE\n"
        write(self.root, {"include/catenae/fft.h": self.FFT,
                          "src/fft_plan.h": '#include "../include/catenae/./fft.h"\n',
                          "src/handler/denoise.cpp": '#include "../fft_plan.h"\n' + outside,
                          "src/handler/window.cpp": '#include <catenae//fft.h>\n' + outside,
                          "src/handler/gain.cpp": '#include "../../fft_plan.h"\n' + outside})
        self.assertRefuses(run("check_fft_namespace.py", "--root", str(self.root)),
                           "src/handler/denoise.cpp: holds a transform", "src/handler/window.cpp: holds a transform",
                           "2 finding(s).")
        inside = "\tCATENAE_BEGIN_NAMESPACE\nnamespace detail { CATENAE_BEGIN_FFT_NAMESPACE\nclass denoise;\n" \
                 "CATENAE_END_FFT_NAMESPACE }\nCATENAE_END_NAMESPACE\n"
        write(self.root, {"src/handler/denoise.cpp": '#include "../fft_plan.h"\n' + inside,
                          "src/handler/window.cpp": '#include <catenae//fft.h>\n' + inside})
        done = run("check_fft_namespace.py", "--root", str(self.root))
        self.assertPasses(done)
        self.assertIn("3 file(s) hold a transform", done.stdout)

    def test_a_directive_by_the_digraph_and_a_character_behind_a_name_are_read(self):
        opened = "CATENAE_BEGIN_NAMESPACE\n{inside}\nCATENAE_END_NAMESPACE\n"
        write(self.root, {"include/catenae/fft.h": self.FFT})
        # An include by the digraph holds its file to the rule, and a macro its definition names opens nothing.
        for text in ('%:include "catenae/fft.h"\n' + opened.replace("{inside}", "class denoise;"),
                     '  %: include <catenae/./fft.h>\n' + opened.replace("{inside}", "class denoise;"),
                     '#include "catenae/fft.h"\n%:define OPEN CATENAE_BEGIN_FFT_NAMESPACE\n'
                     + opened.replace("{inside}", "class denoise;"),
                     '#include "catenae/fft.h"\n' + opened.replace(
                         "{inside}", "const char* const k_said = sizeof'x' ? \"CATENAE_BEGIN_FFT_NAMESPACE\" : \"\";")):
            with self.subTest(text=text):
                (self.root / "src").mkdir(exist_ok=True)
                (self.root / "src/denoise.cpp").write_text(text)
                self.assertRefuses(run("check_fft_namespace.py", "--root", str(self.root)),
                                   "src/denoise.cpp: holds a transform", "1 finding(s).")
        # A quote behind a name that ends in a letter a to f opens a character, so the macro after it is code.
        for inside in ("int size = sizeof'\"'; CATENAE_BEGIN_FFT_NAMESPACE int other = sizeof'\"'; CATENAE_END_FFT_NAMESPACE",
                       "int value = 0xbad'c0de; CATENAE_BEGIN_FFT_NAMESPACE char quote = '\"'; CATENAE_END_FFT_NAMESPACE"):
            with self.subTest(inside=inside):
                (self.root / "src/denoise.cpp").write_text('#include "catenae/fft.h"\n' + opened.replace("{inside}", inside))
                self.assertPasses(run("check_fft_namespace.py", "--root", str(self.root)))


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



class Ceilings(Tree):
    """A tree's probes are what its workshop.toml's [ceilings] section names: catenae's, or a second
    tree's, its record and page its own."""
    SECOND = """
        [ceilings]
        prefix = "outside"
        root_namespace = "outside_probe"
        libraries = ["outside", "catenae"]
        record = "ceilings.json"
        calls_core = ["trim"]

        [ceilings.probes]
        trim = ["reset", "process"]
    """

    def probes(self, root):
        sys.path.insert(0, str(SCRIPTS))
        import ceilings
        return ceilings.Probes(root)

    def test_catenae_s_probes_are_its_own(self):
        probes = self.probes(SCRIPTS.parent)
        self.assertEqual(probes.prefix, "catenae")
        self.assertEqual(probes.size_probe("key"), "catenae_probe_key")
        self.assertEqual(probes.stack_probe("key"), "catenae_stack_key")
        self.assertEqual(probes.record, SCRIPTS.parent / "bench" / "ceilings.json")
        self.assertIn("version", probes.calls_core)
        recorded = json.loads(probes.record.read_text())
        for key, sets in recorded.items():  # each key's figures, by the probe set they measure
            self.assertTrue(sets, key)
            self.assertLessEqual(set(sets), set(probes.sets), key)

    def test_a_second_tree_names_its_probes_roots_libraries_and_record(self):
        write(self.root, {"workshop.toml": self.SECOND})
        probes = self.probes(self.root)
        self.assertEqual(probes.size_probe("trim"), "outside_probe_trim")
        self.assertEqual(probes.stack_probe("trim"), "outside_stack_trim")
        self.assertEqual(probes.sets, {"trim": ["reset", "process"]})
        self.assertEqual(probes.libraries, ["outside", "catenae"])
        self.assertEqual(probes.record, self.root / "ceilings.json")
        self.assertIsNone(probes.readme)
        root = probes.root_pattern.format(call="process")
        self.assertRegex("_ZN13outside_probe13probe_processEv", root)
        self.assertRegex("probe.cpp:_ZN13outside_probe13probe_processEv", root)
        self.assertNotRegex("_GLOBAL__sub_I__ZN13outside_probe13probe_processEv", root)
        self.assertNotRegex("_ZN14catenae_probe13probe_processEv", root)

    def test_a_tree_with_no_section_or_no_page_is_refused_by_name(self):
        write(self.root, {"workshop.toml": "[tree]\n"})
        proc = run("ceilings.py", "docs", "--root", str(self.root))
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("no [ceilings] section", proc.stderr)
        write(self.root, {"workshop.toml": self.SECOND, "ceilings.json": "{}"})
        proc = run("ceilings.py", "docs", "--root", str(self.root))
        self.assertNotEqual(proc.returncode, 0)
        self.assertIn("names no page for the table", proc.stderr)


class RuntimeDepths(unittest.TestCase):
    """The disassembly's bound for the runtime's routines: sb and sl are core registers, and a
    branch into another routine's body, as libgcc's __gesf2 takes into __cmpsf2's after its first
    instruction, charges that routine from its start."""
    DISASSEMBLY = textwrap.dedent("""
        00008000 <__gesf2>:
            8000:	mov.w	ip, #4294967295
            8004:	b.n	800c <__cmpsf2+0x4>
        00008008 <__cmpsf2>:
            8008:	mov.w	ip, #1
            800c:	str.w	ip, [sp, #-4]!
            8010:	beq.n	8018 <__cmpsf2+0x10>
            8014:	add	sp, #4
            8018:	bx	lr
        00008100 <saver>:
            8100:	stmdb	sp!, {r4, r5, r6, r7, r8, sb, sl, fp, lr}
            8104:	vpush	{d8-d9}
            8108:	vpush	{s20}
            810c:	bl	8000 <__gesf2>
    """)
    SYMBOLS = "00008000 T __gesf2\n00008008 T __cmpsf2\n00008100 T saver\n"

    def test_core_registers_and_a_branch_into_a_body(self):
        sys.path.insert(0, str(SCRIPTS))
        import ceilings
        from unittest import mock

        def run(args, **kwargs):
            out = self.SYMBOLS if args[0].endswith("nm") else self.DISASSEMBLY
            return subprocess.CompletedProcess(args, 0, stdout=out, stderr="")

        with mock.patch.object(ceilings.subprocess, "run", side_effect=run):
            by_name, _ = ceilings.runtime_depths("image")
        self.assertEqual(ceilings.count_regs("r4, sb, sl, fp, lr"), (5, 0))
        self.assertEqual(by_name("__cmpsf2"), 4)
        self.assertEqual(by_name("__gesf2"), 4)
        self.assertEqual(by_name("saver"), 9 * 4 + 2 * 8 + 8 + 4)


class ProseOnly(Tree):
    """ci.yml's first job: a change to prose alone is skipped, anything else runs, and a change
    git cannot list runs."""

    def setUp(self):
        super().setUp()
        sys.path.insert(0, str(SCRIPTS))
        import prose_only
        self.prose = prose_only

    def git(self, *args: str) -> str:
        done = subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", *args], cwd=self.root,
                              capture_output=True, text=True, check=True)
        return done.stdout.strip()

    def commit(self, files: dict[str, str]) -> str:
        write(self.root, files)
        self.git("add", "-A")
        self.git("commit", "-q", "-m", "x")
        return self.git("rev-parse", "HEAD")

    def decide(self, *args: str) -> str:
        done = subprocess.run([sys.executable, str(SCRIPTS / "prose_only.py"), *args], cwd=self.root,
                              capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        return done.stdout.strip()

    def test_the_list_matches_as_github_s_filters_do(self):
        prose = ["PLAN.md", "CLAUDE.md", "NOTICE.md", "STYLE.md", "docs/plan.md", "docs/a/b/c.svg",
                 "guide/src/chain.md", "guide/src/a/b.md"]
        code = ["README.md", "guide/src/figures/steady.svg", "guide/book.toml", "src/wire.cpp",
                "docs", "include/catenae/PLAN.md", "bench/README.md", "PLAN.md.orig"]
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
        for name, title in (("ci.yml", "CI gate"), ("style.yml", "Style gate"), ("docs.yml", "Docs gate")):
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
                which = ("hosted" if key == "hosted" else
                         "measures" if key in ("notebooks", "coverage") else "legs")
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


class CiScope(unittest.TestCase):
    """What a run of ci.yml builds: a pull request's legs at C++17 with the audit level on a few
    and waf on one, a push to main's the same with waf on every hosted leg, the nightly's hosted
    legs at C++20 and 23 and its sweep of the audit level on the rest, and a run on demand the
    kind it names."""

    def setUp(self):
        sys.path.insert(0, str(SCRIPTS))
        import ci_scope
        self.scope = ci_scope

    def run_(self, event: str, like: str = "", code: bool = True, age: float = 3600.0) -> dict:
        out = self.scope.scope(event, like, code, 1_000_000.0 - age, 1_000_000.0)
        return dict(out, matrix=json.loads(out["matrix"]))

    def legs(self, out: dict) -> list[tuple[str, str, str, bool]]:
        return [(leg["compiler"], leg["std"], leg["levels"], leg["waf"]) for leg in out["matrix"]]

    def flags(self, out: dict) -> tuple[str, ...]:
        return tuple(out[k] for k in ("hosted", "legs", "measures", "sweep", "waf"))

    def test_a_pull_request_builds_cxx17_with_audit_on_a_few_and_waf_on_one(self):
        out = self.run_("pull_request")
        self.assertEqual(self.flags(out), ("true", "true", "true", "false", "false"))
        self.assertEqual(self.legs(out), [("gcc", "17", "boundary audit", True),
                                          ("clang", "17", "boundary audit", False),
                                          ("apple", "17", "boundary", False),
                                          ("msvc", "17", "boundary audit", False)])

    def test_a_push_to_main_builds_a_pull_request_s_levels_with_waf_everywhere(self):
        out = self.run_("push")
        self.assertEqual(self.flags(out), ("true", "true", "true", "false", "true"))
        self.assertEqual(self.legs(out), [("gcc", "17", "boundary audit", True),
                                          ("clang", "17", "boundary audit", True),
                                          ("apple", "17", "boundary", True),
                                          ("msvc", "17", "boundary audit", True)])

    def test_the_nightly_builds_the_later_standards_and_sweeps_the_audit_level(self):
        out = self.run_("schedule")
        self.assertEqual(self.flags(out), ("true", "true", "false", "true", "true"))
        self.assertEqual(self.legs(out), [(c, s, "boundary audit", True) for s in ("20", "23")
                                          for c in ("gcc", "clang", "msvc")]
                         + [("apple", "17", "audit", True)])

    def test_msvc_s_waf_builds_the_boundary_level_alone(self):
        def waf(kind: str) -> list[tuple[str, str, str]]:
            return [(leg["compiler"], leg["std"], leg["waf_levels"]) for leg in self.run_(kind)["matrix"]]
        self.assertEqual(waf("push"), [("gcc", "17", "boundary audit"), ("clang", "17", "boundary audit"),
                                       ("apple", "17", "boundary"), ("msvc", "17", "boundary")])
        self.assertEqual(waf("schedule"), [(c, s, "boundary" if c == "msvc" else "boundary audit")
                                           for s in ("20", "23") for c in ("gcc", "clang", "msvc")]
                         + [("apple", "17", "audit")])

    def test_a_push_to_main_compiles_the_sound_card_s_step_once_on_each_system(self):
        def live(kind: str) -> list[str]:
            return [leg["compiler"] for leg in self.run_(kind)["matrix"] if leg["live"]]
        self.assertEqual(live("push"), ["gcc", "apple", "msvc"])
        self.assertEqual(live("pull_request"), [])
        self.assertEqual(live("schedule"), [])
        self.assertEqual({leg["os"] for leg in self.run_("push")["matrix"] if leg["live"]},
                         {"ubuntu-24.04", "macos-latest", "windows-latest"})

    def test_every_hosted_leg_builds_each_level_in_some_run(self):
        for compiler in ("gcc", "clang", "apple", "msvc"):
            with self.subTest(compiler=compiler):
                levels = {level for kind in ("push", "schedule")
                          for leg in self.run_(kind)["matrix"] if leg["compiler"] == compiler
                          and leg["std"] == "17" for level in leg["levels"].split()}
                self.assertEqual(levels, {"boundary", "audit"})

    def test_the_nightly_is_skipped_when_main_has_not_moved_for_a_day(self):
        self.assertEqual(self.run_("schedule", age=25 * 3600)["hosted"], "true")
        stale = self.run_("schedule", age=27 * 3600)
        self.assertEqual((stale["hosted"], stale["legs"]), ("false", "false"))
        out = self.scope.scope("schedule", "", True, None, 1_000_000.0)
        self.assertEqual((out["hosted"], out["legs"]), ("false", "false"))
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
                self.assertEqual((out["hosted"], out["legs"], out["measures"]),
                                 ("false", "false", "false"))

    def test_it_prints_each_output_for_github(self):
        done = subprocess.run([sys.executable, str(SCRIPTS / "ci_scope.py"), "--event", "push",
                               "--code", "true"], capture_output=True, text=True)
        self.assertEqual(done.returncode, 0, done.stderr)
        keys = [line.split("=", 1)[0] for line in done.stdout.splitlines()]
        self.assertEqual(keys, ["hosted", "legs", "measures", "sweep", "waf", "matrix"])


if __name__ == "__main__":
    unittest.main()
