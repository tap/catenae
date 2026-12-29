#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The crossover's mutants: one thing broken at a time, to see that a test fails.

    python3 crossover/mutants.py            run from docs/sketches/multiband
    python3 crossover/mutants.py NAME...    only the mutants named

Throwaway (docs/sketches/multiband). It copies the sketch's build files, the seam's sources and
this part once to a directory under the build directory, and for each mutant below replaces one
piece of text in a copy of that, builds the part's tests there as build.sh builds them (g++, the
boundary level, the host; the programs and the counted rows are left out) and runs them. A mutant
is killed when the part does not build or a test fails, and survives when every test passes. It
writes what it prints to crossover/out/mutants.txt, each killed mutant with the tests that failed,
and ends with the survivors.

    SKETCH_BUILD, GTEST_SOURCE, CATENAE_ROOT, JOBS    as build.sh reads them
"""

import os
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

HEADER = "include/sketch/crossover.h"
SUM = "include/sketch/band_sum.h"
DESIGNER = "crossover/crossover_design.cpp"

# (name, file, the text replaced, what replaces it, what is broken)
MUTANTS = [
    ("floor", HEADER, "return word < st.floor[s] ? st.floor[s] : word;", "return word;",
     "the ramp's floor is gone: a word may fall below the lower end of its ramp"),
    ("floor_first_only", HEADER, "return word < st.floor[s] ? st.floor[s] : word;",
     "return s == 0 && word < st.floor[s] ? st.floor[s] : word;", "the floor holds the lowest crossover's word alone"),
    ("longer_length_cut", HEADER, "const std::uint32_t ramp = finite ? asked : 0;",
     "const std::uint32_t ramp = !finite                                    ? 0\n"
     "                                       : st.remaining != 0 && asked > st.remaining ? st.remaining\n"
     "                                                                                 : asked;",
     "a longer length set while a ramp runs is cut to what that ramp had left"),
    ("spec_above_the_highest", HEADER, "crossover_max_frequency = static_cast<S>(0.49);",
     "crossover_max_frequency = catenae::svf_max_frequency<S>;",
     "a corner is taken past 0.49 cycles per sample, to the library's filter's own highest"),
    ("table_above_the_highest", HEADER, "|| g[s] > detail::k_crossover_g_high<S> ||", "|| g[s] > catenae::detail::k_svf_g_high<S> ||",
     "a table's g is taken past the highest corner's"),
    ("sign", HEADER, "                        high = -high;", "                        high = +high;",
     "the high side is not inverted at the orders that invert it (2, 6, 10, 14)"),
    ("allpass_dropped", HEADER, "low            = allpasses<mid + 1, Hi>(w, above, low);",
     "low            = allpasses<mid + 2, Hi>(w, above, low);",
     "the low side misses the first of its compensating all-passes"),
    ("allpass_swapped", HEADER, "high           = allpasses<Lo, mid>(w, below, high);",
     "high           = allpasses<Lo, mid>(w, below, low);",
     "the high side is the low side through the high side's all-passes"),
    ("ramp_a_frame_late", HEADER, "const S word = st.goal[s] - st.step[s] * static_cast<S>(st.remaining);",
     "const S word = st.goal[s] - st.step[s] * static_cast<S>(st.remaining + 1);",
     "every frame of a ramp but its last runs the frame before's words"),
    ("last_frame_derived", HEADER, "for (; frame < frames && st.remaining > 1; ++frame) {",
     "for (; frame < frames && st.remaining > 0; ++frame) {",
     "the ramp's last frame runs in the ramp's loop, its words derived from the goal's g"),
    ("ramp_from_not_finite", HEADER, "const std::uint32_t ramp = finite ? asked : 0;", "const std::uint32_t ramp = asked;",
     "a ramp starts from a word that is not finite"),
    ("ramp_a_frame_long", HEADER, "            st.remaining = ramp;", "            st.remaining = ramp + 1;",
     "a ramp runs a frame longer than its design says, and a length of 0 is a frame"),
    ("ramp_past_the_longest", HEADER,
     "m_design.ramp_frames > crossover_max_ramp_frames ? crossover_max_ramp_frames : m_design.ramp_frames;",
     "m_design.ramp_frames;", "a length past 2^24 written into a design by hand is run"),
    ("step_divisor", HEADER, "st.step[s]  = (goal[s] - now) / static_cast<S>(ramp);",
     "st.step[s]  = (goal[s] - now) / static_cast<S>(ramp + 1);", "a ramp's step is the distance over one frame more"),
    ("start_from_goal", HEADER, "                from[s] = word_at(st, s);", "                from[s] = st.goal[s];",
     "a design set while a ramp runs is ramped to from the old goal, not from the last frame's words"),
    ("one_k", HEADER, "                return plan_k<T>(Order, i);", "                return plan_k<T>(Order, i - i);",
     "every second-order section has the first pair's k"),
    ("equal_neighbours", HEADER, "|| (s > 0 && !(g[s - 1] < g[s]))) {", "|| (s > 0 && g[s - 1] > g[s])) {",
     "two crossovers whose g is one word are accepted"),
    ("path_misses_the_first_split", HEADER, "crossover_pairs_real_poles, 0, bands - 1);",
     "crossover_pairs_real_poles, 1, bands - 1);", "the longest path is counted without the lowest crossover"),
    ("ramp_channel", HEADER, "kernel::frame(w, st.ic[c], from[frame * Ch + c], to + frame * Bands * Ch + c, Ch);",
     "kernel::frame(w, st.ic[0], from[frame * Ch + c], to + frame * Bands * Ch + c, Ch);",
     "a ramp's frames run every channel through the first channel's memory"),
    ("reset_keeps_memory", HEADER, "            st.remaining = 0;\n            st.ic        = {};",
     "            st.remaining = 0;", "the moving form's reset leaves its memory as it was"),
    ("first_section_nodes", HEADER, "T           low   = side<false, 1>(w[mid], at, first.low);",
     "T           low   = side<false, 1>(w[mid], at, first.high);",
     "the low side's later sections are fed the first section's high node"),
    ("ramp_above_most", HEADER, "            if (frames > crossover_max_ramp_frames) {",
     "            if (frames > crossover_max_ramp_frames + 1) {", "a ramp one frame above the most is made"),
    ("table_above_most", HEADER, "catenae::check_always(frames <= crossover_max_ramp_frames,",
     "catenae::check_always(frames <= crossover_max_ramp_frames + 1,", "a table's ramp one frame above the most is taken"),
    ("spec_length_lost", HEADER, "return ramped_crossover_design{*made, frames};",
     "return ramped_crossover_design{*made, 0};", "a design made from a spec jumps, whatever length was written"),
    ("table_length_lost", HEADER, "return ramped_crossover_design{filter_type::from_table(g, numbers), frames};",
     "return ramped_crossover_design{filter_type::from_table(g, numbers), 0};",
     "a design made from a table jumps, whatever length was written"),
    ("sum_misses_a_band", SUM, "for (std::size_t b = 1; b < Bands; ++b) {", "for (std::size_t b = 2; b < Bands; ++b) {",
     "the band sum leaves band 1 out"),
    ("latency_misses_a_split", DESIGNER,
     "                for (std::size_t s = 0; s < splits; ++s) {\n                    delay += allpass_delay(",
     "                for (std::size_t s = 1; s < splits; ++s) {\n                    delay += allpass_delay(",
     "the latency leaves the lowest crossover's all-pass out"),
    ("deviation_without_nyquist", DESIGNER,
     "R       worst   = magnitude(sum_delay(g, splits, R{0}, true, order) - nominal);", "R       worst   = R{0};",
     "the latency's deviation is not taken at Nyquist"),
    ("tail_halved", DESIGNER, "                return whole + 2 * count;", "                return whole / 2;",
     "the tails are half what the bound gives"),
    ("tail_of_the_last_band", DESIGNER, "exact               = e > exact ? e : exact;", "exact               = e;",
     "the exact tail is the highest band's, not the longest"),
    ("practical_of_the_last_band", DESIGNER, "practical           = q > practical ? q : practical;",
     "practical           = q;", "the practical tail is the highest band's, not the longest"),
    ("residue_too_small", DESIGNER, "const R level                 = held * std::numeric_limits<R>::min();",
     "const R level                 = held * std::numeric_limits<R>::min() / static_cast<R>(1000);",
     "the residue is a thousandth of the bound"),
    ("growth_scale_lost", DESIGNER, "                        lifted += k_step_nepers<R>;\n", "",
     "the tail's bound forgets what it took its scale down by"),
    ("residue_of_the_last_section", DESIGNER, "sum += s.held * gain_of(most, slope);",
     "sum = i == count ? s.held * gain_of(most, slope) : sum;",
     "the residue is what the last section of a band's path holds, not every section's"),
    ("pair_without_skew", DESIGNER, "const R    skew    = disc < R{0} ? R{2} * h : static_cast<R>(4) * a2;", "const R    skew    = R{0} * h;",
     "a transition's powers are taken as its poles', with nothing for what its states share"),
]
# The designer's first: they build in seconds.
MUTANTS.sort(key=lambda m: 0 if m[1] == DESIGNER else 1)
MUTANTS += [
    ("first_split_alone", HEADER, "if (!detail::same_words(st.goal, m_design.filter.g())) {",
     "if (!detail::same_words(std::array<S, 1>{st.goal[0]}, std::array<S, 1>{m_design.filter.g()[0]})) {",
     "a design whose first crossover has not moved starts no ramp, whatever the others did"),
    ("tree_middle", HEADER, "return lo + (hi - lo - 1) / 2;", "return lo + (hi - lo) / 2;",
     "the tree splits at the upper middle crossover, not the lower"),
]


def main():
    sketch = pathlib.Path(__file__).resolve().parent.parent
    root = pathlib.Path(os.environ.get("CATENAE_ROOT", sketch.parent.parent.parent))
    build = pathlib.Path(os.environ.get("SKETCH_BUILD", pathlib.Path(tempfile.gettempdir()) / "catenae-sketch-multiband"))
    work = build / "mutants"
    source = work / "source"
    wanted = sys.argv[1:]
    unknown = [name for name in wanted if name not in [m[0] for m in MUTANTS]]
    if unknown:
        sys.exit(f"mutants.py: no mutant named {', '.join(unknown)}")

    # The sketch's build files, the seam's sources and this part, copied once as they are now: every
    # mutant starts from that copy, whatever is edited in the sketch while this runs.
    pristine = work / "pristine"
    if pristine.exists():
        shutil.rmtree(pristine)
    pristine.mkdir(parents=True)
    for name in ("CMakeLists.txt", "build.sh"):
        shutil.copy2(sketch / name, pristine / name)
    for name in ("include", "src", "crossover"):
        shutil.copytree(sketch / name, pristine / name, ignore=shutil.ignore_patterns("out"))
    # The copy builds the part's library source and its tests alone: the programs and the counted
    # rows test nothing.
    lists = pristine / "crossover" / "CMakeLists.txt"
    kept = lists.read_text()
    kept = kept[: kept.index(")", kept.index("sketch_add_tests(")) + 1] + "\n"
    lists.write_text(kept)

    # The copy the mutants are made in, every file written now, so the build sees each as new
    # (shutil.copy keeps a file's mode, which build.sh needs, and not its time).
    if source.exists():
        shutil.rmtree(source)
    shutil.copytree(pristine, source, copy_function=shutil.copy)

    env = dict(os.environ, CATENAE_ROOT=str(root), SKETCH_BUILD=str(work / "build"), CXX="g++", LEVEL="boundary", KEY="host")
    lines = []

    def say(text):
        print(text, flush=True)
        lines.append(text)

    def run():
        done = subprocess.run([str(source / "build.sh"), "crossover"], env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, check=False)
        failed = sorted(set(re.findall(r"^\s*\d+ - crossover\.(\S+)", done.stdout, re.M)))
        built = "== crossover: test" in done.stdout
        return done.returncode, built, failed

    code, built, failed = run()
    if code != 0:
        sys.exit("mutants.py: the part as it is does not pass its tests in the copy")
    say("The crossover's mutants (g++, the boundary level, the host). As it is the part passes its tests.")
    say("")
    survivors = []
    for name, file, old, new, what in MUTANTS:
        if wanted and name not in wanted:
            continue
        path = source / file
        text = (pristine / file).read_text()
        if text.count(old) != 1:
            sys.exit(f"mutants.py: {name}: its text is in {file} {text.count(old)} times, not once")
        path.write_text(text.replace(old, new))
        code, built, failed = run()
        # The file as it was, written again: a file restored with its old time would leave the
        # mutant's objects newer than it, and the next build would keep them.
        path.write_text(text)
        if code == 0:
            survivors.append(name)
            say(f"SURVIVED  {name}: {what}")
        elif not built:
            say(f"killed    {name}: {what}\n          the part does not build")
        else:
            names = sorted(set(re.sub(r"<<type>>|/\d+", "", f) for f in failed))
            say(f"killed    {name}: {what}\n          {len(failed)} tests fail: {', '.join(names)}")
    code, built, failed = run()
    say("")
    say("With the last mutant taken out again the part passes its tests." if code == 0
        else "With the last mutant taken out again the part does NOT pass its tests: the run is not to be trusted.")
    ran = len(wanted) if wanted else len(MUTANTS)
    say(f"{len(survivors)} of the {ran} run survived: {', '.join(survivors)}" if survivors
        else f"none of the {ran} run survived")
    if not wanted:
        out = sketch / "crossover" / "out"
        out.mkdir(exist_ok=True)
        (out / "mutants.txt").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
