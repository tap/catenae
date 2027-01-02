/// @file test_cuts.cpp
/// @brief The cuts as stages (include/catenae/biquad.h, ramped_biquad.h): each beside its design's reading, an
/// order in the spec beside the stage of its own type, at rest and through ramps, and what holds them.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/mailbox.h"
#include "catenae/parallel.h"
#include "catenae/planar_section.h"
#include "catenae/ramped_biquad.h"
#include "catenae/response.h"
#include "catenae/steady.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "cuts_support.h"

namespace {

    using catenae::biquad;
    using catenae::butterworth_design;
    using catenae::butterworth_response;
    using catenae::butterworth_spec;
    using catenae::min_frequency;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using cuts_support::each_order;

    constexpr std::array<butterworth_response, 2> k_responses = {butterworth_response::lowpass,
                                                                 butterworth_response::highpass};

    template <typename S>
    class butterworth_stages : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(butterworth_stages, formats, );

    /// A design, which the corners these tests take are never refused.
    template <typename S, std::size_t Order>
    typename butterworth_design<S, Order>::design_type design_of(const butterworth_spec& spec) {
        const auto made = butterworth_design<S, Order>::from_spec(spec);
        EXPECT_TRUE(made.has_value()) << Order << " at " << spec.cutoff;
        return *made;
    }

    // The stage on settled tones, at its corner and where the tangent is twice it or half, into its stopband, beside
    // what its design reads: a float one's from 1e-3 of the rate, every other's from its format's lowest corner.
    // @relation(CAT-BIQUAD-021, scope=function)
    TYPED_TEST(butterworth_stages, AStageIsItsDesignsReading) {
        using sample        = TypeParam;
        const double lowest = std::is_same<sample, float>::value ? 1e-3 : min_frequency<sample>;
        double       worst  = 0.0;
        each_order<16>([&worst, lowest](auto n) {
            constexpr std::size_t order = decltype(n)::value;
#if defined(CATENAE_TEST_EMULATED)
            if (order % 5 != 1) {
                return;
            }
            const std::array<double, 2> corners = {0.01, 0.2};
            static_cast<void>(lowest);
#else
            // A run at 1e-5 is millions of frames: in double, three orders make it.
            const double                low = order == 1 || order == 3 || order == 16 ? lowest : std::max(lowest, 1e-4);
            const std::array<double, 4> corners = {low, 0.01, 0.2, 0.5 - low};
#endif
            for (const double corner : corners) {
                for (const butterworth_response response : k_responses) {
                    const auto                               design = design_of<sample, order>({corner, response});
                    const biquad<sample, 1, (order + 1) / 2> stage(design);
                    const double                             tangent = std::tan(cuts_support::k_pi * corner);
                    for (const double at : {1.0, response == butterworth_response::highpass ? 0.5 : 2.0}) {
                        const double f      = std::atan(at * tangent) / cuts_support::k_pi;
                        const double slow   = std::min(f, 0.5 - f);
                        const auto   window = static_cast<std::size_t>(std::max(4096.0, 4.0 / slow));
                        const auto   h      = catenae::response_at(design, f);
                        const double read   = std::hypot(h.re, h.im);
                        const double ran =
                            cuts_support::settled_tone<sample>(stage, f, 2 * design.practical_tail_frames(), window)
                                .gain;
                        worst = std::max(worst, std::fabs(ran - read));
                    }
                }
            }
        });
        std::printf("the stage's magnitude within %.3g of its design's reading\n", worst);
        // What a stage rounds: float's and q15's products, and q31's and double's far under them.
        constexpr bool coarse = std::is_same<sample, float>::value || std::is_same<sample, q15>::value;
        EXPECT_LT(worst, coarse ? 5e-4 : 2e-8);
    }

    /// The same order asked of a type of `Type` and in its own, over one input: noise and then silence, in which a
    /// floating tail is flushed to zero. At rest, and through two ramps of its corner.
    template <typename S, std::size_t Order, std::size_t Type>
    void run_beside_its_own(cuts_support::difference& rest, cuts_support::difference& ramped) {
        constexpr std::size_t own_sections  = (Order + 1) / 2;
        constexpr std::size_t type_sections = (Type + 1) / 2;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t frames = 6000;
#else
        constexpr std::size_t frames = 60000;
#endif
        constexpr std::size_t                  silent = frames * 2 / 3;
        [[maybe_unused]] constexpr std::size_t first  = frames / 5;
        [[maybe_unused]] constexpr std::size_t second = frames / 2;
        constexpr std::uint32_t                ramp   = frames / 50;
        auto                                   in     = cuts_support::noise<S>(frames, 0.5, 7);
        std::fill(in.begin() + silent, in.end(), typename decltype(in)::value_type{});
        const auto note = [](cuts_support::difference& sum, const cuts_support::difference& d) {
            sum.values += d.values;
            sum.cleared += d.cleared;
            sum.set += d.set;
        };
        for (const double corner : {100.0 / cuts_support::k_rate, 0.02, 0.2}) {
            for (const butterworth_response response : k_responses) {
                const butterworth_spec own{corner, response};
                const butterworth_spec wide = own.with_order(static_cast<std::uint32_t>(Order));
                const auto             a    = design_of<S, Order>(own);
                const auto             b    = design_of<S, Order>(own.with_cutoff(2.0 * corner));
                const auto             c    = design_of<S, Type>(wide);
                const auto             d    = design_of<S, Type>(wide.with_cutoff(2.0 * corner));
                note(rest, cuts_support::between(cuts_support::through(biquad<S, 1, own_sections>(a), in),
                                                 cuts_support::through(biquad<S, 1, type_sections>(c), in)));
                const auto two_ramps = [&in](auto stage, const auto& other) -> std::vector<catenae::storage_t<S>> {
                    const auto                            back = stage.design();
                    cuts_support::runner<decltype(stage)> run(stage);
                    std::vector<catenae::storage_t<S>>    out = in;
                    run.run(in, out, 0, first);
                    run.set_design(back.with_filter(other));
                    run.run(in, out, first, second);
                    run.set_design(back);
                    run.run(in, out, second, in.size());
                    return out;
                };
                note(ramped, cuts_support::between(two_ramps(catenae::ramped_biquad<S, 1, own_sections>(a, ramp), b),
                                                   two_ramps(catenae::ramped_biquad<S, 1, type_sections>(c, ramp), d)));
            }
        }
    }

    // In value, with contraction off: a -0 can come out of the sections an order does not need as +0.
    // @relation(CAT-BIQUAD-022, CAT-RAMPED-BIQUAD-024, scope=function)
    TYPED_TEST(butterworth_stages, AnOrderInTheSpecIsItsOwnTypesStageInValue) {
        using sample = TypeParam;
        cuts_support::difference rest;
        cuts_support::difference ramped;
        each_order<7>([&rest, &ramped](auto n) { run_beside_its_own<sample, decltype(n)::value, 8>(rest, ramped); });
#if !defined(CATENAE_TEST_EMULATED)
        each_order<15>([&rest, &ramped](auto n) { run_beside_its_own<sample, decltype(n)::value, 16>(rest, ramped); });
#endif
        std::printf("values that differ: %zu at rest and %zu through ramps; a -0 that is +0: %zu and %zu\n",
                    rest.values, ramped.values, rest.cleared, ramped.cleared);
        EXPECT_EQ(rest.values, 0U);
        EXPECT_EQ(ramped.values, 0U);
        // The exception, which float's tails meet wherever the thread flushes, and only ever that way.
        EXPECT_EQ(rest.set, 0U);
        EXPECT_EQ(ramped.set, 0U);
        if (catenae::format_traits<sample>::is_fixed_point) {
            EXPECT_EQ(rest.cleared + ramped.cleared, 0U);
        }
#if !defined(CATENAE_TEST_EMULATED)
        constexpr bool flushed = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<float>;
        if (flushed && std::is_same<sample, float>::value) {
            EXPECT_GT(rest.cleared, 0U);
            EXPECT_GT(ramped.cleared, 0U);
        }
#endif
    }

    // The same zero where the thread does not flush: a signal of float's smallest values, whose products round to -0.
    // @relation(CAT-BIQUAD-022, scope=function)
    TEST(butterworth_stages, AMinusZeroCanBeAPlusZeroWithNoFlushing) {
#if !CATENAE_FLUSH_TO_ZERO || CATENAE_CHECKS != CATENAE_CHECKS_AUDIT // the audit level stops a thread set otherwise
        if (!catenae::detail::k_subnormal_control<float>) {
            return;
        }
        const catenae_test::flush_to_zero_scope gradual(false);
        cuts_support::difference                seen;
        for (std::uint32_t seed = 1; seed <= 16; ++seed) {
            auto in = cuts_support::noise<float>(1200, 1.0, seed);
            for (float& x : in) {
                x *= 1e-20f; // in two steps: no subnormal is made by the compiler
                x *= 1e-25f;
            }
            const auto own  = design_of<float, 2>({0.3, butterworth_response::highpass});
            const auto wide = design_of<float, 8>({0.3, butterworth_response::highpass, 2U});
            const auto d    = cuts_support::between(cuts_support::through(catenae::butterworth<float, 1, 2>(own), in),
                                                    cuts_support::through(catenae::butterworth<float, 1, 8>(wide), in));
            seen.values += d.values;
            seen.cleared += d.cleared;
            seen.set += d.set;
        }
        std::printf("with no flushing, values that differ: %zu; a -0 that is +0: %zu\n", seen.values, seen.cleared);
        EXPECT_EQ(seen.values, 0U);
        EXPECT_GT(seen.cleared, 0U);
        EXPECT_EQ(seen.set, 0U);
#endif
    }

    /// Where an output is finite, from frame `from` on.
    template <typename Word>
    std::size_t finite_from(const std::vector<Word>& v, std::size_t from) {
        std::size_t n = 0;
        for (std::size_t i = from; i < v.size(); ++i) {
            n += std::isfinite(v[i]) ? 1U : 0U;
        }
        return n;
    }

    /// An infinity at frame 300 of 600, through the stage of an order's own type and through a type of 8.
    template <typename S>
    void expect_neither_finite() {
        auto in = cuts_support::noise<S>(600, 0.5, 5);
        in[300] = std::numeric_limits<S>::infinity();
        const butterworth_spec spec{0.1};
        const auto             own = cuts_support::through(catenae::butterworth<S, 1, 1>(design_of<S, 1>(spec)), in);
        const auto             wide =
            cuts_support::through(catenae::butterworth<S, 1, 8>(design_of<S, 8>(spec.with_order(1U))), in);
        for (std::size_t n = 0; n < 300; ++n) {
            ASSERT_EQ(own[n], wide[n]) << n;
        }
        EXPECT_EQ(finite_from(own, 300), 0U);
        EXPECT_EQ(finite_from(wide, 300), 0U);
        // 0 times an infinity is not a number, and a row that passes its input multiplies by 0 too: it is in that row's
        // state, and so in the frame after.
        EXPECT_TRUE(std::isinf(own[301]));
        EXPECT_TRUE(std::isnan(wide[301]));
    }

    // Once an output is not finite the two can part: an infinity from the one and not a number from the other.
    // @relation(CAT-BIQUAD-022, scope=function)
    TEST(butterworth_stages, AnInfinityCanBeNotANumberFromTheLargerType) {
        expect_neither_finite<float>();
        expect_neither_finite<double>();
    }

    /// A stage's output over `in`, in a chain whose entry checks it, and its chain's flush after it.
    template <typename Chain, typename Word>
    std::vector<Word> through_chain(const Chain& chain, const std::vector<Word>& in) {
        typename Chain::state     st{};
        typename Chain::workspace ws{};
        std::vector<Word>         out(in.size());
        chain.reset(st);
        static_cast<void>(chain.process(st, ws, in, out));
        return out;
    }

    // An odd order in the spec of a larger type, its plain row and a row that passes its input in it, held by what
    // holds a stage: each gives what the stage gives.
    // @relation(CAT-BIQUAD-022, scope=function)
    TYPED_TEST(butterworth_stages, WhatHoldsAStageHoldsACut) {
        using sample            = TypeParam;
        using mono              = catenae::butterworth<sample, 1, 8>;
        using stereo            = catenae::butterworth<sample, 2, 8>;
        using design            = typename mono::design_type;
        const design low        = design_of<sample, 8>({0.02, butterworth_response::lowpass, 3U});
        const design high       = design_of<sample, 8>({0.02, butterworth_response::highpass, 5U});
        const auto   left       = cuts_support::noise<sample>(512, 0.25, 3);
        const auto   right      = cuts_support::noise<sample>(512, 0.25, 4);
        const auto   low_left   = cuts_support::through(mono(low), left);
        const auto   low_right  = cuts_support::through(mono(low), right);
        const auto   high_right = cuts_support::through(mono(high), right);
        auto         both       = std::vector<catenae::storage_t<sample>>(2 * left.size());
        for (std::size_t n = 0; n < left.size(); ++n) {
            both[2 * n]     = left[n];
            both[2 * n + 1] = right[n];
        }
        const auto expect_pair = [&left](const auto& out, const auto& one, const auto& other) {
            for (std::size_t n = 0; n < left.size(); ++n) {
                ASSERT_EQ(out[2 * n], one[n]) << n;
                ASSERT_EQ(out[2 * n + 1], other[n]) << n;
            }
        };
        expect_pair(through_chain(catenae::chain(stereo(low)), both), low_left, low_right);
        expect_pair(through_chain(catenae::chain(catenae::steady(stereo(low))), both), low_left, low_right);
        // Two cuts side by side: no latency of theirs is exact, so their caller aligns them.
        using pair = catenae::parallel<mono, mono, catenae::align::by_caller>;
        expect_pair(through_chain(catenae::chain(pair(mono(low), mono(high))), both), low_left, high_right);
        expect_pair(through_chain(catenae::chain(catenae::planar<2>(catenae::chain(mono(low)))), both), low_left,
                    low_right);
        // And one posted to the audio thread and applied there.
        catenae::mailbox<design> box;
        box.post(low);
        auto posted = catenae::chain(stereo(high));
        EXPECT_TRUE(box.take([&posted](const design& d) { catenae::apply_design<0>(posted, d); }));
        expect_pair(through_chain(posted, both), low_left, low_right);
    }

    // @relation(CAT-BIQUAD-022, CAT-RAMPED-BIQUAD-024, scope=function)
    TYPED_TEST(butterworth_stages, ACutPassesTheGenericTests) {
        using sample = TypeParam;
        for (const butterworth_response response : k_responses) {
            const butterworth_spec                          spec{0.03, response};
            const catenae::butterworth<sample, 2, 3>        own(design_of<sample, 3>(spec));
            const catenae::butterworth<sample, 1, 8>        asked(design_of<sample, 8>(spec.with_order(1U)));
            const catenae::ramped_butterworth<sample, 2, 5> ramped(design_of<sample, 5>(spec.with_order(3U)), 64);
            EXPECT_TRUE(catenae_test::reset_ignores_storage(own));
            EXPECT_TRUE(catenae_test::counts_are_exact(own));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(own, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(own));
            EXPECT_TRUE(catenae_test::reset_ignores_storage(asked));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(asked));
            EXPECT_TRUE(catenae_test::reset_ignores_storage(ramped));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(ramped));
        }
    }

    // After its exact tail of silence an order in the spec is as quiet as its own type: within the residue it
    // states floating, and zero in fixed point.
    // @relation(CAT-BIQUAD-022, scope=function)
    TYPED_TEST(butterworth_stages, AfterItsTailACutIsWithinItsResidue) {
        using sample = TypeParam;
        for (const butterworth_response response : k_responses) {
            for (const std::uint32_t order : {1U, 3U, 8U}) {
                for (const double corner : {0.02, 0.3}) {
                    const auto        design = design_of<sample, 8>({corner, response, order});
                    const std::size_t loud   = 4000;
                    auto              in     = cuts_support::noise<sample>(loud + design.tail_frames() + 1000, 1.0, 11);
                    std::fill(in.begin() + loud, in.end(), typename decltype(in)::value_type{});
                    const auto   out  = cuts_support::through(catenae::butterworth<sample, 1, 8>(design), in);
                    const double left = cuts_support::loudest<sample>(out, loud + design.tail_frames(), out.size());
                    EXPECT_LE(left, static_cast<double>(design.flush_residue())) << order << " at " << corner;
                }
            }
        }
    }

} // namespace
