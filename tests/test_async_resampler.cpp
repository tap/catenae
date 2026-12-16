/// @file test_async_resampler.cpp
/// @brief The asynchronous converter's fractional resampler: any split into calls and the chunk,
/// the phase at rest, and a constant input (catenae/detail/async_resampler.h).
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async_bank.h"
#include "catenae/detail/async_resampler.h"
#include "test_async_reference.h"

namespace {

    namespace ar = catenae_test::async_reference;

    template <typename S, std::size_t Ch>
    void expect_any_split_alike(double eps) {
        using bank                = catenae::async_fast;
        const auto        blocks  = ar::run<bank, S, Ch>(eps);
        const auto        ones    = ar::run<bank, S, Ch>(eps, 1);
        const auto        sixties = ar::run<bank, S, Ch>(eps, 64);
        const auto        whole   = ar::run<bank, S, Ch>(eps, ar::out_frames);
        const auto        chunk1  = ar::run<bank, S, Ch, 1>(eps, 37);
        const auto        chunk64 = ar::run<bank, S, Ch, 64>(eps);
        const std::size_t bytes   = blocks.out.size() * sizeof(blocks.out[0]);
        EXPECT_EQ(std::memcmp(blocks.out.data(), ones.out.data(), bytes), 0);
        EXPECT_EQ(std::memcmp(blocks.out.data(), sixties.out.data(), bytes), 0);
        EXPECT_EQ(std::memcmp(blocks.out.data(), whole.out.data(), bytes), 0);
        EXPECT_EQ(std::memcmp(blocks.out.data(), chunk1.out.data(), bytes), 0);
        EXPECT_EQ(std::memcmp(blocks.out.data(), chunk64.out.data(), bytes), 0);
    }

    // @relation(CAT-ASYNC-RESAMPLER-002, scope=function)
    TEST(async_resampler, AnySplitAndChunkGiveTheSameFrames) {
        for (const double eps : ar::deviations) {
            expect_any_split_alike<float, 2>(eps);
            expect_any_split_alike<double, 2>(eps);
            expect_any_split_alike<catenae::q15, 1>(eps);
            expect_any_split_alike<catenae::q31, 3>(eps);
            expect_any_split_alike<catenae::q4_27, 2>(eps);
        }
    }

    /// At a deviation of 0: row 0 against the newest Taps frames, one frame in for each out.
    template <typename S, std::size_t Ch>
    void expect_row_zero_at_rest() {
        using bank      = catenae::async_balanced;
        using value     = catenae::storage_t<S>;
        using traits    = catenae::sample_traits<value>;
        const auto  run = ar::run<bank, S, Ch>(0.0);
        const auto  in  = ar::input<value>(Ch);
        const auto* row = bank::template table<S>().data();
        EXPECT_EQ(run.forward + run.backward, 0u);
        for (std::size_t n = 0; n < ar::out_frames; ++n) {
            for (std::size_t c = 0; c < Ch; ++c) {
                // The window of output n is input frames n + 1 .. n + Taps: primed with Taps, then
                // one more a frame.
                const value* x = in.data() + (n + 1) * Ch + c;
                value        want{};
                if constexpr (traits::is_fixed_point) {
                    typename traits::accum acc{};
                    for (std::size_t t = 0; t < bank::taps; ++t) {
                        acc = traits::mac(acc, x[t * Ch], row[t]);
                    }
                    want = traits::finalize(acc);
                }
                else {
                    value s[4] = {};
                    for (std::size_t t = 0; t < bank::taps; ++t) {
                        s[t % 4] += row[t] * x[t * Ch];
                    }
                    want = (s[0] + s[1]) + (s[2] + s[3]);
                }
                ASSERT_EQ(std::memcmp(&run.out[n * Ch + c], &want, sizeof want), 0) << "frame " << n;
            }
        }
    }

    // @relation(CAT-ASYNC-RESAMPLER-003, scope=function)
    TEST(async_resampler, AtRestEachFrameIsRowZero) {
        expect_row_zero_at_rest<float, 2>();
        expect_row_zero_at_rest<double, 1>();
        expect_row_zero_at_rest<catenae::q15, 2>();
        expect_row_zero_at_rest<catenae::q31, 2>();
    }

    /// A constant `level` through every phase a +5e-3 run passes: the largest departure from it.
    template <typename Bank, typename S>
    double constant_ripple(double level) {
        using value     = catenae::storage_t<S>;
        using resampler = catenae::detail::async_resampler<value, 1, Bank::phases, Bank::taps, ar::staged>;
        static typename resampler::state st;
        resampler::reset(st);
        value x{};
        if constexpr (std::is_floating_point<value>::value) {
            x = static_cast<value>(level);
        }
        else {
            x = static_cast<value>(std::lround(level * std::ldexp(1.0, 8 * static_cast<int>(sizeof(value)) - 1)));
        }
        const auto pop = [&](value* dst, std::size_t most) noexcept {
            for (std::size_t i = 0; i < most; ++i) {
                dst[i] = x;
            }
            return most;
        };
        EXPECT_TRUE(resampler::prime(st, pop));
        std::vector<value> out(1024);
        const auto*        table = Bank::template table<S>().data();
        EXPECT_EQ(resampler::process(st, table, out.data(), out.size(), ar::step_of(1.0 / 997.0), pop), out.size());
        double worst = 0.0;
        for (const value y : out) {
            worst = std::max(worst, std::fabs(static_cast<double>(y) - static_cast<double>(x)));
        }
        if constexpr (!std::is_floating_point<value>::value) {
            worst /= std::ldexp(1.0, 8 * static_cast<int>(sizeof(value)) - 1); // as a fraction of full scale
        }
        return worst;
    }

    // A deviation of 1/997 takes the phase through every row of the fast and balanced banks over
    // 1,024 frames. The ripple is the rows' sums' departure from 1 (CAT-ASYNC-BANK-002), measured
    // on x86-64 (GCC 13, contraction off) and bounded at twice; the figures the requirement quotes
    // are held to their last digit below.
    // @relation(CAT-ASYNC-BANK-002, CAT-ASYNC-RESAMPLER-003, scope=function)
    TEST(async_resampler, AConstantComesOutWithinTheRipple) {
        const double r[]   = {constant_ripple<catenae::async_fast, float>(0.5),
                              constant_ripple<catenae::async_fast, double>(0.5),
                              constant_ripple<catenae::async_fast, catenae::q15>(0.5),
                              constant_ripple<catenae::async_fast, catenae::q31>(0.5),
                              constant_ripple<catenae::async_balanced, float>(0.5),
                              constant_ripple<catenae::async_balanced, double>(0.5),
                              constant_ripple<catenae::async_balanced, catenae::q15>(0.5),
                              constant_ripple<catenae::async_balanced, catenae::q31>(0.5)};
        const double pin[] = {3.7e-6, 3.7e-6, 9.8e-4, 3.7e-6, 2.4e-7, 2.4e-9, 1.1e-3, 2.8e-8};
        for (std::size_t i = 0; i < 8; ++i) {
            std::printf("[ measured ] ripple %u: %.4g\n", static_cast<unsigned>(i), r[i]);
            EXPECT_LE(r[i], pin[i]) << i;
        }
        // The requirement's q15 and q31 figures are exact on every leg, a count of the format's LSBs:
        // q15's 16 and 18 (4.9e-4 and 5.5e-4 of full scale), q31's 3,930 and 30 (1.8e-6 and 1.4e-8).
        const double q15_lsb = 32768.0;
        const double q31_lsb = 2147483648.0;
        std::printf("[ measured ] ripple in LSBs: q15 %.0f and %.0f, q31 %.0f and %.0f\n", r[2] * q15_lsb,
                    r[6] * q15_lsb, r[3] * q31_lsb, r[7] * q31_lsb);
        EXPECT_EQ(r[2] * q15_lsb, 16.0);
        EXPECT_EQ(r[6] * q15_lsb, 18.0);
        EXPECT_EQ(r[3] * q31_lsb, 3930.0);
        EXPECT_EQ(r[7] * q31_lsb, 30.0);
        EXPECT_NEAR(r[2], 4.9e-4, 0.05e-4);
        EXPECT_NEAR(r[6], 5.5e-4, 0.05e-4);
        EXPECT_NEAR(r[3], 1.8e-6, 0.05e-6);
        EXPECT_NEAR(r[7], 1.4e-8, 0.05e-8);
#if !defined(CATENAE_TEST_EMULATED)
        // The float and double figures on a host, each to its last digit: the fast bank's 1.85e-6
        // in float, double's 1.8e-6 and 1.2e-9, and the balanced bank's 1.2e-7 in float.
        EXPECT_NEAR(r[0], 1.85e-6, 0.005e-6);
        EXPECT_NEAR(r[1], 1.8e-6, 0.05e-6);
        EXPECT_NEAR(r[4], 1.2e-7, 0.05e-7);
        EXPECT_NEAR(r[5], 1.2e-9, 0.05e-9);
#endif
    }

} // namespace
