/// @file test_crossover_limits.cpp
/// @brief The limits the crossover's two cards state, each measured on its output or on its design's
/// numbers (include/catenae/crossover.h, crossover_design.h; docs/design/multiband.md section 10.1).
//
// Copyright 2026 Timothy Place
//
// A figure is held from both sides, so it can neither be passed nor stay when it is no longer true.
// On a Cortex-M under QEMU the sweeps are shorter: a test there holds the figures its part reaches,
// and says so where it is not all of them.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/crossover.h"
#include "catenae/crossover_design.h"
#include "catenae/stage.h"
#include "crossover_support.h"

namespace {

    using catenae::crossover;
    using catenae::crossover_design;
    using catenae::crossover_max_frequency;
    using catenae::ramped_crossover_design;
    using catenae::redesign;
    using crossover_support::bits_of;
    using crossover_support::closed_form;
    using crossover_support::decibels;
    using crossover_support::differing;
    using crossover_support::emulated;
    using crossover_support::filter_of;
    using crossover_support::hertz_of;
    using crossover_support::layout;
    using crossover_support::loudest_at_rest;
    using crossover_support::loudest_move;
    using crossover_support::noise;
    using crossover_support::noise_of;
    using crossover_support::pi;
    using crossover_support::rate;
    using crossover_support::rig;
    using crossover_support::sized;
    using crossover_support::spec_of;
    using crossover_support::sum_of;

    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    /// The design whose corners are these, in hertz at 48 kHz.
    template <typename S, std::size_t Bands, std::size_t Order>
    crossover_design<S, Bands, Order> at_hertz(const std::vector<double>& hertz) {
        return filter_of<S, Bands, Order>(spec_of<S, Bands>(hertz));
    }

    /// The `float` design of these corners with each `g` the tangent rounded once to `float`, so that every
    /// target runs the words the figures of the last bits were measured on, whatever its `tanf` gives.
    template <std::size_t Bands, std::size_t Order>
    crossover_design<float, Bands, Order> pinned(const std::vector<double>& hertz) {
        const auto made = at_hertz<float, Bands, Order>(hertz);
        auto       g    = made.g();
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            constexpr float pi_f  = 3.14159265F;
            const float     at    = static_cast<float>(hertz[s] / rate);
            const bool      below = at <= 0.25F;
            const float     tan   = static_cast<float>(std::tan(static_cast<double>(pi_f * (below ? at : 0.5F - at))));
            g[s]                  = below ? tan : 1.0F / tan;
            EXPECT_NEAR(static_cast<double>(g[s]), static_cast<double>(made.g()[s]),
                        4.0e-7 * static_cast<double>(g[s]));
        }
        return crossover_design<float, Bands, Order>::from_table(g, made.numbers());
    }

    // --- What a design reports -------------------------------------------------------------------

    // @relation(CAT-CROSSOVER-DESIGN-023, scope=function)
    TEST(CrossoverDesignLimits, ADesignBetweenTwoReportsMore) {
        const std::array<double, 3> from = {252.0, 8146.8, 13223.9};
        const std::array<double, 3> to   = {290.9, 11859.6, 20000.0};
        const auto                  tail = [&](auto order, double part) {
            std::vector<double> hertz;
            for (std::size_t s = 0; s < 3; ++s) {
                hertz.push_back(from[s] * std::pow(to[s] / from[s], part));
            }
            return static_cast<double>(at_hertz<float, 4, order.value>(hertz).practical_tail_frames());
        };
        const auto held = [&](auto order, double first, double last, double between) {
            std::printf("[ crossover ] limit, a design between: practical tails of %.0f, %.0f and %.0f frames\n",
                        tail(order, 0.0), tail(order, 1.0), tail(order, 7.0 / 24.0));
            EXPECT_NEAR(tail(order, 0.0), first, 2.0);
            EXPECT_NEAR(tail(order, 1.0), last, 2.0);
            EXPECT_NEAR(tail(order, 7.0 / 24.0), between, 2.0);
        };
        held(std::integral_constant<std::size_t, 4>{}, 1369.0, 1131.0, 1549.0);
        held(std::integral_constant<std::size_t, 8>{}, 3475.0, 3046.0, 3754.0);
    }

    // Two bands at the orders with a section of Q 1/2, whose two poles are one: about a quarter of the rate
    // the practical tail is longer than at 0.24 of it and at 0.26.
    // @relation(CAT-CROSSOVER-DESIGN-023, scope=function)
    TEST(CrossoverDesignLimits, AtFourOrdersADesignOfTwoBandsBetweenTwoReportsMore) {
        const auto held = [](auto order, double ends, double between) {
            constexpr std::size_t Order = order.value;
            const auto            tail  = [](double hertz) -> double {
                return static_cast<double>(at_hertz<float, 2, Order>({hertz}).practical_tail_frames());
            };
            std::printf(
                "[ crossover ] limit, a design between, 2 bands of order %lu: practical tails of %.0f, %.0f and "
                "%.0f frames at 0.24, 0.2499 and 0.26 of the rate\n",
                count(Order), tail(11520.0), tail(11995.2), tail(12480.0));
            EXPECT_NEAR(tail(11520.0), ends, 1.0);
            EXPECT_NEAR(tail(12480.0), ends, 1.0);
            EXPECT_NEAR(tail(11995.2), between, 2.0);
        };
        held(std::integral_constant<std::size_t, 6>{}, 56.0, 64.0);
        held(std::integral_constant<std::size_t, 10>{}, 111.0, 124.0);
        held(std::integral_constant<std::size_t, 14>{}, 178.0, 196.0);
    }

    /// The most the delay of the sum of a design of `hertz` departs from its nominal from two octaves under
    /// the lowest corner to two over the highest, 64 points to the octave, and at Nyquist, over its reported
    /// deviation.
    template <std::size_t Bands, std::size_t Order>
    double past_the_deviation(const std::vector<double>& hertz) {
        const auto        design = at_hertz<float, Bands, Order>(hertz);
        const closed_form exact(design);
        const long double at_dc   = exact.delay_at(0.0L);
        long double       most    = std::fabs(exact.delay_at(1.0e7L) - at_dc);
        const long double least   = exact.g().front() / 4.0L;
        const auto        octaves = std::log2(4.0L * exact.g().back() / least);
        for (int j = 0; j <= static_cast<int>(std::ceil(64.0L * octaves)); ++j) {
            most = std::max(most,
                            std::fabs(exact.delay_at(least * std::exp2(static_cast<long double>(j) / 64.0L)) - at_dc));
        }
        return static_cast<double>(most) / static_cast<double>(design.latency().deviation);
    }

    /// The four layouts at 3 and 4 bands and 25 drawn from 20 Hz to 22 kHz at each of 2, 3, 4 and 8: 108.
    template <std::size_t Order>
    double most_past_the_deviation() {
        double most = 0.0;
        for (const layout which : crossover_support::every_layout) {
            most = std::max(most, past_the_deviation<3, Order>(hertz_of(which, 3)));
#if !defined(CATENAE_TEST_EMULATED) // four counts of bands at two orders are more than a board's code memory
            most = std::max(most, past_the_deviation<4, Order>(hertz_of(which, 4)));
#endif
        }
        noise      source(static_cast<std::uint32_t>(101 + Order));
        const auto drawn = [&source](std::size_t bands) -> std::vector<double> {
            std::vector<double> out(bands - 1);
            for (double& hz : out) {
                hz = 20.0 * std::pow(1100.0, 0.5 * (source.next() + 1.0));
            }
            std::sort(out.begin(), out.end());
            return out;
        };
        for (int i = 0; i < sized(25, 4); ++i) {
            most = std::max(most, past_the_deviation<3, Order>(drawn(3)));
#if !defined(CATENAE_TEST_EMULATED)
            most = std::max(most, past_the_deviation<2, Order>(drawn(2)));
            most = std::max(most, past_the_deviation<4, Order>(drawn(4)));
            most = std::max(most, past_the_deviation<8, Order>(drawn(8)));
#endif
        }
        return most;
    }

    // @relation(CAT-CROSSOVER-DESIGN-024, scope=function)
    TEST(CrossoverDesignLimits, TheDelayDepartsMoreBetweenTheDeviationsPoints) {
        const double four  = most_past_the_deviation<4>();
        const double eight = most_past_the_deviation<8>();
        // Two corners more than four octaves apart: between them no point is stated, and the delay is least.
        std::printf("[ crossover ] limit, the deviation's points: 480 and 23,520 Hz, %.4f times it at order 4, %.4f "
                    "at 8\n",
                    past_the_deviation<3, 4>({480.0, 23520.0}), past_the_deviation<3, 8>({480.0, 23520.0}));
        EXPECT_NEAR((past_the_deviation<3, 4>({480.0, 23520.0})), 1.0689, 0.0002);
        EXPECT_NEAR((past_the_deviation<3, 8>({480.0, 23520.0})), 1.0666, 0.0002);
        std::printf("[ crossover ] limit, the deviation's points: %.4f times it between them at order 4, %.4f at 8\n",
                    four, eight);
        EXPECT_LT(four, 1.0083);
        EXPECT_LT(eight, 1.0106);
        EXPECT_GT(four, emulated ? 0.9999 : 1.0081);
        EXPECT_GT(eight, emulated ? 0.9999 : 1.0104);
    }

    // One crossover near the top, where the deviation is of what no programme holds.
    // @relation(CAT-CROSSOVER-DESIGN-024, scope=function)
    TEST(CrossoverDesignLimits, AHighCornersDeviationIsOfTheTopOfTheSpectrum) {
        const auto held = [](const auto& design, double nominal, double deviation, double tolerance) {
            const auto stated = design.latency();
            std::printf("[ crossover ] limit, a high corner: %.3f frames and a deviation of %.3f; at Nyquist %.3f\n",
                        static_cast<double>(stated.nominal), static_cast<double>(stated.deviation),
                        static_cast<double>(closed_form(design).delay_at(1.0e7L)));
            EXPECT_NEAR(static_cast<double>(stated.nominal), nominal, 0.0006);
            EXPECT_NEAR(static_cast<double>(stated.deviation), deviation, tolerance);
        };
        held(at_hertz<float, 2, 4>({20000.0}), 0.379, 6.182, 0.0006);
        held(at_hertz<float, 2, 8>({20000.0}), 0.700, 14.495, 0.0012);
        held(at_hertz<float, 2, 4>({23520.0}), 0.044, 54.118, 0.006);
        held(at_hertz<float, 2, 8>({23520.0}), 0.082, 123.304, 0.012);
        EXPECT_NEAR(static_cast<double>(closed_form(at_hertz<float, 2, 4>({20000.0})).delay_at(1.0e7L)), 5.278, 0.0006);
    }

    /// A crossover's practical tail over the frames its impulse's response takes to fall 120 dB below its
    /// peak, in every band.
    template <std::size_t Bands, std::size_t Order>
    double tail_over_decay(layout which, double stated, double measured) {
        const auto                                              design = filter_of<float, Bands, Order>(which);
        const std::size_t                                       tail   = design.practical_tail_frames();
        rig<crossover<float, 1, Bands, Order, redesign::steps>> mine(design);
        std::vector<float>                                      peaks(tail + 64);
        std::array<float, Bands>                                out{};
        float                                                   peak = 0.0F;
        for (std::size_t n = 0; n < peaks.size(); ++n) {
            const float x = n == 0 ? 1.0F : 0.0F;
            mine.run(&x, 1, out.data());
            for (const float v : out) {
                peaks[n] = std::max(peaks[n], std::fabs(v));
            }
            peak = std::max(peak, peaks[n]);
        }
        std::size_t last = 0;
        for (std::size_t n = 0; n < peaks.size(); ++n) {
            last = static_cast<double>(peaks[n]) > 1.0e-6 * static_cast<double>(peak) ? n + 1 : last;
        }
        const double ratio = static_cast<double>(tail) / static_cast<double>(last);
        std::printf(
            "[ crossover ] limit, the practical tail: %lu bands, order %lu, '%s': %lu frames for %lu, %.2f times\n",
            count(Bands), count(Order), name_of(which), count(tail), count(last), ratio);
        EXPECT_NEAR(static_cast<double>(tail), stated, 1.0 + 1.0e-4 * stated);
        EXPECT_NEAR(static_cast<double>(last), measured, 1.0 + 1.0e-3 * measured);
        return ratio;
    }

    // @relation(CAT-CROSSOVER-DESIGN-025, scope=function)
    TEST(CrossoverDesignLimits, ThePracticalTailIsLongerThanTheDecay) {
        std::vector<double> ratios = {
            tail_over_decay<2, 4>(layout::wide, 313, 214), tail_over_decay<3, 4>(layout::third, 332, 213),
            tail_over_decay<4, 4>(layout::wide, 7832, 3271), tail_over_decay<3, 8>(layout::third, 864, 374)};
        const double least = *std::min_element(ratios.begin(), ratios.end());
        EXPECT_NEAR(least, 1.46, 0.006);
#if !defined(CATENAE_TEST_EMULATED) // seven more shapes than a board's code memory has room for
        ratios.push_back(tail_over_decay<8, 4>(layout::octave, 11050, 3065));
        ratios.push_back(tail_over_decay<10, 4>(layout::third, 1535, 607));
        ratios.push_back(tail_over_decay<10, 4>(layout::wide, 13318, 3859));
        ratios.push_back(tail_over_decay<16, 4>(layout::wide, 19762, 4531));
        ratios.push_back(tail_over_decay<4, 8>(layout::wide, 20562, 6097));
        ratios.push_back(tail_over_decay<10, 8>(layout::third, 4638, 1084));
        ratios.push_back(tail_over_decay<10, 8>(layout::wide, 41338, 7036));
        EXPECT_NEAR(*std::min_element(ratios.begin(), ratios.end()), 1.46, 0.006);
        EXPECT_NEAR(*std::max_element(ratios.begin(), ratios.end()), 5.88, 0.006);
#endif
    }

    // What the traits say; that the form does not compile is the compile-fail battery's.
    // @relation(CAT-CROSSOVER-DESIGN-026, scope=function)
    TEST(CrossoverDesignLimits, ATypeTraitDoesNotSeeTheLengthLeftOut) {
        using filter = crossover_design<float, 3, 4>;
        using ramped = ramped_crossover_design<float, 3, 4>;
        using moving = crossover<float, 2, 3, 4, redesign::ramps>;
        EXPECT_TRUE((std::is_constructible<ramped, filter>::value));
        EXPECT_TRUE((std::is_convertible<filter, ramped>::value));
        EXPECT_TRUE((std::is_constructible<moving, filter>::value));
    }

    // --- The tail of a ramp ----------------------------------------------------------------------

    /// How far under the peak of 4,800 frames of white noise at `from` the output of a moving stage sent to
    /// `to` over `ramp` is, in dB, from `wait` frames of silence after the move on.
    template <std::size_t Bands, std::size_t Order>
    double down_after(const std::vector<double>& from, const std::vector<double>& to, std::uint32_t ramp,
                      bool wait_ramp) {
        rig<crossover<double, 1, Bands, Order, redesign::ramps>> mine(at_hertz<double, Bands, Order>(from));
        double                                                   peak = 0.0;
        for (const double v : mine.run(noise_of<double>(4800, 43))) {
            peak = std::max(peak, std::fabs(v));
        }
        const auto goal = at_hertz<double, Bands, Order>(to);
        mine.set(goal, ramp);
        EXPECT_EQ(mine.stage.practical_tail_frames(), goal.practical_tail_frames());
        EXPECT_EQ(mine.stage.tail_frames(), goal.tail_frames());
        mine.hold(0.0, (wait_ramp ? ramp : 0U) + goal.practical_tail_frames());
        double left = 0.0;
        for (const double v : mine.run(std::vector<double>(64, 0.0))) {
            left = std::max(left, std::fabs(v));
        }
        return -decibels(std::max(left, 1.0e-300) / peak);
    }

    // @relation(CAT-CROSSOVER-033, scope=function)
    TEST(CrossoverLimits, ARunningRampIsInNoTail) {
        const auto   low  = at_hertz<double, 2, 4>({40.0});
        const auto   high = at_hertz<double, 2, 4>({8000.0});
        const double left = down_after<2, 4>({40.0}, {8000.0}, 48000, false);
        std::printf("[ crossover ] limit, a running ramp: %lu frames of tail, from %lu, and %.1f dB down after them\n",
                    count(high.practical_tail_frames()), count(low.practical_tail_frames()), left);
        EXPECT_EQ(high.practical_tail_frames(), 32U);
        EXPECT_NEAR(static_cast<double>(low.practical_tail_frames()), 5361.0, 1.0);
        EXPECT_NEAR(left, 27.6, 0.05);
    }

    // @relation(CAT-CROSSOVER-033, scope=function)
    TEST(CrossoverLimits, TheRampsFramesAndThenTheTailWereEnough) {
        double least = down_after<2, 4>({40.0}, {8000.0}, 480, true);
#if !defined(CATENAE_TEST_EMULATED) // the shapes of four bands are more than a board's code memory has room for
        least = std::min(least, down_after<2, 4>({40.0}, {8000.0}, 4800, true));
        least = std::min(least, down_after<4, 4>({40.0, 80.0, 160.0}, {2000.0, 4000.0, 8000.0}, 64, true));
        least = std::min(least, down_after<4, 8>({40.0, 80.0, 160.0}, {2000.0, 4000.0, 8000.0}, 480, true));
        least = std::min(least, down_after<4, 8>({2000.0, 4000.0, 8000.0}, {40.0, 80.0, 160.0}, 480, true));
#endif
        std::printf("[ crossover ] limit, a running ramp: after the ramp and then the tail at least %.0f dB down\n",
                    least);
        EXPECT_GT(least, 300.0);
    }

    // --- A move under a tone ---------------------------------------------------------------------

    /// The sum of two bands under a tone of peak 1, over every phase of the tone at the move: the stage is
    /// linear, so its two channels, given the sine and the cosine, are every phase.
    struct moved {
        double before = 0.0;   ///< the largest change between two frames of the sum at rest
        double change = 0.0;   ///< and from the move on
        double most   = 0.0;   ///< the sum's largest from the move on
        double least  = 1.0e9; ///< and its least
    };

    /// `tone` hertz through a stage of `from`, `settle` frames, and then `after` frames of `to`, reached over
    /// `ramp` frames by the moving form and stepped to by the static one.
    template <std::size_t Order, redesign Form>
    moved move_under(double from, double to, double tone, std::uint32_t ramp, std::size_t settle, std::size_t after) {
        rig<crossover<double, 2, 2, Order, Form>> mine(at_hertz<double, 2, Order>({from}));
        moved                                     found;
        std::complex<double>                      last(0.0, 0.0);
        for (std::size_t n = 0; n < settle + after; ++n) {
            if (n == settle) {
                mine.set(at_hertz<double, 2, Order>({to}), ramp);
            }
            const double                turns = tone / rate * static_cast<double>(n);
            const double                phase = 2.0 * pi * (turns - std::floor(turns));
            const std::array<double, 2> in    = {std::cos(phase), std::sin(phase)};
            std::array<double, 4>       out{};
            mine.run(in.data(), 1, out.data());
            const std::complex<double> sum(out[0] + out[2], out[1] + out[3]);
            if (n >= settle / 2) {
                double& change = n < settle ? found.before : found.change;
                change         = std::max(change, std::abs(sum - last));
            }
            if (n >= settle) {
                found.most  = std::max(found.most, std::abs(sum));
                found.least = std::min(found.least, std::abs(sum));
            }
            last = sum;
        }
        return found;
    }

    // @relation(CAT-CROSSOVER-034, scope=function)
    TEST(CrossoverLimits, ANewDesignClicksInTheStaticForm) {
        const auto stepped = move_under<4, redesign::steps>(500.0, 2000.0, 1000.0, 0, 4800, 4800);
        std::printf("[ crossover ] limit, a click: the sum changes by at most %.4f a frame, and by %.4f at a step\n",
                    stepped.before, stepped.change);
        EXPECT_NEAR(stepped.before, 0.1308, 0.0001);
        EXPECT_NEAR(stepped.change, 0.4602, 0.0001);
        const auto ramped = [](auto order, std::uint32_t length) {
            const double change = move_under<order.value, redesign::ramps>(500.0, 2000.0, 1000.0, length, 4800,
                                                                           length + std::size_t{4800})
                                      .change;
            std::printf("[ crossover ] limit, a click: order %lu, over %lu frames %.4f\n", count(order.value),
                        count(length), change);
            return change;
        };
        const std::integral_constant<std::size_t, 4> four{};
        EXPECT_NEAR(ramped(four, 64), 0.1593, 0.0001);
        EXPECT_NEAR(ramped(four, 480), 0.1359, 0.0001);
        EXPECT_NEAR(ramped(four, 4800), 0.1313, 0.0001);
        const std::integral_constant<std::size_t, 8> eight{};
        EXPECT_NEAR((move_under<8, redesign::steps>(500.0, 2000.0, 1000.0, 0, 4800, 4800).change), 0.5312, 0.0001);
        EXPECT_NEAR(ramped(eight, 480), 0.1493, 0.0001);
    }

    // @relation(CAT-CROSSOVER-038, scope=function)
    TEST(CrossoverLimits, ARampIsNotAlwaysTheGentler) {
        const double step4 = move_under<4, redesign::ramps>(8000.0, 200.0, 1000.0, 0, 2400, 4800).most;
        const double ramp4 = move_under<4, redesign::ramps>(8000.0, 200.0, 1000.0, 480, 2400, 4800).most;
        const double step8 = move_under<8, redesign::ramps>(8000.0, 200.0, 1000.0, 0, 2400, 4800).most;
        const double ramp8 = move_under<8, redesign::ramps>(8000.0, 200.0, 1000.0, 480, 2400, 4800).most;
        std::printf(
            "[ crossover ] limit, past a tone: %.2f by a step and %.2f by a ramp at order 4, %.2f and %.2f at 8\n",
            step4, ramp4, step8, ramp8);
        EXPECT_NEAR(step4, 2.34, 0.006);
        EXPECT_NEAR(ramp4, 1.97, 0.006);
        EXPECT_NEAR(step8, 2.25, 0.006);
        EXPECT_NEAR(ramp8, 2.61, 0.006);
    }

    /// The least and the most, in dB, the sum's level goes over a move of an octave from 1 kHz up and one
    /// down, over 49 tones to three octaves either side of the two corners' mean; a board takes nine.
    template <std::size_t Order>
    std::array<double, 2> level_over_an_octave(std::uint32_t ramp) {
        std::array<double, 2> found = {1.0e9, -1.0e9};
        for (const double to : {2000.0, 500.0}) {
            for (int i = 0; i < 49; i += sized(1, 6)) {
                const double tone = std::sqrt(1000.0 * to) * std::exp2(static_cast<double>(i - 24) / 8.0);
                const moved  one =
                    move_under<Order, redesign::ramps>(1000.0, to, tone, ramp, 1500, ramp + std::size_t{1000});
                found[0] = std::min(found[0], decibels(one.least));
                found[1] = std::max(found[1], decibels(one.most));
            }
        }
        std::printf("[ crossover ] limit, an octave under a tone, order %lu, over %lu frames: %.2f to %+.2f dB\n",
                    count(Order), count(ramp), found[0], found[1]);
        return found;
    }

    // @relation(CAT-CROSSOVER-040, scope=function)
    TEST(CrossoverLimits, AToneNearAMovingCrossoverMovesInLevel) {
        const auto four  = level_over_an_octave<4>(480);
        const auto eight = level_over_an_octave<8>(480);
        const auto step  = level_over_an_octave<4>(0);
        const auto held  = [](const std::array<double, 2>& found, double least, double most) {
            EXPECT_GT(found[0], least - 0.006);
            EXPECT_LT(found[1], most + 0.006);
            // A board's nine tones are not the ones a level moves the most at.
            const double near = emulated ? 0.5 : 1.0;
            EXPECT_LT(found[0], near * (least + 0.006));
            EXPECT_GT(found[1], near * (most - 0.006));
        };
        held(four, -0.22, 0.43);
        held(eight, -0.73, 1.53);
        held(step, -4.59, 3.69);
    }

    // --- A move under the worst input ------------------------------------------------------------

    // @relation(CAT-CROSSOVER-035, scope=function)
    TEST(CrossoverLimits, AMoveDownFromHighUpIsLoud) {
        const auto played = [](auto order, double from, std::uint32_t ramp, std::size_t settle, std::size_t kept) {
            constexpr std::size_t Order = order.value;
            const auto made = loudest_move(at_hertz<float, 2, Order>({from}), at_hertz<float, 2, Order>({1000.0}), ramp,
                                           settle, kept);
            std::printf(
                "[ crossover ] limit, down from %.0f Hz at order %lu over %lu frames: %.2f, of a bound of %.2f\n", from,
                count(Order), count(ramp), made.played, made.bound);
            return made.played;
        };
        const std::integral_constant<std::size_t, 4> four{};
        const std::integral_constant<std::size_t, 8> eight{};
        EXPECT_NEAR(played(four, 20000.0, 0, 80, 8), 11.46, 0.012);
        EXPECT_NEAR(played(four, 20000.0, 64, 80, 72), 3.46, 0.006);
        EXPECT_NEAR(loudest_at_rest((at_hertz<float, 2, 4>({1000.0})), 4000)[2], 3.36, 0.006);
        EXPECT_NEAR(loudest_at_rest((at_hertz<float, 2, 8>({1000.0})), 4000)[2], 4.26, 0.006);
        if (!emulated) { // the highest corner's memory is long, and what a run costs goes by its square
            constexpr double top = 0.49 * 48000.0;
            EXPECT_NEAR(played(eight, 20000.0, 0, 140, 8), 20.28, 0.02);
            EXPECT_NEAR(played(eight, 20000.0, 64, 140, 72), 4.72, 0.006);
            EXPECT_NEAR(played(four, top, 0, 620, 8), 90.65, 0.1);
            EXPECT_NEAR(played(eight, top, 0, 1100, 8), 164.40, 0.2);
            EXPECT_NEAR(played(four, top, 64, 620, 72), 5.06, 0.01);
            EXPECT_NEAR(played(eight, top, 64, 1100, 72), 14.22, 0.02);
            EXPECT_NEAR(played(four, top, 480, 620, 130), 3.65, 0.006);
            EXPECT_NEAR(played(eight, top, 480, 1100, 130), 4.87, 0.006);
        }
    }

    // The two lengths a host takes, from the corner each is for: 20 kHz at 44.1, and the highest of a rate
    // of 32 kHz, to 0.0208 of the rate.
    // @relation(CAT-CROSSOVER-036, scope=function)
    TEST(CrossoverLimits, TheTwoLengthsAtTwoBands) {
        const auto held = [](auto order, float from, std::uint32_t ramp, std::size_t settle, std::size_t kept,
                             double most, double times) {
            constexpr std::size_t Order = order.value;
            const auto            old   = filter_of<float, 2, Order>({{from}});
            const auto            goal  = filter_of<float, 2, Order>({{1.0F / 48.0F}});
            const double          rest  = std::max(loudest_at_rest(old, 4000)[2], loudest_at_rest(goal, 4000)[2]);
            const double          sum   = loudest_move(old, goal, ramp, settle, kept).played;
            std::printf(
                "[ crossover ] limit, the two lengths: from %.4f of the rate at order %lu over %lu frames %.2f, "
                "%.2f times the louder rest\n",
                static_cast<double>(from), count(Order), count(ramp), sum, sum / rest);
            EXPECT_NEAR(sum, most, 0.001 * most + 0.005);
            EXPECT_NEAR(sum / rest, times, 0.006);
            EXPECT_GT(sum, rest);
        };
        const std::integral_constant<std::size_t, 4> four{};
        const std::integral_constant<std::size_t, 8> eight{};
        constexpr float                              cd = 20000.0F / 44100.0F;
        held(four, cd, 64, 160, 72, 3.54, 1.05);
        if (!emulated) { // as above
            held(eight, cd, 64, 280, 72, 5.05, 1.19);
            held(eight, crossover_max_frequency<float>, 64, 1100, 72, 14.22, 3.14);
            held(eight, crossover_max_frequency<float>, 480, 1100, 130, 4.87, 1.07);
        }
    }

#if !defined(CATENAE_TEST_EMULATED) // ten bands, and memories of 40,000 frames, are no board's
    /// What each frame of the input gives frame `n` after the move, the oldest first, and the sum of their
    /// magnitudes: `of_memory` and `of_input` are that frame's rows.
    double weights_of(const std::vector<double>& memory, const double* of_memory, std::size_t values,
                      const double* of_input, std::size_t n, std::vector<double>& weights) {
        const std::size_t ages = memory.size() / values;
        double            sum  = 0.0;
        for (std::size_t a = 0; a < ages; ++a) {
            double w = 0.0;
            for (std::size_t d = 0; d < values; ++d) {
                w += of_memory[d] * memory[a * values + d];
            }
            weights[ages - 1 - a] = w;
            sum += std::fabs(w);
        }
        for (std::size_t m = 0; ages + m < weights.size(); ++m) {
            weights[ages + m] = m <= n ? of_input[m] : 0.0;
            sum += std::fabs(weights[ages + m]);
        }
        return sum;
    }

    /// The loudest the sum is in frames `first` to `last` after a move, over every input within full scale,
    /// where `loudest_move` would be long: the memory the old design's response left at each age, and what
    /// each value of the memory gives each frame after the move, are the weights of the input before it.
    /// `played` is what the input that does made the `float` stage come to.
    template <std::size_t Bands, std::size_t Order>
    crossover_support::move loudest_of_many(const std::vector<double>& from, const std::vector<double>& to,
                                            std::uint32_t ramp, std::size_t ages, std::size_t first, std::size_t last) {
        using moving             = rig<crossover<double, 1, Bands, Order, redesign::ramps>>;
        const auto        old    = at_hertz<double, Bands, Order>(from);
        const auto        goal   = at_hertz<double, Bands, Order>(to);
        const std::size_t kept   = last + 1;
        const std::size_t values = moving(old).st.ic[0].size();
        const double      one    = 1.0;
        const double      none   = 0.0;

        std::array<double, Bands> out{};
        std::vector<double>       memory(ages * values);
        moving                    before(old);
        for (std::size_t a = 0; a < ages; ++a) {
            before.run(a == 0 ? &one : &none, 1, out.data());
            std::copy(before.st.ic[0].begin(), before.st.ic[0].end(),
                      memory.begin() + static_cast<std::ptrdiff_t>(a * values));
        }
        // Each frame's sum by each value of the memory at the move, and by the input in each frame since.
        std::vector<double> of_memory(kept * values);
        std::vector<double> of_input(kept * kept);
        for (std::size_t d = 0; d < values + kept; ++d) {
            moving            after(old);
            const std::size_t at = d < values ? kept : d - values;
            if (d < values) {
                after.st.ic[0][d] = 1.0;
            }
            after.set(goal, ramp);
            for (std::size_t n = 0; n < kept; ++n) {
                after.run(n == at ? &one : &none, 1, out.data());
                (d < values ? of_memory[n * values + d] : of_input[n * kept + at]) = sum_of<Bands>(out.data());
            }
        }
        std::vector<double>     weights(ages + kept);
        std::vector<double>     best;
        crossover_support::move found{0.0, 0.0};
        std::size_t             row = 0;
        for (std::size_t n = first; n <= last; ++n) {
            const double sum =
                weights_of(memory, of_memory.data() + n * values, values, of_input.data() + n * kept, n, weights);
            if (sum > found.bound) {
                found.bound = sum;
                best        = weights;
                row         = n;
            }
        }
        rig<crossover<float, 1, Bands, Order, redesign::ramps>> loud(at_hertz<float, Bands, Order>(from));
        std::vector<float>                                      in(weights.size());
        for (std::size_t m = 0; m < in.size(); ++m) {
            in[m] = best[m] < 0.0 ? -1.0F : 1.0F;
        }
        std::vector<float> bands(in.size() * Bands);
        loud.run(in.data(), ages, bands.data());
        loud.set(at_hertz<float, Bands, Order>(to), ramp);
        loud.run(in.data() + ages, kept, bands.data());
        found.played = std::fabs(static_cast<double>(sum_of<Bands>(bands.data() + row * Bands)));
        std::printf("[ crossover ] limit, %lu bands, order %lu, a move over %lu frames: %.2f, of a bound of %.2f, at "
                    "frame %lu\n",
                    count(Bands), count(Order), count(ramp), found.played, found.bound, count(row));
        return found;
    }

    /// The louder of two designs' rests.
    template <std::size_t Bands, std::size_t Order>
    double louder_rest(const std::vector<double>& from, const std::vector<double>& to) {
        return std::max(loudest_at_rest(at_hertz<double, Bands, Order>(from), 400000)[Bands],
                        loudest_at_rest(at_hertz<double, Bands, Order>(to), 400000)[Bands]);
    }
#endif

    // The loudest move over 480 frames that the design's search met at each of the three shapes, and the two
    // loudest steps, each beside the same move over 480 frames.
    // @relation(CAT-CROSSOVER-037, scope=function)
    TEST(CrossoverLimits, WithMoreBandsAMoveIsLouder) {
#if defined(CATENAE_TEST_EMULATED)
        std::printf("[ crossover ] limit, more bands: not run on a board, whose memory has no room for its weights\n");
#else
        const std::integral_constant<std::size_t, 4>  four{};
        const std::integral_constant<std::size_t, 8>  eight{};
        const std::integral_constant<std::size_t, 10> ten{};

        // Each about the frame it was loudest at. Corners the search printed as one number are here a part in
        // 5,000 apart, since a design's ascend.
        const auto met = [](auto bands, auto order, const std::vector<double>& from, const std::vector<double>& to,
                            std::size_t frame, double most, double times) {
            constexpr std::size_t Bands = bands.value;
            constexpr std::size_t Order = order.value;
            const double sum  = loudest_of_many<Bands, Order>(from, to, 480, 40000, frame - 3, frame + 3).played;
            const double rest = louder_rest<Bands, Order>(from, to);
            std::printf("[ crossover ] limit, more bands: that is %.2f times the louder rest, %.2f\n", sum / rest,
                        rest);
            EXPECT_NEAR(sum, most, 0.002 * most);
            EXPECT_NEAR(sum / rest, times, 0.02);
        };
        met(four, four, {8.4, 8.4017, 23516.2}, {4.8, 111.7, 111.7223}, 586, 9.21, 1.32);
        met(ten, four, {6.6, 253.3, 1618.7, 23508.1, 23510.8, 23513.4, 23514.6, 23515.0, 23515.6},
            {4.8, 4.801, 4.802, 4.803, 4.804, 4.805, 1279.5, 1281.1, 1289.4}, 543, 19.05, 1.71);
        met(ten, eight, {23513.0, 23513.6, 23515.4, 23515.9, 23516.4, 23516.8, 23519.1, 23519.5, 23520.0},
            {4.8, 4.801, 4.802, 4.803, 4.804, 4.805, 4.806, 4.807, 2637.7}, 499, 46.14, 3.2);

        // Every corner from the top 2 % of the range to 5 to 50 Hz by a step, and the same over 480 frames.
        const auto stepped = [](auto order, double most) {
            constexpr std::size_t Order = order.value;
            std::vector<double>   from;
            std::vector<double>   to;
            for (std::size_t s = 0; s < 9; ++s) {
                const double part = static_cast<double>(s) / 8.0;
                from.push_back(23520.0 * std::pow(0.98, 1.0 - part));
                to.push_back(5.0 * std::pow(10.0, part));
            }
            const double step = loudest_of_many<10, Order>(from, to, 0, 40000, 0, 8).played;
            const double ramp = loudest_of_many<10, Order>(from, to, 480, 5000, 380, 700).bound;
            EXPECT_NEAR(step, most, 0.001 * most);
            EXPECT_LT(ramp, step / 40.0);
        };
        stepped(four, 594.8);
        stepped(eight, 1081.7);
#endif
    }

    // --- One count of frames ---------------------------------------------------------------------

    // @relation(CAT-CROSSOVER-039, scope=function)
    TEST(CrossoverLimits, ASecondMoveStartsTheFirstAgain) {
        const auto lands = [](std::uint32_t ramp, std::uint32_t when) {
            rig<crossover<double, 1, 3, 4, redesign::ramps>> mine(at_hertz<double, 3, 4>({200.0, 2000.0}));
            mine.set(at_hertz<double, 3, 4>({200.0, 4000.0}), ramp);
            mine.hold(0.0, when);
            mine.set(at_hertz<double, 3, 4>({300.0, 4000.0}), ramp);
            std::uint32_t frames = when;
            do {
                mine.hold(0.0, 1);
                ++frames;
            } while (mine.st.remaining != 0);
            return frames;
        };
        EXPECT_EQ(lands(4800, 2400), 7200U);
        EXPECT_EQ(lands(480, 60), 540U);
        EXPECT_EQ(lands(480, 240), 720U);
        EXPECT_EQ(lands(480, 420), 900U);
    }

    // The knob's corner against the one that runs at each buffer's end, read from the state.
    // @relation(CAT-CROSSOVER-039, scope=function)
    TEST(CrossoverLimits, AKnobIsFollowedLate) {
        const auto behind = [](std::uint32_t ramp) {
            rig<crossover<double, 1, 2, 4, redesign::ramps>> mine(at_hertz<double, 2, 4>({200.0}));
            double                                           most = 0.0;
            for (int i = 1; i <= 750; ++i) {
                const double corner = 200.0 * std::pow(20.0, static_cast<double>(i) / 750.0);
                mine.set(at_hertz<double, 2, 4>({corner}), ramp);
                mine.hold(0.0, 64);
                const double g = mine.st.goal[0] - mine.st.step[0] * static_cast<double>(mine.st.remaining);
                most           = std::max(most, std::log2(corner * pi / rate / std::atan(g)));
            }
            std::printf("[ crossover ] limit, a knob: over ramps of %lu frames %.3f octaves behind\n", count(ramp),
                        most);
            return most;
        };
        EXPECT_LT(behind(64), 1.0e-9);
        EXPECT_NEAR(behind(128), 0.006, 0.0006);
        EXPECT_NEAR(behind(480), 0.037, 0.0006);
        EXPECT_NEAR(behind(4800), 0.373, 0.0006);
    }

    // --- Float's last bits -----------------------------------------------------------------------

    /// How far, in dB, the sum of the bands of a constant 1 is from it once the practical tail has passed,
    /// the lowest of `Bands - 1` corners at `lowest` hertz and each next `octaves` above.
    template <std::size_t Bands, std::size_t Order>
    double held_at(double lowest, double octaves) {
        std::vector<double> hertz;
        for (std::size_t s = 0; s + 1 < Bands; ++s) {
            hertz.push_back(lowest * std::exp2(octaves * static_cast<double>(s)));
        }
        rig<crossover<float, 1, Bands, Order, redesign::steps>> mine(pinned<Bands, Order>(hertz));
        mine.hold(1.0F, mine.stage.practical_tail_frames());
        double                     mean   = 0.0;
        constexpr std::size_t      frames = 4096;
        const std::array<float, 1> one    = {1.0F};
        std::array<float, Bands>   out{};
        for (std::size_t n = 0; n < frames; ++n) {
            mine.run(one.data(), 1, out.data());
            for (const float v : out) {
                mean += static_cast<double>(v) / static_cast<double>(frames);
            }
        }
        std::printf("[ crossover ] limit, a low corner: %lu bands, order %lu, from %.1f Hz: %.5f dB off\n",
                    count(Bands), count(Order), lowest, std::fabs(decibels(mean)));
        return std::fabs(decibels(mean));
    }

    // @relation(CAT-CROSSOVER-041, scope=function)
    TEST(CrossoverLimits, ALowCornerInFloatHoldsAConstantLess) {
        EXPECT_NEAR((held_at<2, 4>(5.0, 1.0)), 0.0012, 0.0001);
        EXPECT_NEAR((held_at<2, 8>(5.0, 1.0)), 0.0041, 0.0001);
#if !defined(CATENAE_TEST_EMULATED) // ten bands and thirteen are more code than a board has room for
        EXPECT_NEAR((held_at<10, 4>(5.0, 1.0 / 3.0)), 0.0104, 0.0001);
        EXPECT_NEAR((held_at<13, 4>(5.0, 1.0 / 3.0)), 0.0115, 0.0001);
        EXPECT_LT((held_at<10, 4>(31.5, 1.0)), 0.0001);
#endif
    }

    // Constants of 1 and 0.5 a channel each, four seconds of them; a board stops at half a second, where
    // each is at rest already.
    // @relation(CAT-CROSSOVER-042, scope=function)
    TEST(CrossoverLimits, AConstantStallsShortInFloat) {
        const auto held = [](auto order, double hertz, double expected) {
            constexpr std::size_t                               Order = order.value;
            rig<crossover<float, 2, 2, Order, redesign::steps>> mine(pinned<2, Order>({hertz}));
            const std::array<float, 2>                          in = {1.0F, 0.5F};
            std::array<float, 4>                                out{};
            for (std::size_t n = 0; n < sized(std::size_t{192000}, std::size_t{24000}); ++n) {
                mine.run(in.data(), 1, out.data());
            }
            const auto before = mine.st.ic;
            for (std::size_t c = 0; c < 2; ++c) {
                const double constant = static_cast<double>(in[c]);
                const double low      = static_cast<double>(out[c]);
                const double high     = static_cast<double>(out[2 + c]);
                const double off      = -decibels(std::fabs(low - constant) / constant);
                std::printf(
                    "[ crossover ] limit, a constant of %.1f at %.0f Hz, order %lu: the low band rests %.1f dB under "
                    "it %s, the high band %.2g\n",
                    constant, hertz, count(Order), off, low < constant ? "short" : "past", high);
                EXPECT_NEAR(off, expected, 0.06);
                EXPECT_NEAR(-decibels(std::fabs(low + high - constant) / constant), expected, 0.06);
                EXPECT_LT(std::fabs(high), sized(1.0e-30, 1.0e-6));
            }
            mine.run(in.data(), 1, out.data());
            EXPECT_EQ(bits_of(before[0][0]), bits_of(mine.st.ic[0][0]));
        };
        const std::integral_constant<std::size_t, 4> four{};
        const std::integral_constant<std::size_t, 8> eight{};
        held(four, 20.0, 83.5);
        held(four, 100.0, 101.7);
        held(eight, 20.0, 111.6);
        held(eight, 100.0, 103.7);
    }

    /// How far under its level in the input a tone of 20 Hz is in the sum of the bands, in dB, on a constant
    /// of 0.5 at -60, -80 and -100 dBFS, and at -100 with no constant: a channel each of one `float` stage,
    /// two seconds to settle and one, 20 whole periods, to measure.
    template <std::size_t Bands, std::size_t Order>
    std::array<double, 4> lost(const std::vector<double>& hertz) {
        constexpr std::size_t            Ch       = 4;
        constexpr std::array<double, Ch> peak     = {1.0e-3, 1.0e-4, 1.0e-5, 1.0e-5};
        constexpr std::array<double, Ch> constant = {0.5, 0.5, 0.5, 0.0};
        constexpr std::size_t            settle   = sized(std::size_t{384000}, std::size_t{9600});
        constexpr std::size_t            measure  = sized(std::size_t{480000}, std::size_t{4800});
        rig<crossover<float, Ch, Bands, Order, redesign::steps>> mine(pinned<Bands, Order>(hertz));
        std::array<std::complex<double>, Ch>                     into{};
        std::array<std::complex<double>, Ch>                     from{};
        for (std::size_t n = 0; n < settle + measure; ++n) {
            const double                  phase = 2.0 * pi * static_cast<double>(n % 2400) / 2400.0;
            const std::complex<double>    turn(std::cos(phase), std::sin(phase));
            std::array<float, Ch>         in{};
            std::array<float, Ch * Bands> out{};
            for (std::size_t c = 0; c < Ch; ++c) {
                in[c] = static_cast<float>(constant[c] + peak[c] * turn.imag());
            }
            mine.run(in.data(), 1, out.data());
            for (std::size_t c = 0; n >= settle && c < Ch; ++c) {
                into[c] += static_cast<double>(in[c]) * turn;
                from[c] += static_cast<double>(sum_of<Bands, Ch>(out.data(), c)) * turn;
            }
        }
        std::array<double, Ch> under{};
        for (std::size_t c = 0; c < Ch; ++c) {
            under[c] = -decibels(std::abs(from[c]) / std::abs(into[c]));
        }
        std::printf(
            "[ crossover ] limit, a tone on a constant: %lu bands, order %lu: %.4f, %.4f and %.3f dB under at -60, "
            "-80 and -100 dBFS, and %.4f at -100 with no constant\n",
            count(Bands), count(Order), under[0], under[1], under[2], under[3]);
        return under;
    }

    // @relation(CAT-CROSSOVER-043, scope=function)
    TEST(CrossoverLimits, AQuietLowToneOnAConstantIsLostInFloat) {
        const auto held = [](const std::array<double, 4>& under, double at_80, double at_100) {
            EXPECT_LT(std::fabs(under[0]), 0.005);
            EXPECT_LT(std::fabs(under[3]), 0.005);
            EXPECT_NEAR(under[1], at_80, 0.002);
            EXPECT_NEAR(under[2], at_100, 0.05);
        };
        held(lost<4, 4>({100.0, 894.43, 8000.0}), 0.137, 10.683);
#if !defined(CATENAE_TEST_EMULATED) // as above
        std::vector<double> octaves;
        for (int s = 0; s < 9; ++s) {
            octaves.push_back(44.67 * std::pow(11220.0 / 44.67, s / 8.0));
        }
        held(lost<10, 4>(octaves), 0.253, 44.7);
        held(lost<10, 8>(octaves), 0.242, 78.4);
#endif
    }

    /// How far under white noise the error of the `float` sum of two bands is, in dB, against the `double`
    /// stage of the same words.
    template <std::size_t Order>
    double noise_under(double hertz, std::uint32_t seed = 89) {
        const auto single = pinned<2, Order>({hertz});
        const auto exact  = crossover_design<double, 2, Order>::from_table({static_cast<double>(single.g()[0])}, {});
        rig<crossover<float, 1, 2, Order, redesign::steps>>  a(single);
        rig<crossover<double, 1, 2, Order, redesign::steps>> b(exact);
        noise                                                source(seed);
        double                                               input  = 0.0;
        double                                               error  = 0.0;
        const std::size_t                                    settle = sized(std::size_t{48000}, std::size_t{4800});
        for (std::size_t n = 0; n < 3 * settle; ++n) {
            const float           x = static_cast<float>(0.5 * source.next());
            const double          y = static_cast<double>(x);
            std::array<float, 2>  from_a{};
            std::array<double, 2> from_b{};
            a.run(&x, 1, from_a.data());
            b.run(&y, 1, from_b.data());
            if (n >= settle) {
                const double low  = static_cast<double>(from_a[0]) - from_b[0];
                const double high = static_cast<double>(from_a[1]) - from_b[1];
                input += y * y;
                error += (low + high) * (low + high);
            }
        }
        const double under = 0.5 * decibels(input / error);
        std::printf("[ crossover ] limit, float's noise: order %lu at %.0f Hz %.1f dB under\n", count(Order), hertz,
                    under);
        return under;
    }

    // @relation(CAT-CROSSOVER-044, scope=function)
    TEST(CrossoverLimits, FloatsNoiseIsHighestAtALowCorner) {
        EXPECT_NEAR(noise_under<4>(1000.0), 135.4, 1.0);
        EXPECT_NEAR(noise_under<4>(23000.0), 124.7, 1.0);
        if (!emulated) { // a double stage in software is most of a run there, and 5 Hz takes the longest
            EXPECT_NEAR(noise_under<4>(5.0), 110.6, 1.0);
            EXPECT_NEAR(noise_under<4>(100.0), 123.9, 1.0);
            EXPECT_NEAR(noise_under<8>(5.0), 117.6, 1.0);
            EXPECT_NEAR(noise_under<8>(100.0), 126.8, 1.0);
            EXPECT_NEAR(noise_under<8>(1000.0), 137.2, 1.0);
            EXPECT_NEAR(noise_under<8>(23000.0), 121.7, 1.0);

            const auto highest = [](auto under, double at) { // the most of six noises, and where
                std::pair<double, double> most{1000.0, 0.0};
                for (const double hertz : {5.0, 7.0, 10.0, 14.0, 20.0, 30.0, 50.0, 100.0, 1000.0, 23000.0, 23519.0}) {
                    for (const std::uint32_t seed : {89U, 1U, 2U, 3U, 4U, 5U}) {
                        most = std::min(most, {under(hertz, seed), hertz});
                    }
                }
                EXPECT_GT(most.second, at - 0.5);
                EXPECT_LT(most.second, at + 0.5);
                return most.first;
            };
            EXPECT_NEAR(highest([](double f, std::uint32_t seed) { return noise_under<4>(f, seed); }, 5.0), 108.1, 0.2);
            EXPECT_NEAR(highest([](double f, std::uint32_t seed) { return noise_under<8>(f, seed); }, 7.0), 109.4, 0.2);
        }
    }

    // --- The all-pass ----------------------------------------------------------------------------

    // @relation(CAT-CROSSOVER-045, scope=function)
    TEST(CrossoverLimits, PeaksRise) {
        EXPECT_NEAR(decibels(loudest_at_rest((at_hertz<double, 2, 4>({1000.0})), 4000)[2]), 10.52, 0.006);
        EXPECT_NEAR(decibels(loudest_at_rest((at_hertz<double, 2, 8>({1000.0})), 4000)[2]), 12.59, 0.006);
#if !defined(CATENAE_TEST_EMULATED) // as above
        EXPECT_NEAR(decibels(loudest_at_rest((filter_of<double, 10, 4>(layout::octave)), 24000)[10]), 20.01, 0.006);
        EXPECT_NEAR(decibels(loudest_at_rest((filter_of<double, 10, 8>(layout::octave)), 24000)[10]), 22.88, 0.006);

        const auto                                       design = filter_of<float, 10, 4>(layout::low_third);
        rig<crossover<float, 1, 10, 4, redesign::steps>> mine(design);
        double                                           most = 0.0;
        for (std::size_t n = 0; n < 24000; ++n) {
            const float           x = n % 1102 < 551 ? 1.0F : -1.0F;
            std::array<float, 10> out{};
            mine.run(&x, 1, out.data());
            most = std::max(most, std::fabs(static_cast<double>(sum_of<10>(out.data()))));
        }
        const double bound = decibels(loudest_at_rest(design, 24000)[10]);
        std::printf(
            "[ crossover ] limit, peaks: a square of 44 Hz comes to %.2f dB over full scale, of a bound of %.2f\n",
            decibels(most), bound);
        EXPECT_NEAR(decibels(most), 12.14, 0.006);
        EXPECT_NEAR(bound, 19.85, 0.006);
#endif
    }

    // The mix's level by the closed form, for the notches' places and the width of order 4's, and what the
    // stage itself leaves of a tone at each.
    // @relation(CAT-CROSSOVER-046, scope=function)
    TEST(CrossoverLimits, ADrySignalBesideTheBandsNotches) {
        const auto mix_of = [](const closed_form& exact) {
            return [exact](double hertz) {
                return static_cast<double>(std::abs(0.5L + 0.5L * exact.sum(static_cast<long double>(hertz / rate))));
            };
        };
        const auto held = [&mix_of](const auto& design, const std::vector<double>& notches) {
            const auto          mixed = mix_of(closed_form(design));
            std::vector<double> found;
            double              below = 1.0; // the levels a hertz under and at the last one looked at
            double              here  = mixed(1.0);
            for (int i = 2; i <= 23999; ++i) {
                const double above = mixed(static_cast<double>(i));
                if (here < below && here <= above && here < 0.1) {
                    found.push_back(static_cast<double>(i) - 1.0);
                }
                below = here;
                here  = above;
            }
            EXPECT_EQ(found, notches);
        };
        const auto four  = at_hertz<float, 2, 4>({1000.0});
        const auto eight = at_hertz<double, 2, 8>({1000.0});
        const auto mixed = mix_of(closed_form(four));
        held(four, {1000.0});
        held(eight, {569.0, 1753.0});

        // Where the mix has half its power, by halving, each side of the notch.
        const auto edge = [&mixed](double down, double up) {
            for (int i = 0; i < 60; ++i) {
                const double middle                          = 0.5 * (down + up);
                (mixed(middle) < std::sqrt(0.5) ? down : up) = middle;
            }
            return down;
        };
        const double width = std::log2(edge(1000.0, 10000.0) / edge(1000.0, 10.0));

        const auto deep = [](const auto& design, double hertz) {
            const auto gains = crossover_support::tone_gains(design, hertz / rate, 4800, 4800);
            return -decibels(std::abs(0.5 + 0.5 * gains[2]));
        };
        std::printf(
            "[ crossover ] limit, a dry signal beside: order 4's notch %.3f octaves wide and %.0f dB deep, order 8's "
            "%.0f and %.0f\n",
            width, deep(four, 1000.0), deep(eight, 569.369), deep(eight, 1752.811));
        EXPECT_NEAR(width, 1.893, 0.0006);
        EXPECT_GT(deep(four, 1000.0), 100.0);
        EXPECT_GT(deep(eight, 569.369), 90.0);
        EXPECT_GT(deep(eight, 1752.811), 90.0);
    }

    // The plain sum of the bands as the dry signal, beside the bands: half and half again, and flat.
    // @relation(CAT-CROSSOVER-046, scope=function)
    TEST(CrossoverLimits, TheBandsPlainSumBesideThemIsFlat) {
        rig<crossover<double, 1, 2, 8, redesign::steps>> mine(at_hertz<double, 2, 8>({1000.0}));
        const std::vector<double>                        bands = mine.impulse(4096);
        for (const double hertz : {100.0, 569.369, 1000.0, 1752.811, 8000.0}) {
            std::complex<double> mix(0.0, 0.0);
            for (std::size_t n = 0; n < 4096; ++n) {
                const double dry = sum_of<2>(bands.data() + 2 * n);
                const double wet = bands[2 * n] + bands[2 * n + 1];
                mix += (0.5 * dry + 0.5 * wet) * std::polar(1.0, -2.0 * pi * hertz / rate * static_cast<double>(n));
            }
            EXPECT_NEAR(decibels(std::abs(mix)), 0.0, 1.0e-9) << hertz;
        }
    }

    // --- What is not finite ----------------------------------------------------------------------

    /// A NaN or an infinity in one frame of one channel of two: that channel's bands are not finite
    /// from its frame on, through a new design and its ramp, and the other's are those of a clean input.
    template <typename S, std::size_t Bands, std::size_t Order, redesign Form>
    void spoiled_by(S value) {
        using filter                 = crossover<S, 2, Bands, Order, Form>;
        constexpr std::size_t before = 100;
        constexpr std::size_t frames = 600;
        rig<filter>           mine(filter_of<S, Bands, Order>(layout::octave));
        rig<filter>           clean(filter_of<S, Bands, Order>(layout::octave));
        const auto            goal = filter_of<S, Bands, Order>(layout::third);
        std::vector<S>        good = noise_of<S>(2 * frames, 11);
        for (std::size_t n = 0; n < frames; ++n) {
            if (n == 300) {
                mine.set(goal, 64);
                clean.set(goal, 64);
            }
            const std::array<S, 2>   bad = {n == before ? value : good[2 * n], good[2 * n + 1]};
            std::array<S, 2 * Bands> out{};
            std::array<S, 2 * Bands> expected{};
            mine.run(bad.data(), 1, out.data());
            clean.run(good.data() + 2 * n, 1, expected.data());
            for (std::size_t b = 0; b < Bands; ++b) {
                ASSERT_EQ(std::isfinite(out[2 * b]), n < before) << "band " << b << ", frame " << n;
                ASSERT_EQ(bits_of(out[2 * b + 1]), bits_of(expected[2 * b + 1])) << "band " << b << ", frame " << n;
            }
        }
        // A reset, and nothing else, is what clears it.
        mine.reset();
        clean.reset();
        for (std::size_t n = 0; n < before; ++n) {
            std::array<S, 2 * Bands> out{};
            std::array<S, 2 * Bands> expected{};
            mine.run(good.data() + 2 * n, 1, out.data());
            clean.run(good.data() + 2 * n, 1, expected.data());
            ASSERT_EQ(differing(out, expected), 0U) << "frame " << n << " after the reset";
        }
    }

    // @relation(CAT-CROSSOVER-047, scope=function)
    TEST(CrossoverLimits, AnInputThatIsNotFiniteStays) {
        const auto each = [](auto zero) {
            using sample            = decltype(zero);
            constexpr sample spoils = std::numeric_limits<sample>::infinity();
            for (const sample value : {std::numeric_limits<sample>::quiet_NaN(), spoils, -spoils}) {
                spoiled_by<sample, 3, 4, redesign::steps>(value);
                spoiled_by<sample, 3, 4, redesign::ramps>(value);
#if !defined(CATENAE_TEST_EMULATED) // as above
                spoiled_by<sample, 4, 8, redesign::steps>(value);
                spoiled_by<sample, 4, 8, redesign::ramps>(value);
#endif
            }
        };
        each(0.0F);
        each(0.0);
    }

} // namespace
