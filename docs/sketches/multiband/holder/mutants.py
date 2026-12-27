#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The holder's mutants: one thing broken at a time, to see that a test fails.

    python3 holder/mutants.py            run from docs/sketches/multiband
    python3 holder/mutants.py NAME...    only the mutants named

Throwaway (docs/sketches/multiband). It copies the sketch's build files, the seam's sources and
the crossover's part and this one once to a directory under the build directory, and for each mutant below replaces one
piece of text in a copy of that, builds the part's tests there as build.sh builds them (g++, the
boundary level, the host; the programs and the counted rows are left out) and runs them. It then
runs the part's compile-fail cases over the mutated headers. A mutant is killed when the part does not
build, a test fails or a case is no longer refused in its words, and survives when all pass. It
writes what it prints to holder/out/mutants.txt, each killed mutant with the tests that failed,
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

HEADER = "include/sketch/each_band.h"
MULTIBAND = "include/sketch/multiband.h"
SPLITS = "include/sketch/splits_into_bands.h"

# (name, file, the text replaced, what replaces it, what is broken)
MUTANTS = [
    ("gather_from", HEADER, "in.data() + done * k_in_at[k_count] + k_in_at[I];", "in.data() + done * k_in_at[k_count];",
     "every band reads the first band's channels"),
    ("gather_chunk", HEADER, "in.data() + done * k_in_at[k_count] + k_in_at[I];", "in.data() + k_in_at[I];",
     "every chunk reads the first chunk of the call"),
    ("scatter_to", HEADER, "out.data() + done * k_up * k_out_at[k_count] + k_out_at[I];",
     "out.data() + done * k_up * k_out_at[k_count] + k_in_at[I];",
     "a band writes where its input was and not where its output is"),
    ("scatter_ratio", HEADER, "out.data() + done * k_up * k_out_at[k_count] + k_out_at[I];",
     "out.data() + done * k_out_at[k_count] + k_out_at[I];", "the output's place is counted in input frames"),
    ("planar_out_ratio", HEADER, "to = spans_of<k_out_at[I], band_out>(out, done * k_up, made);",
     "to = spans_of<k_out_at[I], band_out>(out, done, made);", "a planar output's place is counted in input frames"),
    ("planar_in_channel", HEADER, "from = spans_of<k_in_at[I], band_in>(in, done, n);",
     "from = spans_of<0, band_in>(in, done, n);", "a planar band reads the first band's spans"),
    ("over_the_out", HEADER, "constexpr bool        over_the_out = !k_planar_in && traits::is_in_place;",
     "constexpr bool        over_the_out = !k_planar_in;", "a band that is not in place is run over its own input"),
    ("widest_input", HEADER, "if (!in_place[b] && k_in_ch[b] > most) {", "if (!in_place[b] && k_in_ch[b] > most && b + 1 < k_count) {",
     "the input's buffer is sized without the last band"),
    ("widest_output", HEADER, "k_planar_out ? 0 : detail::largest_of(k_out_ch);", "k_planar_out ? 0 : k_out_ch[0];",
     "the output's buffer is the first band's width and not the widest's"),
    ("hold_none", HEADER, "if constexpr (held_of(I) != 0) {\n                hold<I>(st, to, made);", "if constexpr (held_of(I) == 1) {\n                hold<I>(st, to, made);",
     "no band waits"),
    ("hold_one_less", HEADER, "return k_latest - k_latency[b];", "return k_latest - k_latency[b] > 0 ? k_latest - k_latency[b] - 1 : 0;",
     "a band waits one frame too few"),
    ("hold_wrap", HEADER, "at = at + 1 == held_of(I) ? 0 : at + 1;", "at = at + 1 >= held_of(I) + 1 ? 0 : at + 1;",
     "a wait's line is a frame longer than it is"),
    ("hold_line", HEADER, "st.lines.values.data() + k_line_at[I];", "st.lines.values.data();",
     "every waiting band shares the first one's line"),
    ("hold_write", HEADER, "st.write.values[k_write_at[I]];", "st.write.values[0];", "every waiting band shares one write position"),
    ("reset_lines", HEADER, "std::fill(st.lines.values.begin(), st.lines.values.end(), out_value{});", "",
     "a reset leaves the waits' lines as they were"),
    ("reset_write", HEADER, "std::fill(st.write.values.begin(), st.write.values.end(), std::uint32_t{0});", "",
     "a reset leaves the waits' positions as they were"),
    ("reset_first_only", HEADER, "reset_from<I + 1>(st, bs...);", "static_cast<void>(st);", "a reset brings the first band alone to rest"),
    ("in_place_total", HEADER, "if (k_in_ch[b] != k_out_ch[b]) {", "if (k_in_at[k_count] != k_out_at[k_count]) {",
     "in place wherever the totals are equal, so a band may write over the next one's input"),
    ("in_place_planar", HEADER, "&& (!k_planar_in || (catenae::stage_traits<Stages>::is_in_place && ...));", ";",
     "a planar holder claims to run in place though a band of it does not"),
    ("exact_first", HEADER, "exact_latency{static_cast<std::uint32_t>(k_latest), 1};", "exact_latency{static_cast<std::uint32_t>(k_latency[0]), 1};",
     "the exact latency is the first band's"),
    ("latency_wait", HEADER, "each[b].nominal += static_cast<float>(held_of(b));", "",
     "the nominal latency does not count the wait, and the deviation reaches the earliest band"),
    ("latency_spread", HEADER, "return {last, widest + (last - first)};", "return {last, widest};",
     "by the caller the deviation does not reach the earliest band"),
    ("latency_widest", HEADER, "widest = each[b].deviation > widest ? each[b].deviation : widest;", "",
     "the deviation is the first band's and not the widest"),
    ("tail_wait", HEADER, "constexpr std::size_t held = k_by_type ? (held_of(I) + k_up - 1) / k_up : 0;",
     "constexpr std::size_t held = 0;", "the tail does not count the frames a wait holds"),
    ("tail_rounding", HEADER, "constexpr std::size_t held = k_by_type ? (held_of(I) + k_up - 1) / k_up : 0;",
     "constexpr std::size_t held = k_by_type ? held_of(I) / k_up : 0;", "the frames a wait holds are rounded down to the input's"),
    ("tail_last", HEADER, "return own + held > rest ? own + held : rest;", "return rest;", "the tail is the last band's"),
    ("residue_last", HEADER, "return catenae::detail::larger_residue(catenae::detail::residue_of(stage<I>()), residue_from<I + 1>());",
     "return residue_from<I + 1>();", "the residue is the last band's"),
    ("quantum", HEADER, "output_quantum = k_up;", "output_quantum = 1;", "the output quantum is 1 at any ratio"),
    ("frames_needed", HEADER, "return (k + k_up - 1) / k_up;", "return k / k_up;", "frames_needed rounds down"),
    ("holds_view", HEADER, "struct holds_view<sketch::each_band<Stages...>> : std::integral_constant<bool, (holds_view<Stages>::value || ...)> {",
     "struct holds_view<sketch::each_band<Stages...>> : std::integral_constant<bool, (holds_view<Stages>::value && ...)> {",
     "it holds a view only where every band does"),
    ("sizes_backwards", HEADER, "backing_sizes_of(stage<I>())...", "backing_sizes_of(stage<k_count - 1 - I>())...", "the backings' sizes are in the reverse order"),
    ("key_check", HEADER, "static_assert(!(catenae::stage_traits<Stages>::has_key || ...),", "static_assert(true,", "a key in a band is not refused in the holder's words"),
    ("control_check", HEADER, "static_assert(!(catenae::stage_traits<Stages>::has_controls || ...),", "static_assert(true,", "a control in a band is not refused in the holder's words"),
    ("const_band", HEADER, "catenae::detail::pack<catenae::held_t<Stages>...> m_stages;", "catenae::detail::pack<Stages...> m_stages;",
     "a band of a const type is not refused as a holder refuses it"),
    ("two_ways", HEADER, "static_assert(!catenae::detail::k_found_two_ways<T, Stages...>,", "static_assert(true,",
     "a type that names one band and that a tap in another holds finds the first"),
    ("more_stages", MULTIBAND, "sizeof...(Stages) != splits_into_bands<Crossover>::value)", "sizeof...(Stages) < splits_into_bands<Crossover>::value)", "a multiband takes more stages than bands"),
    ("fewer_stages", MULTIBAND, "sizeof...(Stages) != splits_into_bands<Crossover>::value)", "sizeof...(Stages) > splits_into_bands<Crossover>::value)", "a multiband takes fewer stages than bands"),
    ("any_first_part", MULTIBAND, "== splits_into_bands<T>::value * k_audio_channels<typename T::input_port>;",
     "% k_audio_channels<typename T::input_port> == 0;",
     "a first part is any stage whose output's width is a multiple of its input's, whether it says it splits or not"),
    ("trait_through_a_name", SPLITS, "struct splits_into_bands<catenae::named<Name, Stage>> : splits_into_bands<Stage> {};",
     "struct splits_into_bands<catenae::named<Name, Stage>> : splits_into_bands<Name> {};", "a crossover with a name is no first part"),
    ("trait_of_a_bank", SPLITS, ": std::integral_constant<std::size_t, Bands> {};\n\n\n} // namespace sketch",
     ": std::integral_constant<std::size_t, 0> {};\n\n\n} // namespace sketch", "a filter bank is no first part"),
    ("maker_key", MULTIBAND, "else if constexpr ((catenae::stage_traits<Stages>::has_key || ...)) {", "else if constexpr (false) {",
     "a key in a band is left to the holder's words"),
    ("maker_control", MULTIBAND, "else if constexpr ((catenae::stage_traits<Stages>::has_controls || ...)) {", "else if constexpr (false) {",
     "a control in a band is left to the holder's words"),
    ("maker_latency", MULTIBAND, "return multiband_refusal::latency;", "return multiband_refusal::none;",
     "a filter in a band is told the holder's remedy and not the maker's"),
    ("maker_format", MULTIBAND, "return multiband_refusal::format;", "return multiband_refusal::none;",
     "a band of another sample format is left to the chain's words"),
    ("maker_layout", MULTIBAND, "return multiband_refusal::layout;", "return multiband_refusal::none;",
     "a planar band is left to the chain's words"),
    ("maker_ratio", MULTIBAND, "return multiband_refusal::ratio;", "return multiband_refusal::none;",
     "bands at unlike ratios are left to the holder's words"),
    ("maker_bursts", MULTIBAND, "return multiband_refusal::bursts;", "return multiband_refusal::none;",
     "a bursting band is left to the holder's words"),
    ("maker_fraction", MULTIBAND, "return multiband_refusal::fraction;", "return multiband_refusal::none;",
     "a band whose exact latency has a fraction is left to the holder's words"),
    ("backed_elsewhere", HEADER, "|| backed == sizeof...(Stages) || backed == index,", "|| true,",
     "a band found by what it holds may stand beside another whose backing has that name"),
    ("maker_silent", MULTIBAND, "return detail::multiband_parts<Align, Crossover, Stages...>::make(crossover, stages...);",
     "return detail::multiband_stages_for<Align, Crossover, Stages...>::make(crossover, stages...);", "the maker refuses and says nothing"),
    ("by_caller_aligned", MULTIBAND, "std::conditional_t<Align == catenae::align::by_type, each_band<Stages...>,", "std::conditional_t<true, each_band<Stages...>,",
     "by the caller the bands are aligned by type"),
    ("band_reads", MULTIBAND, "::stage_traits<Stages>::input_port>\n                                  == Crossover::input_port::channels)", "::stage_traits<Stages>::input_port>\n                                  != 0)", "a band's input width is not compared with the crossover's"),
    ("band_writes", MULTIBAND, "::stage_traits<Stages>::output_port>\n                                  == Crossover::input_port::channels)", "::stage_traits<Stages>::output_port>\n                                  != 0)", "a band's output width is not compared with the crossover's"),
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
    for name in ("include", "src", "crossover", "holder"):
        shutil.copytree(sketch / name, pristine / name, ignore=shutil.ignore_patterns("out"))
    # The copy builds the part's library source and its tests alone: the programs and the counted
    # rows test nothing.
    crossover = pristine / "crossover" / "CMakeLists.txt"
    crossover.write_text("sketch_add_sources(crossover_design.cpp)\n")
    lists = pristine / "holder" / "CMakeLists.txt"
    kept = lists.read_text().replace(" RUN)", ")")
    lists.write_text(re.sub(r"sketch_add_program\(.*\)\n|.*sketch_holder_(sizes|shapes).*\n", "", kept))

    # The copy the mutants are made in, every file written now, so the build sees each as new
    # (shutil.copy keeps a file's mode, which build.sh needs, and not its time).
    if source.exists():
        shutil.rmtree(source)
    shutil.copytree(pristine, source, copy_function=shutil.copy)

    env = dict(os.environ, CATENAE_ROOT=str(root), SKETCH_BUILD=str(work / "build"), CXX="g++", LEVEL="boundary", KEY="host", COMPILERS="g++",
               CATEDYN_ROOT=os.environ.get("CATEDYN_ROOT", str(root.parent / "catedyn")))
    lines = []

    def say(text):
        print(text, flush=True)
        lines.append(text)

    def run():
        done = subprocess.run([str(source / "build.sh"), "holder"], env=env, stdout=subprocess.PIPE,
                              stderr=subprocess.STDOUT, text=True, check=False)
        failed = sorted(set(re.findall(r"^\s*\d+ - holder\.(\S+)", done.stdout, re.M)))
        built = "== holder: test" in done.stdout
        if done.returncode == 0:
            cases = subprocess.run([str(source / "holder" / "compile_fail.sh")], env=env, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, text=True, check=False)
            refused = sorted(set(re.findall(r"FAILED  (\w+):", cases.stdout)))
            return cases.returncode, built, [f"compile_fail/{name}" for name in refused]
        return done.returncode, built, failed

    code, built, failed = run()
    if code != 0:
        sys.exit("mutants.py: the part as it is does not pass its tests in the copy")
    say("The holder's mutants (g++, the boundary level, the host). As it is the part passes its tests.")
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
            say(f"killed    {name}: {what}\n          {len(failed)} tests or cases fail: {', '.join(names)}")
    code, built, failed = run()
    say("")
    say("With the last mutant taken out again the part passes its tests." if code == 0
        else "With the last mutant taken out again the part does NOT pass its tests: the run is not to be trusted.")
    ran = len(wanted) if wanted else len(MUTANTS)
    say(f"{len(survivors)} of the {ran} run survived: {', '.join(survivors)}" if survivors
        else f"none of the {ran} run survived")
    if not wanted:
        out = sketch / "holder" / "out"
        out.mkdir(exist_ok=True)
        (out / "mutants.txt").write_text("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
