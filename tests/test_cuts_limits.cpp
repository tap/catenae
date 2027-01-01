/// @file test_cuts_limits.cpp
/// @brief What the cuts do not do well, measured: a change of order under a signal, and `float` at the ends of
/// its range and at 20 Hz.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/ramped_biquad.h"
#include "cuts_support.h"

namespace {

    using catenae::butterworth_design;
    using catenae::butterworth_response;
    using catenae::butterworth_spec;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;

    template <typename S>
    class butterworth_limits : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(butterworth_limits, formats, );

    struct cut {
        double               corner; ///< in cycles per sample
        butterworth_response response;
    };

    constexpr double k_rate = cuts_support::k_rate;

    using orders = std::array<std::uint32_t, 2>;

    constexpr butterworth_response k_low  = butterworth_response::lowpass;
    constexpr butterworth_response k_high = butterworth_response::highpass;

    /// A change of order is made at frame `k_change`, and its new filter is run on the input for `k_ahead` frames
    /// before it where a host fades; the frames after a ramp are `k_after`.
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t                  k_change = 20000;
    constexpr std::array<cut, 1>           k_cuts   = {{{20.0 / k_rate, k_high}}};
    constexpr std::array<orders, 2>        k_orders = {{{1, 2}, {2, 1}}};
    constexpr std::array<std::uint32_t, 2> k_ramps  = {0, 1024};
    constexpr std::size_t                  k_places = 1;
#else
    constexpr std::size_t                  k_change = 48000;
    constexpr std::array<cut, 9>           k_cuts   = {{{20.0 / k_rate, k_high},
                                                        {40.0 / k_rate, k_high},
                                                        {80.0 / k_rate, k_high},
                                                        {100.0 / k_rate, k_high},
                                                        {20.0 / k_rate, k_low},
                                                        {40.0 / k_rate, k_low},
                                                        {50.0 / k_rate, k_low},
                                                        {100.0 / k_rate, k_low},
                                                        {1000.0 / k_rate, k_low}}};
    constexpr std::array<orders, 7>        k_orders = {{{1, 2}, {2, 1}, {2, 3}, {3, 2}, {3, 4}, {4, 3}, {7, 8}}};
    constexpr std::array<std::uint32_t, 4> k_ramps  = {0, 1024, 4800, 48000};
    constexpr std::size_t                  k_places = 16;
#endif
    constexpr std::size_t k_ahead = 4800;
    constexpr std::size_t k_after = 9600;

    /// How far the output passes the louder of the two filters' settled levels, the most over the cuts and the
    /// changes of order: `biquad` stepped, `ramped_biquad` at each length, and two `biquad`s faded over it.
    struct excess {
        double                             stepped = -1.0;
        std::array<double, k_ramps.size()> ramped{};
        std::array<double, k_ramps.size()> faded{};
    };

    template <typename S>
    std::vector<catenae::storage_t<S>> half_scale(std::size_t frames, bool tone, double turn) {
        return tone ? cuts_support::tone<S>(frames, 0.5, 50.0 / cuts_support::k_rate, turn)
                    : cuts_support::constant<S>(frames, 0.5);
    }

    template <typename S>
    void change_order(const cut& c, const orders& o, bool tone, std::size_t places, excess& most) {
        using type   = butterworth_design<S, 8>;
        using plain  = catenae::butterworth<S, 1, 8>;
        using ramped = catenae::ramped_butterworth<S, 1, 8>;
        const butterworth_spec spec{c.corner, c.response};
        const auto             from = type::from_spec(spec.with_order(o[0]));
        const auto             to   = type::from_spec(spec.with_order(o[1]));
        ASSERT_TRUE(from.has_value() && to.has_value());
        const auto   still   = half_scale<S>(2 * k_change, tone, 0.0);
        const double settled = std::max(
            cuts_support::loudest<S>(cuts_support::through(plain(*from), still), still.size() - 4800, still.size()),
            cuts_support::loudest<S>(cuts_support::through(plain(*to), still), still.size() - 4800, still.size()));
        for (std::size_t place = 0; place < places; ++place) {
            const double turn  = cuts_support::k_pi * static_cast<double>(place) / static_cast<double>(places);
            const auto   in    = half_scale<S>(k_change + k_ramps.back() + k_after, tone, turn);
            auto         out   = in;
            auto         one   = in;
            auto         other = in;
            cuts_support::runner<plain> stepped{plain(*from)};
            stepped.run(in, one, 0, k_change);
            cuts_support::runner<plain> on = stepped;
            on.run(in, one, k_change, in.size());
            stepped.set_design(*to);
            stepped.run(in, out, k_change, in.size());
            most.stepped = std::max(most.stepped, cuts_support::loudest<S>(out, k_change, in.size()) - settled);
            cuts_support::runner<plain> next{plain(*to)};
            next.run(in, other, k_change - k_ahead, in.size());
            cuts_support::runner<ramped> before{ramped(*from, 0)};
            before.run(in, out, 0, k_change);
            for (std::size_t i = 0; i < k_ramps.size(); ++i) {
                const std::size_t            end   = k_change + k_ramps[i] + k_after;
                cuts_support::runner<ramped> moved = before;
                moved.set_design({*to, k_ramps[i]});
                moved.run(in, out, k_change, end);
                most.ramped[i] = std::max(most.ramped[i], cuts_support::loudest<S>(out, k_change, end) - settled);
                double loud    = 0.0;
                for (std::size_t n = k_change; n < end; ++n) {
                    const double g = std::min(1.0, static_cast<double>(n - k_change + 1)
                                                       / std::max(1.0, static_cast<double>(k_ramps[i])));
                    loud           = std::max(
                        loud, std::fabs((1.0 - g) * static_cast<double>(one[n]) + g * static_cast<double>(other[n])));
                }
                most.faded[i] = std::max(most.faded[i], loud / cuts_support::one_of<S>() - settled);
            }
        }
    }

    template <typename S>
    excess over_every_change(bool tone) {
        excess most;
        for (const cut& c : k_cuts) {
            if (c.corner < catenae::min_frequency<S>) {
                continue;
            }
            for (const orders& o : k_orders) {
                change_order<S>(c, o, tone, tone ? k_places : 1, most);
            }
        }
        std::printf("%s, the order changed across parity: past the settled level by %.3g stepped,",
                    tone ? "a 50 Hz tone of 0.5" : "a constant of 0.5", most.stepped);
        for (std::size_t i = 0; i < k_ramps.size(); ++i) {
            std::printf(" %.3g", most.ramped[i]);
        }
        std::printf(" ramped over");
        for (const std::uint32_t r : k_ramps) {
            std::printf(" %u", static_cast<unsigned>(r));
        }
        std::printf(" frames, and two stages faded");
        for (const double f : most.faded) {
            std::printf(" %.3g", f);
        }
        std::printf("\n");
        return most;
    }

    template <typename S>
    constexpr bool k_floating = !catenae::format_traits<S>::is_fixed_point;

    /// Whether a change was made at all: q15's lowest corner is above an emulated core's only cut.
    bool was_run(const excess& most) {
        return most.stepped > -1.0;
    }

    // @relation(CAT-BIQUAD-023, CAT-RAMPED-BIQUAD-025, scope=function)
    TYPED_TEST(butterworth_limits, AConstantThroughAChangeOfOrder) {
        using sample      = TypeParam;
        const excess most = over_every_change<sample>(false);
        if (!was_run(most)) {
            return;
        }
        // A section that gains its second pole reads products made by a row with one.
        if (k_floating<sample>) {
            EXPECT_NEAR(most.stepped, 87.1, 0.1);
        }
        else {
            EXPECT_LT(most.stepped, 1e-4);
        }
        for (const double ramped : most.ramped) {
            EXPECT_LT(ramped, (std::is_same<sample, float>::value    ? 8e-4
                               : std::is_same<sample, double>::value ? 2e-11
                                                                     : 1e-4));
        }
        // The new cut's own settling, 4,800 frames into the constant.
        for (const double faded : most.faded) {
            EXPECT_LT(faded, 0.025);
        }
    }

    // @relation(CAT-BIQUAD-023, CAT-RAMPED-BIQUAD-025, scope=function)
    TYPED_TEST(butterworth_limits, AToneThroughAChangeOfOrder) {
        using sample      = TypeParam;
        const excess most = over_every_change<sample>(true);
        if (!was_run(most)) {
            return;
        }
        for (std::size_t i = 0; i < k_ramps.size(); ++i) {
            EXPECT_LT(most.ramped[i], k_ramps[i] == 0 ? 0.25 : 0.3) << k_ramps[i];
            EXPECT_LT(most.faded[i], 0.0125) << k_ramps[i];
        }
#if !defined(CATENAE_TEST_EMULATED)
        // No ramp is silent there, however long.
        for (const double ramped : most.ramped) {
            EXPECT_GT(ramped, 0.23);
        }
        EXPECT_NEAR(most.stepped, k_floating<sample> ? 32.3 : 0.24, k_floating<sample> ? 0.2 : 0.01);
#endif
    }

#if !defined(CATENAE_TEST_EMULATED) // millions of frames

    /// A cut of its own type on a settled tone: its gain there, its largest value, and the formula's, in dB.
    struct gains {
        double ran;
        double largest;
        double formula;
    };

    template <typename S, std::size_t Order>
    gains gains_of(const cut& c, double f) {
        const auto made = butterworth_design<S, Order>::from_spec({c.corner, c.response});
        EXPECT_TRUE(made.has_value());
        const auto ran = cuts_support::settled_tone<S>(catenae::butterworth<S, 1, Order>(*made), f, 400000, 200000);
        return {
            cuts_support::decibels(ran.gain), cuts_support::decibels(ran.largest),
            0.5 * cuts_support::decibels(cuts_support::butterworth_power(Order, c.response == k_high, c.corner, f))};
    }

    /// Orders 2, 8 and 16 of one cut, on one tone.
    template <typename S>
    std::array<gains, 3> gains_at(const char* what, const cut& c, double f) {
        const std::array<gains, 3> g = {gains_of<S, 2>(c, f), gains_of<S, 8>(c, f), gains_of<S, 16>(c, f)};
        std::printf(
            "%s at %g, a tone at %g, orders 2, 8 and 16: the tone %.2f, %.2f and %.2f dB, the output's largest %.2f, "
            "%.2f and %.2f, the formula %.2f, %.2f and %.2f\n",
            what, c.corner, f, g[0].ran, g[1].ran, g[2].ran, g[0].largest, g[1].largest, g[2].largest, g[0].formula,
            g[1].formula, g[2].formula);
        return g;
    }

    // @relation(CAT-BIQUAD-024, scope=function)
    TEST(butterworth_limits, FloatAtItsLowestCorner) {
        const cut  low{1e-4, k_low};
        const cut  high{1e-4, k_high};
        const auto corner = gains_at<float>("a float low-pass", low, 1e-4);
        EXPECT_NEAR(corner[0].ran, -2.94, 0.05);
        EXPECT_NEAR(corner[1].ran, -3.95, 0.1);
        EXPECT_NEAR(corner[2].ran, -9.83, 0.1);
        // Above it, a high order's floor is its rounding and not its skirt.
        const auto above = gains_at<float>("a float low-pass", low, 3e-4);
        EXPECT_NEAR(above[0].ran, above[0].formula, 0.1);
        EXPECT_NEAR(above[1].ran, above[1].formula, 0.5);
        EXPECT_GT(above[2].ran, -115.0);
        const auto at = gains_at<float>("a float high-pass", high, 1e-4);
        EXPECT_NEAR(at[1].ran, -3.12, 0.1);
        EXPECT_NEAR(at[2].ran, -3.96, 0.1);
        // A decade under a high-pass the output holds what the sections round, at any order past 2.
        const auto under = gains_at<float>("a float high-pass", high, 1e-5);
        EXPECT_NEAR(under[0].ran, under[0].formula, 1.5);
        EXPECT_NEAR(under[1].largest, -57.6, 3.0);
        EXPECT_NEAR(under[2].largest, -58.7, 3.0);
    }

    // @relation(CAT-BIQUAD-024, scope=function)
    TEST(butterworth_limits, Q31AtItsLowestCorner) {
        for (const butterworth_response response : {k_low, k_high}) {
            const char* what = response == k_low ? "a q31 low-pass" : "a q31 high-pass";
            for (const double f : {1e-4, response == k_low ? 3e-4 : 1e-4 / 3.0}) {
                for (const gains& g : gains_at<q31>(what, {1e-4, response}, f)) {
                    EXPECT_NEAR(g.ran, g.formula, 0.06) << what << " at " << f;
                }
            }
        }
    }

#endif // CATENAE_TEST_EMULATED

    /// A format's stage beside the double one's over noise of half scale: the difference's RMS, in dB re full scale.
    template <typename S, std::size_t Order>
    double from_double(const cut& c) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t settle = 12000;
        constexpr std::size_t frames = 24000;
#else
        constexpr std::size_t settle = 48000;
        constexpr std::size_t frames = 144000;
#endif
        const auto          in = cuts_support::noise<S>(frames, 0.5, 3);
        std::vector<double> wide(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            wide[n] = static_cast<double>(in[n]) / cuts_support::one_of<S>();
        }
        const auto made  = butterworth_design<S, Order>::from_spec({c.corner, c.response});
        const auto exact = butterworth_design<double, Order>::from_spec({c.corner, c.response});
        EXPECT_TRUE(made.has_value() && exact.has_value());
        const auto ran  = cuts_support::through(catenae::butterworth<S, 1, Order>(*made), in);
        const auto want = cuts_support::through(catenae::butterworth<double, 1, Order>(*exact), wide);
        double     sum  = 0.0;
        for (std::size_t n = settle; n < frames; ++n) {
            const double d = static_cast<double>(ran[n]) / cuts_support::one_of<S>() - want[n];
            sum += d * d;
        }
        return cuts_support::decibels(std::sqrt(sum / static_cast<double>(frames - settle)));
    }

    /// Orders 1, 2, 4 and 8 of a high-pass.
    template <typename S>
    std::array<double, 4> distances(const char* what, double hertz) {
        const cut                   c{hertz / k_rate, k_high};
        const std::array<double, 4> d = {from_double<S, 1>(c), from_double<S, 2>(c), from_double<S, 4>(c),
                                         from_double<S, 8>(c)};
        std::printf("a %s high-pass at %g Hz from double's, orders 1, 2, 4 and 8: %.1f, %.1f, %.1f and %.1f dB\n", what,
                    hertz, d[0], d[1], d[2], d[3]);
        return d;
    }

    // @relation(CAT-BIQUAD-025, scope=function)
    TEST(butterworth_limits, HowFarAFormatIsFromDoubleAt20Hz) {
        const auto expect_near = [](const std::array<double, 4>& d, const std::array<double, 4>& want) {
            for (std::size_t i = 0; i < d.size(); ++i) {
                EXPECT_NEAR(d[i], want[i], 3.0) << i;
            }
        };
        expect_near(distances<float>("float", 20.0), {-138.1, -83.6, -79.9, -73.6});
        expect_near(distances<q31>("q31", 20.0), {-183.1, -136.4, -134.5, -126.6});
        expect_near(distances<float>("float", 5000.0), {-157.8, -150.7, -149.3, -145.1});
        expect_near(distances<q31>("q31", 5000.0), {-194.1, -191.0, -193.8, -187.3});
    }

} // namespace
