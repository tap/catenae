/// @file test_half_wave_decorrelator.cpp
/// @brief `half_wave_decorrelator` (include/catenae/half_wave_decorrelator.h): the nonlinearity on
/// each channel, its design, the stage's contract, its limits, and its audibility by Johnston's
/// masking model.
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/closed_loop.h"
#include "cancellers/itu_signals.h"
#include "cancellers/portable_random.h"
#include "catenae/half_wave_decorrelator.h"
#include "catenae_test/harness.h"
#include "catenae_test/masking.h"

namespace {

    using catenae::half_wave_decorrelator;
    using catenae::half_wave_decorrelator_design;
    namespace cn = catenae_test::cancellers;
    namespace mk = catenae_test::masking;

    /// `in` through a decorrelator in one call.
    template <typename S, std::size_t Ch>
    std::vector<S> through(const half_wave_decorrelator<S, Ch>& stage, const std::vector<S>& in) {
        typename half_wave_decorrelator<S, Ch>::state     st{};
        typename half_wave_decorrelator<S, Ch>::workspace ws{};
        std::vector<S>                                    out(in.size());
        static_cast<void>(stage.run(st, ws, catenae::span<const S>(in), catenae::span<S>(out)));
        return out;
    }


    // @relation(CAT-HALF-WAVE-DECORRELATOR-001, scope=function)
    TEST(half_wave_decorrelator, AddsEachChannelsHalfWave) {
        // At a = 0.5: the positive half-wave on channel 0, the negative on channel 1.
        EXPECT_EQ(through(half_wave_decorrelator<float, 2>{0.5f}, {0.5f, 0.5f, -0.5f, -0.5f, 0.0f, 0.0f}),
                  (std::vector<float>{0.75f, 0.5f, -0.5f, -0.75f, 0.0f, 0.0f}));
        // Even channels positive, odd negative, whatever their count.
        EXPECT_EQ(through(half_wave_decorrelator<double, 3>{1.0}, {1.0, 1.0, 1.0, -1.0, -1.0, -1.0}),
                  (std::vector<double>{2.0, 1.0, 2.0, -1.0, -2.0, -1.0}));
        EXPECT_EQ(through(half_wave_decorrelator<double, 1>{0.2}, {2.0, -2.0}), (std::vector<double>{2.4, -2.0}));
        // The expression of the formula, a / 2 formed once, bit for bit: the battery's own form at 0.5.
        std::mt19937       gen(7);
        cn::normal<double> dist(0.0, 0.3);
        std::vector<float> x(2000);
        for (float& v : x) {
            v = static_cast<float>(dist(gen));
        }
        const float              quarter = 0.25f;
        const std::vector<float> y       = through(half_wave_decorrelator<float, 2>{0.5f}, x);
        for (std::size_t i = 0; i < x.size(); i += 2) {
            EXPECT_EQ(y[i], x[i] + quarter * (x[i] + std::fabs(x[i])));
            EXPECT_EQ(y[i + 1], x[i + 1] + quarter * (x[i + 1] - std::fabs(x[i + 1])));
        }
        for (const double a : {0.1, 0.3, 0.7}) {
            const std::vector<double> xd(x.begin(), x.end());
            const std::vector<double> yd = through(half_wave_decorrelator<double, 2>{a}, xd);
            for (std::size_t i = 0; i < xd.size(); i += 2) {
                EXPECT_EQ(yd[i], xd[i] + a * 0.5 * (xd[i] + std::fabs(xd[i])));
                EXPECT_EQ(yd[i + 1], xd[i + 1] + a * 0.5 * (xd[i + 1] - std::fabs(xd[i + 1])));
            }
        }
        // A negative zero is a zero of either sign through either half-wave, and a = 0 passes x.
        const std::vector<float> zeros = through(half_wave_decorrelator<float, 2>{0.5f}, {-0.0f, -0.0f});
        EXPECT_EQ(zeros[0], 0.0f);
        EXPECT_EQ(zeros[1], 0.0f);
        EXPECT_EQ(through(half_wave_decorrelator<float, 2>{0.0f}, x), x);
        // In place: one buffer in and out.
        const half_wave_decorrelator<float, 2>      stage{0.5f};
        half_wave_decorrelator<float, 2>::state     st{};
        half_wave_decorrelator<float, 2>::workspace ws{};
        std::vector<float>                          buffer = {1.0f, 1.0f, -1.0f, -1.0f};
        static_assert(catenae::stage_traits<half_wave_decorrelator<float, 2>>::is_in_place, "in place");
        EXPECT_EQ(stage.run(st, ws, catenae::span<const float>(buffer), catenae::span<float>(buffer)), 2u);
        EXPECT_EQ(buffer, (std::vector<float>{1.5f, 1.0f, -1.0f, -1.5f}));
    }


    // @relation(CAT-HALF-WAVE-DECORRELATOR-002, scope=function)
    TEST(half_wave_decorrelator, IsConfiguredByItsDesign) {
        constexpr half_wave_decorrelator_design<double> d{0.3};
        constexpr half_wave_decorrelator<double, 2>     from_design{d};
        static_assert(from_design.design().a >= 0.3 && from_design.design().a <= 0.3, "made from a design");
        static_assert(d.with_a(0.1).a >= 0.1 && d.with_a(0.1).a <= 0.1, "a setter by name");
        static_assert(std::is_aggregate<half_wave_decorrelator_design<float>>::value, "an aggregate");
        static_assert(
            std::is_same<half_wave_decorrelator<float, 2>::design_type, half_wave_decorrelator_design<float>>::value,
            "its design");
        half_wave_decorrelator<float, 1>            stage{0.5f};
        half_wave_decorrelator<float, 1>::state     st{};
        half_wave_decorrelator<float, 1>::workspace ws{};
        const std::vector<float>                    in = {1.0f, 1.0f};
        std::vector<float>                          out(2);
        static_cast<void>(
            stage.run(st, ws, catenae::span<const float>(in.data(), 1), catenae::span<float>(out.data(), 1)));
        stage.set_design(stage.design().with_a(0.25f));
        EXPECT_EQ(stage.design().a, 0.25f);
        static_cast<void>(
            stage.run(st, ws, catenae::span<const float>(in.data() + 1, 1), catenae::span<float>(out.data() + 1, 1)));
        EXPECT_EQ(out, (std::vector<float>{1.5f, 1.25f})) << "a design set between calls is taken at the next frame";
    }


    // @relation(CAT-HALF-WAVE-DECORRELATOR-003, scope=function)
    TEST(half_wave_decorrelator, IsAStageOfNoMemory) {
        constexpr half_wave_decorrelator<float, 2>  in_float{0.5f};
        constexpr half_wave_decorrelator<double, 3> in_double{0.2};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(in_float));
        EXPECT_TRUE(catenae_test::counts_are_exact(in_float));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(in_float, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_float));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_double));
        static_assert(catenae::stage_traits<half_wave_decorrelator<double, 2>>::rests_at_zero, "no state");
        static_assert(half_wave_decorrelator<double, 2>::tail_frames() == 0, "no tail");
        // Other formats do not compile: tests/compile_fail/half_wave_decorrelator_format.cpp.
    }


    // @relation(CAT-HALF-WAVE-DECORRELATOR-005, scope=function)
    TEST(half_wave_decorrelator, ItsMeanAndANonFiniteSample) {
        // The added part's mean: a / 2 of the mean of x + |x| on an even channel, of x - |x| on an
        // odd, so for a signal of zero mean a / 2 of the mean of |x| and its opposite.
        std::mt19937        gen(11);
        cn::normal<double>  dist(0.0, 1.0);
        std::vector<double> x(20000);
        double              mean      = 0.0;
        double              magnitude = 0.0;
        for (std::size_t i = 0; i < x.size(); i += 2) {
            x[i]     = dist(gen);
            x[i + 1] = x[i];
            mean += x[i];
            magnitude += std::fabs(x[i]);
        }
        mean /= static_cast<double>(x.size() / 2);
        magnitude /= static_cast<double>(x.size() / 2);
        const std::vector<double> y    = through(half_wave_decorrelator<double, 2>{0.4}, x);
        double                    even = 0.0;
        double                    odd  = 0.0;
        for (std::size_t i = 0; i < x.size(); i += 2) {
            even += y[i] - x[i];
            odd += y[i + 1] - x[i + 1];
        }
        even /= static_cast<double>(x.size() / 2);
        odd /= static_cast<double>(x.size() / 2);
        EXPECT_NEAR(even, 0.2 * (mean + magnitude), 1e-12);
        EXPECT_NEAR(odd, 0.2 * (mean - magnitude), 1e-12);
        EXPECT_NEAR(even, 0.2 * magnitude, 0.2 * std::fabs(mean) + 1e-12) << "|x|'s share, x's mean near 0";
        // A sample not a number stays one; an infinity keeps its sign through its own half-wave and
        // through the other's is not a number, the infinity less itself.
        constexpr float          inf = std::numeric_limits<float>::infinity();
        constexpr float          nan = std::numeric_limits<float>::quiet_NaN();
        const std::vector<float> out =
            through(half_wave_decorrelator<float, 2>{0.5f}, {nan, nan, inf, -inf, -inf, inf});
        EXPECT_TRUE(std::isnan(out[0]));
        EXPECT_TRUE(std::isnan(out[1]));
        EXPECT_EQ(out[2], inf);
        EXPECT_EQ(out[3], -inf);
        EXPECT_TRUE(std::isnan(out[4]));
        EXPECT_TRUE(std::isnan(out[5]));
    }


// The masking model's signals are seconds at 48 kHz in double, past the M55's heap: the hosts'.
#if !defined(CATENAE_TEST_EMULATED)

    // The masking model on two signals whose answer the paper gives: a noise 20 dB under a noise is
    // masked (5.5 dB below the spread spectrum), and 20 dB under a tone is not (14.5 + i dB); and
    // its threshold in quiet holds a 4 kHz sine of 2^-15 at 0 dB.
    // @relation(CAT-HALF-WAVE-DECORRELATOR-004, scope=function)
    TEST(half_wave_decorrelator, TheMaskingModelIsJohnstons) {
        const mk::analysis  at48(48000.0, 2048);
        std::mt19937        gen(3);
        cn::normal<double>  dist(0.0, 1.0);
        const std::size_t   n = 48000;
        std::vector<double> noise(n);
        std::vector<double> quiet(n);
        std::vector<double> tone(n);
        for (std::size_t i = 0; i < n; ++i) {
            noise[i] = 0.1 * dist(gen);
            quiet[i] = 0.01 * dist(gen);
            tone[i]  = 0.1 * std::sqrt(2.0) * std::sin(2.0 * mk::pi * 1000.0 * static_cast<double>(i) / 48000.0);
        }
        std::vector<double> noisy(n);
        std::vector<double> tonal(n);
        for (std::size_t i = 0; i < n; ++i) {
            noisy[i] = noise[i] + quiet[i];
            tonal[i] = tone[i] + quiet[i];
        }
        const mk::nmr_result under_noise = mk::nmr(at48, noise, noisy);
        const mk::nmr_result under_tone  = mk::nmr(at48, tone, tonal);
        std::printf("[ masking ] a noise 20 dB under a noise: largest %.1f dB, mean %.1f; under a 1 kHz tone: "
                    "largest %.1f dB in band %u, mean %.1f, %u of %u frames past 0 dB\n",
                    under_noise.largest, under_noise.mean, under_tone.largest, static_cast<unsigned>(under_tone.band),
                    under_tone.mean, static_cast<unsigned>(under_tone.audible),
                    static_cast<unsigned>(under_tone.frames));
        EXPECT_EQ(under_noise.audible, 0u);
        EXPECT_EQ(under_tone.audible, under_tone.frames);
        // The threshold in quiet: the 4 kHz sine alone against silence is at it in its band.
        std::vector<double> sine(2048);
        for (std::size_t i = 0; i < sine.size(); ++i) {
            sine[i] = std::ldexp(1.0, -15) * std::sin(2.0 * mk::pi * 4000.0 * static_cast<double>(i) / 48000.0);
        }
        const std::vector<double> silence(2048, 0.0);
        const std::vector<double> t   = at48.threshold(silence);
        const std::vector<double> e   = at48.band_energy(sine);
        double                    sum = 0.0;
        for (const double v : e) {
            sum += v;
        }
        EXPECT_NEAR(10.0 * std::log10(sum / t[17]), 0.0, 0.01) << "band 18, 3700 to 4400 Hz";
    }


    /// A material's audibility through the decorrelator at a, both channels, in double.
    struct audibility {
        mk::nmr_result positive;
        mk::nmr_result negative;
    };

    audibility audible(const mk::analysis& a, const std::vector<double>& x, double factor) {
        std::vector<double> pair(2 * x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            pair[2 * i]     = x[i];
            pair[2 * i + 1] = x[i];
        }
        const std::vector<double> y = through(half_wave_decorrelator<double, 2>{factor}, pair);
        std::vector<double>       y0(x.size());
        std::vector<double>       y1(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            y0[i] = y[2 * i];
            y1[i] = y[2 * i + 1];
        }
        return {mk::nmr(a, x, y0), mk::nmr(a, x, y1)};
    }

    /// x at an RMS of -20 dB of full scale.
    std::vector<double> at_minus_20(std::vector<double> x) {
        double e = 0.0;
        for (const double v : x) {
            e += v * v;
        }
        const double g = 0.1 / std::sqrt(e / static_cast<double>(x.size()));
        for (double& v : x) {
            v *= g;
        }
        return x;
    }


    // Each material at -20 dB of full scale, the positive half-wave's figures pinned: the frames past
    // 0 dB within 2 and the largest ratio within 0.5 dB, the negative half-wave's within 1.5 dB of it:
    // within 0.6 dB on every material and factor but the voiced near end at 0.5, 27.4 against 26.0.
    // @relation(CAT-HALF-WAVE-DECORRELATOR-004, scope=function)
    TEST(half_wave_decorrelator, ItsAudibilityByJohnstonsModel) {
        struct material {
            const char*         name;
            double              rate;
            std::vector<double> x;
            std::size_t         audible[4]; ///< at a = 0.1, 0.2, 0.3 and 0.5
            double              largest[4]; ///< dB
        };
        const material materials[] = {
            {"P.501 CSS, 48 kHz",
             48000.0,
             at_minus_20(cn::itu::make_css_at(cn::itu::css_config{}, 48000.0)),
             {5, 9, 12, 35},
             {4.8, 10.5, 13.8, 17.7}},
            {"P.501 CSS, 16 kHz",
             16000.0,
             at_minus_20(cn::itu::make_css_at(cn::itu::css_config{}, 16000.0)),
             {0, 0, 3, 4},
             {-7.8, -2.1, 1.2, 5.1}},
            {"chord, 48 kHz",
             48000.0,
             at_minus_20(cn::music_near_end<double>(10 * 48000, 5)),
             {467, 467, 467, 467},
             {11.2, 16.9, 20.1, 24.4}},
            {"speech-like, 16 kHz",
             16000.0,
             at_minus_20(cn::ar_near_end<double>(10 * 16000, 5)),
             {311, 311, 311, 311},
             {15.5, 21.1, 24.2, 27.8}},
            {"voiced, 16 kHz",
             16000.0,
             at_minus_20(cn::voiced_near_end<double>(10 * 16000, 5)),
             {311, 311, 311, 311},
             {13.5, 19.4, 22.5, 26.0}},
        };
        const double       factors[] = {0.1, 0.2, 0.3, 0.5};
        const mk::analysis at48(48000.0, 2048);
        const mk::analysis at16(16000.0, 1024);
        for (const material& m : materials) {
            for (std::size_t f = 0; f < 4; ++f) {
                SCOPED_TRACE(m.name);
                const audibility r = audible(m.rate > 20000.0 ? at48 : at16, m.x, factors[f]);
                for (const auto& side :
                     {std::make_pair("positive", r.positive), std::make_pair("negative", r.negative)}) {
                    std::printf("[ masking ] %-20s a = %.1f %s: %4u of %4u frames past 0 dB, largest %6.1f dB in band "
                                "%2u, mean of each frame's largest %6.1f dB\n",
                                m.name, factors[f], side.first, static_cast<unsigned>(side.second.audible),
                                static_cast<unsigned>(side.second.frames), side.second.largest,
                                static_cast<unsigned>(side.second.band), side.second.mean);
                }
                EXPECT_NEAR(static_cast<double>(r.positive.audible), static_cast<double>(m.audible[f]), 2.0);
                EXPECT_NEAR(r.positive.largest, m.largest[f], 0.5);
                EXPECT_NEAR(r.negative.largest, r.positive.largest, 1.5);
                if (m.audible[f] >= 300) {
                    EXPECT_EQ(r.positive.audible, r.positive.frames) << "every frame";
                }
            }
        }
    }

#endif

} // namespace
