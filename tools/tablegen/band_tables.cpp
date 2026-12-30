/// @file band_tables.cpp
/// @brief The bands' table generator (PLAN.md 3.3, 12): writes a crossover's and a filter bank's words
/// and numbers as constants, so that an image whose design is a table runs no designer.
//
// Copyright 2026 Timothy Place
//
//   catenae_tablegen_bands CROSSOVER_HEADER BANK_HEADER
//
// writes examples/three_bands_tables.h, the design of three bands of LR4 in float that cross at 250
// Hz and 4 kHz at 48 kHz, as crossover_design<float, 3, 4>::from_table() takes it, and the same in
// Q4.27; and examples/third_octaves_tables.h, the 31 third-octave bands from 20 Hz to 20 kHz at 48
// kHz, three sections each, in float, as filter_bank_design<float, 31, 3>::from_table() takes it.
// Each is to be the same text on every host. The crossover's two parts come to that by two ways:
//
//   - The words, each crossover's g = tan(pi f), are this directory's own tan_pi (cx_math.h) in
//     double, which calls no C library maths, rounded to float. The generator refuses a corner whose
//     tangent is too near halfway between two floats for that to be the correctly rounded one.
//   - The numbers, the latency, the tails and the residue, are the library's own designer's,
//     from_spec(), linked from the core. It works in float over the C library's tanf, whose last bit
//     no host promises, and a last bit of g moves the latency's, the deviation's and the residue's.
//     So it is asked at the corner nearest f whose g on this host is the table's: f itself where
//     tanf rounds correctly there, a float or two away where it does not. The numbers are functions
//     of the words alone, so what it reports there is the table's. Past tanf, the three floats are
//     arithmetic and square roots, which IEEE 754 fixes. The two tails go through log1pf, expf and
//     logf as well, and are whole frames, rounded up, which takes in those functions' last bits
//     where a tail is not at an edge of a frame, as neither is here.
//
// In Q4.27 the library's designer works in float over the words, so the two parts are the same two:
// each g is the float table's rounded to its word, Q5.26, and the numbers are that designer's at the
// corners above, whose float g is the table's.
//
// The bank's words are each more than a tangent, so:
//
//   - g, k and m1 and the latency are the library's double designer's of the float spec, rounded to
//     float: its error, and what the C library's last bits do to it, are some 2^-49 of a word, and the
//     generator refuses a word within 2^-44 of halfway between two floats. a1 and a2 are then derived
//     from the float g and k as the library derives them, by arithmetic alone.
//   - The tails and the residue are bounds that differ in a float design and a double one, so they are
//     the float designer's, which this host's tanf can move by a frame, taken up to a whole thousand
//     frames and to a power of two; one within 16 frames of a thousand, or a residue within a
//     thousandth of a power of two, is refused.
//
// CTest runs it on the hosted Linux legs and fails when a committed header is not what it writes
// (tablegen.ThreeBandsTablesAreTheGeneratorsOutput, tablegen.ThirdOctavesTablesAreTheGeneratorsOutput).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "catenae/bands.h"
#include "catenae/crossover_design.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/filter_bank_design.h"
#include "catenae/sample_format.h"
#include "cx_math.h"

namespace {

    constexpr std::size_t k_bands = 3;
    constexpr std::size_t k_order = 4;
    constexpr float       k_rate  = 48000.0f;

    using design       = catenae::crossover_design<float, k_bands, k_order>;
    using spec_type    = design::spec_type;
    using fixed_design = catenae::crossover_design<catenae::q4_27, k_bands, k_order>;

    /// The corners in hertz, as the header's spec writes them.
    constexpr std::array<float, k_bands - 1> k_hertz = {250.0f, 4000.0f};

    /// tan(pi f) correctly rounded to float, or false where tan_pi's own error could decide the
    /// rounding: it is a few last bits of a double, and 2^-48 is sixteen of them.
    bool rounded_tangent(float f, float& g) {
        const double t      = catenae_tablegen::cx::tan_pi(static_cast<double>(f));
        const double margin = t * 0x1p-48;
        g                   = static_cast<float>(t);
        return !(static_cast<float>(t - margin) < static_cast<float>(t + margin));
    }


    /// Moves `f` to the nearest corner at which the library's designer, over this host's tanf, holds
    /// `g`, or returns false where none is within four floats.
    bool corner_of(float g, float& f) {
        using one  = catenae::crossover_design<float, 2, k_order>;
        float up   = f;
        float down = f;
        for (int away = 0; away <= 4; ++away) {
            for (const float corner : {up, down}) {
                const auto made = one::from_spec(one::spec_type{}.with_frequency({corner}));
                if (made && std::memcmp(&made->g()[0], &g, sizeof g) == 0) {
                    f = corner;
                    return true;
                }
            }
            up   = std::nextafter(up, 1.0f);
            down = std::nextafter(down, 0.0f);
        }
        return false;
    }


    /// A float as a hexadecimal literal: every bit, and the suffix.
    std::string literal(float v) {
        char text[64];
        std::snprintf(text, sizeof text, "%af", static_cast<double>(v));
        return text;
    }


    /// A value a line, each with what it is, the comments aligned as clang-format aligns them.
    struct entry {
        std::string value;
        std::string what;
    };

    std::string lines(const std::vector<entry>& entries) {
        std::size_t widest = 0;
        for (const entry& e : entries) {
            widest = std::max(widest, e.value.size());
        }
        std::string s;
        for (const entry& e : entries) {
            s += "        " + e.value + "," + std::string(widest - e.value.size() + 1, ' ') + "// " + e.what + "\n";
        }
        return s;
    }

    const char* const k_head = R"(/// @file three_bands_tables.h
/// @brief A crossover as a table in ROM: three bands of LR4 that cross at 250 Hz and 4 kHz at 48
/// kHz, in float and in Q4.27, and its numbers. Generated by tools/tablegen, never edited by hand.
//
// Copyright 2026 Timothy Place
//
// Generated by tools/tablegen/band_tables.cpp; regenerate with
//   catenae_tablegen_bands examples/three_bands_tables.h examples/third_octaves_tables.h
//
// Each crossover's g is the tangent of its corner, tan(pi f), correctly rounded to float by the
// generator's own arithmetic, and the numbers are what the library's designer reports of those
// words, crossover_design<float, 3, 4>::from_spec(). Each float is in hexadecimal, so every bit is
// written. A host whose tanf rounds another way makes a design a last bit from this one of the
// same spec. In Q4.27 each g is the float one rounded to its word, Q5.26, and the numbers are what
// that format's designer reports of the words. from_table() derives the other words and checks them
// as it compiles, so nothing here runs a designer: an image whose crossovers are all tables links no
// software double and no libm.

#ifndef CATENAE_EXAMPLES_THREE_BANDS_TABLES_H
#define CATENAE_EXAMPLES_THREE_BANDS_TABLES_H

#include <array>
#include <cstdint>

#include "catenae/crossover_design.h"
#include "catenae/sample_format.h"
#include "catenae/svf_design.h"

namespace example {

    /// What the table is made from: three bands that cross at 250 Hz and 4 kHz, at 48 kHz.
    inline constexpr auto three_bands_spec =
        catenae::crossover_spec<float, 3>{}.with_frequency({250.0f / 48000.0f, 4000.0f / 48000.0f});

    /// Each crossover's `g`, ascending.
    inline constexpr std::array<float, 2> three_bands_g = {{
)";

    const char* const k_middle = R"(    }};

    /// What a stage of the table reports, in frames but for the residue.
    inline constexpr catenae::svf_numbers three_bands_numbers = {
)";

    const char* const k_tail = R"(    };

    /// The static form's design, checked as it compiles.
    inline constexpr auto three_bands_design =
        catenae::crossover_design<float, 3, 4>::from_table(three_bands_g, three_bands_numbers);

    /// The moving form's, reached over 480 frames, 10 ms: the same words and the same numbers.
    inline constexpr auto three_bands_ramped =
        catenae::ramped_crossover_design<float, 3, 4>::from_table(three_bands_g, three_bands_numbers, 480);

    /// The same spec in Q4.27, whose frequencies are in float too.
    inline constexpr auto three_bands_spec_q4_27 =
        catenae::crossover_spec<catenae::q4_27, 3>{}.with_frequency(three_bands_spec.frequency);

    /// Each crossover's `g` as its word, Q5.26, ascending.
    inline constexpr std::array<std::int32_t, 2> three_bands_g_q4_27 = {{
)";

    const char* const k_middle_q4_27 = R"(    }};

    /// What a stage of those words reports, in frames but for the residue.
    inline constexpr catenae::svf_numbers three_bands_numbers_q4_27 = {
)";

    const char* const k_tail_q4_27 = R"(    };

    /// The static form's design in Q4.27, checked as it compiles.
    inline constexpr auto three_bands_design_q4_27 =
        catenae::crossover_design<catenae::q4_27, 3, 4>::from_table(three_bands_g_q4_27, three_bands_numbers_q4_27);

    /// The moving form's in Q4.27, reached over 480 frames.
    inline constexpr auto three_bands_ramped_q4_27 = catenae::ramped_crossover_design<catenae::q4_27, 3, 4>::from_table(
        three_bands_g_q4_27, three_bands_numbers_q4_27, 480);

} // namespace example

#endif // CATENAE_EXAMPLES_THREE_BANDS_TABLES_H
)";

    /// The numbers a crossover reports, a value a line.
    std::string lines(const catenae::svf_numbers& numbers) {
        return lines({{literal(numbers.nominal_latency), "the latency at DC"},
                      {literal(numbers.latency_deviation), "the largest departure from it"},
                      {std::to_string(numbers.tail_frames), "the exact tail"},
                      {std::to_string(numbers.practical_tail_frames), "the practical tail"},
                      {literal(numbers.flush_residue), "the residue after the exact tail"}});
    }

    /// The crossover's header, or false.
    bool crossover_text(std::string& text) {
        spec_type       spec{};
        design::gs_type g{};
        for (std::size_t s = 0; s < k_hertz.size(); ++s) {
            spec.frequency[s] = k_hertz[s] / k_rate;
            if (!rounded_tangent(spec.frequency[s], g[s])) {
                std::fprintf(stderr, "catenae_tablegen_bands: a corner's tangent is too near halfway to be rounded\n");
                return false;
            }
            if (!corner_of(g[s], spec.frequency[s])) {
                std::fprintf(stderr, "catenae_tablegen_bands: no corner has the table's tangent by this host's tanf\n");
                return false;
            }
        }
        const auto made  = design::from_spec(spec); // its words are the table's, by corner_of
        const auto fixed = fixed_design::from_spec(fixed_design::spec_type{}.with_frequency(spec.frequency));
        if (!made || !fixed) {
            std::fprintf(stderr, "catenae_tablegen_bands: the crossover was refused\n");
            return false;
        }
        const fixed_design::gs_type words = fixed->g();
        for (std::size_t s = 0; s < words.size(); ++s) {
            const double word = std::nearbyint(static_cast<double>(g[s]) * 0x1p26); // a tie to the even one
            if (static_cast<double>(words[s]) < word || static_cast<double>(words[s]) > word) {
                std::fprintf(stderr, "catenae_tablegen_bands: a word is not its float's nearest\n");
                return false;
            }
        }
        text = std::string(k_head) + lines({{literal(g[0]), "at 250 Hz"}, {literal(g[1]), "at 4 kHz"}}) + k_middle
               + lines(made->numbers()) + k_tail
               + lines({{std::to_string(words[0]), "at 250 Hz"}, {std::to_string(words[1]), "at 4 kHz"}})
               + k_middle_q4_27 + lines(fixed->numbers()) + k_tail_q4_27;
        return true;
    }

    // --- The filter bank ---------------------------------------------------------------------------

    constexpr std::size_t k_thirds   = 31;
    constexpr std::size_t k_sections = 3;

    /// The third-octave bands from 20 Hz to 20 kHz at 48 kHz, as the header's spec writes them.
    constexpr auto k_third_octaves =
        *catenae::at_rate<float>(*catenae::standard_bands<k_thirds>(20.0f, 20000.0f), 48000);

    /// `exact` to the nearest float, or false where its error could decide which that is.
    bool rounded(double exact, float& out) {
        const double margin = std::fabs(exact) * 0x1p-44;
        out                 = static_cast<float>(exact);
        return !(static_cast<float>(exact - margin) < static_cast<float>(exact + margin));
    }


    /// `frames` up to a whole thousand, or false where a few frames would decide which.
    bool raised(std::uint32_t frames, std::uint32_t& out) {
        const std::uint32_t past = frames % 1000;
        out                      = frames - past + 1000;
        return past > 16 && past < 984;
    }


    /// `level` up to a power of two, or false where its last bits would decide which.
    bool raised(float level, float& out) {
        int          power = 0;
        const double part  = std::frexp(static_cast<double>(level), &power); // from 1/2 to 1
        out                = static_cast<float>(std::ldexp(1.0, power));
        return part > 0.501 && part < 0.999;
    }

    /// The numbers' and the words' names on the bank's page, by band.
    constexpr std::array<const char*, k_thirds> k_labels = {
        "20 Hz",  "25 Hz",   "31.5 Hz",  "40 Hz",   "50 Hz",    "63 Hz",   "80 Hz",    "100 Hz",
        "125 Hz", "160 Hz",  "200 Hz",   "250 Hz",  "315 Hz",   "400 Hz",  "500 Hz",   "630 Hz",
        "800 Hz", "1 kHz",   "1.25 kHz", "1.6 kHz", "2 kHz",    "2.5 kHz", "3.15 kHz", "4 kHz",
        "5 kHz",  "6.3 kHz", "8 kHz",    "10 kHz",  "12.5 kHz", "16 kHz",  "20 kHz"};

    const char* const k_bank_head = R"(/// @file third_octaves_tables.h
/// @brief A filter bank as a table in ROM: the 31 third-octave bands from 20 Hz to 20 kHz at 48 kHz,
/// three sections each, in float, and its numbers. Generated by tools/tablegen, never edited by hand.
//
// Copyright 2026 Timothy Place
//
// Generated by tools/tablegen/band_tables.cpp; regenerate with
//   catenae_tablegen_bands examples/three_bands_tables.h examples/third_octaves_tables.h
//
// Each section's g, k and m1 are the library's double designer's of the float spec, correctly rounded
// to float, and a1 and a2 are derived from the rounded two, so a design that float's own designer
// makes of the same spec is a few last bits from this one. The latency is the double designer's too;
// the tails are the float designer's taken up to a whole thousand frames, and the residue to a power
// of two. Each float is in hexadecimal, so every bit is written. from_table() checks the words as it
// compiles, so nothing here runs a designer.

#ifndef CATENAE_EXAMPLES_THIRD_OCTAVES_TABLES_H
#define CATENAE_EXAMPLES_THIRD_OCTAVES_TABLES_H

#include <array>

#include "catenae/bands.h"
#include "catenae/filter_bank_design.h"

namespace example {

    /// What the table is made from: the standard's third-octave centres from 20 Hz to 20 kHz at 48 kHz,
    /// each band read by its edges.
    inline constexpr auto third_octaves_spec = catenae::filter_bank_spec<float, 31>{}.with_bands(
        *catenae::at_rate<float>(*catenae::standard_bands<31>(20.0f, 20000.0f), 48000));

    /// Every section's `g`, `k`, `m1`, `a1` and `a2`, a band's three together.
    inline constexpr std::array<catenae::band_section<float>, 93> third_octaves_sections = {{
)";

    const char* const k_bank_middle = R"(    }};

    /// What a stage of the table reports, in frames but for the residue.
    inline constexpr catenae::filter_bank_numbers third_octaves_numbers = {
)";

    const char* const k_bank_tail = R"(    };

    /// The static form's design, a view of the table, checked as it compiles.
    inline constexpr auto third_octaves_design =
        catenae::filter_bank_design<float, 31, 3>::from_table(third_octaves_sections, third_octaves_numbers);

    /// The moving form's, reached over 480 frames, 10 ms: the same words and the same numbers.
    inline constexpr auto third_octaves_ramped = catenae::ramped_filter_bank_design<float, 31, 3>::from_table(
        third_octaves_sections, third_octaves_numbers, 480);

} // namespace example

#endif // CATENAE_EXAMPLES_THIRD_OCTAVES_TABLES_H
)";

    /// The bank's header, or false.
    bool bank_text(std::string& text) {
        catenae::filter_bank_spec<float, k_thirds>  spec{};
        catenae::filter_bank_spec<double, k_thirds> widened{};
        spec.bands = k_third_octaves;
        for (std::size_t b = 0; b < k_thirds; ++b) {
            widened.bands.centre[b] = static_cast<double>(spec.bands.centre[b]);
            widened.bands.q[b]      = static_cast<double>(spec.bands.q[b]);
        }
        const auto exact = catenae::filter_bank_table<double, k_thirds, k_sections>::from_spec(widened);
        const auto made  = catenae::filter_bank_table<float, k_thirds, k_sections>::from_spec(spec);
        if (!exact || !made) {
            std::fprintf(stderr, "catenae_tablegen_bands: the filter bank was refused\n");
            return false;
        }
        bool               ok = true;
        std::vector<entry> rows;
        for (std::size_t i = 0; i < k_thirds * k_sections; ++i) {
            const catenae::band_section<double>& from = exact->sections[i];
            catenae::band_section<float>         to{};
            ok              = rounded(from.g, to.g) && rounded(from.k, to.k) && rounded(from.m1, to.m1) && ok;
            const auto pair = catenae::detail::svf_derived(to.g, to.k);
            rows.push_back({"{" + literal(to.g) + ", " + literal(to.k) + ", " + literal(to.m1) + ", " + literal(pair[0])
                                + ", " + literal(pair[1]) + "}",
                            k_labels[i / k_sections]});
        }
        // The double designer's two latencies are floats already, each the nearest to its double, which
        // no last bit of a libm moves but where that stands halfway.
        const catenae::filter_bank_numbers& latency = exact->numbers;
        catenae::filter_bank_numbers        bound{};
        ok = raised(made->numbers.tail_frames, bound.tail_frames)
             && raised(made->numbers.practical_tail_frames, bound.practical_tail_frames)
             && raised(made->numbers.flush_residue, bound.flush_residue) && ok;
        if (!ok) {
            std::fprintf(stderr, "catenae_tablegen_bands: a word or a bound is too near an edge to be rounded\n");
            return false;
        }
        text = std::string(k_bank_head) + lines(rows) + k_bank_middle
               + lines({{literal(latency.nominal_latency), "the middle of the bands' delays"},
                        {literal(latency.latency_deviation), "half their spread"},
                        {std::to_string(bound.tail_frames), "the slowest band's exact tail"},
                        {std::to_string(bound.practical_tail_frames), "its practical tail"},
                        {literal(bound.flush_residue), "the residue after the exact tail"}})
               + k_bank_tail;
        return true;
    }

    /// Writes `text` to the file at `path`.
    bool write(const char* path, const std::string& text) {
        std::FILE* const f = std::fopen(path, "wb");
        if (f == nullptr) {
            std::fprintf(stderr, "catenae_tablegen_bands: cannot write %s\n", path);
            return false;
        }
        const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        return std::fclose(f) == 0 && ok;
    }

} // namespace


int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: catenae_tablegen_bands CROSSOVER_HEADER BANK_HEADER\n");
        return 2;
    }
    std::string crossover;
    std::string bank;
    if (!crossover_text(crossover) || !bank_text(bank)) {
        return 1;
    }
    return write(argv[1], crossover) && write(argv[2], bank) ? 0 : 1;
}
