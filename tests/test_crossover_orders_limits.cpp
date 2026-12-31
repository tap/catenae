/// @file test_crossover_orders_limits.cpp
/// @brief The limits of a crossover at the orders other than 4 and 8, each pinned by what it costs: more
/// than two bands of an odd order and their gains, the latency of order 1, a deviation between its
/// points, the practical tail, and a move from high up.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/crossover.h"
#include "catenae/crossover_design.h"
#include "crossover_measures.h"
#include "crossover_support.h"

namespace {

    using crossover_support::closed_form;
    using crossover_support::crossover;
    using crossover_support::crossover_design;
    using crossover_support::decibels;
    using crossover_support::delay_of;
    using crossover_support::emulated;
    using crossover_support::filter_of;
    using crossover_support::layout;
    using crossover_support::level_range;
    using crossover_support::loudest_at_rest;
    using crossover_support::loudest_move;
    using crossover_support::name_of;
    using crossover_support::past_the_deviation;
    using crossover_support::pi;
    using crossover_support::responses;
    using crossover_support::rig;
    using crossover_support::sized;
    using crossover_support::spec_of;
    using crossover_support::summed_at_gains;
    using crossover_support::tail_over_decay;
    using crossover_support::tone_gains;
    using crossover_support::tones;

    /// A count as printf takes it on every target.
    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    // --- More than two bands of an odd order -----------------------------------------------------

    /// The most two neighbours of four bands stand off a quarter turn, in degrees, at the frequency they
    /// cross at.
    template <std::size_t Order>
    double off_a_quarter_turn(layout which) {
        const auto spec   = spec_of<double, 4>(which);
        const auto design = filter_of<double, 4, Order>(spec);
        double     most   = 0.0;
        for (const double nu : spec.frequency) {
            const auto   gains = tone_gains(design, nu, 2 * design.practical_tail_frames(), 12000);
            const auto   s     = static_cast<std::size_t>(std::count_if(spec.frequency.begin(), spec.frequency.end(),
                                                                        [nu](double corner) { return corner < nu; }));
            const double angle = std::fabs(std::arg(gains[s + 1] / gains[s])) * 180.0 / pi;
            most               = std::max(most, std::fabs(angle - 90.0));
        }
        std::printf("[ crossover orders ] limit, four bands of order %lu, '%s': neighbours up to %.2f degrees off a "
                    "quarter turn\n",
                    count(Order), name_of(which), most);
        return most;
    }

    // @relation(CAT-CROSSOVER-061, scope=function)
    TEST(crossover_orders_limits, MoreBandsOfAnOddOrderAreNotAQuarterTurnApart) {
        EXPECT_NEAR(off_a_quarter_turn<1>(layout::third), 76.9, 0.06);
        EXPECT_NEAR(off_a_quarter_turn<3>(layout::third), 53.1, 0.06);
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(off_a_quarter_turn<5>(layout::third), 35.0, 0.06);
        EXPECT_NEAR(off_a_quarter_turn<7>(layout::third), 22.5, 0.06);
        EXPECT_NEAR(off_a_quarter_turn<1>(layout::octave), 53.2, 0.06);
        EXPECT_NEAR(off_a_quarter_turn<3>(layout::octave), 14.35, 0.06);
        EXPECT_NEAR(off_a_quarter_turn<5>(layout::octave), 3.62, 0.006);
        EXPECT_NEAR(off_a_quarter_turn<7>(layout::octave), 0.91, 0.006);
#endif
    }

    /// The sum of `Bands` bands an octave apart, each at 0 or 12 dB, against the range it was measured over.
    template <std::size_t Bands, std::size_t Order>
    void leaves_the_range(double low, double high) {
        const auto design = filter_of<double, Bands, Order>(spec_of<double, Bands>(
            Bands == 3 ? std::vector<double>{500.0, 1000.0} : std::vector<double>{250.0, 500.0, 1000.0}));
        const auto bands =
            responses(design, tones(sized<std::size_t>(400, 24), 20.0, 23900.0), 2 * design.practical_tail_frames());
        const level_range got = summed_at_gains<Bands, Order>(bands, 1.0, std::pow(10.0, 12.0 / 20.0));
        std::printf("[ crossover orders ] limit, each band at 0 or 12 dB, %lu bands, order %lu: the sum from %+.2f to "
                    "%+.2f dB\n",
                    count(Bands), count(Order), got.low, got.high);
        // Past the ends of the gains' range at all, and by what was measured; a board's 24 tones miss the ends.
        EXPECT_LT(got.low, 0.0);
        EXPECT_GT(got.high, 12.0);
        EXPECT_GT(got.low, low - 0.02);
        EXPECT_LT(got.high, high + 0.02);
        if (!emulated) {
            EXPECT_LT(got.low, low + 0.02);
            EXPECT_GT(got.high, high - 0.02);
        }
    }

    // @relation(CAT-CROSSOVER-062, scope=function)
    TEST(crossover_orders_limits, GainsOnMoreBandsOfAnOddOrderLeaveTheirRange) {
        leaves_the_range<3, 1>(-2.24, 12.82);
        leaves_the_range<3, 3>(-1.26, 12.43);
#if !defined(CATENAE_TEST_EMULATED)
        leaves_the_range<4, 1>(-7.87, 13.21);
        leaves_the_range<4, 3>(-3.35, 12.67);
        leaves_the_range<3, 7>(-0.15, 12.04);
        leaves_the_range<4, 7>(-0.20, 12.05);
#endif
    }

    // --- What a design reports -------------------------------------------------------------------

    // The delay at DC of the lowest band's own impulse response, beside the latency stated.
    // @relation(CAT-CROSSOVER-DESIGN-032, scope=function)
    TEST(crossover_orders_limits, TheLatencyOfOrderOneIsOfNoBand) {
        const auto design = filter_of<double, 4, 1>(layout::wide);
        rig<crossover<double, 1, 4, 1, crossover_support::redesign::steps>> mine(design);
        std::array<double, 4>                                               out{};
        std::vector<double>                                                 h;
        for (std::size_t n = 0; n < 2 * design.practical_tail_frames(); ++n) {
            const double x = n == 0 ? 1.0 : 0.0;
            mine.run(&x, 1, out.data());
            h.push_back(out[0]);
        }
        const double late = delay_of(h, 0.0);
        std::printf("[ crossover orders ] limit, order 1 states %.1f frames; its lowest band of four is %.4f late\n",
                    static_cast<double>(design.latency().nominal), late);
        EXPECT_FALSE(design.latency().nominal > 0.0F);
        EXPECT_FALSE(design.latency().deviation > 0.0F);
        EXPECT_NEAR(late, 202.0045, 0.0002);
    }

    // The three corners a search over every order found the delay leaves the deviation most at.
    // @relation(CAT-CROSSOVER-DESIGN-024, scope=function)
    TEST(crossover_orders_limits, TheDelayDepartsMoreBetweenThePointsAtOrderEleven) {
        const double past =
            past_the_deviation<4, 11>({0.00022281 * 48000.0, 0.00025484 * 48000.0, 0.00025486 * 48000.0});
        std::printf("[ crossover orders ] limit, the deviation's points: %.4f times it between them at order 11\n",
                    past);
        EXPECT_NEAR(past, 1.088, 0.0005);
    }

    /// The deviation a design of four bands from 40 Hz to 12 kHz states, over its nominal.
    template <std::size_t Order>
    double deviation_over_nominal() {
        const auto   stated = filter_of<double, 4, Order>(layout::wide).latency();
        const double ratio  = static_cast<double>(stated.deviation) / static_cast<double>(stated.nominal);
        std::printf("[ crossover orders ] the deviation over the nominal, 4 bands, order %lu: %.4f\n", count(Order),
                    ratio);
        return ratio;
    }

    // At every fourth order from 3 the delay of one crossover rises past twice its value at DC, and no other's.
    // @relation(CAT-CROSSOVER-DESIGN-019, scope=function)
    TEST(crossover_orders_limits, TheDeviationCanBeAboveTheNominal) {
        EXPECT_NEAR(deviation_over_nominal<3>(), 1.088, 0.001);
        EXPECT_LT(deviation_over_nominal<2>(), 1.0);
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(deviation_over_nominal<7>(), 1.409, 0.001);
        EXPECT_NEAR(deviation_over_nominal<11>(), 1.633, 0.001);
        EXPECT_NEAR(deviation_over_nominal<15>(), 1.783, 0.001);
        EXPECT_LT(deviation_over_nominal<5>(), 1.0);
        EXPECT_LT(deviation_over_nominal<9>(), 1.0);
        EXPECT_LT(deviation_over_nominal<13>(), 1.0);
        EXPECT_LT(deviation_over_nominal<6>(), 1.0);
        EXPECT_LT(deviation_over_nominal<16>(), 1.0);
#endif
    }

    // The shortest cascade and the longest a design holds, two bands of order 1 and 14 of order 16; and the
    // least and the largest a search over corners met.
    // @relation(CAT-CROSSOVER-DESIGN-025, scope=function)
    TEST(crossover_orders_limits, ThePracticalTailIsLongerThanTheDecay) {
        EXPECT_NEAR((tail_over_decay<2, 1>(layout::wide, 159, 127)), 1.25, 0.02);
        EXPECT_NEAR((tail_over_decay<2, 1>({6355.0}, 17, 16)), 1.06, 0.07); // a frame of either count
        EXPECT_NEAR((tail_over_decay<2, 3>(layout::wide, 353, 246)), 1.43, 0.02);
#if !defined(CATENAE_TEST_EMULATED) // 193,830 frames, and more sections than a board's code memory has room for
        EXPECT_NEAR((tail_over_decay<2, 2>(layout::wide, 198, 156)), 1.27, 0.02);
        EXPECT_NEAR((tail_over_decay<4, 16>(layout::wide, 67172, 11989)), 5.60, 0.02);
        EXPECT_NEAR((tail_over_decay<14, 16>(layout::wide, 193830, 15267)), 12.70, 0.03);
        std::vector<double> widest(7);
        for (std::size_t s = 0; s < widest.size(); ++s) {
            widest[s] = 10.0 * std::pow(2350.0, static_cast<double>(s) / 6.0);
        }
        EXPECT_NEAR((tail_over_decay<8, 15>(widest, 900133, 53831)), 16.72, 0.04);
#endif
    }

    // --- A move under the worst input ------------------------------------------------------------

    /// The largest the sum of two bands comes to under the input that is worst for a move from `from` of the
    /// rate to `to` over `ramp` frames, `settle` frames before it on, held to `most`; and that over the louder
    /// of the two rests, held to `times`.
    template <std::size_t Order>
    void a_move_comes_to(float from, float to, std::uint32_t ramp, std::size_t settle, std::size_t kept, double most,
                         double times) {
        const auto   old  = filter_of<float, 2, Order>({{from}});
        const auto   goal = filter_of<float, 2, Order>({{to}});
        const double rest = std::max(loudest_at_rest(old, 4000)[2], loudest_at_rest(goal, 4000)[2]);
        const double sum  = loudest_move(old, goal, ramp, settle, kept).played;
        std::printf("[ crossover orders ] limit, two bands of order %lu from %.4f of the rate to %.4f over %lu frames: "
                    "%.2f, %.2f times the louder rest\n",
                    count(Order), static_cast<double>(from), static_cast<double>(to), count(ramp), sum, sum / rest);
        EXPECT_NEAR(sum, most, 0.002 * most + 0.005);
        EXPECT_NEAR(sum / rest, times, 0.006 + 0.002 * times);
    }

    constexpr float cd        = 20000.0F / 44100.0F; ///< 20 kHz at 44.1
    constexpr float one_kh    = 1.0F / 48.0F;        ///< 1 kHz at 48
    constexpr float uppermost = catenae::crossover_max_frequency<float>;

    // @relation(CAT-CROSSOVER-035, scope=function)
    TEST(crossover_orders_limits, AStepDownFromHighUpIsLoud) {
        a_move_comes_to<1>(uppermost, one_kh, 0, 160, 8, 1.0, 1.0);
#if !defined(CATENAE_TEST_EMULATED) // the highest corner's memory is long, and what a run costs goes by its square
        a_move_comes_to<2>(uppermost, one_kh, 0, 700, 8, 60.60, 21.06);
        a_move_comes_to<16>(uppermost, one_kh, 0, 3000, 8, 288.01, 46.79);
#endif
    }

    // The two lengths, from the corner each is for to where the ratio was found the largest.
    // @relation(CAT-CROSSOVER-036, scope=function)
    TEST(crossover_orders_limits, TheTwoLengthsAtTwoBands) {
        a_move_comes_to<2>(cd, one_kh, 64, 160, 72, 2.75, 1.0);
#if !defined(CATENAE_TEST_EMULATED)
        a_move_comes_to<10>(cd, 0.04736F, 64, 400, 72, 5.53, 1.36);
        a_move_comes_to<15>(cd, 0.03324F, 64, 800, 72, 11.02, 1.85);
        a_move_comes_to<16>(cd, 0.04412F, 64, 600, 72, 8.95, 1.69);
        a_move_comes_to<15>(uppermost, one_kh, 480, 3000, 130, 7.79, 1.16);
        a_move_comes_to<16>(uppermost, one_kh, 480, 3000, 130, 6.97, 1.13);
        a_move_comes_to<16>(uppermost, one_kh, 64, 3000, 72, 64.94, 10.55);
#endif
    }

} // namespace
