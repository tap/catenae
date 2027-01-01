/// @file response_support.h
/// @brief What the reader's battery reads designs against: the response and the group delay of a
/// design's held words in long double, and a stage's own, taken from its output.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_RESPONSE_SUPPORT_H
#define CATENAE_TESTS_RESPONSE_SUPPORT_H

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include "catenae/biquad_design.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/svf_design.h"

namespace response_support {

    using wide         = long double;
    using wide_complex = std::complex<wide>;

    inline constexpr wide k_pi = 3.141592653589793238462643383279502884L;

    /// A bound on a reading in double. Where long double is no wider than double (the Arm boards,
    /// MSVC, AppleClang on arm64) what it is held to rounds as coarsely, and a test allows `narrow`.
    constexpr wide against_wide(wide bound, wide narrow) {
        return LDBL_MANT_DIG > DBL_MANT_DIG ? bound : narrow;
    }

    inline std::uint32_t bits_of(float x) {
        std::uint32_t out = 0;
        std::memcpy(&out, &x, sizeof out);
        return out;
    }

    inline std::uint64_t bits_of(double x) {
        std::uint64_t out = 0;
        std::memcpy(&out, &x, sizeof out);
        return out;
    }

    /// A sequence of numbers from 0 to 1 that is the same on every target.
    class numbers {
      public:
        explicit numbers(std::uint64_t seed)
        : m_state(seed) {}

        double next() {
            m_state ^= m_state << 13U;
            m_state ^= m_state >> 7U;
            m_state ^= m_state << 17U;
            return static_cast<double>(m_state >> 11U) * 1.1102230246251565e-16;
        }

      private:
        std::uint64_t m_state;
    };

    /// A section's numerator and denominator in s, as its words have them.
    struct section_words {
        std::array<wide, 3> n;
        std::array<wide, 3> d;
    };

    /// A biquad row's, each sum exact where long double is wider than the words.
    template <typename W>
    section_words words_of(const catenae::detail::biquad_row<W>& row) {
        const wide unit = std::is_integral<W>::value ? 0x1p-30L : 1.0L;
        const wide b0   = static_cast<wide>(row[0]) * unit;
        const wide b1   = static_cast<wide>(row[1]) * unit;
        const wide b2   = static_cast<wide>(row[2]) * unit;
        const wide a1   = static_cast<wide>(row[3]) * unit;
        const wide a2   = static_cast<wide>(row[4]) * unit;
        return {{(b0 + b2) + b1, 2 * (b0 - b2), (b0 + b2) - b1}, {(1 + a2) + a1, 2 * (1 - a2), (1 + a2) - a1}};
    }

    /// Whether a state-variable row's numerator is read with no middle term: where the row's m0 k, rounded
    /// to a word, is -m1, as a high-pass's, a notch's and a peak's is and a morph's between them may be.
    template <typename W>
    bool is_bare(const catenae::detail::svf_row<W>& row) {
        if constexpr (std::is_integral<W>::value) {
            const wide word = std::floor(static_cast<wide>(row[2]) * static_cast<wide>(row[1]) * 0x1p-26L + 0.5L);
            return std::fabs(word + static_cast<wide>(row[3])) < 0.5L;
        }
        else {
            const W product = row[2] * row[1];
            return !(product < -row[3]) && !(product > -row[3]);
        }
    }

    /// How a numerator with no middle term of its own is taken: as it is read, or with what the roundings
    /// of a1 and a2 leave the filter that runs.
    enum class middle { as_read, left_in };

    /// A state-variable section's.
    template <typename W>
    section_words words_of(const catenae::detail::svf_row<W>& row, const catenae::detail::svf_pair<W>& held,
                           middle how) {
        const bool fixed = std::is_integral<W>::value;
        const bool bare  = how == middle::as_read && is_bare(row);
        const wide q26   = fixed ? 0x1p-26L : 1.0L;
        const wide q30   = fixed ? 0x1p-30L : 1.0L;
        const wide g     = static_cast<wide>(row[0]) * q26;
        const wide m0    = static_cast<wide>(row[2]) * q26;
        const wide m1    = static_cast<wide>(row[3]) * q26;
        const wide m2    = static_cast<wide>(row[4]) * q26;
        const wide a1    = static_cast<wide>(held[0]) * q30;
        const wide a2    = static_cast<wide>(held[1]) * q30;
        const wide half  = (1 - a1) - g * a2;
        return {{(m0 + m2) * g * a2, bare ? wide{0} : m0 * half + m1 * a2, m0 * a1}, {g * a2, half, a1}};
    }

    /// A design's sections.
    template <typename S, std::size_t Sections>
    std::vector<section_words> sections_of(const catenae::biquad_design<S, Sections>& design) {
        std::vector<section_words> out;
        for (const auto& row : design.table()) {
            out.push_back(words_of(row));
        }
        return out;
    }

    /// The same of a state-variable design.
    template <typename S, std::size_t Sections>
    std::vector<section_words> sections_of(const catenae::svf_design<S, Sections>& design,
                                           middle                                  how = middle::as_read) {
        std::vector<section_words> out;
        for (std::size_t i = 0; i < Sections; ++i) {
            out.push_back(words_of(design.rows()[i], design.derived()[i], how));
        }
        return out;
    }

    /// A quadratic's value at a frequency, over (1 + s)^2's size.
    inline wide_complex value_of(const std::array<wide, 3>& c, wide p, wide q) {
        return {c[0] * q * q - c[2] * p * p, c[1] * p * q};
    }

    /// Whether x is 0.
    inline bool is_zero(wide x) {
        return std::fpclassify(x) == FP_ZERO;
    }

    /// The delay of a quadratic's phase, less the map's own, which a section's two share. At a zero
    /// of its own it is the limit.
    inline wide delay_of(const std::array<wide, 3>& c, wide p, wide q) {
        const wide n = std::norm(value_of(c, p, q));
        if (is_zero(c[1])) {
            return 0;
        }
        if (is_zero(n)) {
            return is_zero(p) ? c[2] / (2 * c[1]) : c[0] / (2 * c[1]);
        }
        return c[1] * (c[0] * q * q + c[2] * p * p) / (2 * n);
    }

    /// A reading in long double, and the delays of every numerator and denominator, their magnitudes
    /// added, which a reading's own is the difference of.
    struct wide_reading {
        wide_complex h;
        wide         delay;
        wide         parts = 0;
    };

    /// What the sections' words do at f, 0 to 1/2, exactly at its ends.
    inline wide_reading reading_of(const std::vector<section_words>& sections, wide f) {
        const wide   p   = is_zero(f - 0.5L) ? wide{1} : std::sin(k_pi * f);
        const wide   q   = is_zero(f - 0.5L) ? wide{0} : std::cos(k_pi * f);
        wide_reading out = {1, 0, 0};
        for (const section_words& s : sections) {
            out.h *= value_of(s.n, p, q) / value_of(s.d, p, q);
            const wide poles = delay_of(s.d, p, q);
            const wide zeros = delay_of(s.n, p, q);
            out.delay += poles - zeros;
            out.parts += std::fabs(poles) + std::fabs(zeros);
        }
        return out;
    }

    /// A storage value as a number: a fixed format's over its full scale of 1.
    template <typename S>
    double as_number(catenae::storage_t<S> x) {
        return std::ldexp(static_cast<double>(x), -catenae::format_traits<S>::fraction_bits);
    }

    /// A mono stage's own response and group delay at f, from its output for an impulse of `level` and
    /// silence, `frames` in all: the transform of the output at f, and its derivative's part.
    template <typename S, typename Stage>
    wide_reading measured_at(const Stage& stage, double f, double level, std::size_t frames) {
        using value = catenae::storage_t<S>;
        typename Stage::state     st{};
        typename Stage::workspace ws{};
        catenae::stage_traits<Stage>::reset(stage, st);
        std::vector<value> in(256, value(0));
        std::vector<value> out(in.size());
        in[0]                       = static_cast<value>(std::ldexp(level, catenae::format_traits<S>::fraction_bits));
        std::complex<double> sum    = 0.0;
        std::complex<double> ramped = 0.0;
        for (std::size_t n = 0; n < frames; n += in.size()) {
            static_cast<void>(stage.run(st, ws, catenae::span<const value>(in), catenae::span<value>(out)));
            in[0] = value(0);
            for (std::size_t i = 0; i < out.size(); ++i) {
                const auto                 at = static_cast<double>(n + i);
                const std::complex<double> y =
                    as_number<S>(out[i]) * std::polar(1.0, -2.0 * static_cast<double>(k_pi) * std::fmod(f * at, 1.0));
                sum += y;
                ramped += at * y;
            }
        }
        return {wide_complex(sum / level), static_cast<wide>((ramped / sum).real()), 0};
    }

    /// 20 log10 of a magnitude.
    inline double decibels(wide magnitude) {
        return 20.0 * std::log10(static_cast<double>(magnitude));
    }

} // namespace response_support

#endif // CATENAE_TESTS_RESPONSE_SUPPORT_H
