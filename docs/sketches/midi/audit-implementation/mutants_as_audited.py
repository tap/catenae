#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The lead's mutants for the audit of the MIDI implementation.

Throwaway evidence for docs/audits/2026-12-22-midi-implementation.md: not library code.
This is the runner as audited: it runs over the tree at 4d50f86e, and `mutants.py` beside it over the corrected one.

Each mutant is one change of one line of the library, made in a copy. The battery's own test
source is built over the copy and run. A mutant that the battery passes is printed as SURVIVES,
with what `lead_check` (or, for the C ABI, `capi_counts`) prints over the library and over the
mutant, so that it is seen to change behaviour. The mutants named "control" are ones the battery
is known to catch: they show the runner can fail.

    cmake -S . -B build-midi -DCMAKE_BUILD_TYPE=Release
    cmake --build build-midi --target catenae_tests_midi catenae_c catenae_capi_tests
    cmake -S . -B build-audit-midi -DCMAKE_BUILD_TYPE=Release -DCATENAE_CHECKS=audit
    cmake --build build-audit-midi --target catenae_tests_midi
    python3 docs/sketches/midi/audit-implementation/mutants.py            # every mutant
    python3 docs/sketches/midi/audit-implementation/mutants.py play_ capi_ # those whose name begins so

Nothing in the repository is written: the copies and objects go under build-midi/audit-implementation.
"""

import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
HERE = pathlib.Path(__file__).resolve().parent
BUILD = {"boundary": ROOT / "build-midi", "audit": ROOT / "build-audit-midi"}
WORK = BUILD["boundary"] / "audit-implementation"
CXX = ["g++", "-O1", "-DNDEBUG", "-std=c++17", "-fno-exceptions", "-fno-rtti", "-ffp-contract=off"]

PLAY = "include/catenae/play.h"
MIDI_H = "include/catenae/midi.h"
MIDI = "src/midi.cpp"
CAPI = "capi/catenae_c_definitions.h"
BUILT = set()  # the levels lead_check is built at over the library, in this run

# name, file, the text as it is, the text of the mutant, the test source, the level, the witness.
MUTANTS = [
    # A call of no frames (the audit's finding 2).
    ("play_none_publishes_nothing", PLAY,
     "const std::uint32_t   first    = clock.begin(*src.clock_state, ticks);",
     "const std::uint32_t   first    = frames != 0 ? clock.begin(*src.clock_state, ticks) : "
     "src.clock_state->next_frame;",
     "tests/test_play.cpp", "boundary", ["zero_frame"]),
    ("play_none_applies_nothing", PLAY, "for (;;) {", "for (; frames != 0;) {",
     "tests/test_play.cpp", "boundary", ["zero_frame"]),
    # The entry's audit check (finding 3).
    ("play_no_overlap_check", PLAY, "(check_audit(out_v::apart(", "(check_audit(true || out_v::apart(",
     "tests/test_play.cpp", "audit", ["overlap_whole"]),
    ("play_control_late_counted_twice", PLAY, "src.late += late ? 1u : 0u;", "src.late += late ? 2u : 0u;",
     "tests/test_play.cpp", "boundary", None),
    # The parser (finding 4).
    ("parser_system_common_keeps_the_part", MIDI, "st.gathered = 0u;\n        switch (byte) {",
     "switch (byte) {", "tests/test_midi.cpp", "boundary", ["parse", "90", "3C", "F1", "05"]),
    ("parser_f9_fd_as_statuses", MIDI, "if (byte >= 0xF8u) {",
     "if (byte >= 0xF8u && byte != 0xF9u && byte != 0xFDu) {",
     "tests/test_midi.cpp", "boundary", ["parse", "90", "3C", "64", "F9", "3E", "5A"]),
    ("parser_long_sysex_cut_is_complete", MIDI,
     "send_sysex(st, group, st.sysex_started != 0u ? 3u : 0u, p);",
     "send_sysex(st, group, st.sysex_started != 0u && byte == 0xF7u ? 3u : 0u, p);",
     "tests/test_midi.cpp", "boundary",
     ["parse", "F0", "01", "02", "03", "04", "05", "06", "07", "90", "3C", "64"]),
    ("parser_f3_runs", MIDI, "if (sys) {\n            st.status = 0u;",
     "if (sys && st.status != 0xF3u) {\n            st.status = 0u;",
     "tests/test_midi.cpp", "boundary", ["parse", "F3", "05", "06"]),
    ("parser_tune_request_loses_its_group", MIDI, "p.add(0x10000000u | group | (0xF6u << 16u), 0u);",
     "p.add(0x10000000u | (0xF6u << 16u), 0u);", "tests/test_midi.cpp", "boundary", ["parse", "F6"]),
    ("parser_control_no_running_status", MIDI, "st.gathered = 0u;\n        if (sys) {",
     "st.gathered = 0u;\n        st.status   = 0u;\n        if (sys) {", "tests/test_midi.cpp", "boundary", None),
    # The translation (finding 5).
    ("translator_note_off_by_a_shift", MIDI,
     "out = message(head | (0x8u << 20u) | (d0 << 8u), min_center_max(d1, 7u, 16u) << 16u);",
     "out = message(head | (0x8u << 20u) | (d0 << 8u), (d1 << 9u) << 16u);",
     "tests/test_midi.cpp", "boundary", ["translate", "80", "3C", "7F"]),
    ("translator_other_types_two_words", MIDI, "out = in;\n        return true;",
     "out = packet{{in.words[0], in.words[1], 0u, 0u}};\n        return true;",
     "tests/test_midi.cpp", "boundary", ["packet", "D0100000", "11111111", "22222222", "33333333"]),
    ("translator_nrpn_null_function_sent", MIDI, "(ch.param_msb == 0x7Fu && ch.param_lsb == 0x7Fu)",
     "(ch.param_kind == 1u && ch.param_msb == 0x7Fu && ch.param_lsb == 0x7Fu)",
     "tests/test_midi.cpp", "boundary", ["translate", "B0", "63", "7F", "62", "7F", "06", "05", "26", "00"]),
    ("translator_zero_extension_at_msb_0_only", MIDI, "ch.param_kind == 1u && ch.param_lsb < 32u;",
     "ch.param_kind == 1u && ch.param_msb == 0u && ch.param_lsb < 32u;",
     "tests/test_midi.cpp", "boundary", ["translate", "B0", "65", "3D", "64", "00", "06", "7F", "26", "7F"]),
    ("scaling_short_branch_repeats_nothing", MIDI_H, "repeat >>= repeat_bits - scale_bits;", "repeat = 0u;",
     "tests/test_midi.cpp", "boundary", ["scale", "7F", "7", "13"]),
    ("translator_control_velocity_0_is_0", MIDI, "message(head | (0x8u << 20u) | (d0 << 8u), 0x80000000u)",
     "message(head | (0x8u << 20u) | (d0 << 8u), 0u)", "tests/test_midi.cpp", "boundary", None),
    # The C ABI's two counts (finding 6).
    ("capi_late_reads_0", CAPI, "*count = Late ? st->late :", "*count = Late ? 0u :", "capi", "boundary", "capi"),
    ("capi_counts_exchanged", CAPI, "*count = Late ? st->late : catenae::midi_queue<Capacity>{}.dropped(st->queue);",
     "*count = Late ? catenae::midi_queue<Capacity>{}.dropped(st->queue) : st->late;", "capi", "boundary", "capi"),
    ("capi_late_never_added", CAPI, "st->late += src.late;", "static_cast<void>(src.late);", "capi", "boundary",
     "capi"),
    ("capi_control_latency_one_short", CAPI, "if (frames > st->clock.latency_frames) {",
     "if (frames >= st->clock.latency_frames) {", "capi", "boundary", None),
]


def run(command, **kw):
    return subprocess.run([str(c) for c in command], capture_output=True, text=True, **kw)


def must(command, **kw):
    done = run(command, **kw)
    if done.returncode != 0:
        sys.exit("failed: " + " ".join(str(c) for c in command) + "\n" + done.stdout + done.stderr)
    return done


def includes(level, overlay=None):
    b = BUILD[level]
    first = ["-I", overlay] if overlay else []
    return first + ["-I", ROOT / "tests/support", "-I", ROOT / "tests/fixtures", "-I", ROOT / "examples",
                    "-I", b / "generated/include", "-I", ROOT / "include",
                    "-isystem", b / "_deps/googletest-src/googletest/include"]


def link_test(level, objects, out):
    b = BUILD[level]
    helpers = [b / "CMakeFiles/catenae_test_support.dir/tests/support/catenae_test/floating_point.cpp.o",
               b / "CMakeFiles/catenae_check_trap.dir/tests/support/catenae_test/check_trap.cpp.o"]
    must(CXX + objects + helpers + ["-o", out, b / "libcatenae.a", b / "lib/libgtest_main.a", b / "libcatenae.a",
                                    b / "lib/libgtest.a", "-lpthread"])


def lead_check(level, out, overlay=None, objects=()):
    """lead_check.cpp over the library, or over a mutant's copy."""
    b = BUILD[level]
    first = ["-I", overlay] if overlay else []
    must(CXX + first + ["-I", ROOT / "include", "-I", b / "generated/include", "-I", ROOT / "tests/fixtures",
                        HERE / "lead_check.cpp"] + list(objects) + [b / "libcatenae.a", "-o", out])


def tail(done):
    lines = [line.strip() for line in (done.stdout + done.stderr).splitlines() if line.strip()]
    failed = [line.split(" (")[0] for line in lines if line.startswith("[  FAILED  ]")]
    passed = [line for line in lines if line.startswith("[  PASSED  ]")]
    if failed:
        return f"{len(failed)} failed, the first {failed[0]}"
    return (passed or lines or ["(no output)"])[-1]


def mutate(name, file, old, new):
    text = (ROOT / file).read_text()
    if text.count(old) != 1:
        sys.exit(f"{name}: the text to change is found {text.count(old)} times in {file}")
    return text.replace(old, new)


def capi_library(directory, definitions):
    """The midi_voice section built over `definitions`, as a library that is loaded first."""
    b = BUILD["boundary"]
    directory.mkdir(parents=True, exist_ok=True)
    (directory / "catenae_c_definitions.h").write_text(definitions)
    (directory / "midi_voice.cpp").write_text((ROOT / "capi/midi_voice.cpp").read_text())
    out = directory / "section.so"
    must(CXX + ["-fPIC", "-shared", "-Dcatenae_c_EXPORTS", "-I", directory, "-I", ROOT / "capi", "-I", ROOT / "examples",
                "-I", b / "generated/include", "-I", ROOT / "include", directory / "midi_voice.cpp",
                ROOT / "src/midi.cpp", ROOT / "src/frame_clock.cpp", "-o", out])
    return out


def capi_counts():
    b = BUILD["boundary"]
    out = WORK / "capi_counts"
    must(["gcc", "-std=c11", "-O1", "-Wall", "-Wextra", "-I", ROOT / "capi", "-I", b / "capi",
          "-I", b / "generated/include", HERE / "capi_counts.c", "-o", out, "-L", b / "capi", "-lcatenae_c",
          f"-Wl,-rpath,{b / 'capi'}"])
    return out


def one(name, file, old, new, test, level, witness):
    work = WORK / name
    work.mkdir(parents=True, exist_ok=True)
    text = mutate(name, file, old, new)
    b = BUILD[level]
    if test == "capi":
        section = capi_library(work, text)
        done = run([BUILD["boundary"] / "capi/catenae_capi_tests", "--gtest_brief=1"], env={"LD_PRELOAD": str(section)})
        verdict = "SURVIVES" if done.returncode == 0 else "killed"
        print(f"{name} ({file}), tests/capi/test_capi.cpp: {tail(done)} -> {verdict}")
        if witness and verdict == "SURVIVES":
            counts = capi_counts()
            print("    library: " + " | ".join(run([counts]).stdout.split("\n")[:-1]))
            print("    mutant : " + " | ".join(run([counts], env={"LD_PRELOAD": str(section)}).stdout.split("\n")[:-1]))
        return verdict
    overlay, objects = None, []
    if file.startswith("include/"):
        overlay = work / "include"
        target = overlay / pathlib.Path(file).relative_to("include")
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text)
        if file == MIDI_H:  # the compiled core uses the header too
            must(CXX + ["-I", overlay, "-I", ROOT / "include", "-I", b / "generated/include", "-c", ROOT / MIDI,
                        "-o", work / "midi.o"])
            objects = [work / "midi.o"]
    else:
        source = work / pathlib.Path(file).name
        source.write_text(text)
        must(CXX + ["-I", ROOT / "include", "-I", b / "generated/include", "-c", source, "-o", work / "source.o"])
        objects = [work / "source.o"]
    test_object = work / "test.o"
    must(CXX + ["-DCATENAE_TEST_THREADS"] + includes(level, overlay) + ["-c", ROOT / test, "-o", test_object])
    link_test(level, [test_object] + objects, work / "tests")
    done = run([work / "tests", "--gtest_brief=1"])
    verdict = "SURVIVES" if done.returncode == 0 else "killed"
    print(f"{name} ({file}), {test} at {level}: {tail(done)} -> {verdict}")
    if witness and verdict == "SURVIVES":
        base = WORK / f"lead_check_{level}"
        if level not in BUILT:
            lead_check(level, base)
            BUILT.add(level)
        lead_check(level, work / "lead_check", overlay, objects)
        print("    library: " + " | ".join(run([base] + witness).stdout.strip().split("\n")))
        print("    mutant : " + " | ".join(run([work / "lead_check"] + witness).stdout.strip().split("\n")))
    return verdict


def main():
    wanted = sys.argv[1:]
    WORK.mkdir(parents=True, exist_ok=True)
    survived = 0
    ran = 0
    for mutant in MUTANTS:
        if wanted and not any(mutant[0].startswith(w) for w in wanted):
            continue
        ran += 1
        survived += one(*mutant) == "SURVIVES"
    print(f"{ran} mutants, {survived} survive")


if __name__ == "__main__":
    main()
