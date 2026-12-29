// Copyright 2026 Timothy Place

/// @file test_crossover_response.cpp
/// @brief What the crossover does to a signal: the plain sum's flatness as the model measures it,
/// each band against a closed form worked from the definitions, the bands' phase where two cross,
/// the latency and the tails the design reports against what the stage does.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ crossover ]" is a number
/// crossover/README.md quotes. Under an emulator the sweeps stride, and say so.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/detail/residue.h"
#include "catenae_test/floating_point.h"
#include "crossover_support.h"
#include "sketch/crossover.h"

namespace {

    using crossover_test::closed_form;
    using crossover_test::count;
    using crossover_test::decibels;
    using crossover_test::k_pi;
    using crossover_test::k_rate;
    using crossover_test::layout;
    using crossover_test::name_of;
    using crossover_test::spec_of;
    using crossover_test::tone_gains;
    using sketch::crossover;
    using sketch::crossover_design;
    using sketch::redesign;

#if defined(CATENAE_TEST_EMULATED)
    constexpr bool k_emulated = true;
#else
    constexpr bool k_emulated = false;
#endif

    const char* order_name(std::size_t order) {
        static const char* const names[] = {"",     "order 1",  "LR2",  "order 3",  "LR4",  "order 5",
                                            "LR6",  "order 7",  "LR8",  "order 9",  "LR10", "order 11",
                                            "LR12", "order 13", "LR14", "order 15", "LR16"};
        return names[order];
    }

    template <typename S>
    class CrossoverResponse : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(CrossoverResponse, formats, );

    /// The model's tones: `n` from 20 Hz to 20 kHz, evenly in the logarithm.
    std::vector<double> model_tones(std::size_t n) {
        std::vector<double> out(n);
        for (std::size_t i = 0; i < n; ++i) {
            out[i] = 20.0 * std::pow(1000.0, static_cast<double>(i) / static_cast<double>(n - 1));
        }
        return out;
    }

    constexpr std::array<layout, 4> k_layouts = {layout::octave, layout::third, layout::low_third, layout::wide};

    /// The worst |sum| from 0 dB over the model's tones, for one count of bands, by layout.
    template <typename S, std::size_t Bands, std::size_t Order>
    void flatness_at(std::array<double, 4>& worst) {
        const std::vector<double> tones = model_tones(k_emulated ? 3 : 36);
        for (std::size_t which = 0; which < k_layouts.size(); ++which) {
            const auto design = crossover_design<S, Bands, Order>::from_spec(spec_of<S, Bands>(k_layouts[which]));
            ASSERT_TRUE(design.has_value());
            for (const double hertz : tones) {
                // A board runs fewer tones and fewer counts of bands, each settled as long: a start not yet
                // decayed is not the tree's flatness.
                const auto gains = tone_gains(*design, hertz / k_rate, 20000, 12000);
                worst[which]     = std::max(worst[which], std::fabs(decibels(std::abs(gains[Bands]))));
            }
        }
    }

    /// The same over 2 to 10 bands (2, 5 and 10 under an emulator), printed, and held under `bound`.
    template <typename S, std::size_t Order>
    void flatness(double bound) {
        std::array<double, 4> worst{};
        flatness_at<S, 2, Order>(worst);
        flatness_at<S, 5, Order>(worst);
        flatness_at<S, 10, Order>(worst);
        if (!k_emulated) {
            flatness_at<S, 3, Order>(worst);
            flatness_at<S, 4, Order>(worst);
            flatness_at<S, 6, Order>(worst);
            flatness_at<S, 7, Order>(worst);
            flatness_at<S, 8, Order>(worst);
            flatness_at<S, 9, Order>(worst);
        }
        const double all = *std::max_element(worst.begin(), worst.end());
        // 'low third' has crossovers from 22.4 Hz up: after the model's 20000 frames its sections
        // have not settled to a double's digits, so in double that layout is held to less.
        const double settled = std::max(std::max(worst[0], worst[1]), worst[3]);
        EXPECT_LT(settled, bound);
        std::printf(
            "[ crossover ] flat, %s, %s, %s: worst |sum| from 0 dB, by layout: octave %.3g, third %.3g, low third %.3g, "
            "wide %.3g; the four %.3g dB\n",
            k_emulated ? "2, 5 and 10 bands and 3 tones" : "2 to 10 bands and 36 tones", name_of<S>(),
            order_name(Order), worst[0], worst[1], worst[2], worst[3], all);
        EXPECT_LT(all, sizeof(S) == 4 ? bound : 1e-5);
    }

    // The plain sum of the bands is flat: the model's measurement (its section D), on the stage. The
    // bounds are this test's own, some ten times what it measures; crossover/compare_with_model.py
    // sets the figures printed here beside the model's.
    TYPED_TEST(CrossoverResponse, TheSumIsFlatAsTheModelMeasuresIt) {
        using S            = TypeParam;
        const double bound = sizeof(S) == 4 ? 5e-3 : 1e-11;
        flatness<S, 4>(bound);
        flatness<S, 8>(bound);
        flatness<S, 2>(bound);
        flatness<S, 3>(bound);
        flatness<S, 1>(sizeof(S) == 4 ? 1e-5 : 1e-13);
    }

    // At order 1 the bands' sum is the input: no all-pass at all, and the difference the arithmetic's.
    TYPED_TEST(CrossoverResponse, AtOrderOneTheSumIsTheInput) {
        using S = TypeParam;
        std::array<double, 4> worst{};
        flatness_at<S, 2, 1>(worst);
        flatness_at<S, 10, 1>(worst);
        const double flat = *std::max_element(worst.begin(), worst.end());
        // And frame by frame, on noise: the largest difference of the sum from the input.
        const auto design = crossover_design<S, 10, 1>::from_spec(spec_of<S, 10>(layout::wide));
        ASSERT_TRUE(design.has_value());
        crossover_test::rig<S, 1, 10, 1, redesign::steps> mine(crossover<S, 1, 10, 1, redesign::steps>{*design});
        const auto in  = crossover_test::noise_of<S>(k_emulated ? 2000 : 48000, 41);
        const auto out = mine.run(in);
        double     far = 0.0;
        for (std::size_t n = 0; n < in.size(); ++n) {
            S sum = out[n * 10];
            for (std::size_t b = 1; b < 10; ++b) {
                sum += out[n * 10 + b];
            }
            far = std::max(far, std::fabs(static_cast<double>(sum) - static_cast<double>(in[n])));
        }
        const double epsilon = static_cast<double>(std::numeric_limits<S>::epsilon());
        std::printf(
            "[ crossover ] order 1, %s: worst |sum| from 0 dB over 2 and 10 bands %.3g dB; on noise of peak 0.5 through "
            "10 bands the sum is within %.3g of the input, %.1f of the type's epsilon\n",
            name_of<S>(), flat, far, far / epsilon);
        EXPECT_LT(flat, sizeof(S) == 4 ? 1e-5 : 1e-13);
        EXPECT_LT(far, 64.0 * epsilon);
    }

    /// The largest distance of a measured band from the closed form over a few tones, and the largest
    /// departure of the closed form's own sum from a magnitude of 1.
    template <typename S, std::size_t Bands, std::size_t Order>
    void bands_at(layout which, double& far, double& sum_far) {
        const auto design = crossover_design<S, Bands, Order>::from_spec(spec_of<S, Bands>(which));
        ASSERT_TRUE(design.has_value());
        const closed_form exact(crossover_test::g_of(*design), Order);
        // A split of a high order has sections of high Q, which take longer to settle to a double's digits.
        const std::size_t settle = Order > 8 ? 240000 : 30000;
        for (const double hertz : {50.0, 300.0, 1000.0, 5000.0, 15000.0}) {
            const auto           gains = tone_gains(*design, hertz / k_rate, settle, 12000);
            const auto           want  = exact.bands(hertz / k_rate);
            std::complex<double> sum(0.0, 0.0);
            for (std::size_t b = 0; b < Bands; ++b) {
                far = std::max(far, std::abs(gains[b] - want[b]));
                sum += want[b];
            }
            sum_far = std::max(sum_far, std::fabs(std::abs(sum) - 1.0));
            far     = std::max(far, std::abs(gains[Bands] - sum));
        }
    }

    // Each band alone, and the sum, against the closed form at five tones: the tree is the model's
    // shape, each side the Butterworth it should be and each all-pass the sum of a split's two sides.
    TYPED_TEST(CrossoverResponse, EachBandIsTheClosedForm) {
        using S            = TypeParam;
        const double bound = sizeof(S) == 4 ? 5e-4 : 1e-10;
        const auto   check = [bound](const char* what, double far, double sum_far) {
            std::printf(
                "[ crossover ] bands, %s, %s: the bands and their sum within %.3g of the closed form at 5 tones; the closed "
                  "form's sum within %.3g of magnitude 1\n",
                name_of<S>(), what, far, sum_far);
            EXPECT_LT(far, bound) << what;
            EXPECT_LT(sum_far, 1e-12) << what;
        };
        double far = 0.0;
        double sum = 0.0;
        bands_at<S, 2, 4>(layout::wide, far, sum);
        bands_at<S, 3, 4>(layout::wide, far, sum);
        bands_at<S, 5, 4>(layout::wide, far, sum);
        bands_at<S, 8, 4>(layout::octave, far, sum);
        check("LR4 at 2, 3, 5 and 8 bands", far, sum);
        far = sum = 0.0;
        bands_at<S, 2, 8>(layout::wide, far, sum);
        bands_at<S, 3, 8>(layout::wide, far, sum);
        bands_at<S, 5, 8>(layout::wide, far, sum);
        bands_at<S, 8, 8>(layout::octave, far, sum);
        check("LR8 at 2, 3, 5 and 8 bands", far, sum);
        far = sum = 0.0;
        bands_at<S, 2, 1>(layout::wide, far, sum);
        bands_at<S, 5, 1>(layout::wide, far, sum);
        check("order 1 at 2 and 5 bands", far, sum);
        far = sum = 0.0;
        bands_at<S, 2, 2>(layout::wide, far, sum);
        bands_at<S, 5, 2>(layout::wide, far, sum);
        check("LR2 at 2 and 5 bands", far, sum);
        far = sum = 0.0;
        bands_at<S, 2, 3>(layout::wide, far, sum);
        bands_at<S, 5, 3>(layout::wide, far, sum);
        check("order 3 at 2 and 5 bands", far, sum);
        far = sum = 0.0;
        bands_at<S, 3, 5>(layout::wide, far, sum);
        bands_at<S, 3, 6>(layout::wide, far, sum);
        bands_at<S, 3, 7>(layout::wide, far, sum);
        check("orders 5, 6 and 7 at 3 bands", far, sum);
        if (!k_emulated) {
            far = sum = 0.0;
            bands_at<S, 3, 9>(layout::wide, far, sum);
            bands_at<S, 3, 10>(layout::wide, far, sum);
            bands_at<S, 3, 11>(layout::wide, far, sum);
            bands_at<S, 3, 12>(layout::wide, far, sum);
            check("orders 9 to 12 at 3 bands", far, sum);
            far = sum = 0.0;
            bands_at<S, 3, 13>(layout::wide, far, sum);
            bands_at<S, 3, 14>(layout::wide, far, sum);
            bands_at<S, 3, 15>(layout::wide, far, sum);
            bands_at<S, 3, 16>(layout::wide, far, sum);
            check("orders 13 to 16 at 3 bands", far, sum);
        }
    }

    /// The phase between the two bands either side of each crossover, at the crossover, in degrees: the
    /// largest distance from `want`; and how far the stage's angles are from the closed form's.
    template <typename S, std::size_t Bands, std::size_t Order>
    double phase_at_crossovers(layout which, double want, double& from_closed) {
        const auto spec   = spec_of<S, Bands>(which);
        const auto design = crossover_design<S, Bands, Order>::from_spec(spec);
        EXPECT_TRUE(design.has_value());
        const closed_form exact(crossover_test::g_of(*design), Order);
        double            far = 0.0;
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            const double nu    = static_cast<double>(spec.frequency[s]);
            const auto   gains = tone_gains(*design, nu, 30000, 12000);
            const auto   ideal = exact.bands(nu);
            const double turn  = std::fabs(std::arg(gains[s + 1] / gains[s])) * 180.0 / k_pi;
            far                = std::max(far, std::fabs(turn - want));
            from_closed =
                std::max(from_closed, std::fabs(turn - std::fabs(std::arg(ideal[s + 1] / ideal[s])) * 180.0 / k_pi));
            if (which == layout::wide) {
                // Each of the two is half the power at an odd order and half the amplitude at an even one,
                // where the other crossovers are far.
                const double level = Order % 2 == 0 ? 0.5 : std::sqrt(0.5);
                EXPECT_NEAR(std::abs(gains[s]), level, 2e-3);
                EXPECT_NEAR(std::abs(gains[s + 1]), level, 2e-3);
            }
        }
        return far;
    }

    // At an even order two bands are in phase where they cross, whatever the layout, and 6 dB down where
    // the others are far. At an odd one the two sides of a split are a quarter turn apart, each 3 dB
    // down; and with more than two bands a neighbour has passed the other splits' sides too, so how far
    // two neighbours are from a quarter turn is the layout's: a few degrees at crossovers far apart,
    // tens of them at an octave or a third of one. A Limit.
    TYPED_TEST(CrossoverResponse, TheBandsArePhasedAsTheirOrderIs) {
        using S            = TypeParam;
        const double bound = sizeof(S) == 4 ? 0.05 : 1e-6;
        double       off   = 0.0;
        const double lr2   = phase_at_crossovers<S, 4, 2>(layout::wide, 0.0, off);
        const double lr4   = phase_at_crossovers<S, 4, 4>(layout::wide, 0.0, off);
        const double lr8   = phase_at_crossovers<S, 4, 8>(layout::wide, 0.0, off);
        const double lr2t  = phase_at_crossovers<S, 4, 2>(layout::third, 0.0, off);
        const double lr4t  = phase_at_crossovers<S, 4, 4>(layout::third, 0.0, off);
        const double lr8t  = phase_at_crossovers<S, 4, 8>(layout::third, 0.0, off);
        const double two1  = phase_at_crossovers<S, 2, 1>(layout::wide, 90.0, off);
        const double two3  = phase_at_crossovers<S, 2, 3>(layout::wide, 90.0, off);
        std::printf(
            "[ crossover ] phase between neighbours at their crossover, %s: at 4 bands LR2, LR4 and LR8 within %.3g, "
            "%.3g and %.3g degrees of 0 from 40 Hz to 12 kHz and %.3g, %.3g and %.3g a third of an octave apart; at 2 "
            "bands orders 1 and 3 within %.3g and %.3g degrees of 90\n",
            name_of<S>(), lr2, lr4, lr8, lr2t, lr4t, lr8t, two1, two3);
        for (const double far : {lr2, lr4, lr8, lr2t, lr4t, lr8t, two1, two3}) {
            EXPECT_LT(far, bound);
        }
        const std::array<double, 4> apart  = {phase_at_crossovers<S, 4, 1>(layout::wide, 90.0, off),
                                              phase_at_crossovers<S, 4, 3>(layout::wide, 90.0, off),
                                              phase_at_crossovers<S, 4, 5>(layout::wide, 90.0, off),
                                              phase_at_crossovers<S, 4, 7>(layout::wide, 90.0, off)};
        const std::array<double, 4> octave = {phase_at_crossovers<S, 4, 1>(layout::octave, 90.0, off),
                                              phase_at_crossovers<S, 4, 3>(layout::octave, 90.0, off),
                                              phase_at_crossovers<S, 4, 5>(layout::octave, 90.0, off),
                                              phase_at_crossovers<S, 4, 7>(layout::octave, 90.0, off)};
        const std::array<double, 4> third  = {phase_at_crossovers<S, 4, 1>(layout::third, 90.0, off),
                                              phase_at_crossovers<S, 4, 3>(layout::third, 90.0, off),
                                              phase_at_crossovers<S, 4, 5>(layout::third, 90.0, off),
                                              phase_at_crossovers<S, 4, 7>(layout::third, 90.0, off)};
        std::printf(
            "[ crossover ] limit, odd orders' phase, %s, 4 bands: neighbours depart from 90 degrees at orders 1, 3, 5 and "
            "7 by %.3g, %.3g, %.2g and %.2g with crossovers from 40 Hz to 12 kHz, by %.1f, %.1f, %.2f and %.2f an octave "
            "apart, and by %.1f, %.1f, %.1f and %.1f a third of an octave apart\n",
            name_of<S>(), apart[0], apart[1], apart[2], apart[3], octave[0], octave[1], octave[2], octave[3], third[0],
            third[1], third[2], third[3]);
        std::printf("[ crossover ] phase, %s: every angle above is within %.3g degrees of the closed form's\n",
                    name_of<S>(), off);
        EXPECT_LT(off, bound);
        EXPECT_GT(octave[0], 50.0);
        EXPECT_GT(octave[1], 14.0);
        EXPECT_GT(third[0], 70.0);
        EXPECT_GT(third[1], 50.0);
        EXPECT_LT(apart[0], 6.0);
    }

    /// A crossover's impulse response: `frames` of every band, channel 0.
    template <typename S, std::size_t Bands, std::size_t Order>
    std::vector<S> impulse_of(const crossover_design<S, Bands, Order>& design, std::size_t frames) {
        crossover_test::rig<S, 1, Bands, Order, redesign::steps> mine(
            crossover<S, 1, Bands, Order, redesign::steps>{design});
        std::vector<S> in(frames, S{0});
        if (!in.empty()) {
            in.front() = S{1};
        }
        return mine.run(in);
    }

    /// The group delay, in frames, of a response at `nu` cycles per sample: the real part of the
    /// quotient of the transform of n h[n] and the transform of h[n].
    double delay_at(const std::vector<double>& h, double nu) {
        std::complex<double> top(0.0, 0.0);
        std::complex<double> bottom(0.0, 0.0);
        for (std::size_t n = 0; n < h.size(); ++n) {
            const double               turns = nu * static_cast<double>(n);
            const double               phase = -2.0 * k_pi * (turns - std::floor(turns));
            const std::complex<double> e(std::cos(phase), std::sin(phase));
            top += static_cast<double>(n) * h[n] * e;
            bottom += h[n] * e;
        }
        return (top / bottom).real();
    }

    /// What the latency a design reports is against the delay its stage has: the delay of the sum at
    /// DC against the nominal, and its largest departure at the card's points, and over a finer sweep,
    /// against the deviation.
    template <std::size_t Bands, std::size_t Order>
    void latency_of(layout which) {
        const auto spec   = spec_of<double, Bands>(which);
        const auto design = crossover_design<double, Bands, Order>::from_spec(spec);
        ASSERT_TRUE(design.has_value());
        const std::size_t   frames = k_emulated ? 8192 : 65536;
        const auto          bands  = impulse_of(*design, frames);
        std::vector<double> sum(frames, 0.0);
        std::vector<double> lowest(frames, 0.0);
        for (std::size_t n = 0; n < frames; ++n) {
            for (std::size_t b = 0; b < Bands; ++b) {
                sum[n] += bands[n * Bands + b];
            }
            lowest[n] = bands[n * Bands];
        }
        const catenae::stage_latency reported = design->latency();
        const double                 at_dc    = delay_at(sum, 0.0);
        EXPECT_NEAR(at_dc, static_cast<double>(reported.nominal), 1e-5 * at_dc + 1e-6);
        // The card's points: Nyquist, and each crossover's corner times 2^(j/4), j from -8 to 8.
        double stated = std::fabs(delay_at(sum, 0.5) - at_dc);
        double finer  = stated;
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            const double corner = static_cast<double>(spec.frequency[s]);
            for (int j = -8; j <= 8; ++j) {
                // The card's point is in the tangent's scale: tan(pi nu) = g 2^(j/4).
                const double nu = std::atan(std::tan(k_pi * corner) * std::pow(2.0, 0.25 * j)) / k_pi;
                stated          = std::max(stated, std::fabs(delay_at(sum, nu) - at_dc));
            }
            if (!k_emulated) {
                for (int j = -160; j <= 160; ++j) {
                    const double nu = std::atan(std::tan(k_pi * corner) * std::pow(2.0, j / 64.0)) / k_pi;
                    finer           = std::max(finer, std::fabs(delay_at(sum, nu) - at_dc));
                }
            }
        }
        finer = std::max(finer, stated);
        EXPECT_NEAR(stated, static_cast<double>(reported.deviation), 1e-4 * stated + 1e-6);
        // The lowest band's own delay at DC is the sum's, at every order from 2.
        const double band = delay_at(lowest, 0.0);
        std::printf(
            "[ crossover ] latency, double, %lu bands, %s, '%s': reported %.6f +/- %.6f frames; the sum's delay at DC "
            "%.6f, its largest departure at the card's points %.6f and over 64 points to the octave %.6f (%.4f of the "
            "reported); the lowest band's delay at DC %.6f\n",
            count(Bands), order_name(Order), crossover_test::name_of(which), static_cast<double>(reported.nominal),
            static_cast<double>(reported.deviation), at_dc, stated, finer,
            finer / static_cast<double>(reported.deviation), band);
        EXPECT_NEAR(band, at_dc, 1e-6 * at_dc);
    }

    // The latency a design reports is the sum's group delay at DC, and its deviation the largest
    // departure over the card's points. What lies between the points is printed: a Limit.
    TEST(CrossoverNumbers, TheLatencyIsTheSumsDelay) {
        latency_of<3, 4>(layout::third);
        latency_of<3, 8>(layout::third);
        latency_of<4, 4>(layout::wide);
        latency_of<3, 3>(layout::third);
        latency_of<3, 2>(layout::third);
        if (!k_emulated) {
            latency_of<8, 4>(layout::third);
            latency_of<4, 8>(layout::wide);
            latency_of<3, 5>(layout::third);
        }
        // Order 1 has no all-pass: the sum is the input, and it reports 0, which is no band's own delay.
        const auto one = crossover_design<double, 4, 1>::from_spec(spec_of<double, 4>(layout::wide));
        ASSERT_TRUE(one.has_value());
        EXPECT_EQ(one->latency().nominal, 0.0f);
        EXPECT_EQ(one->latency().deviation, 0.0f);
        const std::size_t   frames = k_emulated ? 8192 : 65536;
        const auto          bands  = impulse_of(*one, frames);
        std::vector<double> lowest(frames, 0.0);
        for (std::size_t n = 0; n < frames; ++n) {
            lowest[n] = bands[n * 4];
        }
        const double band = delay_at(lowest, 0.0);
        std::printf(
            "[ crossover ] limit, order 1's latency, double, 4 bands, 'wide': reported 0 +/- 0 frames, the sum's; the "
            "lowest band's delay at DC is %.4f\n",
            band);
        EXPECT_GT(band, 100.0);
        // A float design reports what a double one of the same spec does, to the float's digits.
        const auto f = crossover_design<float, 4, 4>::from_spec(spec_of<float, 4>(layout::wide));
        const auto d = crossover_design<double, 4, 4>::from_spec(spec_of<double, 4>(layout::wide));
        ASSERT_TRUE(f.has_value() && d.has_value());
        EXPECT_NEAR(f->latency().nominal, d->latency().nominal, 1e-4f * d->latency().nominal);
        EXPECT_NEAR(f->latency().deviation, d->latency().deviation, 1e-4f * d->latency().deviation);
    }

    /// A reported latency against the sum's delay worked from the Butterworth poles, at the crossovers
    /// `g`: its nominal is the delay at DC, its deviation the largest departure at the card's points,
    /// and `worst` takes the largest departure over a fine sweep, over the reported one.
    void latency_against_poles(const std::vector<double>& g, std::size_t order, catenae::stage_latency reported,
                               double loose, double& worst) {
        const double nominal   = static_cast<double>(reported.nominal);
        const double deviation = static_cast<double>(reported.deviation);
        const double at_dc     = crossover_test::sum_delay_from_poles(g, order, 0.0);
        double       stated    = std::fabs(crossover_test::sum_delay_from_poles(g, order, 1e7) - at_dc);
        double       finer     = stated;
        const int    octaves   = k_emulated ? 2 : 4;
        for (const double corner : g) {
            for (int j = -64 * octaves; j <= 64 * octaves; ++j) {
                const double far =
                    std::fabs(crossover_test::sum_delay_from_poles(g, order, corner * std::exp2(j / 64.0)) - at_dc);
                finer = std::max(finer, far);
                if (j % 16 == 0 && std::abs(j) <= 128) {
                    stated = std::max(stated, far);
                }
            }
        }
        EXPECT_NEAR(nominal, at_dc, loose * at_dc) << order;
        EXPECT_NEAR(deviation, stated, 4.0 * loose * stated) << order;
        worst = std::max(worst, finer / deviation);
    }

    template <typename S, std::size_t Bands, std::size_t Order>
    void latency_from_poles(const std::vector<double>& hertz, double& worst) {
        const auto design = crossover_design<S, Bands, Order>::from_spec(spec_of<S, Bands>(hertz));
        ASSERT_TRUE(design.has_value());
        latency_against_poles(crossover_test::g_of(*design), Order, design->latency(), sizeof(S) == 4 ? 2e-5 : 1e-6,
                              worst);
    }

    /// That over layouts at one order: the four at 3 and 4 bands, and 25 of crossovers drawn from 20 Hz
    /// to 22 kHz, evenly in the logarithm, at each of 2, 3, 4 and 8 bands. On a board, in float alone,
    /// the four at 3 bands and 4 drawn, all its code memory has room for.
    template <typename S, std::size_t Order>
    void latency_at(double& worst) {
        for (const layout which : k_layouts) {
            latency_from_poles<S, 3, Order>(crossover_test::layout_hertz(which, 3), worst);
#if !defined(CATENAE_TEST_EMULATED)
            latency_from_poles<S, 4, Order>(crossover_test::layout_hertz(which, 4), worst);
#endif
        }
        crossover_test::noise source(static_cast<std::uint32_t>(101 + Order));
        const auto            drawn = [&source](std::size_t bands) {
            std::vector<double> out(bands - 1);
            for (double& v : out) {
                v = 20.0 * std::pow(1100.0, 0.5 * (source.next() + 1.0));
            }
            std::sort(out.begin(), out.end());
            return out;
        };
        for (int i = 0; i < (k_emulated ? 4 : 25); ++i) {
            latency_from_poles<S, 3, Order>(drawn(3), worst);
#if !defined(CATENAE_TEST_EMULATED)
            latency_from_poles<S, 2, Order>(drawn(2), worst);
            latency_from_poles<S, 4, Order>(drawn(4), worst);
            latency_from_poles<S, 8, Order>(drawn(8), worst);
#endif
        }
    }

    template <typename S, std::size_t... Orders>
    void latency_at_every_order(std::array<double, 17>& worst, std::index_sequence<Orders...>) {
        (latency_at<S, Orders + 2>(worst[Orders + 2]), ...);
    }

    // The reported latency at every order from 2, against the delay worked from the Butterworth poles:
    // the nominal, the deviation at the card's points, and, a Limit, how far past it the delay goes
    // between them.
    TYPED_TEST(CrossoverResponse, TheLatencyIsTheSumsDelayAtEveryOrder) {
        using S = TypeParam;
        std::array<double, 17> worst{};
        if constexpr (k_emulated && sizeof(S) == 8) {
            std::printf(
                "[ crossover ] the latency's points: not run in double on a board, whose code memory has no room for both\n");
            return;
        }
        else {
            latency_at_every_order<S>(worst, std::make_index_sequence<15>{});
        }
        std::printf(
            "[ crossover ] limit, the latency's points, %s: the sum's delay departs from the nominal by, of the reported "
            "deviation, at most",
            name_of<S>());
        for (std::size_t order = 2; order <= 16; ++order) {
            std::printf(" %.4f%s", worst[order], order < 16 ? "," : " at orders 2 to 16");
        }
        const double most = *std::max_element(worst.begin(), worst.end());
        std::printf(" (%s): %.4f\n", k_emulated ? "8 layouts each" : "108 layouts each", most);
        EXPECT_LT(most, 1.1);
        EXPECT_GE(*std::min_element(worst.begin() + 2, worst.end()), 0.9999);
    }

    // The nominal is less than its own deviation where the all-pass's delay peaks near a corner: orders
    // 3, 7, 11 and 15, whose reported range takes in a delay below zero that no frequency has.
    TEST(CrossoverNumbers, WhereTheDeviationIsPastTheNominal) {
        const auto o3  = crossover_design<double, 3, 3>::from_spec(spec_of<double, 3>(layout::third));
        const auto o7  = crossover_design<double, 3, 7>::from_spec(spec_of<double, 3>(layout::third));
        const auto o11 = crossover_design<double, 3, 11>::from_spec(spec_of<double, 3>(layout::third));
        const auto o15 = crossover_design<double, 3, 15>::from_spec(spec_of<double, 3>(layout::third));
        ASSERT_TRUE(o3.has_value() && o7.has_value() && o11.has_value() && o15.has_value());
        std::printf(
            "[ crossover ] latency, double, 3 bands, 'third': order 3 %.2f +/- %.2f, order 7 %.2f +/- %.2f, order 11 %.2f "
            "+/- %.2f, order 15 %.2f +/- %.2f frames\n",
            static_cast<double>(o3->latency().nominal), static_cast<double>(o3->latency().deviation),
            static_cast<double>(o7->latency().nominal), static_cast<double>(o7->latency().deviation),
            static_cast<double>(o11->latency().nominal), static_cast<double>(o11->latency().deviation),
            static_cast<double>(o15->latency().nominal), static_cast<double>(o15->latency().deviation));
        EXPECT_GT(o7->latency().deviation, o7->latency().nominal);
        EXPECT_GT(o11->latency().deviation, o11->latency().nominal);
        EXPECT_GT(o15->latency().deviation, o15->latency().nominal);
    }

    /// A residue as a double, by its bits: a double stage's is float's smallest positive value, which
    /// a thread that flushes to zero reads as 0 in any arithmetic.
    double residue_of(float residue) {
        const std::uint32_t bits = catenae::detail::residue_bits(residue);
        if (((bits >> 23U) & 0xFFU) == 0) {
            return std::ldexp(static_cast<double>(bits & 0x7FFFFFU), -149);
        }
        return static_cast<double>(residue);
    }

    /// After a full-scale square wave and then the exact tail of zero input, the largest output of
    /// any band over 256 frames more, as a multiple of the residue; with `large`, from memory near
    /// the largest the type holds in place of the square wave.
    template <typename S, std::size_t Bands, std::size_t Order>
    double after_its_tail(layout which, bool large, std::size_t& tail) {
        const auto design = crossover_design<S, Bands, Order>::from_spec(spec_of<S, Bands>(which));
        EXPECT_TRUE(design.has_value());
        crossover_test::rig<S, 1, Bands, Order, redesign::steps> mine(
            crossover<S, 1, Bands, Order, redesign::steps>{*design});
        std::vector<S> out(4096 * Bands);
        if (large) {
            // Near the largest: a tree's sections feed one another, and memory at the largest overflows.
            const S     big = std::numeric_limits<S>::max() / static_cast<S>(16777216);
            std::size_t i   = 0;
            for (S& v : mine.st.ic[0]) {
                v = static_cast<S>(std::cos(0.7 * static_cast<double>(i++))) * big;
            }
        }
        else {
            std::vector<S> in(4096);
            for (std::size_t n = 0; n < in.size(); ++n) {
                in[n] = (n / 32) % 2 == 0 ? S{1} : S{-1};
            }
            mine.run(in.data(), in.size(), out.data());
        }
        const std::vector<S> zeros(4096, S{0});
        tail = design->tail_frames();
        for (std::size_t left = tail; left > 0;) {
            const std::size_t n = left < zeros.size() ? left : zeros.size();
            mine.run(zeros.data(), n, out.data());
            left -= n;
        }
        mine.run(zeros.data(), 256, out.data());
        const double residue = residue_of(design->flush_residue());
        double       top     = 0.0;
        for (std::size_t i = 0; i < 256 * Bands; ++i) {
            const double v = std::fabs(static_cast<double>(out[i]));
            top            = std::max(top, std::isfinite(v) ? v / residue : std::numeric_limits<double>::infinity());
        }
        return top;
    }

    // After its exact tail of zero input every band is within the residue, from a full-scale square
    // wave and from memory near the largest the type holds, with the thread's flush-to-zero on and,
    // in the boundary build, off (at audit the stage checks the build's setting).
    TYPED_TEST(CrossoverResponse, AfterItsTailEveryBandIsWithinTheResidue) {
        using S = TypeParam;
        for (const bool on : {true, false}) {
            if (catenae::detail::k_audit_level && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                continue;
            }
            const catenae_test::flush_to_zero_scope scope(on);
            double                                  worst   = 0.0;
            std::size_t                             longest = 0;
            std::size_t                             tail    = 0;
            for (const bool large : {false, true}) {
                worst   = std::max(worst, after_its_tail<S, 3, 4>(layout::third, large, tail));
                longest = std::max(longest, tail);
                worst   = std::max(worst, after_its_tail<S, 2, 8>(layout::wide, large, tail));
                worst   = std::max(worst, after_its_tail<S, 3, 3>(layout::third, large, tail));
                worst   = std::max(worst, after_its_tail<S, 3, 1>(layout::third, large, tail));
                worst   = std::max(worst, after_its_tail<S, 3, 2>(layout::third, large, tail));
                // Bands whose own tails are far apart: at an odd order a high band has passed no pole of
                // a low crossover, and the longest is the lowest band's.
                worst = std::max(worst, after_its_tail<S, 8, 1>(layout::threes, large, tail));
                if (!k_emulated) {
                    worst   = std::max(worst, after_its_tail<S, 4, 8>(layout::wide, large, tail));
                    longest = std::max(longest, tail);
                    worst   = std::max(worst, after_its_tail<S, 8, 4>(layout::octave, large, tail));
                    longest = std::max(longest, tail);
                }
            }
            std::printf(
                "[ crossover ] exact tail, %s, flush-to-zero %s: after it the largest output is %.3g of the residue (the "
                "longest tail run %lu frames)\n",
                name_of<S>(), on ? "on" : "off", worst, count(longest));
            EXPECT_LE(worst, 1.0);
        }
    }

    /// The practical tail against the decay measured: the last frame at which any band of the impulse
    /// response is above a millionth of the response's peak. Prints the shape's own line.
    template <typename S, std::size_t Bands, std::size_t Order>
    void practical_of(layout which, double& least, double& most) {
        const auto design = crossover_design<S, Bands, Order>::from_spec(spec_of<S, Bands>(which));
        ASSERT_TRUE(design.has_value());
        const std::size_t practical = design->practical_tail_frames();
        const auto        h         = impulse_of(*design, practical + 64);
        double            peak      = 0.0;
        for (const S v : h) {
            peak = std::max(peak, std::fabs(static_cast<double>(v)));
        }
        std::size_t last = 0;
        for (std::size_t n = 0; n < h.size() / Bands; ++n) {
            for (std::size_t b = 0; b < Bands; ++b) {
                if (std::fabs(static_cast<double>(h[n * Bands + b])) > 1e-6 * peak) {
                    last = n + 1;
                }
            }
        }
        EXPECT_LE(last, practical);
        EXPECT_GE(design->tail_frames(), practical);
        const double ratio = static_cast<double>(practical) / static_cast<double>(last);
        std::printf(
            "[ crossover ] practical tail, %s, %lu bands, %s, '%s': %lu frames, %.2f times the %lu an impulse's response "
            "takes to fall 120 dB\n",
            name_of<S>(), count(Bands), order_name(Order), name_of(which), count(practical), ratio, count(last));
        least = std::min(least, ratio);
        most  = std::max(most, ratio);
    }

    // The practical tail is never shorter than the decay measured on an impulse, and how much longer is
    // printed: a Limit, since it is a bound over each band's cascade, not that cascade's own decay, and
    // grows with its sections.
    TYPED_TEST(CrossoverResponse, ThePracticalTailCoversTheDecay) {
        using S      = TypeParam;
        double least = 1e9;
        double most  = 0.0;
        practical_of<S, 2, 4>(layout::wide, least, most);
        practical_of<S, 3, 4>(layout::third, least, most);
        practical_of<S, 4, 4>(layout::wide, least, most);
        practical_of<S, 3, 8>(layout::third, least, most);
        practical_of<S, 3, 1>(layout::third, least, most);
        practical_of<S, 3, 2>(layout::third, least, most);
        practical_of<S, 3, 3>(layout::third, least, most);
        practical_of<S, 8, 1>(layout::threes, least, most);
        if (!k_emulated) {
            practical_of<S, 8, 4>(layout::octave, least, most);
            practical_of<S, 10, 4>(layout::third, least, most);
            practical_of<S, 10, 4>(layout::wide, least, most);
            practical_of<S, 16, 4>(layout::wide, least, most);
            practical_of<S, 4, 8>(layout::wide, least, most);
            practical_of<S, 10, 8>(layout::third, least, most);
            practical_of<S, 10, 8>(layout::wide, least, most);
            practical_of<S, 10, 6>(layout::wide, least, most);
            practical_of<S, 8, 5>(layout::threes, least, most);
            practical_of<S, 8, 10>(layout::wide, least, most);
            practical_of<S, 5, 14>(layout::wide, least, most);
            practical_of<S, 4, 15>(layout::wide, least, most);
            practical_of<S, 4, 16>(layout::wide, least, most);
        }
        std::printf(
            "[ crossover ] limit, the practical tail, %s: over the shapes above, %.2f to %.2f times the frames an "
            "impulse's response takes to fall 120 dB below its peak\n",
            name_of<S>(), least, most);
    }

#if !defined(CATENAE_TEST_EMULATED) // a board's code memory has no room for its eight shapes
    /// Zero input from the frame a ramp starts, after noise: how far below the noise's peak the output
    /// is after the ramp's frames and the new design's practical tail, in decibels.
    template <std::size_t Bands, std::size_t Order>
    double after_the_ramp_and_the_tail(double from, double to, std::uint32_t ramp) {
        using stage_t = crossover<double, 1, Bands, Order>;
        std::vector<double> a(Bands - 1);
        std::vector<double> b(Bands - 1);
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            a[s] = from * std::exp2(static_cast<double>(s));
            b[s] = to * std::exp2(static_cast<double>(s));
        }
        const auto first  = stage_t::from_spec(spec_of<double, Bands>(a), 0);
        const auto second = stage_t::from_spec(spec_of<double, Bands>(b), ramp);
        EXPECT_TRUE(first.has_value() && second.has_value());
        crossover_test::rig<double, 1, Bands, Order, redesign::ramps> mine(*first);
        double                                                        peak = 0.0;
        for (const double v : mine.run(crossover_test::noise_of<double>(9600, 47))) {
            peak = std::max(peak, std::fabs(v));
        }
        mine.stage.set_design(second->design());
        const std::size_t quiet = ramp + mine.stage.practical_tail_frames();
        const auto        after = mine.run(std::vector<double>(quiet + 256, 0.0));
        double            left  = 0.0;
        for (std::size_t i = quiet * Bands; i < after.size(); ++i) {
            left = std::max(left, std::fabs(after[i]));
        }
        return -decibels(std::max(left, 1e-300) / peak);
    }

    // What a caller who redesigns can wait for: the ramp's frames and then the new design's practical
    // tail were enough in every ramp tried. A Limit: measured, not proven.
    TEST(CrossoverNumbers, TheRampsFramesAndThenTheTailWereEnough) {
        double least = 1e9;
        least        = std::min(least, after_the_ramp_and_the_tail<2, 4>(40.0, 8000.0, 480));
        least        = std::min(least, after_the_ramp_and_the_tail<2, 4>(40.0, 8000.0, 4800));
        least        = std::min(least, after_the_ramp_and_the_tail<4, 4>(40.0, 2000.0, 64));
        least        = std::min(least, after_the_ramp_and_the_tail<4, 8>(40.0, 2000.0, 480));
        least        = std::min(least, after_the_ramp_and_the_tail<2, 16>(40.0, 8000.0, 200));
        least        = std::min(least, after_the_ramp_and_the_tail<4, 8>(2000.0, 40.0, 480));
        least        = std::min(least, after_the_ramp_and_the_tail<4, 3>(2000.0, 200.0, 48));
        least        = std::min(least, after_the_ramp_and_the_tail<3, 1>(40.0, 4000.0, 16));
        std::printf(
            "[ crossover ] limit, a running ramp: after the ramp's frames and then the new design's practical tail of zero "
            "input the output is at least %.1f dB below the peak, over 8 ramps\n",
            least);
        EXPECT_GT(least, 120.0);
    }
#endif

    // A Limit: the tails and the latency are the design's alone. While a ramp runs toward a design of
    // shorter tail the stage still rings as the words it is leaving do, so after the new design's
    // practical tail of zero input the output is not yet 120 dB down.
    TEST(CrossoverNumbers, ARunningRampIsNotInTheTail) {
        using stage_t   = crossover<double, 1, 2, 4>;
        const auto low  = stage_t::from_spec({{40.0 / k_rate}}, 0);
        const auto high = stage_t::from_spec({{8000.0 / k_rate}}, 48000);
        ASSERT_TRUE(low.has_value() && high.has_value());
        crossover_test::rig<double, 1, 2, 4, redesign::ramps> mine(*low);
        const auto                                            in   = crossover_test::noise_of<double>(4800, 43);
        const auto                                            out  = mine.run(in);
        double                                                peak = 0.0;
        for (const double v : out) {
            peak = std::max(peak, std::fabs(v));
        }
        mine.stage.set_design(high->design());
        const std::size_t tail = mine.stage.practical_tail_frames();
        EXPECT_EQ(tail, high->design().filter.practical_tail_frames());
        EXPECT_LT(tail, low->practical_tail_frames());
        const std::vector<double> zeros(tail + 64, 0.0);
        const auto                after = mine.run(zeros);
        double                    left  = 0.0;
        for (std::size_t n = tail; n < tail + 64; ++n) {
            left = std::max(left, std::max(std::fabs(after[2 * n]), std::fabs(after[2 * n + 1])));
        }
        std::printf(
            "[ crossover ] limit, a running ramp: from 40 Hz toward 8 kHz over 48000 frames the design's practical tail is "
            "%lu frames (it was %lu), and after that many frames of zero input the output is %.1f dB below the peak, not "
            "120\n",
            count(tail), count(low->practical_tail_frames()), -decibels(left / peak));
        EXPECT_GT(left, 1e-6 * peak);
    }

    /// What a new design does to the sum of two bands under a steady sine, at the phase each is largest
    /// at: the stage is linear, so its two channels, given the sine and the cosine, are every phase.
    struct moved {
        double before; ///< the largest step between two frames of the sum, before it
        double after;  ///< and from it on
        double peak;   ///< the sum's largest magnitude from it on
    };

    template <redesign Form, std::size_t Order>
    moved move_under(double from, double to, double tone, std::uint32_t ramp) {
        using stage_t = crossover<double, 2, 2, Order, Form>;
        const auto a  = crossover_design<double, 2, Order>::from_spec({{from / k_rate}});
        const auto b  = crossover_design<double, 2, Order>::from_spec({{to / k_rate}});
        EXPECT_TRUE(a.has_value() && b.has_value());
        const auto design_of = [ramp](const crossover_design<double, 2, Order>& d) {
            if constexpr (Form == redesign::ramps) {
                return typename stage_t::design_type{d, ramp};
            }
            else {
                static_cast<void>(ramp);
                return d;
            }
        };
        crossover_test::rig<double, 2, 2, Order, Form> mine(stage_t{design_of(*a)});
        // Calls of 4800 frames, so that a board holds them: a second of each design.
        constexpr std::size_t half  = 48000;
        constexpr std::size_t piece = 4800;
        std::vector<double>   in(2 * piece);
        std::vector<double>   out(4 * piece);
        moved                 got{};
        std::array<double, 2> last{};
        for (std::size_t at = 0; at < 2 * half; at += piece) {
            for (std::size_t n = 0; n < piece; ++n) {
                const double phase = 2.0 * k_pi * tone / k_rate * static_cast<double>(at + n);
                in[2 * n]          = std::sin(phase);
                in[2 * n + 1]      = std::cos(phase);
            }
            if (at == half) {
                mine.stage.set_design(design_of(*b));
            }
            mine.run(in.data(), piece, out.data());
            for (std::size_t n = 0; n < piece; ++n) {
                const std::array<double, 2> sum = {out[4 * n] + out[4 * n + 2], out[4 * n + 1] + out[4 * n + 3]};
                if (at + n >= half / 2) {
                    double& into = at < half ? got.before : got.after;
                    into         = std::max(into, std::hypot(sum[0] - last[0], sum[1] - last[1]));
                }
                if (at >= half) {
                    got.peak = std::max(got.peak, std::hypot(sum[0], sum[1]));
                }
                last = sum;
            }
        }
        return got;
    }

    // A Limit: a new design under a steady input. The static form's output steps, since a band's node
    // reads the new `g` over the memory the old one left: its value jumps, not its derivative alone.
    // The moving form at a length of 0 is that step, and a ramp makes it smaller the longer it is.
    TEST(CrossoverNumbers, ANewDesignIsAStepInTheStaticFormAndSmallerOverARamp) {
        const moved step = move_under<redesign::steps, 4>(500.0, 2000.0, 1000.0, 0);
        const moved jump = move_under<redesign::ramps, 4>(500.0, 2000.0, 1000.0, 0);
        const moved r64  = move_under<redesign::ramps, 4>(500.0, 2000.0, 1000.0, 64);
        const moved r480 = move_under<redesign::ramps, 4>(500.0, 2000.0, 1000.0, 480);
        const moved r4k8 = move_under<redesign::ramps, 4>(500.0, 2000.0, 1000.0, 4800);
        std::printf(
            "[ crossover ] limit, a new design, double, 2 bands, LR4, 500 to 2000 Hz under a 1 kHz sine of peak 1, "
            "any phase: the largest step between two frames of the sum is %.4f before it, %.4f after the static form's step, and over a "
            "ramp of 64, 480 and 4800 frames %.4f, %.4f and %.4f\n",
            step.before, step.after, r64.after, r480.after, r4k8.after);
        EXPECT_GT(step.after, 2.0 * step.before);
        EXPECT_EQ(crossover_test::bits_of(jump.after), crossover_test::bits_of(step.after));
        EXPECT_LT(r64.after, step.after);
        EXPECT_LT(r480.after, r64.after);
        EXPECT_LT(r4k8.after, r480.after);
#if !defined(CATENAE_TEST_EMULATED) // as above
        const moved lr8   = move_under<redesign::steps, 8>(500.0, 2000.0, 1000.0, 0);
        const moved lr8r  = move_under<redesign::ramps, 8>(500.0, 2000.0, 1000.0, 480);
        const moved bass  = move_under<redesign::steps, 4>(40.0, 8000.0, 50.0, 0);
        const moved bassr = move_under<redesign::ramps, 4>(40.0, 8000.0, 50.0, 480);
        const moved down  = move_under<redesign::steps, 4>(8000.0, 200.0, 1000.0, 0);
        const moved downr = move_under<redesign::ramps, 4>(8000.0, 200.0, 1000.0, 480);
        const moved deep  = move_under<redesign::steps, 8>(8000.0, 200.0, 1000.0, 0);
        const moved deepr = move_under<redesign::ramps, 8>(8000.0, 200.0, 1000.0, 480);
        std::printf(
            "[ crossover ] limit, a new design, double, 2 bands: LR8, 500 to 2000 Hz under 1 kHz, %.4f before, %.4f after a "
            "step and %.4f over 480 frames; LR4, 40 to 8000 Hz under 50 Hz, %.4f, %.4f and %.4f; 8000 to 200 Hz under "
            "1 kHz, the sum's peak %.2f after a step and %.2f over 480 frames at LR4, %.2f and %.2f at LR8\n",
            lr8.before, lr8.after, lr8r.after, bass.before, bass.after, bassr.after, down.peak, downr.peak, deep.peak,
            deepr.peak);
        EXPECT_GT(bass.after, 50.0 * bass.before);
        EXPECT_GT(down.peak, downr.peak);
        // A ramp makes the click smaller and not always the level: at LR8 this one is the louder.
        EXPECT_GT(deepr.peak, 1.1 * deep.peak);
#endif
    }

    /// What the bands of a unit step sum to once the practical tail has passed, in decibels from 1, the
    /// lowest crossover at `frequency` and each `apart` times the one below.
    template <std::size_t Order, std::size_t Bands = 2>
    double held_at(float frequency, double apart = 1.0) {
        std::array<float, Bands - 1> corners{};
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            corners[s] = static_cast<float>(static_cast<double>(frequency) * std::pow(apart, static_cast<double>(s)));
        }
        const auto design = crossover_design<float, Bands, Order>::from_spec({corners});
        EXPECT_TRUE(design.has_value());
        crossover_test::rig<float, 1, Bands, Order, redesign::steps> mine(
            crossover<float, 1, Bands, Order, redesign::steps>{*design});
        const std::vector<float> ones(4096, 1.0f);
        std::vector<float>       out(Bands * ones.size());
        for (std::size_t left = design->practical_tail_frames(); left > 0;) {
            const std::size_t n = left < ones.size() ? left : ones.size();
            mine.run(ones.data(), n, out.data());
            left -= n;
        }
        mine.run(ones.data(), ones.size(), out.data());
        double mean = 0.0;
        for (const float v : out) {
            mean += static_cast<double>(v) / static_cast<double>(ones.size());
        }
        return decibels(mean);
    }

    // A Limit of `float` at low corners: the words' rounding is larger beside a small `g`, and what the
    // sum holds of a constant is off by it.
    TEST(CrossoverNumbers, ALowCornerInFloatHoldsAConstantLess) {
        const float  five   = static_cast<float>(5.0 / k_rate);
        const float  lowest = catenae::svf_min_frequency<float>;
        const double a4     = held_at<4>(five);
        const double a8     = held_at<8>(five);
        const double a16    = held_at<16>(five);
        const double b4     = held_at<4>(lowest);
        const double b8     = held_at<8>(lowest);
        const double b16    = held_at<16>(lowest);
        std::printf(
            "[ crossover ] limit, a low corner, float, 2 bands: a constant's sum is %.2g, %.2g and %.2g dB from it at LR4, "
            "LR8 and LR16 crossing at 5 Hz, and %.2g, %.2g and %.2g at the lowest corner the format takes, %.3g Hz\n",
            a4, a8, a16, b4, b8, b16, static_cast<double>(lowest) * k_rate);
        for (const double v : {a4, a8, a16, b4, b8, b16}) {
            EXPECT_LT(std::fabs(v), 0.02);
        }
        // It is the layout's too: the crossovers a third of an octave apart from 5 Hz.
        const double third = std::exp2(1.0 / 3.0);
        const double c10   = held_at<4, 10>(five, third);
        const double c13   = held_at<4, 13>(five, third);
        const double d10   = held_at<8, 10>(five, third);
        std::printf(
            "[ crossover ] limit, a low corner, float, a third of an octave apart from 5 Hz: %.5f and %.5f dB at 10 "
            "and 13 bands of LR4, %.5f at 10 of LR8\n",
            c10, c13, d10);
        EXPECT_GT(std::fabs(c13), 2.0 * std::fabs(a4));
        for (const double v : {c10, c13, d10}) {
            EXPECT_LT(std::fabs(v), 0.02);
        }
    }

} // namespace
