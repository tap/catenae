#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""Three more mutants of the crossover, run by the sketch's own runner (crossover/mutants.py).

    python3 -B audit/mutants.py

Throwaway (docs/sketches/multiband/audit). Two break a sentence of the ramp that the design states;
the third is one the sketch's battery is known to kill, so that a run in which nothing dies shows.
"""
import importlib.util
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("mutants_of_the_crossover", HERE.parent / "crossover" / "mutants.py")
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
