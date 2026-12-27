#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Three more mutants of the crossover, run by the audited sketch's own runner (as_audited/crossover/mutants.py).

    python3 -B audit/mutants.py

Throwaway (docs/sketches/multiband/audit). Two break a sentence of the ramp that the design states;
the third is one the sketch's battery is known to kill, so that a run in which nothing dies shows.

The runner takes the sketch's CMakeLists.txt and build.sh from the directory that holds crossover/. as_audited/
keeps the two in project/, since the sketch's own build takes every directory of the sketch that holds a
CMakeLists.txt for a part. So the audited sketch is laid out as it was under SKETCH_BUILD, and run from there.

    SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as the runner reads them; CATENAE_ROOT is this checkout
"""
import importlib.util
import os
import pathlib
import shutil
import sys
import tempfile

HERE = pathlib.Path(__file__).resolve().parent
AUDITED = HERE.parent / "as_audited"
os.environ.setdefault("CATENAE_ROOT", str(HERE.parents[3]))
laid = pathlib.Path(os.environ.get("SKETCH_BUILD", pathlib.Path(tempfile.gettempdir()) / "catenae-audit-multiband")) / "as_audited"
shutil.rmtree(laid, ignore_errors=True)
shutil.copytree(AUDITED, laid)
for name in ("CMakeLists.txt", "build.sh"):
    shutil.copy2(AUDITED / "project" / name, laid / name)

spec = importlib.util.spec_from_file_location("mutants_of_the_crossover", laid / "crossover" / "mutants.py")
runner = importlib.util.module_from_spec(spec)
spec.loader.exec_module(runner)

runner.MUTANTS = [
    ("floor_first_only", runner.HEADER, "return word < st.floor[s] ? st.floor[s] : word;",
     "return s == 0 && word < st.floor[s] ? st.floor[s] : word;",
     "the ramp's floor is held at the lowest crossover alone"),
    ("longer_length_cut", runner.HEADER, "const std::uint32_t ramp = finite ? asked : 0;",
     "const std::uint32_t ramp = !finite ? 0 : st.remaining != 0 && asked > st.remaining ? st.remaining : asked;",
     "a longer length set while a ramp runs is cut to what that ramp has left"),
    ("ramp_a_frame_long", runner.HEADER, "            st.remaining = ramp;", "            st.remaining = ramp + 1;",
     "a ramp runs a frame longer than its design says"),
]
sys.argv = [sys.argv[0]] + [mutant[0] for mutant in runner.MUTANTS]  # named, so nothing is written to crossover/out
runner.main()
