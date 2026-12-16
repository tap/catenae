/// @file test_pink_noise.cpp
/// @brief pink_noise's contract (include/catenae/pink_noise.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/detail/xorshift.h"
#include "catenae/pink_noise.h"
#include "catenae/resample.h"
#include "generator_support.h"

namespace {

    constexpr double k_pi = 3.14159265358979323846;

    template <typename S>
    class pink_noise : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(pink_noise, formats, );

    /// The sections' response at f of the rate, times sqrt(f), in dB: constant where it is pink.
    template <std::size_t Sections>
    double pinkness_db(double f) {
        using design                 = catenae::pink_noise_design<double, Sections>;
        const std::complex<double> z = std::polar(1.0, -2.0 * k_pi * f);
        std::complex<double>       h = 1.0;
        for (std::size_t k = 0; k < design::sections; ++k) {
            h *= (1.0 - design::zeros[k] * z) / (1.0 - design::poles[k] * z);
        }
        return 20.0 * std::log10(std::abs(h)) + 10.0 * std::log10(f);
    }

    /// The peak-to-peak departure from 1 / sqrt(f) over 2,000 points from `low_edge` to 1/2.
    template <std::size_t Sections>
    double ripple_db() {
        const double low   = catenae::pink_noise_design<double, Sections>::low_edge;
        double       least = std::numeric_limits<double>::max();
        double       most  = -std::numeric_limits<double>::max();
        for (int i = 0; i <= 2000; ++i) {
            const double d = pinkness_db<Sections>(low * std::pow(0.5 / low, static_cast<double>(i) / 2000.0));
            least          = std::fmin(least, d);
            most           = std::fmax(most, d);
        }
        return most - least;
    }

    /// The sum of the squares of the impulse response of the sections, over `frames` frames.
    template <std::size_t Sections>
    double summed_energy(std::size_t frames) {
        using design = catenae::pink_noise_design<double, Sections>;
        std::array<double, design::sections> history{};
        double                               energy = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            double x = n == 0 ? 1.0 : 0.0;
            for (std::size_t k = 0; k < design::sections; ++k) {
                const double y = x + history[k];
                history[k]     = design::poles[k] * y - design::zeros[k] * x;
                x              = y;
            }
            energy += x * x;
        }
        return energy;
    }

    // @relation(CAT-PINK-001, scope=function)
    TEST(pink_noise_design, TheSectionsFallThreeDecibelsAnOctave) {
        EXPECT_LE(ripple_db<3>(), 0.07);
        EXPECT_LE(ripple_db<4>(), 0.07);
        EXPECT_LE(ripple_db<5>(), 0.07);
        EXPECT_LE(ripple_db<6>(), 0.07);
        EXPECT_LE(ripple_db<7>(), 0.07);
        EXPECT_LE(ripple_db<8>(), 0.07);
        EXPECT_LE(ripple_db<9>(), 0.07);
        EXPECT_LE(ripple_db<10>(), 0.07);
        // The ladder: exp(-2 pi f) at 0.326566 x 4^-k, each zero its pole's square, the edge four
        // times the lowest pole.
        using design = catenae::pink_noise_design<double, 10>;
        double f     = 0.326566;
        for (std::size_t k = 0; k < 10; ++k) {
            EXPECT_NEAR(design::poles[2 + k], std::exp(-2.0 * k_pi * f), 4.0e-16) << k;
            EXPECT_EQ(design::zeros[2 + k], design::poles[2 + k] * design::poles[2 + k]) << k;
            f *= 0.25;
        }
        EXPECT_DOUBLE_EQ(design::lowest_pole, 0.326566 / 262144.0);
        EXPECT_DOUBLE_EQ(design::low_edge, 4.0 * 0.326566 / 262144.0);
        EXPECT_DOUBLE_EQ((catenae::pink_noise_design<float, 7>::low_edge), 1.306264 / 4096.0);
        static_assert(catenae::pink_noise<float, 2>::sections == 9 && catenae::pink_noise<float, 2, 3>::sections == 5,
                      "the ladder and the two fitted sections");
        // sigma is the root of a third of the response's energy: the partial fractions' sum is the
        // impulse response's, summed until it has decayed.
        constexpr double sigma_3 = catenae::pink_noise_design<double, 3>::sigma;
        constexpr double sigma_7 = catenae::pink_noise_design<double, 7>::sigma;
        EXPECT_NEAR(3.0 * sigma_3 * sigma_3, summed_energy<3>(2000), 1e-9);
        EXPECT_NEAR(3.0 * sigma_7 * sigma_7, summed_energy<7>(100000), 1e-9);
    }

    // @relation(CAT-PINK-002, scope=function)
    TYPED_TEST(pink_noise, TheDrawsThroughTheSectionsScaledAndClipped) {
        using sample           = TypeParam;
        using generator        = catenae::pink_noise<sample, 2, 7>;
        using design           = catenae::pink_noise_design<sample, 7>;
        const double tolerance = sizeof(sample) == sizeof(float) ? 2.0e-4 : 1.0e-12;
        for (const double crest : {12.0, 6.0}) {
            const auto made = design::from_spec({0.1, crest});
            ASSERT_TRUE(made.has_value());
            const generator           g{*made, 77u};
            constexpr std::size_t     frames = 20000;
            const std::vector<sample> out    = generator_test::run(g, frames);
            EXPECT_EQ(generator_test::run(g, frames, {1, 0, 333, 64}), out) << "any split into calls";
            EXPECT_EQ(generator_test::run(g, frames), out) << "one seed, one sequence";
            EXPECT_NE(generator_test::run(generator{*made, 78u}, frames), out);
            // The reference: each section in direct form, y = x - zero x1 + pole y1, in long double.
            for (std::size_t c = 0; c < 2; ++c) {
                std::uint32_t                             word = catenae::detail::xorshift32_start(77u, c);
                std::array<long double, design::sections> x1{};
                std::array<long double, design::sections> y1{};
                const auto                                peak = static_cast<long double>(made->peak());
                for (std::size_t n = 0; n < frames; ++n) {
                    long double x = static_cast<long double>(catenae::detail::xorshift32_centred(word)) / 16777216.0L;
                    for (std::size_t k = 0; k < design::sections; ++k) {
                        const long double y = x - static_cast<long double>(design::zeros[k]) * x1[k]
                                              + static_cast<long double>(design::poles[k]) * y1[k];
                        x1[k] = x;
                        y1[k] = y;
                        x     = y;
                    }
                    long double v = x * static_cast<long double>(made->gain());
                    v             = v > peak ? peak : (v < -peak ? -peak : v);
                    ASSERT_LE(static_cast<double>(std::fabs(static_cast<long double>(out[2 * n + c]) - v)),
                              0.1 * tolerance)
                        << "channel " << c << " frame " << n;
                }
            }
        }
        // The channels are not one another's.
        const std::vector<sample> out = generator_test::run(generator{}, 64);
        EXPECT_NE(out[0], out[1]);
    }

#if !defined(CATENAE_TEST_EMULATED)
    // @relation(CAT-PINK-003, scope=function)
    TYPED_TEST(pink_noise, ItsLevelAndCrestFactorAreItsDesigns) {
        using sample = TypeParam;
        for (const double crest : {12.0, 9.0, 6.0, 3.0}) {
            const auto made = catenae::pink_noise_design<sample>::from_spec({0.1, crest});
            ASSERT_TRUE(made.has_value());
            const catenae::pink_noise<sample, 1> g{*made};
            const generator_test::level          long_run = generator_test::level_of(g, std::size_t{1} << 22);
            EXPECT_NEAR(20.0 * std::log10(long_run.rms / 0.1), 0.0, 0.1) << crest;
            EXPECT_NEAR(long_run.crest_db, crest, 0.1) << crest;
            EXPECT_EQ(long_run.peak, static_cast<double>(made->peak())) << "the peaks reach the clip, and stop there";
            const generator_test::level short_run = generator_test::level_of(g, std::size_t{1} << 18);
            EXPECT_NEAR(20.0 * std::log10(short_run.rms / 0.1), 0.0, 0.3) << crest;
            EXPECT_NEAR(short_run.crest_db, crest, 0.3) << crest;
        }
        // The level is the design's at any level, and a new design changes it between calls.
        const auto                     loud = catenae::pink_noise_design<sample>::from_spec({0.25, 6.0});
        catenae::pink_noise<sample, 1> g{};
        g.set_design(*loud);
        EXPECT_NEAR(20.0 * std::log10(generator_test::level_of(g, std::size_t{1} << 22).rms / 0.25), 0.0, 0.1);
        EXPECT_EQ(g.peak(), loud->peak());
    }
#endif

    // @relation(CAT-PINK-004, scope=function)
    TYPED_TEST(pink_noise, MakeRefusesWhatItsCardNames) {
        using sample     = TypeParam;
        using design     = catenae::pink_noise_design<sample>;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        EXPECT_EQ(design::from_spec({0.0, 6.0}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(design::from_spec({-0.1, 6.0}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(design::from_spec({nan, 6.0}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(design::from_spec({inf, 6.0}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(design::from_spec({0.1, 2.99}).error(), catenae::status::out_of_range);
        EXPECT_EQ(design::from_spec({0.1, 12.01}).error(), catenae::status::out_of_range);
        EXPECT_EQ(design::from_spec({0.1, nan}).error(), catenae::status::out_of_range);
        EXPECT_EQ(design::from_spec({0.1, inf}).error(), catenae::status::out_of_range);
        EXPECT_TRUE(design::from_spec({0.1, 3.0}).has_value());
        EXPECT_TRUE(design::from_spec({0.1, 12.0}).has_value());
        // The peak is the RMS times the crest factor.
        const auto six = design::from_spec({0.1, 6.0});
        EXPECT_NEAR(static_cast<double>(six->peak()), 0.1 * std::pow(10.0, 6.0 / 20.0), 1e-7);
        EXPECT_EQ(six->rms(), 0.1f);
        EXPECT_EQ(six->crest_db(), 6.0f);
        // The default is from_spec({0.1, 12})'s, a constant.
        constexpr design by_default{};
        const auto       made = design::from_spec({0.1, 12.0});
        EXPECT_NEAR(static_cast<double>(by_default.gain()), static_cast<double>(made->gain()), 1e-7);
        EXPECT_NEAR(static_cast<double>(by_default.peak()), static_cast<double>(made->peak()), 1e-7);
        EXPECT_EQ(by_default.rms(), 0.1f);
        EXPECT_EQ(by_default.crest_db(), 12.0f);
    }

#if !defined(CATENAE_TEST_EMULATED)
    /// The power in each of `levels` octaves below the Nyquist frequency, the highest first, of
    /// 2^22 frames of pink noise at `crest`: the power lost at each of a cascade of half-band
    /// decimators (`down2`, in double).
    std::vector<double> octave_powers(double crest, std::size_t levels) {
        using generator = catenae::pink_noise<double, 1>;
        const generator  g{*catenae::pink_noise_design<double>::from_spec({0.1, crest})};
        generator::state st{};
        g.reset(st);
        constexpr auto half = catenae::chain(catenae::down2<double, 1>{});
        using half_t        = decltype(half);
        std::vector<std::unique_ptr<catenae::memory_of<half_t>>> memory;
        for (std::size_t k = 0; k < levels; ++k) {
            memory.push_back(std::make_unique<catenae::memory_of<half_t>>());
            half.reset(memory.back()->state);
        }
        const std::size_t   block = std::size_t{1} << levels;
        std::vector<double> a(block);
        std::vector<double> b(block);
        std::vector<double> squares(levels + 1, 0.0);
        std::vector<double> counts(levels + 1, 0.0);
        for (std::size_t done = 0; done < (std::size_t{1} << 22); done += block) {
            g.generate(st, catenae::span<double>(a));
            std::size_t n = block;
            for (std::size_t k = 0; k <= levels; ++k) {
                for (std::size_t i = 0; i < n; ++i) {
                    squares[k] += a[i] * a[i];
                }
                counts[k] += static_cast<double>(n);
                if (k < levels) {
                    n = half.process(*memory[k], catenae::span<const double>(a.data(), n),
                                     catenae::span<double>(b.data(), n / 2));
                    a.swap(b);
                }
            }
        }
        std::vector<double> powers(levels);
        for (std::size_t k = 0; k < levels; ++k) {
            powers[k] = squares[k] / counts[k] - squares[k + 1] / counts[k + 1];
        }
        return powers;
    }

    // @relation(CAT-PINK-005, CAT-PINK-006, scope=function)
    TEST(pink_noise_spectrum, EqualPowerInEveryOctaveAndAClipsTilt) {
        constexpr std::size_t     levels = 10;
        const std::vector<double> at_12  = octave_powers(12.0, levels);
        // The nine octaves below a quarter of the rate: each the mean's within 0.2 dB. (The top
        // octave is measured against the half-band's own transition, so it is not among them.)
        double mean_db = 0.0;
        for (std::size_t k = 1; k < levels; ++k) {
            mean_db += 10.0 * std::log10(at_12[k]) / static_cast<double>(levels - 1);
        }
        for (std::size_t k = 1; k < levels; ++k) {
            EXPECT_NEAR(10.0 * std::log10(at_12[k]), mean_db, 0.2) << "octave " << k;
        }
        // A clip's effect on each of the ten octaves, against the same noise at 12 dB: the top octave
        // moves most.
        const auto moves = [&](double crest, double most, double least) {
            const std::vector<double> clipped = octave_powers(crest, levels);
            const double              top     = 10.0 * std::log10(clipped[0] / at_12[0]);
            if (least >= 0.0) { // at 9 dB, where the requirement quotes the largest move alone
                EXPECT_NEAR(top, most, 0.005) << "the requirement's figure at 9 dB, reached, to its last digit";
            }
            for (std::size_t k = 0; k < levels; ++k) {
                const double change = 10.0 * std::log10(clipped[k] / at_12[k]);
                EXPECT_LE(change, most) << crest << " dB, octave " << k;
                EXPECT_GE(change, least) << crest << " dB, octave " << k;
                if (k > 0) {
                    EXPECT_LT(std::fabs(change), top) << crest << " dB, octave " << k << ": the top octave moves most";
                }
            }
        };
        moves(9.0, 0.03, 0.0);
        moves(6.0, 0.25, -0.1);
        moves(3.0, 1.1, -0.5);
    }
#endif

    /// The crest factor of a run, in dB: 20 log10 of its largest magnitude over its RMS.
    double crest_db(const std::vector<double>& run) {
        double squares = 0.0;
        double peak    = 0.0;
        for (const double v : run) {
            squares += v * v;
            peak = std::fmax(peak, std::fabs(v));
        }
        return 20.0 * std::log10(peak / std::sqrt(squares / static_cast<double>(run.size())));
    }

    // A filter after the clip raises the crest factor again: pink noise at 3 and at 6 dB, over 2^14
    // frames, through a one-pole low-pass, y = (x + y1) / 2, and through a difference of one frame,
    // x - x1, has a crest factor more than 0.5 dB above its design's.
    // @relation(CAT-PINK-007, scope=function)
    TEST(pink_noise_crest, AFilterAfterTheClipRaisesItAgain) {
        constexpr std::size_t frames = std::size_t{1} << 14;
        for (const double crest : {3.0, 6.0}) {
            const auto made = catenae::pink_noise_design<double>::from_spec({0.1, crest});
            ASSERT_TRUE(made.has_value());
            const std::vector<double> x = generator_test::run(catenae::pink_noise<double, 1>{*made}, frames);
            std::vector<double>       low(frames);
            std::vector<double>       difference(frames);
            double                    x1 = 0.0;
            double                    y1 = 0.0;
            for (std::size_t n = 0; n < frames; ++n) {
                y1            = 0.5 * (x[n] + y1);
                low[n]        = y1;
                difference[n] = x[n] - x1;
                x1            = x[n];
            }
            EXPECT_GT(crest_db(low), crest + 0.5) << crest << " dB, low-passed";
            EXPECT_GT(crest_db(difference), crest + 0.5) << crest << " dB, differenced";
        }
    }

} // namespace
