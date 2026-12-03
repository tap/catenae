/// @file test_noise.cpp
/// @brief noise's contract (include/catenae/noise.h).
// Copyright 2026 Timothy Place and the catenae contributors
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/dither.h"
#include "catenae/noise.h"
#include "catenae/pink_noise.h"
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

    // Verifies CAT-NOISE-005.
    TYPED_TEST(noise, ADesignSetBetweenCallsKeepsTheSequence) {
        using sample   = TypeParam;
        using noise_t  = catenae::basic_noise<sample, 2>;
        using design_t = catenae::noise_design<sample>;
        static_assert(std::is_same<typename noise_t::design_type, design_t>::value, "the design it names");
        // A default design is the constructor's default amplitude, and a noise made from a design
        // is the one made from its amplitude.
        EXPECT_EQ(design_t{}.amplitude, sample{1});
        EXPECT_EQ(generator_test::run(noise_t{design_t{}.with_amplitude(sample{0.5}), 7u}, 64),
                  generator_test::run(noise_t{sample{0.5}, 7u}, 64));
        const std::vector<sample> whole = generator_test::run(noise_t{}, 64);
        noise_t                   n{};
        EXPECT_EQ(n.design().amplitude, sample{1});
        typename noise_t::state    st{};
        std::array<sample, 2 * 32> first{};
        std::array<sample, 2 * 32> rest{};
        n.reset(st);
        n.generate(st, catenae::span<sample>(first));
        n.set_design(n.design().with_amplitude(sample{0.5}));
        EXPECT_EQ(n.amplitude(), sample{0.5});
        n.generate(st, catenae::span<sample>(rest));
        for (std::size_t i = 0; i < first.size(); ++i) {
            ASSERT_EQ(first[i], whole[i]) << i;
            ASSERT_EQ(rest[i], whole[first.size() + i] * sample{0.5}) << i; // the draws that followed, halved
        }
    }

    // Verifies CAT-NOISE-004.
    TEST(noise_seeds, DefaultGeneratorsDoNotShareASequence) {
        constexpr std::uint32_t white  = catenae::noise<1>{}.seed();
        constexpr std::uint32_t pink   = catenae::pink_noise<1>{}.seed();
        constexpr std::uint32_t dither = catenae::dither<1, 16>{}.seed();
        static_assert(white != pink && white != dither && pink != dither, "a default seed each");
        // No channel of one starts at the word a channel of another starts at, over 64 channels.
        const std::array<std::uint32_t, 3> seeds = {white, pink, dither};
        for (std::size_t a = 0; a < seeds.size(); ++a) {
            for (std::size_t b = a + 1; b < seeds.size(); ++b) {
                for (std::size_t i = 0; i < 64; ++i) {
                    for (std::size_t j = 0; j < 64; ++j) {
                        ASSERT_NE(catenae::detail::xorshift32_start(seeds[a], i),
                                  catenae::detail::xorshift32_start(seeds[b], j))
                            << a << " channel " << i << ", " << b << " channel " << j;
                    }
                }
            }
        }
        // Default-constructed, a noise and a pink noise are uncorrelated: 0 within 5 / sqrt(n).
        constexpr std::size_t    frames = std::size_t{1} << 16;
        const std::vector<float> w      = generator_test::run(catenae::noise<1>{}, frames);
        const std::vector<float> p      = generator_test::run(catenae::pink_noise<1>{}, frames);
        double                   wp     = 0.0;
        double                   ww     = 0.0;
        double                   pp     = 0.0;
        for (std::size_t i = 0; i < frames; ++i) {
            wp += static_cast<double>(w[i]) * static_cast<double>(p[i]);
            ww += static_cast<double>(w[i]) * static_cast<double>(w[i]);
            pp += static_cast<double>(p[i]) * static_cast<double>(p[i]);
        }
        EXPECT_LT(std::fabs(wp / std::sqrt(ww * pp)), 5.0 / std::sqrt(static_cast<double>(frames)));
        // One seed given to both is one sequence: the pink noise is that noise, filtered.
        const std::vector<float> same =
            generator_test::run(catenae::pink_noise<1>{catenae::pink_noise_design<float>{}, white}, frames);
        double ws = 0.0;
        double ss = 0.0;
        for (std::size_t i = 0; i < frames; ++i) {
            ws += static_cast<double>(w[i]) * static_cast<double>(same[i]);
            ss += static_cast<double>(same[i]) * static_cast<double>(same[i]);
        }
        EXPECT_GT(ws / std::sqrt(ww * ss), 0.5);
    }

} // namespace
