/// @file test_cuts_svf.cpp
/// @brief The state-variable filter's cuts as stages (include/catenae/svf.h): each beside its design's reading, an
/// order in the spec beside the stage of its own type, at rest, through ramps and under a control, and what
/// holds them.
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

#include "catenae/chain.h"
#include "catenae/mailbox.h"
#include "catenae/parallel.h"
#include "catenae/planar_section.h"
#include "catenae/response.h"
#include "catenae/steady.h"
#include "catenae/svf.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "cuts_support.h"
#include "svf_cuts_support.h"
#include "svf_reference.h"

namespace {

    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::svf;
    using catenae::svf_control;
    using catenae::svf_design;
    using catenae::svf_response;
    using catenae::svf_spec;
    using cuts_support::each_order;
    using svf_cuts_support::cut;
    using svf_cuts_support::k_responses;
    using svf_cuts_support::real_of;

    template <typename S>
    constexpr bool k_fixed = catenae::format_traits<S>::is_fixed_point;

    template <typename S>
    class svf_cut_stages : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(svf_cut_stages, formats, );

    /// A design, which the specs these tests take are never refused.
    template <typename S, std::size_t Sections>
    svf_design<S, Sections> design_of(const svf_spec<S>& spec) {
        const auto made = svf_design<S, Sections>::from_spec(spec);
        EXPECT_TRUE(made.has_value()) << spec.order << " at " << static_cast<double>(spec.frequency);
        return *made;
    }

    // The stage of an order's own type on settled tones, at its corner and where the tangent is twice it or half,
    // into its stopband, beside what its design reads, from its format's lowest corner.
    // @relation(CAT-SVF-042, scope=function)
    TYPED_TEST(svf_cut_stages, AStageIsItsDesignsReading) {
        using sample = TypeParam;
        double worst = 0.0;
        each_order<8>([&worst](auto n) {
            constexpr std::size_t order = decltype(n)::value;
#if defined(CATENAE_TEST_EMULATED)
            const std::array<double, 2> corners = {0.01, 0.2};
            if (order % 3 != 0) {
                return;
            }
#else
            const std::array<double, 4> corners = {1e-4, 0.01, 0.2, 0.48};
#endif
            for (const double corner : corners) {
                for (const svf_response response : k_responses) {
                    const auto design = design_of<sample, (order + 1) / 2>(
                        cut<sample>(corner, response, static_cast<std::uint32_t>(order)));
                    const svf<sample, 1, (order + 1) / 2> stage(design);
                    const double                          tangent = std::tan(cuts_support::k_pi * corner);
                    for (const double at : {1.0, response == svf_response::highpass ? 0.5 : 2.0}) {
                        const double f      = std::atan(at * tangent) / cuts_support::k_pi;
                        const double slow   = std::min(f, 0.5 - f);
                        const auto   window = static_cast<std::size_t>(std::max(4096.0, 4.0 / slow));
                        const auto   h      = catenae::response_at(design, f);
                        const double read   = std::hypot(static_cast<double>(h.re), static_cast<double>(h.im));
                        const double ran =
                            cuts_support::settled_tone<sample>(stage, f, 2 * design.practical_tail_frames(), window)
                                .gain;
                        worst = std::max(worst, std::fabs(ran - read));
                    }
                }
            }
        });
        std::printf("the stage's magnitude within %.3g of its design's reading\n", worst);
        // What a stage rounds: float's and q15's sums, and q31's and double's far under them.
        constexpr bool coarse = std::is_same<sample, float>::value || std::is_same<sample, q15>::value;
        EXPECT_LT(worst, coarse ? 5e-4 : 2e-7);
    }

    /// What two outputs over the same input differ by: the frames that differ, a flushed zero's sign apart, and
    /// the largest difference in the last bit of a fixed-point word.
    struct apart {
        std::size_t              frames     = 0;
        std::size_t              not_finite = 0; ///< in either, which a comparison of values does not see
        cuts_support::difference d;
        double                   most = 0.0;

        template <typename Word>
        void add(const std::vector<Word>& a, const std::vector<Word>& b) {
            const cuts_support::difference one = cuts_support::between(a, b);
            frames += a.size();
            d.values += one.values;
            d.cleared += one.cleared;
            d.set += one.set;
            for (std::size_t n = 0; n < a.size(); ++n) {
                const double off = std::fabs(static_cast<double>(a[n]) - static_cast<double>(b[n]));
                not_finite += std::isfinite(off) ? 0U : 1U;
                most = std::max(most, off);
            }
        }
    };

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_frames = 6000;
#else
    constexpr std::size_t k_frames = 60000;
#endif

    /// What a comparison of the two types runs beside its defaults: an input of half scale and no resonance.
    struct asked {
        double resonance = 0.0;
        double scale     = 1.0; ///< of the input, a power of two, in a floating format
    };

    /// Noise, and then a third as long of silence, in which a floating tail is flushed to zero.
    template <typename S>
    std::vector<catenae::storage_t<S>> noise_then_silence(double scale) {
        auto in = cuts_support::noise<S>(k_frames, 0.5, 7);
        if constexpr (!k_fixed<S>) {
            for (S& x : in) {
                x *= static_cast<S>(scale);
            }
        }
        std::fill(in.begin() + k_frames * 2 / 3, in.end(), typename decltype(in)::value_type{});
        return in;
    }

    /// The same order asked of a type of four sections and in its own, over one input: at rest, and through two
    /// ramps of its corner.
    template <typename S, std::size_t Order>
    void run_beside_its_own(apart& rest, apart& ramped, const asked& how) {
        constexpr std::size_t   own    = (Order + 1) / 2;
        constexpr std::uint32_t ramp   = k_frames / 50;
        const auto              in     = noise_then_silence<S>(how.scale);
        const auto              moving = [&in](auto stage, const auto& other) -> std::vector<catenae::storage_t<S>> {
            const auto                            back = stage.design();
            cuts_support::runner<decltype(stage)> run(stage);
            std::vector<catenae::storage_t<S>>    out = in;
            run.run(in, out, 0, k_frames / 5);
            run.set_design(other);
            run.run(in, out, k_frames / 5, k_frames / 2);
            run.set_design(back);
            run.run(in, out, k_frames / 2, in.size());
            return out;
        };
        for (const double corner : {100.0 / cuts_support::k_rate, 0.02, 0.2}) {
            for (const svf_response response : k_responses) {
                const auto spec = cut<S>(corner, response, static_cast<std::uint32_t>(Order))
                                      .with_resonance(static_cast<real_of<S>>(how.resonance))
                                      .with_ramp_frames(ramp);
                const auto           other = spec.with_frequency(static_cast<real_of<S>>(2.0 * corner));
                const svf<S, 1, own> a(design_of<S, own>(spec));
                const svf<S, 1, 4>   b(design_of<S, 4>(spec));
                rest.add(cuts_support::through(a, in), cuts_support::through(b, in));
                ramped.add(moving(a, design_of<S, own>(other)), moving(b, design_of<S, 4>(other)));
            }
        }
    }

    /// What `what` measured, held to the rule: a floating stage's values are its own type's, a flushed tail's -0 that
    /// comes out +0 apart, and a fixed-point one's within one of the last bit and seldom off at all.
    template <typename S>
    void expect_its_own_types_values(const char* what, const apart& a) {
        std::printf("%s: of %zu frames %zu differ, by at most %g; a -0 that is +0: %zu\n", what, a.frames, a.d.values,
                    a.most, a.d.cleared);
        EXPECT_EQ(a.not_finite, 0U);
        EXPECT_EQ(a.d.set, 0U);
        if constexpr (k_fixed<S>) {
            EXPECT_LE(a.most, 1.0);
            EXPECT_LT(static_cast<double>(a.d.values), 1e-3 * static_cast<double>(a.frames));
            EXPECT_EQ(a.d.cleared, 0U);
        }
        else {
            EXPECT_EQ(a.d.values, 0U);
        }
    }

    // In value, with contraction off: a section that passes its input adds two zeros to it, and a -0 comes out +0.
    // @relation(CAT-SVF-043, CAT-SVF-044, scope=function)
    TYPED_TEST(svf_cut_stages, AnOrderInTheSpecIsItsOwnTypesStageInValue) {
        using sample = TypeParam;
        apart rest;
        apart ramped;
        each_order<6>(
            [&rest, &ramped](auto n) { run_beside_its_own<sample, decltype(n)::value>(rest, ramped, asked{}); });
        expect_its_own_types_values<sample>("at rest", rest);
        expect_its_own_types_values<sample>("through two ramps", ramped);
#if !defined(CATENAE_TEST_EMULATED)
        constexpr bool flushed = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<float>;
        if (flushed && std::is_same<sample, float>::value) { // the exception, met wherever the thread flushes
            EXPECT_GT(rest.d.cleared, 0U);
        }
#endif
    }

    // The same zero where the thread does not flush: a signal of float's smallest values, whose products round to -0.
    // @relation(CAT-SVF-043, scope=function)
    TEST(svf_order_in_the_spec, AMinusZeroCanBeAPlusZeroWithNoFlushing) {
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
            const auto spec = cut<float>(0.3, svf_response::highpass, 2U);
            const auto d =
                cuts_support::between(cuts_support::through(svf<float, 1, 1>(design_of<float, 1>(spec)), in),
                                      cuts_support::through(svf<float, 1, 4>(design_of<float, 4>(spec)), in));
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

    /// How many outputs are finite, from frame `from` on.
    template <typename Word>
    std::size_t finite_from(const std::vector<Word>& v, std::size_t from) {
        std::size_t n = 0;
        for (std::size_t i = from; i < v.size(); ++i) {
            n += std::isfinite(v[i]) ? 1U : 0U;
        }
        return n;
    }

    /// An infinity at frame 300 of 600 through each order's own type and through a type of four sections.
    template <typename S>
    void expect_neither_finite() {
        auto in = cuts_support::noise<S>(600, 0.5, 5);
        in[300] = std::numeric_limits<S>::infinity();
        each_order<6>([&in](auto n) {
            constexpr std::size_t order = decltype(n)::value;
            for (const svf_response response : k_responses) {
                const auto spec = cut<S>(0.1, response, static_cast<std::uint32_t>(order));
                const auto own =
                    cuts_support::through(svf<S, 1, (order + 1) / 2>(design_of<S, (order + 1) / 2>(spec)), in);
                const auto wide = cuts_support::through(svf<S, 1, 4>(design_of<S, 4>(spec)), in);
                for (std::size_t i = 0; i < 300; ++i) {
                    ASSERT_EQ(own[i], wide[i]) << order << " at " << i;
                }
                EXPECT_EQ(finite_from(own, 300), 0U) << order;
                EXPECT_EQ(finite_from(wide, 300), 0U) << order;
            }
        });
    }

    // From an input that is not finite on, neither type's output is finite until a reset.
    // @relation(CAT-SVF-043, scope=function)
    TEST(svf_order_in_the_spec, WhereTheOneIsNotFiniteNeitherIsTheOther) {
        expect_neither_finite<float>();
        expect_neither_finite<double>();
    }

    /// An order of four sections and of its own type under one control that sweeps all of a range.
    template <typename S, std::size_t Order>
    void sweep_beside_its_own(apart& swept, const asked& how) {
        using real       = real_of<S>;
        const auto in    = noise_then_silence<S>(how.scale);
        const auto range = catenae::svf_control_range<S>{static_cast<real>(0.002), static_cast<real>(0.3)};
        std::vector<svf_cuts_support::control_word<S>> control(in.size());
        for (std::size_t n = 0; n < control.size(); ++n) {
            const double turn = 0.5 + 0.5 * std::sin(0.0037 * static_cast<double>(n));
            control[n]        = svf_cuts_support::control_of<S>(0.002 * std::pow(150.0, turn));
        }
        const auto through = [&in, &control](const auto& made) -> std::vector<catenae::storage_t<S>> {
            EXPECT_TRUE(made.has_value());
            using stage_type = svf<S, 1, std::decay_t<decltype(*made)>::sections, svf_control::frequency>;
            const stage_type                   stage(*made);
            typename stage_type::state         st{};
            catenae::no_workspace              ws{};
            std::vector<catenae::storage_t<S>> out = in;
            stage.reset(st);
            static_cast<void>(stage.run(st, ws, catenae::span<const typename decltype(out)::value_type>(in),
                                        catenae::span<typename decltype(out)::value_type>(out),
                                        catenae::span<const svf_cuts_support::control_word<S>>(control)));
            return out;
        };
        for (const svf_response response : k_responses) {
            const auto spec = cut<S>(0.05, response, static_cast<std::uint32_t>(Order))
                                  .with_resonance(static_cast<real>(how.resonance));
            swept.add(through(catenae::svf_controlled_design<S, (Order + 1) / 2>::from_spec(spec, range)),
                      through(catenae::svf_controlled_design<S, 4>::from_spec(spec, range)));
        }
    }

    // @relation(CAT-SVF-043, CAT-SVF-044, scope=function)
    TYPED_TEST(svf_cut_stages, UnderAControlAnOrderIsItsOwnTypesStageInValue) {
        using sample = TypeParam;
        apart swept;
        each_order<6>([&swept](auto n) { sweep_beside_its_own<sample, decltype(n)::value>(swept, asked{}); });
        expect_its_own_types_values<sample>("under a control that sweeps", swept);
    }

    /// The two types over an input of `scale`, at no resonance and at the largest: at rest, ramping and under a
    /// control.
    template <typename S>
    void expect_the_same_values_at(double scale) {
        apart rest;
        apart ramped;
        apart swept;
        each_order<6>([&rest, &ramped, &swept, scale](auto n) {
            constexpr std::size_t order = decltype(n)::value;
#if defined(CATENAE_TEST_EMULATED)
            constexpr std::array<double, 1> resonances = {1.0};
#else
            constexpr std::array<double, 2> resonances = {0.0, 1.0};
#endif
            for (const double resonance : resonances) {
                const asked how = {resonance, scale};
                run_beside_its_own<S, order>(rest, ramped, how);
                sweep_beside_its_own<S, order>(swept, how);
            }
        });
        std::printf("an input of %.3g:\n", scale);
        expect_its_own_types_values<S>("  at rest", rest);
        expect_its_own_types_values<S>("  through two ramps", ramped);
        expect_its_own_types_values<S>("  under a control that sweeps", swept);
    }

    // To the largest input the promise is of, every value of both types is finite and the same: 28 doublings under
    // float's largest and 124 under double's, where no sum of either passes 2^22 of its input.
    // @relation(CAT-SVF-043, scope=function)
    TEST(svf_order_in_the_spec, TheTwoAreTheSameValuesToTheLargestInput) {
        expect_the_same_values_at<float>(0x1p100);
        expect_the_same_values_at<double>(0x1p900);
    }

    /// A stage's output over `in`, in a chain whose entry checks it.
    template <typename Chain, typename Word>
    std::vector<Word> through_chain(const Chain& chain, const std::vector<Word>& in) {
        typename Chain::state     st{};
        typename Chain::workspace ws{};
        std::vector<Word>         out(in.size());
        chain.reset(st);
        static_cast<void>(chain.process(st, ws, in, out));
        return out;
    }

    // A cut whose first section has one pole and whose last passes its input, held by what holds a stage: each gives
    // what the stage gives.
    // @relation(CAT-SVF-043, scope=function)
    TYPED_TEST(svf_cut_stages, WhatHoldsAStageHoldsACut) {
        using sample            = TypeParam;
        using mono              = svf<sample, 1, 3>;
        using stereo            = svf<sample, 2, 3>;
        using design            = typename mono::design_type;
        const design low        = design_of<sample, 3>(cut<sample>(0.02, svf_response::lowpass, 3U));
        const design high       = design_of<sample, 3>(cut<sample>(0.02, svf_response::highpass, 1U));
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
        // And one posted to the audio thread and applied there, in the first buffer and so with no ramp to it.
        catenae::mailbox<design> box;
        box.post(low);
        auto posted = catenae::chain(stereo(high));
        EXPECT_TRUE(box.take([&posted](const design& d) { catenae::apply_design<0>(posted, d); }));
        expect_pair(through_chain(posted, both), low_left, low_right);
    }

    // @relation(CAT-SVF-001, CAT-SVF-043, scope=function)
    TYPED_TEST(svf_cut_stages, ACutPassesTheGenericTests) {
        using sample = TypeParam;
        for (const svf_response response : k_responses) {
            const svf<sample, 2, 3> own(design_of<sample, 3>(cut<sample>(0.03, response, 0U)));
            const svf<sample, 2, 3> lower(design_of<sample, 3>(cut<sample>(0.03, response, 3U)));
            EXPECT_TRUE(catenae_test::reset_ignores_storage(own));
            EXPECT_TRUE(catenae_test::counts_are_exact(own));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(own, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(own));
            EXPECT_TRUE(catenae_test::reset_ignores_storage(lower));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(lower));
        }
    }

    // Three sections are three stages of one, in series: a cascade's output is its sections', bit for bit in float and
    // double, where a joint is the sample's type.
    // @relation(CAT-SVF-004, scope=function)
    TYPED_TEST(svf_cut_stages, ThreeSectionsAreThreeStagesInSeries) {
        using sample = TypeParam;
        if constexpr (!k_fixed<sample>) {
            const auto made = design_of<sample, 3>(cut<sample>(0.03, svf_response::highpass, 5U));
            auto       v    = cuts_support::noise<sample>(4000, 0.5, 5);
            const auto want = cuts_support::through(svf<sample, 1, 3>(made), v);
            for (std::size_t s = 0; s < 3; ++s) {
                const auto one = svf_design<sample, 1>::from_table({{made.rows()[s]}}, made.numbers());
                v              = cuts_support::through(svf<sample, 1, 1>(one), v);
            }
            EXPECT_EQ(v, want);
        }
    }

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::array<double, 2> k_tail_corners = {0.02, 0.3};
#else
    constexpr std::array<double, 4> k_tail_corners = {5e-4, 2e-3, 0.02, 0.3};
#endif

    // After its exact tail of silence an order in the spec is within the residue it states, its own type's, though in
    // q15 a section that passes its input rounds it once more.
    // @relation(CAT-SVF-DESIGN-037, scope=function)
    TYPED_TEST(svf_cut_stages, AfterItsTailACutIsWithinItsResidue) {
        using sample = TypeParam;
        double most  = 0.0;
        for (const svf_response response : k_responses) {
            for (const std::uint32_t order : {1U, 2U, 3U, 5U, 8U}) {
                for (const double corner : k_tail_corners) {
                    const auto        design = design_of<sample, 4>(cut<sample>(corner, response, order));
                    const std::size_t loud   = 4000;
                    auto              in     = cuts_support::noise<sample>(loud + design.tail_frames() + 1000, 1.0, 11);
                    std::fill(in.begin() + loud, in.end(), typename decltype(in)::value_type{});
                    const auto   out  = cuts_support::through(svf<sample, 1, 4>(design), in);
                    const double left = cuts_support::loudest<sample>(out, loud + design.tail_frames(), out.size());
                    const double kept = svf_reference::residue_of(design.flush_residue());
                    EXPECT_LE(left, kept) << order << " at " << corner;
                    most = kept > 0.0 ? std::max(most, left / kept) : most;
                }
            }
        }
        std::printf("after its tail at most %.3g of the residue it states\n", most);
    }

} // namespace
