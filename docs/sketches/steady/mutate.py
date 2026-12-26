#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Puts one mistake at a time into the patched headers and says what catches each.

usage: mutate.py PATCHED CONFIG_INCLUDE GTEST_INCLUDE SCRATCH

Each mutant's headers are a copy in SCRATCH. host_check.cpp is compiled over them and run, and the
refusals are compared with refusals_after.txt. A mutant neither notices is SURVIVED, and the script
fails.
"""
import pathlib
import shutil
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent

MUTANTS = [
    ("in place whatever its ports", "steady.h",
     "is_in_place = std::is_same<input_port, output_port>::value;", "is_in_place = true;"),
    ("never in place", "steady.h",
     "is_in_place = std::is_same<input_port, output_port>::value;", "is_in_place = false;"),
    ("not found by the type it holds", "steady.h",
     "struct holds_a<Config, steady<Config>> : std::true_type {};",
     "struct holds_a<Config, steady<Config>> : std::false_type {};"),
    ("made from what converts to a design", "steady.h",
     "detail::is_design_of<D, Config>::value, int> = 0>",
     "std::is_constructible<Config, const D&>::value && "
     "!std::is_same<D, Config>::value, int> = 0>"),
    ("set_design() does nothing", "steady.h", "m_inner.set_design(design);",
     "static_cast<void>(design);"),
    ("one empty base for every steady", "steady.h",
     "detail::held_design<Config, detail::steady_base<Config>>",
     "detail::held_design<Config, detail::steady_base<void>>"),
    ("a holder's name finds no backing", "chain.h",
     "std::is_same<typename View::stage_type, Name>::value || backing_meets<View, Entry>::k_stage;",
     "backing_meets<View, Entry>::k_stage;"),
    ("under a name the stage's type finds none", "chain.h",
     "std::is_same<typename View::stage_type, Name>::value || backing_meets<View, Entry>::k_stage;",
     "std::is_same<typename View::stage_type, Name>::value;"),
    ("the first view handed on, whichever it names", "chain.h",
     "if constexpr (is_view_named<Name, View>::value && List::size == 1) {",
     "if constexpr (is_backing_view<View>::value && List::size == 1) {"),
    ("no view handed on", "chain.h",
     "if constexpr (is_view_named<Name, View>::value && List::size == 1) {",
     "if constexpr (is_view_named<Name, View>::value && List::size == 0) {"),
    ("a named chain's own reset is the chain's", "named.h",
     "std::conditional_t<has_chain_reset<held>::value, named_chain<Name, held>, "
     "named_holder<Name, held>>>;",
     "named_holder<Name, held>>;"),
    ("any holder that is_chain is of has a chain's reset", "named.h",
     "std::conditional_t<has_chain_reset<held>::value,", "std::conditional_t<is_chain<held>::value,"),
    ("a named holder's own list has no name", "named.h",
     "using backings = typename backings_under<Name, held_backings>::type;",
     "using backings = held_backings;"),
    ("a design no stage takes has no message", "chain.h",
     "constexpr bool k_takes = k_is_detected<takes_design_op, std::remove_const_t<T>, Design>;",
     "constexpr bool k_takes = sizeof(T) != 0;"),
    ("a type found two ways is not refused", "chain.h",
     "static_assert(!k_found_two_ways<T, Ts...>,", "static_assert(sizeof...(Ts) != 0,"),
    ("a name puts one entry under it, not each", "stage_traits.h",
     "using type = backing_list<backing_under<Name, Es>...>;", "using type = backing_list<Es...>;"),
]


def run(command):
    return subprocess.run(command, capture_output=True, text=True)


def refusals(tree, config):
    # The cases are compiled over the mutant's headers, whose tests/ is the patched tree's.
    return run([str(HERE / "refusals.sh"), str(tree), config]).stdout


def main():
    patched, config, gtest, scratch = (pathlib.Path(a).resolve() for a in sys.argv[1:5])
    wanted = (HERE / "refusals_after.txt").read_text()
    survived = 0
    for number, (what, header, old, new) in enumerate(MUTANTS, 1):
        tree = scratch / "mutant"
        shutil.rmtree(tree, ignore_errors=True)
        tree.mkdir(parents=True)
        shutil.copytree(patched / "include", tree / "include")
        (tree / "tests").symlink_to(patched / "tests")
        path = tree / "include" / "catenae" / header
        text = path.read_text()
        if text.count(old) != 1:
            sys.exit(f"mutant {number}: its text is found {text.count(old)} times")
        path.write_text(text.replace(old, new))
        caught = []
        binary = tree / "host_check"
        built = run(["g++-13", "-std=c++17", "-O1", "-fno-exceptions", "-fno-rtti",
                     "-ffp-contract=off", "-I", str(tree / "include"), "-I", str(config),
                     "-I", str(patched / "tests/fixtures"), "-I", str(patched / "tests/support"),
                     "-I", str(gtest), str(HERE / "host_check.cpp"), "-o", str(binary),
                     *sys.argv[5:]])
        if built.returncode:
            caught.append("host_check does not compile")
        else:
            ran = run([str(binary)])
            fails = ran.stdout.count("FAIL")
            if ran.returncode < 0:
                caught.append("host_check stops at a check")
            elif fails:
                caught.append(f"host_check: {fails} FAIL")
        got = refusals(tree, str(config))
        changed = [a.split(":")[0] for a, b in zip(got.splitlines(), wanted.splitlines()) if a != b]
        if changed:
            caught.append(f"refusals {', '.join(c.split('_')[0] for c in changed)}")
        verdict = "caught  " if caught else "SURVIVED"
        print(f"{number:2}  {verdict}  {what}: {'; '.join(caught)}", flush=True)
        survived += not caught
    return 1 if survived else 0


if __name__ == "__main__":
    sys.exit(main())
