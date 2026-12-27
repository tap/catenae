// Copyright 2026 Timothy Place

/// @file test_crossover_limits.cpp
/// @brief What a crossover's card states as Limits that the other files do not: how loud a move from the
/// top of its range is and what a ramp makes of it, a moving crossover in silence, and an odd order's
/// bands at unequal gains.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ crossover ]" is a number
/// crossover/README.md quotes. crossover/loud.cpp and crossover/still.cpp have the tables these are
/// points of.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "crossover_support.h"
#include "sketch/crossover.h"

namespace {

    using crossover_test::closed_form;
    using crossover_test::decibels;
    using crossover_test::k_rate;
    using crossover_test::name_of;
    using crossover_test::rig;
    using sketch::crossover_design;
    using sketch::ramped_crossover_design;
    using sketch::redesign;

    /// The largest the sum of two bands comes to under an input of +1 and -1, one move of the design, by
    /// the `float` stage: what an impulse at each frame gives each frame after the move, `settle` frames
    /// before it on, gives the signs, which are then played.
    template <std::size_t Order>
    double loudest(double from, double to, std::uint32_t ramp, std::size_t settle, std::size_t kept) {
        using moving = rig<float, 1, 2, Order, redesign::ramps>;
        using design = ramped_crossover_design<float, 2, Order>;
        const auto a = design::from_spec({{static_cast<float>(from / k_rate)}}, ramp);
        const auto b = design::from_spec({{static_cast<float>(to / k_rate)}}, ramp);
        EXPECT_TRUE(a.has_value() && b.has_value());
        const std::size_t  total = settle + kept;
        std::vector<float> weights(total * kept);
        std::vector<float> in(total);
        std::vector<float> out(2 * total);
        const auto         play = [&](std::size_t first) {
            moving mine(typename moving::stage_type{*a});
            if (first < settle) {
                mine.run(in.data() + first, settle - first, out.data() + 2 * first);
            }
            mine.stage.set_design(*b);
            mine.run(in.data() + settle, kept, out.data() + 2 * settle);
        };
        for (std::size_t m = 0; m < total; ++m) {
            std::fill(in.begin(), in.end(), 0.0f);
            in[m] = 1.0f;
            play(m);
            for (std::size_t n = 0; n < kept; ++n) {
                const std::size_t at   = settle + n;
                weights[n * total + m] = at < m ? 0.0f : out[2 * at] + out[2 * at + 1];
            }
        }
        double      most = 0.0;
        std::size_t row  = 0;
        for (std::size_t n = 0; n < kept; ++n) {
            double sum = 0.0;
            for (std::size_t m = 0; m < total; ++m) {
                sum += static_cast<double>(std::fabs(weights[n * total + m]));
            }
            if (sum > most) {
                most = sum;
                row  = n;
            }
        }
        for (std::size_t m = 0; m < total; ++m) {
            in[m] = weights[row * total + m] < 0.0f ? -1.0f : 1.0f;
        }
        play(0);
        const std::size_t at = settle + row;
        return std::fabs(static_cast<double>(out[2 * at]) + static_cast<double>(out[2 * at + 1]));
    }

    // The Limit: a step reads at the new corner a memory the old one left, which grows with the old
    // corner's `g`. From the highest corner the sum comes to 90 and 164 times full scale; 64 frames of ramp
    // bring a move from 20 kHz back to what a crossover at rest comes to, and 480 one from the highest.
    TEST(CrossoverLimits, AStepFromTheTopIsLoudAndARampBringsItDown) {
        const double top = 0.49 * k_rate;
        const auto   by  = [](double lr4, double lr8, double at4, double at8, const char* what) {
            std::printf(
                "[ crossover ] limit, any input within full scale, float, 2 bands to 1 kHz at 48 kHz: %s, the sum "
                   "comes to %.2f at LR4 and %.2f at LR8\n",
                what, lr4, lr8);
            EXPECT_NEAR(lr4, at4, 0.01 * at4);
            EXPECT_NEAR(lr8, at8, 0.01 * at8);
        };
        by(loudest<4>(top, 1000.0, 0, 620, 8), loudest<8>(top, 1000.0, 0, 1100, 8), 90.65, 164.4, "a step from 0.49");
        by(loudest<4>(top, 1000.0, 64, 620, 72), loudest<8>(top, 1000.0, 64, 1100, 72), 5.06, 14.22,
           "64 frames from 0.49");
        by(loudest<4>(top, 1000.0, 480, 620, 130), loudest<8>(top, 1000.0, 480, 1100, 130), 3.65, 4.87,
           "480 frames from 0.49");
        by(loudest<4>(20000.0, 1000.0, 0, 80, 8), loudest<8>(20000.0, 1000.0, 0, 140, 8), 11.46, 20.28,
           "a step from 20 kHz");
        by(loudest<4>(20000.0, 1000.0, 64, 80, 72), loudest<8>(20000.0, 1000.0, 64, 140, 72), 3.46, 4.72,
           "64 frames from 20 kHz");
    }

    /// What two bands at rest give any input within full scale, their sum: the sizes of its response to an
    /// impulse, added.
    template <std::size_t Order>
    double resting(double corner, std::size_t frames) {
        using still       = rig<float, 1, 2, Order, redesign::ramps>;
        const auto design = ramped_crossover_design<float, 2, Order>::from_spec({{static_cast<float>(corner)}}, 0);
        EXPECT_TRUE(design.has_value());
        still                mine(typename still::stage_type{*design});
        std::array<float, 2> out{};
        double               sum = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const float x = n == 0 ? 1.0f : 0.0f;
            mine.run(&x, 1, out.data());
            sum += std::fabs(static_cast<double>(out[0]) + static_cast<double>(out[1]));
        }
        return sum;
    }

    // The two lengths a host ramps by are of the corner's fraction of the rate, not of its hertz: 64 frames
    // to 0.4535 of the rate, which is 20 kHz at 44.1 kHz, and 480 above. 15,680 Hz is under 20 kHz, and at 32
    // kHz it is 0.49 of the rate, where 64 frames leave three times what the louder filter gives at rest.
    // The goal is 0.0208 of the rate, 1 kHz at 48.
    TEST(CrossoverLimits, TheTwoLengthsAreOfTheCornersFractionOfTheRate) {
        const double goal = 1000.0 / k_rate;
        const double line = 20000.0 / 44100.0;
        const double high = 15680.0 / 32000.0;
        const auto   by   = [&](const char* what, double loud, double before, double after) {
            const double over = loud / std::max(before, after);
            std::printf(
                "[ crossover ] limit, any input within full scale, float, 2 bands to 0.0208 of the rate: %s, the "
                    "sum comes to %.2f, %.2f times the louder rest\n",
                what, loud, over);
            return over;
        };
        const double low4  = resting<4>(goal, 4000);
        const double low8  = resting<8>(goal, 4000);
        const double low15 = resting<15>(goal, 8000);
        const double at4  = by("LR4, 64 frames from 20 kHz at 44.1 kHz", loudest<4>(line * k_rate, 1000.0, 64, 160, 72),
                               resting<4>(line, 4000), low4);
        const double at8  = by("LR8, 64 frames from 20 kHz at 44.1 kHz", loudest<8>(line * k_rate, 1000.0, 64, 280, 72),
                               resting<8>(line, 4000), low8);
        const double at15 = by("order 15, 64 frames from 20 kHz at 44.1 kHz",
                               loudest<15>(line * k_rate, 1000.0, 64, 560, 72), resting<15>(line, 4000), low15);
        const double past8 = by("LR8, 64 frames from 15,680 Hz at 32 kHz",
                                loudest<8>(high * k_rate, 1000.0, 64, 1100, 72), resting<8>(high, 4000), low8);
        const double long8 = by("LR8, 480 frames from 15,680 Hz at 32 kHz",
                                loudest<8>(high * k_rate, 1000.0, 480, 1100, 130), resting<8>(high, 4000), low8);
        EXPECT_LT(at4, 1.4);
        EXPECT_LT(at8, 1.4);
        EXPECT_GT(at15, 1.4);
        EXPECT_LT(at15, 1.9);
        EXPECT_GT(past8, 2.9);
        EXPECT_LT(long8, 1.4);
    }

    template <typename S>
    class CrossoverSilence : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(CrossoverSilence, formats, );

    /// A crossover given a full-scale input and then none, its corners new before every frame and
    /// anywhere in the range: the most the first section's energy is of the frame before's, and the
    /// largest band at the end.
    template <typename S, std::size_t Bands, std::size_t Order, redesign Form>
    void in_silence(std::uint32_t ramp, double& most, double& left) {
        using filter       = crossover_design<S, Bands, Order>;
        std::uint32_t seed = 1;
        const auto    draw = [&seed] {
            seed = seed * 1664525U + 1013904223U;
            return static_cast<double>(seed >> 8U) / 16777216.0;
        };
        const auto next = [&] {
            std::array<S, Bands - 1> g{};
            for (S& word : g) {
                word = static_cast<S>(1.0e-3 * std::pow(3.18e4, draw()));
            }
            std::sort(g.begin(), g.end());
            for (std::size_t s = 1; s + 1 < Bands; ++s) {
                g[s] = g[s] > g[s - 1] ? g[s] : g[s - 1] * S(1.001);
            }
            const filter design = filter::from_table(g, {});
            if constexpr (Form == redesign::ramps) {
                return ramped_crossover_design<S, Bands, Order>{design, ramp};
            }
            else {
                static_cast<void>(ramp);
                return design;
            }
        };
        using tried = rig<S, 1, Bands, Order, Form>;
        tried                mine(typename tried::stage_type{next()});
        std::array<S, Bands> out{};
        for (int n = 0; n < 300; ++n) {
            const S x = draw() < 0.5 ? S(-1) : S(1);
            mine.run(&x, 1, out.data());
        }
        // The first split's section, whose memory the tree lays first: two values, or one at order 1.
        const auto energy = [&mine] {
            const double a = static_cast<double>(mine.st.ic[0][0]);
            const double b =
                sketch::detail::split_plan<Order>::first_memory == 2 ? static_cast<double>(mine.st.ic[0][1]) : 0.0;
            return a * a + b * b;
        };
        double  before = energy();
        const S quiet  = S(0);
        for (int n = 0; n < 20000; ++n) {
            if (ramp == 0 || n % 7 == 0) {
                mine.stage.set_design(next());
            }
            mine.run(&quiet, 1, out.data());
            const double now = energy();
            if (before > 1.0e-30) {
                most = std::max(most, now / before);
            }
            before = now;
        }
        for (const S v : out) {
            left = std::max(left, std::fabs(static_cast<double>(v)));
        }
    }

    // With no input the first section's energy never rises, whatever its corner is and however it moves,
    // and the sections after it are fed by it and come to rest after it: the format's rounding over the
    // frame before's at most, and every band under the last bit of anything at the end.
    TYPED_TEST(CrossoverSilence, NothingRisesHoweverTheCornersMove) {
        using S     = TypeParam;
        double most = 0.0;
        double left = 0.0;
        in_silence<S, 2, 4, redesign::steps>(0, most, left);
        in_silence<S, 4, 8, redesign::steps>(0, most, left);
        in_silence<S, 3, 2, redesign::steps>(0, most, left);
        in_silence<S, 3, 1, redesign::steps>(0, most, left);
        in_silence<S, 4, 3, redesign::steps>(0, most, left);
        in_silence<S, 2, 4, redesign::ramps>(100, most, left);
        in_silence<S, 4, 8, redesign::ramps>(100, most, left);
        std::printf(
            "[ crossover ] silence, %s: corners new every frame, or every 7 on ramps of 100, over 20000 frames with "
            "no input: the first section's energy at most %.17g of the frame before's, the bands' largest value at "
            "the end %.2g\n",
            name_of<S>(), most, left);
        EXPECT_LE(most, 1.0 + 8.0 * static_cast<double>(std::numeric_limits<S>::epsilon()));
        EXPECT_LT(left, 1.0e-20);
    }

    /// How far a crossover's sum goes past its bands' gains, in decibels, with each band at 0 or `raised`
    /// dB, every choice but all alike, over 20 Hz to 23.9 kHz; and with some muted and the rest at 0 dB.
    struct spill {
        double under = 0.0;
        double over  = 0.0;
        double muted = 0.0;
    };

    template <std::size_t Order>
    spill at_unequal_gains(const std::vector<double>& hertz, double raised) {
        std::vector<double> g;
        for (const double hz : hertz) {
            g.push_back(std::tan(crossover_test::k_pi * hz / k_rate));
        }
        const closed_form form(g, Order);
        const std::size_t bands = hertz.size() + 1;
        const double      gain  = std::pow(10.0, raised / 20.0);
        spill             found{1.0e9, -1.0e9, -1.0e9};
        for (int t = 0; t < 400; ++t) {
            const auto h = form.bands(20.0 * std::pow(23900.0 / 20.0, t / 399.0) / k_rate);
            for (std::size_t choice = 1; choice + 1 < (std::size_t{1} << bands); ++choice) {
                std::complex<double> louder = 0.0;
                std::complex<double> gated  = 0.0;
                for (std::size_t b = 0; b < bands; ++b) {
                    const bool on = (choice >> b & 1U) != 0;
                    louder += h[b] * (on ? gain : 1.0);
                    gated += h[b] * (on ? 1.0 : 0.0);
                }
                found.under = std::min(found.under, decibels(std::abs(louder)));
                found.over  = std::max(found.over, decibels(std::abs(louder)) - raised);
                found.muted = std::max(found.muted, decibels(std::max(std::abs(gated), 1.0e-300)));
            }
        }
        return found;
    }

    // An even order's sum stays between its bands' gains, and an odd one's at two bands: past two its bands
    // are not a quarter turn apart, and the sum leaves the range either way. The bands are the closed form's,
    // which the stage's are held to (CrossoverResponse.EachBandIsTheClosedForm).
    TEST(CrossoverLimits, AtAnOddOrderPastTwoBandsTheSumLeavesTheGainsRange) {
        const auto say = [](const char* what, const spill& s) {
            std::printf(
                "[ crossover ] limit, bands at 0 or 12 dB an octave apart: %s, the sum from %+.2f to %+.2f dB, and "
                "with some muted up to %+.2f\n",
                what, s.under, 12.0 + s.over, s.muted);
        };
        const spill two   = at_unequal_gains<1>({500.0}, 12.0);
        const spill three = at_unequal_gains<1>({500.0, 1000.0}, 12.0);
        const spill four  = at_unequal_gains<1>({250.0, 500.0, 1000.0}, 12.0);
        const spill third = at_unequal_gains<3>({250.0, 500.0, 1000.0}, 12.0);
        const spill fifth = at_unequal_gains<5>({250.0, 500.0, 1000.0}, 12.0);
        const spill lr4   = at_unequal_gains<4>({250.0, 500.0, 1000.0}, 12.0);
        say("order 1, two bands", two);
        say("order 1, three bands", three);
        say("order 1, four bands", four);
        say("order 3, four bands", third);
        say("order 5, four bands", fifth);
        say("LR4, four bands", lr4);
        for (const spill& s : {two, lr4}) {
            EXPECT_GT(s.under, -1.0e-9);
            EXPECT_LT(s.over, 1.0e-9);
            EXPECT_LT(s.muted, 1.0e-9);
        }
        EXPECT_LT(three.under, -2.0);
        EXPECT_LT(four.under, -7.0);
        EXPECT_GT(four.over, 1.0);
        EXPECT_GT(four.muted, 1.5);
        EXPECT_LT(third.under, -3.0);
        EXPECT_LT(fifth.under, -0.5);
    }

} // namespace
