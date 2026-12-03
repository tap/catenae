/// @file test_bridge_drive.h
/// @brief What bridge's measuring batteries share (tests/test_bridge_quality.cpp, _design,
/// _saturation and _non_finite): the stage run from rest, a tone in a format's words, and a
/// format's words as the fractions the instruments read.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_TEST_BRIDGE_DRIVE_H
#define CATENAE_TESTS_TEST_BRIDGE_DRIVE_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/bridge.h"
#include "catenae/profile.h"
#include "catenae_test/analysis.h"

namespace catenae_test {

    namespace bridge_drive {

        using up   = catenae::ratio_t<160, 147>; ///< 44.1 to 48 kHz
        using down = catenae::ratio_t<147, 160>; ///< 48 to 44.1 kHz

        /// The rate a direction reads at, in Hz at the base pair.
        template <typename Ratio>
        constexpr double input_rate = Ratio::up > Ratio::down ? 44100.0 : 48000.0;

        /// The rate it writes at.
        template <typename Ratio>
        constexpr double output_rate = Ratio::up > Ratio::down ? 48000.0 : 44100.0;

        /// S's 1.0 in its words: 1 in a floating format, 2^F in a fixed one.
        template <typename S>
        constexpr double unity = static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);

        /// The exponent the instruments report S's words at: they read an integer as its Q0.15 or
        /// Q0.31 fraction, 2^-e of its value in a format of e integer bits (Q4.27's 4).
        template <typename S>
        constexpr int exponent = catenae::format_traits<S>::integer_bits;

        /// A value in units of 1.0 as S's word: as it is in a floating format, rounded half away
        /// from zero and saturated in a fixed one.
        template <typename S>
        catenae::storage_t<S> word(double value) noexcept {
            using v = catenae::storage_t<S>;
            if constexpr (std::is_floating_point<v>::value) {
                return static_cast<v>(value);
            }
            else {
                return catenae::round_sat<v>(value * unity<S>);
            }
        }

        /// A word of the storage V as a fraction of its full scale: a floating value as it is, an
        /// integer over 2^15 or 2^31, whatever its format's binary point.
        template <typename V>
        constexpr double of_full_scale(V w) noexcept {
            if constexpr (std::is_floating_point<V>::value) {
                return static_cast<double>(w);
            }
            else {
                return static_cast<double>(w) / -static_cast<double>(std::numeric_limits<V>::min());
            }
        }

        /// `frames` frames of a sine of `amplitude`, in units of 1.0, at `cycles` a frame, in S's
        /// words.
        template <typename S>
        std::vector<catenae::storage_t<S>> tone(double amplitude, double cycles, std::size_t frames) {
            std::vector<catenae::storage_t<S>> x(frames);
            for (std::size_t i = 0; i < frames; ++i) {
                x[i] = word<S>(amplitude * std::sin(2.0 * analysis::pi * cycles * static_cast<double>(i)));
            }
            return x;
        }

        /// x, interleaved, through the stage from rest in one call.
        template <typename Stage>
        std::vector<typename Stage::input_port::value_type>
        converted(const std::vector<typename Stage::input_port::value_type>& x) {
            using v                  = typename Stage::input_port::value_type;
            constexpr std::size_t ch = Stage::input_port::channels;
            const Stage           stage{};
            const auto            st = std::make_unique<typename Stage::state>();
            catenae::no_workspace ws{};
            stage.reset(*st);
            std::vector<v>    y(Stage::outputs_from_rest(x.size() / ch) * ch);
            const std::size_t made =
                stage.run(*st, ws, catenae::span<const v>(x.data(), x.size()), catenae::span<v>(y.data(), y.size()));
            EXPECT_EQ(made * ch, y.size());
            return y;
        }

        /// The outputs from rest whose window still holds the silence before the input: what a
        /// measurement of the steady state leaves out.
        template <typename Stage>
        constexpr std::size_t fill = Stage::outputs_from_rest(Stage::row_length());

    } // namespace bridge_drive

} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_BRIDGE_DRIVE_H
