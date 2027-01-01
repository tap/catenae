/// @file test_cuts_svf_limits.cpp
/// @brief What the state-variable filter's cuts do not do, or do no better, measured: the corners and the resonances a
/// fixed-point format refuses, the ends of the range, how far a format is from double, and a change of order
/// under a signal.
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

#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "cuts_support.h"
#include "svf_cuts_support.h"

namespace {

    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::svf;
    using catenae::svf_design;
    using catenae::svf_response;
    using catenae::svf_spec;
    using cuts_support::each_order;
    using svf_cuts_support::cut;
    using svf_cuts_support::k_responses;
    using svf_cuts_support::real_of;

    constexpr double k_rate = cuts_support::k_rate;

    constexpr svf_response k_low  = svf_response::lowpass;
    constexpr svf_response k_high = svf_response::highpass;

    /// Whether a format's designer makes a cut of an order in a type of `Sections`.
    template <typename S, std::size_t Sections>
    bool accepted(std::uint32_t order, svf_response response, double corner, double resonance = 0.0) {
        return svf_design<S, Sections>::from_spec(
                   cut<S>(corner, response, order).with_resonance(static_cast<real_of<S>>(resonance)))
            .has_value();
    }

    /// The highest corner, in ten-thousandths of the rate, up to which an order is made at every one from `from`.
    template <typename S, std::size_t Sections>
    int highest_made(std::uint32_t order, svf_response response, int from) {
        int at = from;
        while (at <= 4900 && accepted<S, Sections>(order, response, 1e-4 * at)) {
            ++at;
        }
        return at - 1;
    }

    // @relation(CAT-SVF-DESIGN-038, scope=function)
    TEST(svf_cut_limits, Q15MakesItsHighestOrdersToAlmostItsHighestCorner) {
        constexpr std::array<std::array<int, 3>, 2> want = {{{4896, 4888, 4881}, {4895, 4889, 4884}}};
        for (const svf_response response : k_responses) {
            const bool highpass = response == k_high;
            std::printf("q15, a %s-pass is made to", highpass ? "high" : "low");
            for (std::uint32_t order = 1; order <= 8; ++order) {
                const int at = highest_made<q15, 4>(order, response, 4870);
                std::printf(" %.4f", 1e-4 * at);
                EXPECT_EQ(at, order < 6 ? 4900 : want[highpass ? 1 : 0][order - 6]) << order;
            }
            std::printf(" of the rate, orders 1 to 8\n");
            // And in its own type alike.
            EXPECT_EQ((highest_made<q15, 3>(6U, response, 4870)), want[highpass ? 1 : 0][0]);
            EXPECT_EQ((highest_made<q15, 3>(0U, response, 4870)), want[highpass ? 1 : 0][0]);
            EXPECT_EQ((highest_made<q15, 4>(0U, response, 4870)), want[highpass ? 1 : 0][2]);
            for (std::uint32_t order = 1; order <= 8; ++order) { // the other formats' every corner
                EXPECT_TRUE((accepted<q31, 4>(order, response, 0.49) && accepted<q4_27, 4>(order, response, 0.49)
                             && accepted<q31, 4>(order, response, 1e-2) && accepted<q15, 4>(order, response, 1e-2)))
                    << order;
            }
        }
    }

    /// The largest resonance, in thousandths, that an order is made at.
    template <typename S, std::size_t Sections>
    int largest_resonance(std::uint32_t order, svf_response response, double corner) {
        int z = 1000;
        while (z >= 0 && !accepted<S, Sections>(order, response, corner, 1e-3 * z)) {
            --z;
        }
        return z;
    }

    struct most_resonance {
        int asked = 1000; ///< of four sections, by the order in the spec
        int own   = 1000; ///< of the order's own type
    };

    /// The least over the two cuts and some corners, of the orders 2 to 6, whose type has fewer than four sections.
    template <typename S>
    most_resonance least_resonances(const char* what) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::array<double, 1> corners = {0.1};
#else
        constexpr std::array<double, 3> corners = {0.01, 0.1, 0.25};
#endif
        most_resonance least;
        for (const double corner : corners) {
            std::printf("%s at %g, orders 2 to 6, the largest resonance of a low-pass and of a high-pass:", what,
                        corner);
            each_order<5>([&least, corner](auto n) {
                constexpr std::size_t order = decltype(n)::value + 1;
                for (const svf_response response : k_responses) {
                    const int asked = largest_resonance<S, 4>(static_cast<std::uint32_t>(order), response, corner);
                    const int own =
                        largest_resonance<S, (order + 1) / 2>(static_cast<std::uint32_t>(order), response, corner);
                    std::printf(" %.3f", 1e-3 * asked);
                    EXPECT_LE(asked, own) << order << " at " << corner;
                    least.asked = std::min(least.asked, asked);
                    least.own   = std::min(least.own, own);
                }
            });
            std::printf("\n");
        }
        std::printf("%s: at least %.3f asked of four sections, and %.3f of its own type\n", what, 1e-3 * least.asked,
                    1e-3 * least.own);
        return least;
    }

    // A section that passes its input has the cut's output at its joint, whose limit is a third of a state's.
    // @relation(CAT-SVF-DESIGN-039, scope=function)
    TEST(svf_cut_limits, AResonanceNearOneIsRefusedWhereAnIdleSectionFollows) {
        const most_resonance in_q15 = least_resonances<q15>("q15");
        EXPECT_GE(in_q15.asked, 931);
        EXPECT_GE(in_q15.own, 967);
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_EQ(in_q15.asked, 931);
        EXPECT_EQ(in_q15.own, 967);
        const most_resonance in_q31 = least_resonances<q31>("q31");
        EXPECT_EQ(in_q31.asked, 984);
        EXPECT_EQ(in_q31.own, 992);
#endif
    }

#if !defined(CATENAE_TEST_EMULATED) // a run at 1e-4 is hundreds of thousands of frames

    /// A cut of its own type on a settled tone: its gain, the formula's and the output's largest value, in dB.
    template <typename S, std::size_t Order>
    std::array<double, 3> gains_of(svf_response response, double corner, double f) {
        const auto spec = cut<S>(corner, response, static_cast<std::uint32_t>(Order));
        const auto made = svf_design<S, (Order + 1) / 2>::from_spec(spec);
        EXPECT_TRUE(made.has_value());
        const auto ran = cuts_support::settled_tone<S>(svf<S, 1, (Order + 1) / 2>(*made), f, 400000, 200000);
        return {cuts_support::decibels(ran.gain),
                0.5
                    * cuts_support::decibels(cuts_support::butterworth_power(Order, response == k_high,
                                                                             static_cast<double>(spec.frequency), f)),
                cuts_support::decibels(ran.largest)};
    }

    /// Orders 1 to 8 of one cut on one tone, printed; the largest distance from the formula's, in dB.
    template <typename S>
    double beside_the_formula(const char* what, svf_response response, double corner, double f) {
        double most = 0.0;
        std::printf("%s at %g, a tone at %g, orders 1 to 8:", what, corner, f);
        each_order<8>([&most, response, corner, f](auto n) {
            const std::array<double, 3> g = gains_of<S, decltype(n)::value>(response, corner, f);
            std::printf(" %.2f", g[0]);
            most = std::max(most, std::fabs(g[0] - g[1]));
        });
        std::printf(" dB, within %.3g of the formula\n", most);
        return most;
    }

    // At the corner itself every order is its formula's, at either end of the range; well into a stopband a float's
    // output is the rounding of its sections.
    // @relation(CAT-SVF-045, scope=function)
    TEST(svf_cut_limits, TheEndsOfTheRange) {
        for (const svf_response response : k_responses) {
            const char* cut_name = response == k_low ? "low-pass" : "high-pass";
            std::printf("%s:\n", cut_name);
            EXPECT_LT(beside_the_formula<float>("  float", response, 1e-4, 1e-4), 0.02);
            EXPECT_LT(beside_the_formula<float>("  float", response, 0.4999, 0.4999), 0.02);
            EXPECT_LT(beside_the_formula<double>("  double", response, 1e-4, 1e-4), 1e-4);
            EXPECT_LT(beside_the_formula<q31>("  q31", response, 1e-4, 1e-4), 0.02);
            EXPECT_LT(beside_the_formula<q31>("  q31", response, 0.49, 0.49), 0.02);
            EXPECT_LT(beside_the_formula<q15>("  q15", response, 1e-4, 1e-4), 0.05);
        }
        // Three times the corner of a low-pass, and a decade under a high-pass's.
        EXPECT_LT(beside_the_formula<float>("  float low-pass", k_low, 1e-4, 3e-4), 0.1);
        EXPECT_LT(beside_the_formula<float>("  float high-pass", k_high, 1e-4, 1e-5), 0.1);
        // The tone's own part is the formula's, and what the sections round stands beside it.
        const std::array<double, 4> largest = {
            gains_of<float, 1>(k_high, 1e-4, 1e-5)[2], gains_of<float, 2>(k_high, 1e-4, 1e-5)[2],
            gains_of<float, 4>(k_high, 1e-4, 1e-5)[2], gains_of<float, 8>(k_high, 1e-4, 1e-5)[2]};
        std::printf("    the output's largest value there, orders 1, 2, 4 and 8: %.1f, %.1f, %.1f and %.1f dB\n",
                    largest[0], largest[1], largest[2], largest[3]);
        EXPECT_NEAR(largest[0], -20.0, 0.1);
        EXPECT_NEAR(largest[1], -40.0, 0.1);
        EXPECT_NEAR(largest[2], -80.0, 0.5);
        EXPECT_NEAR(largest[3], -114.9, 3.0);
    }

#endif // CATENAE_TEST_EMULATED

    /// A format's stage beside the double one's over noise of half scale: the difference's RMS, in dB re full scale.
    template <typename S, std::size_t Order>
    double from_double(svf_response response, double hertz) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t settle = 12000;
        constexpr std::size_t frames = 24000;
#else
        constexpr std::size_t settle = 48000;
        constexpr std::size_t frames = 144000;
#endif
        constexpr std::size_t sections = (Order + 1) / 2;
        const auto            in       = cuts_support::noise<S>(frames, 0.5, 3);
        std::vector<double>   wide(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            wide[n] = static_cast<double>(in[n]) / cuts_support::one_of<S>();
        }
        const auto order = static_cast<std::uint32_t>(Order);
        const auto made  = svf_design<S, sections>::from_spec(cut<S>(hertz / k_rate, response, order));
        const auto exact = svf_design<double, sections>::from_spec(cut<double>(hertz / k_rate, response, order));
        EXPECT_TRUE(made.has_value() && exact.has_value());
        const auto ran  = cuts_support::through(svf<S, 1, sections>(*made), in);
        const auto want = cuts_support::through(svf<double, 1, sections>(*exact), wide);
        double     sum  = 0.0;
        for (std::size_t n = settle; n < frames; ++n) {
            const double d = static_cast<double>(ran[n]) / cuts_support::one_of<S>() - want[n];
            sum += d * d;
        }
        return cuts_support::decibels(std::sqrt(sum / static_cast<double>(frames - settle)));
    }

    /// Orders 1, 2, 4, 6 and 8 of a cut, each within 3 dB of what it measured.
    template <typename S>
    void expect_distances(const char* what, svf_response response, double hertz, const std::array<double, 5>& want) {
        const std::array<double, 5> d = {from_double<S, 1>(response, hertz), from_double<S, 2>(response, hertz),
                                         from_double<S, 4>(response, hertz), from_double<S, 6>(response, hertz),
                                         from_double<S, 8>(response, hertz)};
        std::printf(
            "a %s %s-pass at %g Hz from double's, orders 1, 2, 4, 6 and 8: %.1f, %.1f, %.1f, %.1f and %.1f dB\n", what,
            response == k_low ? "low" : "high", hertz, d[0], d[1], d[2], d[3], d[4]);
        for (std::size_t i = 0; i < d.size(); ++i) {
            EXPECT_NEAR(d[i], want[i], 3.0) << what << " at " << hertz << ", " << i;
        }
    }

    // @relation(CAT-SVF-046, scope=function)
    TEST(svf_cut_limits, HowFarAFormatIsFromDouble) {
        expect_distances<float>("float", k_high, 20.0, {-143.9, -141.5, -134.1, -125.9, -127.4});
        expect_distances<q31>("q31", k_high, 20.0, {-151.8, -146.6, -139.9, -136.7, -134.2});
        expect_distances<float>("float", k_high, 5000.0, {-153.6, -150.8, -150.7, -149.2, -144.5});
        expect_distances<q31>("q31", k_high, 5000.0, {-181.3, -176.0, -167.2, -166.3, -163.5});
        expect_distances<float>("float", k_low, 20.0, {-144.0, -146.4, -136.1, -128.0, -131.0});
        expect_distances<q31>("q31", k_low, 20.0, {-151.8, -149.1, -144.1, -141.2, -139.0});
    }

    // --- A change of order -----------------------------------------------------------------------

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t                  k_change = 20000;
    constexpr std::array<double, 1>        k_hertz  = {20.0};
    constexpr std::array<std::uint32_t, 2> k_ramps  = {0, 1024};
    constexpr std::array<double, 2>        k_passes = {0.45, 0.1};
    constexpr std::size_t                  k_places = 1;
#else
    constexpr std::size_t                  k_change = 48000;
    constexpr std::array<double, 4>        k_hertz  = {20.0, 50.0, 100.0, 1000.0};
    constexpr std::array<std::uint32_t, 4> k_ramps  = {0, 1024, 4800, 48000};
    constexpr std::array<double, 4>        k_passes = {0.45, 0.1, 0.022, 0.0055}; // the tone, at each length
    constexpr std::size_t                  k_places = 8;
#endif
    constexpr std::size_t k_after = 9600;

    using orders = std::array<std::uint32_t, 2>;

    /// Across parity and within it, one section and several at a time.
    constexpr std::array<orders, 10> k_orders = {
        {{1, 2}, {2, 1}, {2, 3}, {3, 2}, {3, 4}, {4, 3}, {7, 8}, {2, 8}, {8, 2}, {1, 8}}};

    /// How far the output passes the louder of the two filters' settled levels, the most over the cuts and the changes
    /// of order, at each length of ramp.
    using excess = std::array<double, k_ramps.size()>;

    template <typename S>
    void change_order(const svf_spec<S>& spec, const orders& o, bool tone, excess& most) {
        using stage_type  = svf<S, 1, 4>;
        const auto from   = svf_design<S, 4>::from_spec(spec.with_order(o[0]));
        const auto to     = svf_design<S, 4>::from_spec(spec.with_order(o[1]));
        const auto signal = [tone](std::size_t frames, double turn) {
            return tone ? cuts_support::tone<S>(frames, 0.5, 50.0 / k_rate, turn)
                        : cuts_support::constant<S>(frames, 0.5);
        };
        ASSERT_TRUE(from.has_value() && to.has_value());
        const auto   still   = signal(2 * k_change, 0.0);
        const double settled = std::max(
            cuts_support::loudest<S>(cuts_support::through(stage_type(*from), still), still.size() - 4800,
                                     still.size()),
            cuts_support::loudest<S>(cuts_support::through(stage_type(*to), still), still.size() - 4800, still.size()));
        for (std::size_t place = 0; place < (tone ? k_places : 1); ++place) {
            const double turn = cuts_support::k_pi * static_cast<double>(place) / static_cast<double>(k_places);
            const auto   in   = signal(k_change + k_ramps.back() + k_after, turn);
            auto         out  = in;
            cuts_support::runner<stage_type> before{stage_type(*from)};
            before.run(in, out, 0, k_change);
            for (std::size_t i = 0; i < k_ramps.size(); ++i) {
                const std::size_t                end   = k_change + k_ramps[i] + k_after;
                cuts_support::runner<stage_type> moved = before;
                moved.set_design(to->with_ramp_frames(k_ramps[i]));
                moved.run(in, out, k_change, end);
                most[i] = std::max(most[i], cuts_support::loudest<S>(out, k_change, end) - settled);
            }
        }
    }

    template <typename S>
    excess over_every_change(bool tone) {
        excess most;
        most.fill(-1.0);
        for (const double hertz : k_hertz) {
            for (const svf_response response : k_responses) {
                for (const orders& o : k_orders) {
                    change_order<S>(cut<S>(hertz / k_rate, response, 0U), o, tone, most);
                }
            }
        }
        std::printf("%s, the order changed: past the settled level by",
                    tone ? "a 50 Hz tone of 0.5" : "a constant of 0.5");
        for (const double m : most) {
            std::printf(" %.3g", m);
        }
        std::printf(" over ramps of");
        for (const std::uint32_t r : k_ramps) {
            std::printf(" %u", static_cast<unsigned>(r));
        }
        std::printf(" frames\n");
        return most;
    }

    template <typename S>
    class svf_order_changes : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(svf_order_changes, formats, );

    // @relation(CAT-SVF-047, scope=function)
    TYPED_TEST(svf_order_changes, AConstantThroughAChangeOfOrder) {
        for (const double m : over_every_change<TypeParam>(false)) {
            EXPECT_LT(m, 1e-4);
        }
    }

    // @relation(CAT-SVF-047, scope=function)
    TYPED_TEST(svf_order_changes, AToneThroughAChangeOfOrder) {
        const excess m = over_every_change<TypeParam>(true);
        for (std::size_t i = 0; i < m.size(); ++i) {
            EXPECT_LT(m[i], k_passes[i]) << k_ramps[i];
        }
    }

} // namespace
