/// @file test_noise.cpp
/// @brief noise's contract (include/catenae/noise.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/noise.h"
#include "generator_support.h"

namespace {

    /// Fewer samples under an emulator, where 2^20 would take minutes and more memory than a
    /// Cortex-M board has; the tolerances below are stated for the count used.
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_samples = std::size_t{1} << 14;
#else
    constexpr std::size_t k_samples = std::size_t{1} << 20;
#endif

    template <typename S>
    class noise : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(noise, formats, );

    // Verifies CAT-NOISE-001.
    TYPED_TEST(noise, UniformInsideTheAmplitude) {
        using sample = TypeParam;
        const catenae::basic_noise<sample, 1> g{sample{0.5}};
        const std::vector<sample>             out = generator_test::run(g, k_samples);
        const double                          n   = static_cast<double>(k_samples);
        double                                sum = 0.0;
        double                                sq  = 0.0;
        std::array<std::size_t, 16>           bins{};
        for (const sample v : out) {
            // An odd multiple of amplitude x 2^-24, inside the amplitude.
            const double units = static_cast<double>(v) * 2.0 * 16777216.0;
            ASSERT_EQ(units, std::floor(units));
            ASSERT_EQ(std::fmod(std::fabs(units), 2.0), 1.0);
            ASSERT_LT(std::fabs(v), sample{0.5});
            sum += static_cast<double>(v);
            sq += static_cast<double>(v) * static_cast<double>(v);
            ++bins[static_cast<std::size_t>((static_cast<double>(v) + 0.5) * 16.0)];
        }
        // The mean of n uniform draws of deviation a / sqrt(3) has deviation a / sqrt(3 n): 5 of them.
        const double sigma = 0.5 / std::sqrt(3.0);
        EXPECT_LT(std::fabs(sum / n), 5.0 * sigma / std::sqrt(n));
        // The RMS: the mean square's deviation is a^2 sqrt(4 / 45) / sqrt(n); 5 of them.
        EXPECT_NEAR(sq / n, sigma * sigma, 5.0 * 0.25 * std::sqrt(4.0 / 45.0) / std::sqrt(n));
        // A flat histogram: 16 bins, chi-squared with 15 degrees of freedom, below 44.3 (p = 1e-4).
        double chi = 0.0;
        for (const std::size_t count : bins) {
            const double e = n / 16.0;
            chi += (static_cast<double>(count) - e) * (static_cast<double>(count) - e) / e;
        }
        EXPECT_LT(chi, 44.3);
        EXPECT_EQ(g.amplitude(), sample{0.5});
    }

    // Verifies CAT-NOISE-002.
    TYPED_TEST(noise, AFunctionOfItsSeedAlone) {
        using sample = TypeParam;
        const catenae::basic_noise<sample, 2> g{sample{1}, 1234u};
        const std::vector<sample>             out = generator_test::run(g, 4096);
        EXPECT_EQ(generator_test::run(g, 4096), out);
        EXPECT_EQ(generator_test::run(g, 4096, {1, 0, 63, 500}), out);
        EXPECT_NE(generator_test::run(catenae::basic_noise<sample, 2>{sample{1}, 1235u}, 4096), out);
        EXPECT_EQ(g.seed(), 1234u);
        // The same draws in float and in double.
        const std::vector<float>  f = generator_test::run(catenae::noise<2>{1.0f, 1234u}, 4096);
        const std::vector<double> d = generator_test::run(catenae::noise_f64<2>{1.0, 1234u}, 4096);
        for (std::size_t i = 0; i < f.size(); ++i) {
            ASSERT_EQ(static_cast<double>(f[i]), d[i]) << i;
        }
        // The channels run their own sequences: their correlation is 0 within 5 / sqrt(n).
        const std::vector<sample> two = generator_test::run(catenae::basic_noise<sample, 2>{}, k_samples);
        double                    xy  = 0.0;
        double                    xx  = 0.0;
        double                    yy  = 0.0;
        for (std::size_t i = 0; i < k_samples; ++i) {
            const auto x = static_cast<double>(two[2 * i]);
            const auto y = static_cast<double>(two[2 * i + 1]);
            xy += x * y;
            xx += x * x;
            yy += y * y;
        }
        EXPECT_LT(std::fabs(xy / std::sqrt(xx * yy)), 5.0 / std::sqrt(static_cast<double>(k_samples)));
        // A seed whose start would be 0 starts at the spread instead: it is not silence.
        const catenae::basic_noise<sample, 1> zero{sample{1}, 0u};
        EXPECT_NE(generator_test::run(zero, 4)[0], sample{0});
    }

    // Verifies CAT-NOISE-003.
    TYPED_TEST(noise, White) {
        using sample                  = TypeParam;
        const std::vector<sample> out = generator_test::run(catenae::basic_noise<sample, 1>{}, k_samples);
        double                    r0  = 0.0;
        for (const sample v : out) {
            r0 += static_cast<double>(v) * static_cast<double>(v);
        }
        for (std::size_t lag = 1; lag <= 64; ++lag) {
            double r = 0.0;
            for (std::size_t i = lag; i < k_samples; ++i) {
                r += static_cast<double>(out[i]) * static_cast<double>(out[i - lag]);
            }
            EXPECT_LT(std::fabs(r / r0), 5.0 / std::sqrt(static_cast<double>(k_samples))) << "lag " << lag;
        }
    }

} // namespace
