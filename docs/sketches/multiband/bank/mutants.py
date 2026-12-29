#!/usr/bin/env python3
# Copyright 2026 Timothy Place
"""The bank's mutants: one fault at a time in the bank's headers and designer, and whether the
part's tests find it.

    bank/mutants.py [-B DIR] [--out FILE] [--merge] [NAME...]

It copies the sketch to DIR/mutants/sketch (DIR is build.sh's: SKETCH_BUILD, or
${TMPDIR:-/tmp}/catenae-sketch-multiband), and for each mutant below puts one fault into the copy,
runs the copy's `./build.sh bank` over this checkout of catenae in a tree of its own
(DIR/mutants/trees) and records what happened: the tests that failed, that it no longer compiles,
or that it survived. The slow tests (SLOW, below) run only where no other found the fault, so a line
that names quick ones does not say that no slow one would have found it. The unmutated copy runs first and must pass. Nothing here is written to but
FILE, bank/out/mutants.txt by default, by a run of them all; a run of some with --merge puts their
lines into FILE in place of the ones it had and counts the whole again. A mutant whose text is no
longer in its file stops the run.

It runs on the host with g++ at the boundary level, built at -O1, which compiles
in a sixth of the time -O3 takes and computes the same words, contraction being off: a fault the
audit level alone would find (a check of the library's own promise) is not among the mutants.
"""

import argparse
import os
import pathlib
import shutil
import subprocess
import sys

HERE = pathlib.Path(__file__).resolve().parent.parent
BANK = "include/sketch/filter_bank.h"
METER = "include/sketch/band_meter.h"
DESIGNER = "bank/filter_bank_design.cpp"

# The tests that take a second or more, run where the others found nothing.
SLOW = ("compile_fail|link_gate|butterworth_band_pass|closed_form|latency_spans|tails_cover|designer_makes|"
        "pink_noise|white_noise|quiet_tone|long_time_constant|stops_short|sharpest_section_holds")

# name, file, the text as written, the fault, what the fault is
MUTANTS = [
    # --- what the verification found ---------------------------------------------------------------
    ("refused_table_written", BANK, "const detail::bank_outcome judged = table_type::designed(spec, nullptr, numbers);",
     "const detail::bank_outcome judged = table_type::designed(spec, table.data(), numbers);",
     "from_spec(spec, table) writes the caller's table before the spec is judged whole"),
    ("viewed_table_unchecked", BANK, "ok = ok && detail::band_section_accepted(table[i]);",
     "ok = ok && (section_count > 60 || detail::band_section_accepted(table[i]));",
     "from_table() takes any table of more than 60 sections, the ones a design views"),
    ("viewed_table_checked_in_part", BANK, "ok = ok && detail::band_section_accepted(table[i]);",
     "ok = ok && (i >= 60 || detail::band_section_accepted(table[i]));",
     "from_table() checks a table's first 60 sections alone"),
    # --- the designer --------------------------------------------------------------------------
    ("edges_centre_not_the_edges_mean", DESIGNER, "out.g0       = std::sqrt(t1 * t2);", "out.g0       = g_of(centre);",
     "by its edges, a band is centred on its list's centre and not on its warped edges' mean"),
    ("edges_width_not_warped", DESIGNER, "out.d        = (t2 - t1) / out.g0;", "out.d        = R{1} / q;",
     "by its edges, a band's width is 1 / Q and not its warped edges' difference"),
    ("edges_arithmetic_not_geometric", DESIGNER, "const R root  = std::sqrt(R{1} + h * h);", "const R root  = R{1};",
     "the edges are centre / (1 + h) and centre (1 + h)"),
    ("centre_width_halved", DESIGNER, "out.d  = R{1} / q;", "out.d  = R{1} / (q + q);",
     "by its centre, a band is half as wide"),
    ("refusal_names_band_0", DESIGNER, "return {false, why, b};", "return {false, why, 0};",
     "a refused spec names band 0, whichever was refused"),
    ("pair_damping_halved", DESIGNER, "const R k = -R{2} * upper.re / radius;", "const R k = -upper.re / radius;",
     "a pair's sections have half their damping"),
    ("upper_section_mix", DESIGNER, "|| !section_of(band.g0 * radius, k, band.d / radius, out[at + 1])) {",
     "|| !section_of(band.g0 * radius, k, band.d * radius, out[at + 1])) {",
     "a pair's upper section takes the lower section's mix"),
    ("pair_sections_swapped", DESIGNER,
     "if (!section_of(band.g0 / radius, k, band.d * radius, out[at])\n"
     "                        || !section_of(band.g0 * radius, k, band.d / radius, out[at + 1])) {",
     "if (!section_of(band.g0 / radius, k, band.d * radius, out[at + 1])\n"
     "                        || !section_of(band.g0 * radius, k, band.d / radius, out[at])) {",
     "a pair's upper section comes first"),
    ("real_pole_mix", DESIGNER, "if (!section_of(band.g0, band.d, band.d, out[at])) {",
     "if (!section_of(band.g0, band.d, R{1}, out[at])) {", "the real pole's section has a mix of 1"),
    ("latency_is_the_longest", DESIGNER,
     "numbers.nominal_latency       = static_cast<float>((least + greatest) / R{2});",
     "numbers.nominal_latency       = static_cast<float>(greatest);", "the stated latency is the longest delay"),
    ("deviation_halved", DESIGNER,
     "numbers.latency_deviation     = static_cast<float>((greatest - least) / R{2});",
     "numbers.latency_deviation     = static_cast<float>((greatest - least) / R{4});",
     "the stated deviation is half what the delays span"),
    ("latency_without_the_edges", DESIGNER, "for (const R w : {band.g0, band.g0 / reach, band.g0 * reach}) {",
     "for (const R w : {band.g0}) {", "a band's delay is not taken at its two edges, where the scan stops short"),
    ("latency_without_the_scan", DESIGNER, "for (std::size_t i = 1; i < k_delay_steps; ++i) {",
     "for (std::size_t i = k_delay_steps; i < k_delay_steps; ++i) {",
     "a band's delay is taken at its centre and its edges alone, not between them"),
    ("practical_tail_the_last_band", DESIGNER, "practical = tails.practical > practical ? tails.practical : practical;",
     "practical = tails.practical;", "the practical tail is the last band's, the fastest"),
    ("exact_tail_the_last_band", DESIGNER, "exact     = tails.exact > exact ? tails.exact : exact;",
     "exact     = tails.exact;", "the exact tail is the last band's"),
    ("practical_tail_one_section", DESIGNER,
     "out.practical = sum(out.practical, held(one->practical_tail_frames()));",
     "out.practical = held(one->practical_tail_frames());", "a band's practical tail is its last section's alone"),
    ("residue_zero", DESIGNER, "numbers.flush_residue = units * std::numeric_limits<float>::min();",
     "numbers.flush_residue = 0.0f;", "a float bank states no residue"),
    ("coefficient_float_linear", DESIGNER, "return -std::expm1(-1.0f / frames);", "return 1.0f / frames;",
     "a float meter's coefficient is 1 / T"),
    ("coefficient_double_linear", DESIGNER, "return -std::expm1(-1.0 / frames);", "return 1.0 / frames;",
     "a double meter's coefficient is 1 / T"),
    # --- the bank ------------------------------------------------------------------------------
    ("output_by_channel_then_band", BANK, "to[f * (Bands * Ch) + b * Ch + c] = band_frame(",
     "to[f * (Bands * Ch) + c * Bands + b] = band_frame(",
     "band b's channel c is written at c * Bands + b"),
    ("mix_dropped", BANK, "x                        = w.m1 * two_pole_tick(", "x                        = two_pole_tick(",
     "a section's mix is not applied"),
    ("low_node", BANK, "ic[s], x).band;", "ic[s], x).low;", "a section is read at its low-pass node"),
    ("bank_set_design_ignored", BANK,
     "/// calls only; it cannot fail.\n        constexpr void set_design(const design_type& design) noexcept {\n"
     "            m_design = design;",
     "/// calls only; it cannot fail.\n        constexpr void set_design(const design_type& design) noexcept {\n"
     "            static_cast<void>(design);",
     "the static form's set_design() does nothing"),
    ("memory_not_kept", BANK, "memory[b][c] = ic;", "static_cast<void>(memory);",
     "a call's memory is not written back to the state"),
    ("by_value_to_256_bytes", BANK, "sizeof(table_type) <= catenae::max_configuration_bytes;",
     "sizeof(table_type) <= 256;", "a design is held by value to 256 bytes"),
    ("by_value_to_1024_bytes", BANK, "sizeof(table_type) <= catenae::max_configuration_bytes;",
     "sizeof(table_type) <= 1024;", "a design is held by value to 1024 bytes"),
    ("table_checks_first_section", BANK, "ok = ok && detail::band_section_accepted(table[i]);",
     "ok = ok && detail::band_section_accepted(table[0]);", "from_table() checks the first section alone"),
    ("table_takes_any_pair", BANK,
     "return band_word_near(s.a1, derived[0]) && band_word_near(s.a2, derived[1])\n"
     "                   && catenae::detail::svf_damped(s.g, s.k, s.a1, s.a2);",
     "static_cast<void>(derived);\n            return catenae::detail::svf_damped(s.g, s.k, s.a1, s.a2);",
     "from_table() takes held words that are not their row's"),
    ("table_takes_any_k", BANK,
     "|| s.k < catenae::detail::k_svf_k_low<T> || s.k > catenae::detail::k_svf_k_high<T>) {", ") {",
     "from_table() takes a damping outside the kernel's bounds"),
    ("table_takes_any_numbers", BANK, "bool ok = detail::bank_numbers_accepted(numbers);", "bool ok = true;",
     "from_table() takes any numbers"),
    ("refused_band_none", BANK, "return outcome.made ? Bands : outcome.band;",
     "static_cast<void>(outcome);\n            return Bands;",
     "refused_band() says no band was refused"),
    ("exact_latency_claimed", BANK, "static constexpr bool        has_exact_latency = false;",
     "static constexpr bool        has_exact_latency = true; ", "the bank claims an exact latency"),
    ("in_place_claimed", BANK, "static constexpr bool        is_in_place       = false;",
     "static constexpr bool        is_in_place       = true; ", "the bank claims to run in place"),
    # --- the held edge -------------------------------------------------------------------------
    ("edge_not_held", DESIGNER, "const R high = asked < held ? asked : held;", "const R high = asked;",
     "an upper edge past 0.49 of the rate is taken as it was asked"),
    ("edge_held_lower", BANK, "static_cast<typename catenae::svf_spec<S>::real>(0.49);",
     "static_cast<typename catenae::svf_spec<S>::real>(0.48);", "the upper edge is held at 0.48 of the rate"),
    ("held_centre_taken", DESIGNER, "if (!finite(low) || low < low_bound || !(centre < held)) {",
     "if (!finite(low) || low < low_bound) {", "a band whose centre is past the held edge is not refused for it"),
    # --- the ramping form ----------------------------------------------------------------------
    ("ramp_set_design_ignored", BANK,
     "/// alone is refused by the design's own words.\n"
     "        constexpr void set_design(const design_type& design) noexcept {\n            m_design = design;",
     "/// alone is refused by the design's own words.\n"
     "        constexpr void set_design(const design_type& design) noexcept {\n            static_cast<void>(design);",
     "the ramping form's set_design() does nothing"),
    ("ramp_a_frame_longer", BANK, "const std::size_t before_last = st.remaining - 1;",
     "const std::size_t before_last = st.remaining;", "a ramp's last frame is not a frame at rest"),
    ("ramp_counts_the_buffer", BANK, "st.remaining -= static_cast<std::uint32_t>(moving);",
     "st.remaining -= 1;", "a call takes one frame off the count, however many it ran"),
    ("ramp_starts_a_frame_late", BANK, "--left;", "left -= f == 0 ? 0u : 1u;", "a ramp's first frame runs the words the last frame ran"),
    ("ramp_moves_k_for_m1", BANK, "return {s.g, s.k, s.m1};", "return {s.g, s.k, s.k};",
     "the mix a ramp moves is the damping"),
    ("ramp_notices_the_first_section", BANK, "if (!detail::band_same_words(st.ramp[i].goal, detail::band_moving(rows[i]))) {",
     "if (i == 0 && !detail::band_same_words(st.ramp[i].goal, detail::band_moving(rows[i]))) {",
     "a new design is noticed by its first section alone"),
    ("ramp_notices_two_words", BANK, "for (std::size_t i = 0; i < 3; ++i) {\n                bits_type x{};",
     "for (std::size_t i = 0; i < 2; ++i) {\n                bits_type x{};", "a new design is noticed by g and k alone"),
    ("ramp_from_the_goal", BANK, "const std::array<S, 3> now = detail::band_word_at(r, st.remaining);",
     "const std::array<S, 3> now = r.goal;", "a design set in the middle of a ramp starts from the last one's goal"),
    ("ramp_steps_backward", BANK, "r.step[w] = (r.goal[w] - now[w]) / static_cast<S>(length);",
     "r.step[w] = (now[w] - r.goal[w]) / static_cast<S>(length);", "a ramp goes away from its goal"),
    ("ramp_floor_the_goal", BANK, "r.floor[w] = now[w] < r.goal[w] ? now[w] : r.goal[w];", "r.floor[w] = r.goal[w];",
     "a rising word is not below its goal, so it jumps"),
    ("ramp_floor_missing", BANK, "word[1]                 = word[1] < r.floor[1] ? r.floor[1] : word[1];", "",
     "a ramp's k has no lower end"),
    ("ramp_floor_missing_g", BANK, "word[0]                 = word[0] < r.floor[0] ? r.floor[0] : word[0];", "",
     "a ramp's g has no lower end"),
    ("ramp_derives_from_the_goal", BANK, "derived = two_pole_derived(w[0], w[1]);",
     "derived = two_pole_derived(r[s].goal[0], r[s].goal[1]);", "a ramp frame's a1 and a2 are the goal's"),
    ("ramp_past_the_longest", BANK,
     "m_design.ramp_frames > filter_bank_max_ramp_frames ? filter_bank_max_ramp_frames : m_design.ramp_frames;",
     "m_design.ramp_frames;", "a length past 2^24 written by hand is run"),
    ("ramp_length_unchecked_by_value", BANK,
     "if constexpr (holds_by_value) {\n                if (frames > filter_bank_max_ramp_frames) {",
     "if constexpr (holds_by_value) {\n                if (frames > 0xfffffffeu) {",
     "from_spec(spec, ramp_frames) takes a length past 2^24"),
    ("ramp_length_unchecked_over_a_table", BANK,
     "if constexpr (!holds_by_value) {\n                if (frames > filter_bank_max_ramp_frames) {",
     "if constexpr (!holds_by_value) {\n                if (frames > 0xfffffffeu) {",
     "from_spec(spec, table, ramp_frames) takes a length past 2^24"),
    ("ramp_length_unchecked_by_from_table", BANK,
     "catenae::check_always(frames <= filter_bank_max_ramp_frames, catenae::check::table_rejected);",
     "static_cast<void>(frames);", "from_table() takes a length past 2^24"),
    ("ramp_zero_does_not_jump", BANK, "bool jump = length == 0;", "bool jump = false;", "a length of 0 is divided by"),
    ("ramp_from_a_word_not_finite", BANK, "jump = jump || !catenae::detail::svf_finite(word);",
     "static_cast<void>(word);", "a ramp starts from a word that is not finite"),
    ("ramp_reset_keeps_the_memory", BANK, "settle(st);\n            st.ic = {};", "settle(st);",
     "reset() leaves the memory as it was"),
    ("ramp_reset_keeps_the_count", BANK, "st.remaining = 0;\n        }", "}", "reset() and a jump leave a ramp running"),
    ("ramp_output_by_channel_then_band", BANK, "to[f * (Bands * Ch) + b * Ch + c] = detail::band_frame(",
     "to[f * (Bands * Ch) + c * Bands + b] = detail::band_frame(",
     "a ramp's band b's channel c is written at c * Bands + b"),
    ("ramp_memory_not_kept", BANK, "st.ic[b] = ic;", "static_cast<void>(ic);",
     "a ramp's memory is not written back to the state"),
    ("ramp_starts_in_an_empty_call", BANK, "if (frames == 0) {\n                return 0;\n            }\n", "",
     "a call of no frame starts a ramp"),
    ("with_ramp_frames_writes_0", BANK, "constexpr ramped_filter_bank_design with_ramp_frames(std::uint32_t value) "
     "const noexcept {\n            return ramped_filter_bank_design{filter, value};",
     "constexpr ramped_filter_bank_design with_ramp_frames(std::uint32_t value) "
     "const noexcept {\n            return ramped_filter_bank_design{filter, value - value};",
     "with_ramp_frames() writes 0"),
    # --- the meter -----------------------------------------------------------------------------
    ("level_never_falls", METER, "m += (y * y - m) * a;", "m += (y * y) * a;", "a level is a running sum"),
    ("level_of_the_value", METER, "m += (y * y - m) * a;", "m += (y - m) * a;", "a level is the mean and not the mean square"),
    ("no_floor", METER, "level = level < std::numeric_limits<S>::min() ? S{} : level;", "level = level < S{} ? S{} : level;",
     "a subnormal level is kept"),
    ("floor_at_the_call_s_end", METER, "st.level[b * Ch + c] = m;",
     "st.level[b * Ch + c] = m < std::numeric_limits<S>::min() ? S{} : m;",
     "a subnormal level becomes 0 at the end of every piece, so where the caller's calls end, too"),
    ("results_not_counted", METER, "++st.ready;", "static_cast<void>(st.ready);", "results_ready() does not move"),
    ("no_split_at_the_hop", METER,
     "const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;",
     "const std::size_t n = frames - done;", "a call is not cut at the hop"),
    ("fast_is_250_ms", METER, "static_cast<R>(rate) * static_cast<R>(0.125);", "static_cast<R>(rate) * static_cast<R>(0.25);",
     "time weighting F is 250 ms"),
    ("summed_is_the_last_channel", METER, "sum += st.level[b * Ch + c];", "sum = st.level[b * Ch + c];",
     "a summed result is the last channel's level"),
    ("decibels_doubled", METER, "return catenae::detail::power_db(static_cast<reading_type>(mean_square));",
     "return catenae::detail::power_db(static_cast<reading_type>(mean_square)) * reading_type{2};",
     "decibels() is 20 log10 of a mean square"),
    ("meter_set_design_ignored", METER, "m_design = design;", "static_cast<void>(design);",
     "the meter's set_design() does nothing"),
    ("meter_memory_not_kept", METER, "st.bank.ic[b][c]     = ic;", "static_cast<void>(st.bank);",
     "a call's filter memory is not written back"),
    ("levels_from_channel_0", METER, "S                             m  = st.level[b * Ch + c];",
     "S                             m  = st.level[b * Ch];", "every channel's level starts from channel 0's"),
    ("time_constant_under_a_frame", METER, "if (frames < 1 || frames > longest_time_constant_frames) {",
     "if (frames < 0 || frames > longest_time_constant_frames) {",
     "a time constant under a frame is taken"),
    ("time_constant_any_sign", METER, "if (!catenae::detail::svf_finite(frames) || !(frames > 0)) {",
     "if (!catenae::detail::svf_finite(frames)) {", "a time constant of 0 or below is not an invalid argument"),
    ("time_constant_of_any_length", METER, "if (frames < 1 || frames > longest_time_constant_frames) {",
     "if (frames < 1) {", "a time constant past the format's longest is taken where its coefficient is"),
    ("coefficient_to_the_smallest_normal", METER, "return a >= k_meter_least_coefficient<T> && a <= k_meter_largest_coefficient<T>;",
     "return a >= std::numeric_limits<T>::min() && a <= k_meter_largest_coefficient<T>;",
     "a coefficient is accepted down to the format's smallest normal value"),
    ("coefficient_to_one", METER, "return a >= k_meter_least_coefficient<T> && a <= k_meter_largest_coefficient<T>;",
     "return a >= k_meter_least_coefficient<T> && a <= T{1};",
     "a coefficient above the shortest time constant's is accepted, to 1"),
    ("longest_is_sixteen_times_longer", METER,
     "static_cast<T>(std::uint64_t{1} << static_cast<unsigned>(std::numeric_limits<T>::digits - 4));",
     "static_cast<T>(std::uint64_t{1} << static_cast<unsigned>(std::numeric_limits<T>::digits));",
     "the longest time constant is 2^digits frames"),
    ("parts_take_any_coefficient", METER,
     "catenae::check_always(detail::meter_coefficient_accepted(coefficient), catenae::check::table_rejected);",
     "static_cast<void>(detail::meter_coefficient_accepted(coefficient));", "from_table() takes any coefficient"),
]


def run(copy, trees, root):
    env = dict(os.environ, CATENAE_ROOT=str(root), LEVEL="boundary", KEY="host", CXX="g++", TYPE="Debug", CXXFLAGS="-O1")
    env.pop("RECORD", None)
    env.pop("STRICT", None)
    env["TESTS"] = "0"

    def step(*command):
        done = subprocess.run(command, env=env, cwd=copy, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True, errors="replace")
        return done.returncode, done.stdout

    tree = step(str(copy / "build.sh"), "-B", str(trees), "-t")[1].strip()
    whole = (str(copy / "build.sh"), "-B", str(trees), "bank")
    tests = ("ctest", "--test-dir", tree, "-L", "^bank$", "-j", str(os.cpu_count() or 4), "--no-tests=error")
    image = ("cmake", "--build", tree, "--target", "sketch_bank_tests")
    built = os.path.exists(os.path.join(tree, "build.ninja")) or os.path.exists(os.path.join(tree, "Makefile"))
    # The test image alone, then its quick tests, then the rest of the part and the slow ones.
    for command in (image if built else whole, (*tests, "-E", SLOW), whole, (*tests, "-R", SLOW)):
        code, output = step(*command)
        if code != 0:
            break
    return code, output


def verdict(code, output):
    if code == 0:
        return "SURVIVED"
    failed = []
    for line in output.splitlines():
        line = line.strip()
        if line.endswith("(Failed)") or line.endswith("(Timeout)") or line.endswith("(Subprocess aborted)"):
            name = line.split(" - ", 1)[-1].rsplit(" (", 1)[0]
            failed.append(name.replace("<<type>>", ""))
    if failed:
        names = sorted(set(failed))
        shown = ", ".join(names[:4]) + (", and %d more" % (len(names) - 4) if len(names) > 4 else "")
        return "killed by %d test(s): %s" % (len(failed), shown)
    # A mutant that only trips a warning of its own (a variable it left unused) was not judged by
    # any test: it is written again, not counted.
    for line in output.splitlines():
        if "error:" in line and "[-Werror=" in line:
            return "NOT JUDGED: the mutant does not compile under the sketch's warnings (" \
                + line.split("error:", 1)[-1].strip()[:90] + ")"
    for line in output.splitlines():
        if "static assertion failed" in line:
            return "killed: it does not compile (" + line.split("static assertion failed: ", 1)[-1].strip()[:90] + ")"
    for line in output.splitlines():
        if "error:" in line:
            return "killed: it does not compile (" + line.split("error:", 1)[-1].strip()[:90] + ")"
    return "killed: the build failed"


def summary(lines):
    """How many of the lines' mutants were killed, and the names of the ones that were not."""
    names = {word: [line.split(" (", 1)[0] for line in lines if "): " + word in line] for word in ("SURVIVED", "NOT JUDGED")}
    survived, unjudged = names["SURVIVED"], names["NOT JUDGED"]
    return ("%d mutants, %d killed, %d survived%s, %d not judged%s"
            % (len(lines), len(lines) - len(survived) - len(unjudged), len(survived),
               ": " + ", ".join(survived) if survived else "", len(unjudged),
               ": " + ", ".join(unjudged) if unjudged else ""))


def write(record, known, kept):
    """The record, in the list's order: the unmutated copy, each mutant judged, and the count."""
    lines = [kept[name] for name in known if name in kept]
    record.write_text("\n".join(["unmutated: passes"] + lines + [summary(lines)]) + "\n")


def main():
    default = os.environ.get("SKETCH_BUILD") or os.path.join(os.environ.get("TMPDIR", "/tmp"), "catenae-sketch-multiband")
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-B", dest="build", default=default)
    parser.add_argument("--out", default=str(HERE / "bank" / "out" / "mutants.txt"))
    parser.add_argument("names", nargs="*")
    parser.add_argument("--merge", action="store_true", help="record the named ones into FILE beside its others")
    args = parser.parse_args()
    record = pathlib.Path(args.out)
    kept = {}
    if args.merge and record.exists():
        kept = {line.split(" (", 1)[0]: line for line in record.read_text().splitlines()[1:-1]}

    known = [m[0] for m in MUTANTS]
    if len(set(known)) != len(known):
        sys.exit("mutants.py: a name is used twice")
    for name in args.names:
        if name not in known:
            sys.exit("mutants.py: no mutant '%s'" % name)
    chosen = [m for m in MUTANTS if not args.names or m[0] in args.names]

    work = pathlib.Path(args.build) / "mutants"
    copy = work / "sketch"
    trees = work / "trees"
    if copy.exists():
        shutil.rmtree(copy)
    work.mkdir(parents=True, exist_ok=True)
    shutil.copytree(HERE, copy, ignore=shutil.ignore_patterns("out", "__pycache__"))
    root = HERE.parent.parent.parent
    originals = {path: (copy / path).read_text() for path in (BANK, METER, DESIGNER)}
    # A copy keeps its files' times, and the trees may hold objects of a run that was stopped inside
    # a mutant: each file a mutant can change is written anew, so the build reads it again.
    for path, original in originals.items():
        (copy / path).write_text(original)

    code, output = run(copy, trees, root)
    if code != 0:
        sys.stdout.write(output)
        sys.exit("mutants.py: the unmutated copy does not pass")
    print("unmutated: passes", flush=True)
    for name, path, text, fault, what in chosen:
        for other, original in originals.items():
            (copy / other).write_text(original)
        if originals[path].count(text) != 1:
            sys.exit("mutants.py: '%s' is in %s %d times, not once" % (name, path, originals[path].count(text)))
        (copy / path).write_text(originals[path].replace(text, fault))
        code, output = run(copy, trees, root)
        line = "%s (%s: %s): %s" % (name, path, what, verdict(code, output))
        print(line, flush=True)
        kept[name] = line
        if not args.names or args.merge:
            write(record, known, kept)
    print(summary([kept[name] for name in known if name in kept]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
