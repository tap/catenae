/// @file test_async_quality.h
/// @brief The asynchronous converter's quality, measured as SampleRateTap measures its own: a sine
/// through two clocks, the output's residual after the best-fitting sine (tests/test_async_<bank>
/// call it, one a bank; SampleRateTap's own numbers are tests/support/async_converter_reference.h).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_TEST_ASYNC_QUALITY_H
#define CATENAE_TESTS_TEST_ASYNC_QUALITY_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "async_converter_reference.h"
#include "async_sine_fit.h"
#include "catenae/async.h"
#include "catenae/sample_format.h"

namespace catenae_test {
    namespace async_quality {

        // The scenario, SampleRateTap's (async/tests/test_quality.cpp at 4496888), and the reference
        // generator's: a 997 Hz sine at half of full scale pushed a frame at a time at 48 kHz
        // (1 + 200e-6) and pulled a frame at a time at 48 kHz, for 40 s, so the quiet loop forgets its
        // acquisition; the last second analysed by a sine fit that tracks its frequency.
        constexpr double      rate     = 48000.0;
        constexpr double      tone     = 997.0;
        constexpr double      ppm      = 200.0;
        constexpr std::size_t seconds  = 40;
        constexpr std::size_t analysed = 48000;
        constexpr double      pi       = 3.14159265358979323846;

        /// The input's frame k, in the words of `V`: 0.5 sin(2 pi 997 k / 48000), rounded to the
        /// format's step in a fixed one.
        template <typename V>
        V input(std::size_t k) noexcept {
            const double x = 0.5 * std::sin(2.0 * pi * tone * static_cast<double>(k) / rate);
            if constexpr (std::is_floating_point<V>::value) {
                return static_cast<V>(x);
            }
            else {
                return static_cast<V>(std::lround(x * std::ldexp(1.0, 8 * static_cast<int>(sizeof(V)) - 1)));
            }
        }

        using async_fit::fit_sine_tracked;
        using async_fit::sine_fit;
        using async_fit::snr_db;

        /// What the scenario measures of a converter.
        struct measured {
            double snr_db; ///< over the last second
            double ppm;    ///< the estimate at the end
        };

        template <typename J>
        measured run(const J& j) {
            using value     = typename J::sink_port::value_type;
            auto       st   = std::make_unique<typename J::state>();
            const auto full = [] {
                if constexpr (std::is_floating_point<value>::value) {
                    return 1.0;
                }
                else {
                    return std::ldexp(1.0, 8 * static_cast<int>(sizeof(value)) - 1);
                }
            }();
            std::vector<double> kept;
            kept.reserve(analysed);
            const double      in_rate = rate * (1.0 + ppm * 1e-6);
            const std::size_t total   = seconds * static_cast<std::size_t>(rate);
            double            t_in = 0.0, t_out = 0.0;
            std::size_t       k = 0, frames_out = 0;
            while (frames_out < total) {
                if (t_in <= t_out) {
                    const value x = input<value>(k++);
                    static_cast<void>(j.push(*st, catenae::span<const value>(&x, 1)));
                    t_in += 1.0 / in_rate;
                    continue;
                }
                value y{};
                static_cast<void>(j.pull(*st, catenae::span<value>(&y, 1)));
                t_out += 1.0 / rate;
                if (++frames_out > total - analysed) {
                    kept.push_back(static_cast<double>(y) / full);
                }
            }
            EXPECT_EQ(j.report(*st).underruns, 0u);
            const sine_fit fit = fit_sine_tracked(kept, tone * (1.0 + ppm * 1e-6) / rate);
            return {snr_db(fit), static_cast<double>(j.report(*st).ppm)};
        }

        /// The converter over `Bank` in S that the scenario runs: a frame a push and a pull, and
        /// SampleRateTap's default target of 48.
        template <typename S, typename Bank>
        using converter = catenae::basic_async<S, 1, 256, 48, 1, Bank>;

        /// Each format's SNR at least its floor, and at least SampleRateTap's for its profile less
        /// 1 dB in float, q15 and q31; the estimate within 0.05 ppm of the truth.
        template <typename Bank>
        void check(std::size_t index, const double (&floors)[5]) {
            const async_reference::converter_row& srt = async_reference::k_converters[index];
            const measured                        f   = run(converter<float, Bank>{});
            const measured                        d   = run(converter<double, Bank>{});
            const measured                        a   = run(converter<catenae::q15, Bank>{});
            const measured                        b   = run(converter<catenae::q31, Bank>{});
            const measured                        c   = run(converter<catenae::q4_27, Bank>{});
            std::printf("[ measured ] SNR at 997 Hz, +200 ppm: float %.2f, double %.2f, q15 %.2f, q31 %.2f, Q4.27 %.2f "
                        "dB; SampleRateTap's float %.2f, q15 %.2f, q31 %.2f dB\n",
                        f.snr_db, d.snr_db, a.snr_db, b.snr_db, c.snr_db, srt.float_snr_db, srt.q15_snr_db,
                        srt.q31_snr_db);
            EXPECT_GE(f.snr_db, floors[0]);
            EXPECT_GE(d.snr_db, floors[1]);
            EXPECT_GE(a.snr_db, floors[2]);
            EXPECT_GE(b.snr_db, floors[3]);
            EXPECT_GE(c.snr_db, floors[4]);
            EXPECT_GE(f.snr_db, srt.float_snr_db - 1.0);
            EXPECT_GE(a.snr_db, srt.q15_snr_db - 1.0);
            EXPECT_GE(b.snr_db, srt.q31_snr_db - 1.0);
            EXPECT_NEAR(f.ppm, ppm, 0.05);
            EXPECT_NEAR(srt.float_ppm, ppm, 0.05);
        }

    } // namespace async_quality
} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_ASYNC_QUALITY_H
