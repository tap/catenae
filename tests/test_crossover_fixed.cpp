/// @file test_crossover_fixed.cpp
/// @brief The crossover and the sum of its bands in Q4.27 (include/catenae/crossover.h,
/// crossover_design.h and band_sum.h): bit for bit against a model written again from the
/// requirements, its designs in integers, its tails and its rest at 0, and its limits, each played.
//
// Copyright 2026 Timothy Place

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

#include "catenae/band_sum.h"
#include "catenae/bands.h"
#include "catenae/crossover.h"
#include "catenae/stage.h"
#include "catenae_test/check_trap.h"
#include "crossover_fixed_checks.h"
#include "crossover_fixed_support.h"
#include "crossover_support.h"

namespace {

    using catenae::band_sum;
    using catenae::crossover;
    using catenae::crossover_design;
    using catenae::crossover_spec;
    using catenae::q4_27;
    using catenae::ramped_crossover_design;
    using catenae::redesign;
    using catenae::status;
    using catenae::svf_numbers;
    using crossover_fixed_checks::after_the_practical_tail;
    using crossover_fixed_checks::after_the_tail;
    using crossover_fixed_checks::angle_at_the_crossings;
    using crossover_fixed_checks::at_fractions;
    using crossover_fixed_checks::count;
    using crossover_fixed_checks::crowded_at_the_bottom;
    using crossover_fixed_checks::crowded_at_the_top;
    using crossover_fixed_checks::default_is_made;
    using crossover_fixed_checks::differing_memory;
    using crossover_fixed_checks::drawn;
    using crossover_fixed_checks::flatness;
    using crossover_fixed_checks::format_least;
    using crossover_fixed_checks::format_most;
    using crossover_fixed_checks::from_double;
    using crossover_fixed_checks::g_high;
    using crossover_fixed_checks::g_low;
    using crossover_fixed_checks::gains_are_the_sums_bounds;
    using crossover_fixed_checks::gs_of;
    using crossover_fixed_checks::in_silence;
    using crossover_fixed_checks::is_the_model;
    using crossover_fixed_checks::latency_is_the_closed_forms;
    using crossover_fixed_checks::levels_at_gains;
    using crossover_fixed_checks::peak_one;
    using crossover_fixed_checks::play;
    using crossover_fixed_checks::played;
    using crossover_fixed_checks::ramped_on_its_worst;
    using crossover_fixed_checks::say;
    using crossover_fixed_checks::strayed;
    using crossover_fixed_checks::table_of;
    using crossover_fixed_checks::wide_gs;
    using crossover_fixed_checks::wide_of;
    using crossover_fixed_checks::words_are_the_requirements;
    using crossover_fixed_support::account;
    using crossover_fixed_support::kernel;
    using crossover_fixed_support::moves;
    using crossover_fixed_support::pair_of;
    using crossover_fixed_support::pair_words;
    using crossover_fixed_support::part;
    using crossover_fixed_support::watched;
    using crossover_fixed_support::weights_at_rest;
    using crossover_fixed_support::words_of;
    using crossover_support::decibels;
    using crossover_support::differing;
    using crossover_support::emulated;
    using crossover_support::filter_of;
    using crossover_support::layout;
    using crossover_support::noise;
    using crossover_support::rate;
    using crossover_support::rig;
    using crossover_support::sized;
    using crossover_support::spec_of;

    // The model's own arithmetic at values worked by hand, before anything stands on it.
    //
    // @relation(CAT-CROSSOVER-048, scope=function)
    TEST(crossover_fixed, TheModelsArithmeticIsExact) {
        using namespace crossover_fixed_support;
        constexpr std::int64_t big = std::int64_t{1} << 62U;
        const wide             p   = times(big, -((std::int64_t{1} << 31U) + 1)); // -(2^93 + 2^62)
        EXPECT_EQ(p.hi, ~std::uint64_t{0} - (std::uint64_t{1} << 29U));
        EXPECT_EQ(p.lo, ~std::uint64_t{0} - (std::uint64_t{1} << 62U) + 1U);
        EXPECT_EQ(down(p, 62U).lo, static_cast<std::uint64_t>(-((std::int64_t{1} << 31U) + 1)));
        EXPECT_EQ(less(up(from(3), 63U), from(1)).hi, 1U); // 3 x 2^63 - 1
        EXPECT_EQ(less(up(from(3), 63U), from(1)).lo, (std::uint64_t{1} << 63U) - 1U);
        // Half up: 1.5 to 2, -1.5 to -1, 1.25 to 1 and -1.75 to -2.
        for (const auto& [v, want] : {std::pair<int, int>{6, 2}, {-6, -1}, {5, 1}, {-7, -2}}) {
            EXPECT_EQ(static_cast<std::int64_t>(half_up(from(v), 2U).lo), want) << v;
        }
        EXPECT_EQ(hold(from(5), 4).value, 4);
        EXPECT_EQ(hold(from(-5), 4).value, -4);
        EXPECT_TRUE(hold(from(-4), 4).within);
        EXPECT_FALSE(hold(up(from(1), 63U), k_most).within);
    }

    // Designs over the whole range, moves by a step and over ramps, calls of any length, and an input
    // that fills the format and drives the memory, the joints and the bands past their limits.
    //
    // @relation(CAT-CROSSOVER-048, CAT-CROSSOVER-049, CAT-CROSSOVER-004, CAT-CROSSOVER-005, scope=function)
    TEST(crossover_fixed, IsTheModelBitForBit) {
        account met{};
#if defined(CATENAE_TEST_EMULATED)
        is_the_model<1, 2, 4>(3, 12, met);
        is_the_model<2, 4, 8>(5, 12, met);
#else
        is_the_model<1, 2, 4>(3, 200, met);
        is_the_model<2, 3, 4>(7, 100, met);
        is_the_model<1, 6, 4>(11, 100, met);
        is_the_model<1, 9, 4>(13, 60, met);
        is_the_model<1, 2, 8>(17, 200, met);
        is_the_model<2, 4, 8>(5, 100, met);
        is_the_model<1, 7, 8>(23, 60, met);
#endif
        std::printf("[ crossover fixed ] the model: %lu values of memory, %lu joints and %lu bands held at their "
                    "limits\n",
                    count(met.states), count(met.joints), count(met.bands));
        EXPECT_EQ(met.words, 0U); // no memory within its limit takes `v2` past 64 bits
        EXPECT_GT(met.states, 0U);
        EXPECT_GT(met.joints, 0U);
        EXPECT_GT(met.bands, 0U);
    }

    // The widest tree, whose subtrees are functions of their own, at rest and across one move.
    //
    // @relation(CAT-CROSSOVER-048, scope=function)
    TEST(crossover_fixed, SixteenBandsAreTheModel) {
        account met{};
        is_the_model<1, 16, 4>(29, sized(24, 4), met);
    }

    // --- A ramp ----------------------------------------------------------------------------------

    // Any frame of a ramp of any length to 2^24 frames, where a frame moves a word by far less than its
    // last bit: the count left is set in the state, so a frame is run without those ahead of it. It is the
    // model's, and its `g` lies between the ramp's two ends and within a last bit and a 64th of the line.
    //
    // @relation(CAT-CROSSOVER-049, CAT-CROSSOVER-024, scope=function)
    TEST(crossover_fixed, AnyFrameOfARampIsTheLawsAndBetweenItsEnds) {
        noise       source(31);
        std::size_t outside = 0;
        double      off     = 0.0;
        std::size_t wrong   = 0;
        for (int i = 0; i < sized(5000, 100); ++i) {
            const gs_of<2> from = drawn<2>(source);
            const gs_of<2> to   = drawn<2>(source);
            if (from == to) {
                continue;
            }
            const auto          length = static_cast<std::uint32_t>(std::pow(2.0, 12.05 * (source.next() + 1.0))) + 2U;
            const std::uint32_t frames = std::min(length, std::uint32_t{1} << 24U);
            for (const std::uint32_t frame : {std::uint32_t{1}, frames / 3, frames / 2, frames - 1}) {
                rig<crossover<q4_27, 1, 2, 4>> mine(table_of<4>(from));
                kernel                         model(4, 2);
                crossover_fixed_support::ramp  law(wide_of(from));
                std::array<std::int32_t, 2>    got{};
                std::array<std::int32_t, 2>    want{};
                mine.set(table_of<4>(to), length);
                mine.run(&peak_one, 1, got.data());
                model.frame(words_of(4, law.next(wide_of(to), length)), peak_one, want.data());
                law.left             = frames - std::max(frame, std::uint32_t{1});
                mine.st.remaining    = law.left;
                const std::int64_t g = law.next(wide_of(to), length)[0];
                mine.run(&peak_one, 1, got.data());
                model.frame(words_of(4, wide_gs{g}), peak_one, want.data());
                wrong += differing(got.data(), want.data(), 2) + differing_memory(mine.st.ic[0], model);
                outside += g < std::min(from[0], to[0]) || g > std::max(from[0], to[0]) ? 1U : 0U;
                const long double left = static_cast<long double>(law.left) / static_cast<long double>(frames);
                const long double line = static_cast<long double>(to[0])
                                         - (static_cast<long double>(to[0]) - static_cast<long double>(from[0])) * left;
                off = std::max(off, static_cast<double>(std::fabs(static_cast<long double>(g) - line)));
            }
        }
        std::printf("[ crossover fixed ] a ramp's g is at most %.4f of its last bit off the line\n", off);
        EXPECT_EQ(wrong, 0U);
        EXPECT_EQ(outside, 0U);
        EXPECT_LE(off, 1.0 + 1.0 / 64.0); // the step's own rounding is under 2^24 of its 30 bits
    }

    // --- The design ------------------------------------------------------------------------------

    // @relation(CAT-CROSSOVER-DESIGN-027, scope=function)
    TEST(crossover_fixed_design, TheWordsAreIntegersOfTheFloatTangent) {
        using design = crossover_design<q4_27, 4, 8>;
        static_assert(std::is_same<design::real, float>::value, "its designer works in float");
        static_assert(std::is_same<decltype(crossover_spec<q4_27, 4>::frequency), std::array<float, 3>>::value,
                      "and its spec is in float");
        static_assert(std::is_same<design::gs_type, std::array<std::int32_t, 3>>::value, "its words are integers");
        EXPECT_EQ(crossover_fixed_support::ks_of(4), (wide_gs{94906266}));
        EXPECT_EQ(crossover_fixed_support::ks_of(8), (wide_gs{124001012, 51362901}));
        noise source(37);
        for (int i = 0; i < sized(400, 20); ++i) {
            std::array<double, 3> f{};
            for (double& one_of : f) {
                one_of = 1.0001e-4 * std::pow(4899.0, 0.5 * (source.next() + 1.0));
            }
            std::sort(f.begin(), f.end());
            crossover_spec<q4_27, 4> spec{};
            for (std::size_t s = 0; s < f.size(); ++s) {
                spec.frequency[s] = static_cast<float>(f[s]);
            }
            words_are_the_requirements<4, 4>(spec);
            words_are_the_requirements<4, 8>(spec);
        }
        // `a1` against 1 / (1 + g (g + k)) in long double: under it, and by about a last bit of Q1.30.
        const wide_gs ks      = {94906266, 124001012, 51362901};
        double        deepest = 0.0;
        for (int i = 0; i < sized(200000, 2000); ++i) {
            const std::int64_t g = drawn<2>(source)[0];
            for (const std::int64_t k : ks) {
                const long double x     = static_cast<long double>(g) / 67108864.0L;
                const long double exact = 1073741824.0L / (1.0L + x * (x + static_cast<long double>(k) / 67108864.0L));
                const double      under = static_cast<double>(exact - static_cast<long double>(pair_of(g, k).a1));
                EXPECT_GE(under, -1e-5); // where long double is double, its own rounding
                deepest = std::max(deepest, under);
            }
        }
        std::printf("[ crossover fixed ] a1 is at most %.4f of its last bit under the quotient\n", deepest);
        EXPECT_LE(deepest, 1.001);
    }

    /// Whether a design was refused, and for that.
    template <typename Made>
    bool refused(const Made& made, status why) {
        return !made.has_value() && made.error() == why;
    }

    // @relation(CAT-CROSSOVER-DESIGN-028, CAT-CROSSOVER-DESIGN-008, CAT-CROSSOVER-DESIGN-009, scope=function)
    TEST(crossover_fixed_design, ItTakesAndRefusesWhatFloatDoes) {
        using two         = crossover_design<q4_27, 2, 4>;
        using three       = crossover_design<q4_27, 3, 8>;
        const float low   = catenae::svf_min_frequency<q4_27>;
        const float high  = catenae::crossover_max_frequency<q4_27>;
        const float nan   = std::numeric_limits<float>::quiet_NaN();
        const float under = std::nextafter(low, 0.0f);
        const float above = std::nextafter(high, 1.0f);
        EXPECT_EQ(low, catenae::svf_min_frequency<float>);
        EXPECT_EQ(high, catenae::crossover_max_frequency<float>);
        const auto lowest  = two::from_spec({{low}});
        const auto highest = two::from_spec({{high}});
        ASSERT_TRUE(lowest.has_value() && highest.has_value());
        EXPECT_EQ(lowest->g()[0], g_low);
        EXPECT_NEAR(highest->g()[0], g_high, 512); // a last bit of the float tangent, 128 words, or a few
        EXPECT_TRUE(three::from_spec({{low, high}}).has_value());
        EXPECT_TRUE(refused(two::from_spec({{under}}), status::out_of_range));
        EXPECT_TRUE(refused(two::from_spec({{above}}), status::out_of_range));
        EXPECT_TRUE(refused(two::from_spec({{0.0f}}), status::out_of_range));
        EXPECT_TRUE(refused(two::from_spec({{nan}}), status::invalid_argument));
        EXPECT_TRUE(refused(three::from_spec({{0.2f, 0.1f}}), status::invalid_argument));
        EXPECT_TRUE(refused(three::from_spec({{0.2f, nan}}), status::invalid_argument));
        // Two corners of one word, which at the bottom of the range are some hundreds of floats apart, and
        // two of the nearest words there are.
        EXPECT_TRUE(refused(three::from_spec({{0.001f, std::nextafter(0.001f, 1.0f)}}), status::out_of_range));
        EXPECT_TRUE(refused(three::from_spec({{1.0001e-4f, 1.00011e-4f}}), status::out_of_range));
        const auto near = three::from_spec({{1.0001e-4f, 1.0006e-4f}});
        ASSERT_TRUE(near.has_value());
        EXPECT_GT(near->g()[1], near->g()[0]);
        // The stages of either form pass the status on, and a length is refused as float's is.
        using stepped = crossover<q4_27, 1, 2, 4, redesign::steps>;
        using moving  = crossover<q4_27, 1, 2, 4>;
        EXPECT_TRUE(refused(stepped::from_spec({{above}}), status::out_of_range));
        EXPECT_TRUE(refused(moving::from_spec({{nan}}, 480), status::invalid_argument));
        EXPECT_TRUE(refused(moving::from_spec({}, (1U << 24U) + 1U), status::out_of_range));
    }

    constexpr crossover_design<q4_27, 3, 8> k_constant =
        crossover_design<q4_27, 3, 8>::from_table({1099511, 17895697}, svf_numbers{1.0f, 2.0f, 300, 200, 0.0f});
    static_assert(k_constant.words()[1][0] == 17895697 && k_constant.tail_frames() == 300, "a table is a constant");

    // @relation(CAT-CROSSOVER-DESIGN-029, CAT-CROSSOVER-DESIGN-010, CAT-CROSSOVER-DESIGN-011, scope=function)
    TEST(crossover_fixed_design, ATableIsItsDesignAndABadOneReachesTheHandler) {
        const auto made  = filter_of<q4_27, 4, 8>(layout::wide);
        const auto again = crossover_design<q4_27, 4, 8>::from_table(made.g(), made.numbers());
        EXPECT_EQ(again.words(), made.words());
        EXPECT_EQ(again.tail_frames(), made.tail_frames());
        const pair_words constant = pair_of(17895697, crossover_fixed_support::ks_of(8)[1]);
        EXPECT_EQ(k_constant.words()[1][3], constant.a1);
        EXPECT_EQ(k_constant.words()[1][4], constant.a2);

        using table                 = crossover_design<q4_27, 3, 4>;
        using ramped                = ramped_crossover_design<q4_27, 3, 4>;
        constexpr svf_numbers fine  = {1.0f, 1.0f, 10, 10, 0.0f};
        const std::int32_t    floor = static_cast<std::int32_t>(std::floor(3.1415e-4 * 67108864.0 + 0.5));
        for (const table::gs_type g : {table::gs_type{g_low, g_high}, {floor, g_low}, {g_low, 2135443840}}) {
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(table::from_table(g, fine)));
        }
        for (const table::gs_type g : {table::gs_type{floor - 1, 1000000},
                                       {0, 1000000},
                                       {-1000000, 1000000},
                                       {format_least, 1000000},
                                       {1000000, 1000000},
                                       {1000001, 1000000},
                                       {1000000, format_most},
                                       {1000000, 2135443841}}) {
            SCOPED_TRACE(::testing::Message() << g[0] << ", " << g[1]);
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(table::from_table(g, fine)));
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(ramped::from_table(g, fine, 64)));
        }
        svf_numbers odd   = fine;
        odd.flush_residue = std::numeric_limits<float>::infinity();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(table::from_table({g_low, g_high}, odd)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(ramped::from_table({g_low, g_high}, fine, (1U << 24U) + 1U)));
    }

    // A spec is float's, so a default and a list's are float's own; and a design is a maker's alone.
    //
    // @relation(CAT-CROSSOVER-DESIGN-003, CAT-CROSSOVER-DESIGN-005, CAT-CROSSOVER-DESIGN-013, scope=function)
    TEST(crossover_fixed_design, ASpecIsFloatsAndADesignItsMakers) {
        using design = crossover_design<q4_27, 16, 8>;
        using ramped = ramped_crossover_design<q4_27, 16, 8>;
        static_assert(!std::is_default_constructible<design>::value, "only a maker makes one");
        static_assert(!std::is_default_constructible<ramped>::value, "of either form");
        static_assert(std::is_trivially_copyable<design>::value && std::is_trivially_copyable<ramped>::value, "");
        static_assert(!std::is_aggregate<ramped>::value, "its length is always written");
        static_assert(sizeof(design) <= 512 && sizeof(ramped) <= 512, "at the most bands and the higher order");
        EXPECT_EQ((crossover_spec<q4_27, 16>{}.frequency), (crossover_spec<float, 16>{}.frequency));
        constexpr auto list = *catenae::at_rate<float>(*catenae::standard_bands<4>(500.0f, 4000.0f), 48000.0f);
        EXPECT_EQ((crossover_spec<q4_27, 4>::from_bands(list).frequency),
                  (crossover_spec<float, 4>::from_bands(list).frequency));
        const auto moving = ramped::from_spec({}, 480);
        ASSERT_TRUE(moving.has_value());
        EXPECT_EQ(moving->ramp_frames, 480U);
        EXPECT_EQ(moving->with_ramp_frames(7).ramp_frames, 7U);
        EXPECT_EQ(moving->filter.words(), design::from_spec({})->words());
    }

    // @relation(CAT-CROSSOVER-DESIGN-002, CAT-CROSSOVER-DESIGN-030, scope=function)
    TEST(crossover_fixed_design, ADefaultSpecIsMadeAtEveryShape) {
        default_is_made<2, 4>();
        default_is_made<16, 8>();
        if constexpr (!emulated) {
            default_is_made<3, 4>();
            default_is_made<5, 8>();
            default_is_made<9, 4>();
            default_is_made<12, 8>();
            default_is_made<16, 4>();
        }
    }

    // @relation(CAT-CROSSOVER-DESIGN-021, scope=function)
    TEST(crossover_fixed_design, ThePracticalTailCoversTheDecay) {
        double worst = 0.0;
        for (const layout which : crossover_support::every_layout) {
            worst = std::max(worst, after_the_practical_tail<2, 4>(which));
            worst = std::max(worst, after_the_practical_tail<4, 8>(which));
            if constexpr (!emulated) {
                worst = std::max(worst, after_the_practical_tail<8, 4>(which));
                worst = std::max(worst, after_the_practical_tail<10, 8>(which));
            }
        }
        std::printf("[ crossover fixed ] practical tail: from it on no band is above %.3g of the response's peak\n",
                    worst);
        EXPECT_LE(worst, 1e-6);
    }

    // The latency is of the words the stage runs, and the bands their closed form.
    //
    // @relation(CAT-CROSSOVER-DESIGN-018, CAT-CROSSOVER-DESIGN-019, scope=function)
    TEST(crossover_fixed_design, TheLatencyIsTheClosedFormsDelay) {
        for (const layout which : crossover_support::every_layout) {
            latency_is_the_closed_forms(filter_of<q4_27, 3, 4>(which));
            latency_is_the_closed_forms(filter_of<q4_27, 3, 8>(which));
            latency_is_the_closed_forms(filter_of<q4_27, 8, 4>(which));
        }
    }

    // --- The tails, the residue and silence ------------------------------------------------------

    /// Three corners a third of an octave apart from the lowest, whose residue is the most here.
    constexpr std::array<float, 3> thirds_from_the_lowest = {1.0e-4f, 1.2599e-4f, 1.5874e-4f};

    // @relation(CAT-CROSSOVER-DESIGN-030, CAT-CROSSOVER-DESIGN-031, CAT-CROSSOVER-DESIGN-020, scope=function)
    TEST(crossover_fixed_design, AfterTheExactTailEveryBandIsZero) {
        std::int64_t largest = 0;
        const auto   play    = [&largest](const auto& design, std::uint32_t seed) {
            largest = std::max(largest, after_the_tail(design, seed));
        };
        play(filter_of<q4_27, 3, 4>(layout::third), 41);
        play(filter_of<q4_27, 2, 8>(layout::wide), 43);
        if constexpr (!emulated) {
            play(filter_of<q4_27, 8, 4>(layout::octave), 47);
            play(filter_of<q4_27, 4, 8>(layout::wide), 53);
            play(at_fractions<2, 4>({1e-4f}), 59);
            for (const std::uint32_t seed : {61U, 67U, 71U, 73U}) { // the two whose residue is not 0
                play(at_fractions<2, 8>({1e-4f}), seed);
                play(at_fractions<4, 8>(thirds_from_the_lowest), seed);
            }
        }
        EXPECT_EQ(largest, 0);
    }

    // The residue in last bits of the sample: 0 but where corners crowd near the bottom of the range,
    // and there what the kernel's roundings may hold a band at. And the tails of those corners.
    //
    // @relation(CAT-CROSSOVER-DESIGN-030, CAT-CROSSOVER-DESIGN-031, scope=function)
    TEST(crossover_fixed_design, ItsNumbersAreTheKernels) {
        const auto bits  = [](const auto& design) { return static_cast<double>(design.flush_residue()) * 134217728.0; };
        const auto four  = at_fractions<2, 4>({1e-4f});
        const auto eight = at_fractions<2, 8>({1e-4f});
        EXPECT_NEAR(static_cast<double>(at_fractions<2, 4>({100.0f / 48000.0f}).tail_frames()), 4364.0, 4.0);
        EXPECT_NEAR(static_cast<double>(four.tail_frames()), 90840.0, 91.0);
        EXPECT_NEAR(static_cast<double>(at_fractions<2, 8>({100.0f / 48000.0f}).tail_frames()), 9212.0, 9.0);
        EXPECT_NEAR(static_cast<double>(eight.tail_frames()), 191837.0, 192.0);
        EXPECT_LE(four.practical_tail_frames(), four.tail_frames());
        EXPECT_EQ(bits(four), 0.0);
        EXPECT_EQ(bits(eight), 1.0);
        EXPECT_EQ(bits(at_fractions<4, 8>(thirds_from_the_lowest)), 6.0);
        // One that what the states still hold at the tail's end takes from 2 to 3, and one whose largest
        // is not the last band's.
        EXPECT_EQ(bits(at_fractions<4, 8>({1.24e-4f, 2.2568e-4f, 4.107376e-4f})), 3.0);
        EXPECT_EQ(bits(at_fractions<8, 4>({1.308e-4f, 1.925376e-4f, 2.8341535e-4f, 4.171874e-4f, 6.1409985e-4f,
                                           9.0395497e-4f, 1.3306217e-3f})),
                  1.0);
        for (const layout which : crossover_support::every_layout) {
            EXPECT_EQ(bits(filter_of<q4_27, 2, 4>(which)), 0.0) << name_of(which);
            EXPECT_EQ(bits(filter_of<q4_27, 8, 4>(which)), 0.0) << name_of(which);
            EXPECT_EQ(bits(filter_of<q4_27, 2, 8>(which)), 0.0) << name_of(which);
            EXPECT_EQ(bits(filter_of<q4_27, 8, 8>(which)), which == layout::low_third ? 2.0 : 0.0) << name_of(which);
        }
    }

    // @relation(CAT-CROSSOVER-050, scope=function)
    TEST(crossover_fixed, SilenceComesToZeroHoweverTheCornersMove) {
        double            rises  = 0.0;
        std::int64_t      left   = 0;
        const std::size_t frames = 20000;
        in_silence<crossover<q4_27, 1, 2, 4, redesign::steps>>(1, 0, frames, rises, left);
        in_silence<crossover<q4_27, 1, 4, 8, redesign::ramps>>(7, 100, frames, rises, left);
        if constexpr (!emulated) {
            in_silence<crossover<q4_27, 1, 4, 8, redesign::steps>>(1, 0, frames, rises, left);
            in_silence<crossover<q4_27, 1, 2, 4, redesign::ramps>>(7, 100, frames, rises, left);
            in_silence<crossover<q4_27, 1, 8, 4, redesign::ramps>>(1, 0, frames, rises, left);
        }
        std::printf("[ crossover fixed ] silence: the first section's energy at most %.12f of the frame before's, and "
                    "the bands' integers at most %ld after %lu frames\n",
                    rises, static_cast<long>(left), count(frames));
        EXPECT_LE(rises, 1.0 + 1e-9);
        EXPECT_GT(rises, 0.99);
        EXPECT_EQ(left, 0);
    }

    // --- The sum of the bands --------------------------------------------------------------------

    // Bands whose partial sums pass the format either way: the sum is of integers of 64 bits and is
    // held once, at its end, so the order the bands are added in moves nothing.
    //
    // @relation(CAT-BAND-SUM-007, scope=function)
    TEST(crossover_fixed_sum, IsExactAndHeldOnce) {
        const band_sum<q4_27, 1, 16>           sum{};
        typename band_sum<q4_27, 1, 16>::state st{};
        catenae::no_workspace                  ws{};
        const auto                             of = [&](std::array<std::int32_t, 16> bands) {
            std::int32_t out = 1;
            EXPECT_EQ(sum.run(st, ws, catenae::span<const std::int32_t>(bands), catenae::span<std::int32_t>(&out, 1)),
                                                  1U);
            return out;
        };
        EXPECT_EQ(of({format_most, format_most, format_most, format_least, format_least, format_least}), -3);
        EXPECT_EQ(of({format_least, format_least, format_least, format_most, format_most, format_most}), -3);
        EXPECT_EQ(of({format_most, 1}), format_most);
        EXPECT_EQ(of({format_most, 1, -2}), format_most - 1);
        EXPECT_EQ(of({format_least, -1, 2}), format_least + 1);
        EXPECT_EQ(of({format_most, format_most, format_most, format_most, format_most, format_most, format_most,
                      format_most, format_most, format_most, format_most, format_most, format_most, format_most,
                      format_most, format_most}),
                  format_most);
        EXPECT_EQ(of({format_least, format_least, format_least, format_least, format_least, format_least, format_least,
                      format_least, format_least, format_least, format_least, format_least, format_least, format_least,
                      format_least, format_least}),
                  format_least);
        noise source(73);
        for (int i = 0; i < 2000; ++i) {
            std::array<std::int32_t, 16> bands{};
            std::int64_t                 exact = 0;
            for (std::int32_t& v : bands) {
                v = static_cast<std::int32_t>(source.next() * 2147483647.0);
                exact += v;
            }
            const std::int64_t held = std::min(std::max(exact, std::int64_t{format_least}), std::int64_t{format_most});
            ASSERT_EQ(of(bands), held);
            std::reverse(bands.begin(), bands.end());
            ASSERT_EQ(of(bands), held);
        }
    }

    // --- Its limits ------------------------------------------------------------------------------

    constexpr std::int32_t peak_full = format_most; ///< an input that fills the format, 16.0 less its last bit

    // One design set in one step after a rest at the top, on the worst input for one node. Within 1.0 the
    // kernel of two bands holds nothing back, and their ports do, for more than a thousand frames; the
    // kernel's limits are passed from 12 bands of order 4 and 7 of order 8, the bands at their ports then,
    // and by two bands for an input that fills the format. What is held is the model's, bit for bit, is of
    // its own sign, and is over when the memory has died away.
    //
    // @relation(CAT-CROSSOVER-051, CAT-CROSSOVER-053, CAT-CROSSOVER-054, scope=function)
    TEST(crossover_fixed_limits, AStepFromTheTopPassesTheKernelsLimits) {
        const moves  two   = {4, {crowded_at_the_top(1), {g_low}}, {600}};
        const played small = play<2, 4, redesign::steps>(two, {part::node, 3}, 600, peak_one, 2000);
        say("order 4, 2 bands, a step within 1.0", small);
        EXPECT_NEAR(small.worst, 101.0, 0.1);
        EXPECT_NEAR(small.met.most_joint, 101.0, 0.1);
        EXPECT_NEAR(static_cast<double>(small.met.bands), 1335.0, 3.0);
        EXPECT_EQ(small.met.joints + small.met.states + small.off + small.wrong, 0U);

        const played filled = play<2, 4, redesign::steps>(two, {part::node, 3}, 600, peak_full, 6000);
        say("order 4, 2 bands, a step at 16.0", filled);
        EXPECT_GT(filled.met.joints, 0U);
        EXPECT_NEAR(filled.met.most_joint, 16.0 * 101.0, 2.0);
        EXPECT_EQ(filled.wrong + filled.turned, 0U);

        // The moving form at a length of 0 is the same step, and over 480 frames there is none to hold.
        const played jumped = play<2, 4, redesign::ramps>(two, {part::node, 3}, 600, peak_full, 6000);
        EXPECT_EQ(jumped.met.joints, filled.met.joints);
        EXPECT_EQ(jumped.off, filled.off);
        EXPECT_EQ(jumped.wrong, 0U);
        const played eased = play<2, 4, redesign::ramps>(two, {part::node, 3}, 600, peak_full, 6000, 480);
        say("order 4, 2 bands, 480 frames of ramp at 16.0", eased);
        EXPECT_EQ(eased.met.joints + eased.met.states + eased.off + eased.wrong, 0U);

        const moves  eight = {8, {crowded_at_the_top(1), {g_low}}, {600}};
        const played sharp = play<2, 8, redesign::steps>(eight, {part::node, 7}, 600, peak_one, 4000);
        say("order 8, 2 bands, a step within 1.0", sharp);
        EXPECT_NEAR(sharp.worst, 189.9, 0.1);
        EXPECT_NEAR(static_cast<double>(sharp.met.bands), 2410.0, 5.0);
        EXPECT_EQ(sharp.met.joints + sharp.met.states + sharp.off + sharp.wrong, 0U);

        if constexpr (!emulated) {
            // Over 480 frames, each on the input that is worst for the high band as the ramp ends.
            const played soft = ramped_on_its_worst<2, 4>(two, {part::band, 1}, 479, 480, 2000);
            say("order 4, 2 bands, 480 frames of ramp within 1.0", soft);
            EXPECT_NEAR(soft.worst, 3.10, 0.01);
            EXPECT_EQ(soft.met.bands + soft.met.joints + soft.met.states + soft.off + soft.wrong, 0U);
            const played round = ramped_on_its_worst<2, 8>(eight, {part::band, 1}, 479, 480, 2000);
            say("order 8, 2 bands, 480 frames of ramp within 1.0", round);
            EXPECT_NEAR(round.worst, 4.42, 0.01);
            EXPECT_EQ(round.met.bands + round.met.joints + round.met.states + round.off + round.wrong, 0U);

            const moves  wide = {4, {crowded_at_the_top(11), crowded_at_the_bottom(11, 403308576)}, {1200}};
            const played past = play<12, 4, redesign::steps>(wide, {part::node, 64}, 1201, peak_one, 4000);
            say("order 4, 12 bands, a step within 1.0", past);
            EXPECT_NEAR(past.worst, 1133.5, 0.5);
            EXPECT_GT(past.met.joints, 0U);
            EXPECT_GT(past.met.bands, 0U);
            EXPECT_EQ(past.off + past.wrong + past.turned, 0U); // the bands were at their ports as it was lost
            const played ramped = play<12, 4, redesign::ramps>(wide, {part::node, 64}, 1201, peak_one, 4000, 480);
            say("order 4, 12 bands, 480 frames of ramp within 1.0", ramped);
            EXPECT_EQ(ramped.met.bands + ramped.met.joints + ramped.met.states + ramped.off + ramped.wrong, 0U);

            // Another of 12 bands, over 480 frames on the input that is worst for band 9: just past the port.
            const moves near = {
                4,
                {{2135372480, 2135379100, 2135385719, 2135392339, 2135398959, 2135405579, 2135412198, 2135418818,
                  2135425438, 2135432058, 2135438678},
                 {21083, 21084, 21085, 21087, 21088, 21089, 21090, 21092, 1766903, 2135432058, 2135438678}},
                {1200}};
            const played grazed = ramped_on_its_worst<12, 4>(near, {part::band, 9}, 500, 480, 100);
            say("order 4, 12 bands, another 480 frames of ramp within 1.0", grazed);
            EXPECT_NEAR(grazed.worst, 16.26, 0.01);
            EXPECT_GT(grazed.met.bands, 0U);
            EXPECT_EQ(grazed.met.joints + grazed.met.states + grazed.off + grazed.wrong, 0U);

            const moves  seven = {8, {crowded_at_the_top(6), crowded_at_the_bottom(6, 118297328)}, {1200}};
            const played steep = play<7, 8, redesign::steps>(seven, {part::node, 60}, 1203, peak_one, 4000);
            say("order 8, 7 bands, a step within 1.0", steep);
            EXPECT_NEAR(steep.worst, 1093.9, 0.5);
            EXPECT_GT(steep.met.joints, 0U);
            EXPECT_GT(steep.met.bands, 0U);
            EXPECT_EQ(steep.off + steep.wrong + steep.turned, 0U);

            // And a move of seven bands of order 8 that passes a port over 480 frames, the kernel's limits far.
            const moves  long_way = {8,
                                     {{2135408768, 2135415168, 2135421440, 2135427840, 2135434112, 2135440768},
                                      {21083, 21084, 21085, 21086, 4576640, 2135440768}},
                                     {1200}};
            const played clipped  = ramped_on_its_worst<7, 8>(long_way, {part::band, 5}, 490, 480, 100);
            say("order 8, 7 bands, 480 frames of ramp within 1.0", clipped);
            EXPECT_NEAR(clipped.worst, 19.8, 0.1);
            EXPECT_GT(clipped.met.bands, 0U);
            EXPECT_EQ(clipped.met.joints + clipped.met.states + clipped.off + clipped.wrong, 0U);
        }
    }

    // Four bands of order 8, which one step within 1.0 leaves at about half a joint's limit, given six
    // designs in 22 frames: the memory of one is what the next starts from, and a joint passes its limit.
    //
    // @relation(CAT-CROSSOVER-052, scope=function)
    TEST(crossover_fixed_limits, StepsCloseTogetherAddUp) {
        const wide_gs     top    = {2135427840, 2135434112, 2135440768};
        const std::size_t settle = 800;
        const moves       alone  = {8, {top, {g_low, g_low + 1, g_low + 2}}, {settle}};
        const played      once   = play<4, 8, redesign::steps>(alone, {part::node, 27}, settle, peak_one, 0);
        say("order 8, 4 bands, one step", once);
        EXPECT_NEAR(once.worst, 543.6, 1.0);
        EXPECT_EQ(once.met.joints + once.wrong, 0U);
        const moves  often = {8,
                              {top,
                               {21083, 21084, 1380175232},
                               top,
                               {21083, 21084, 2135440768},
                               {106947496, 106947512, 106947544},
                               {21083, 21084, 2135440768},
                               {58540, 67712, 415439}},
                              {settle + 3, 1, 17, 1, 1, 1, 1}};
        const played added = play<4, 8, redesign::steps>(often, {part::node, 24}, settle + 26, peak_one, 4000);
        say("order 8, 4 bands, six designs in 22 frames", added);
        EXPECT_NEAR(added.worst, 1299.6, 0.5);
        EXPECT_NEAR(static_cast<double>(added.met.joints), 257.0, 3.0);
        EXPECT_GT(added.off, 0U);
        EXPECT_NEAR(static_cast<double>(added.last), 1893.0, 5.0);
        EXPECT_EQ(added.wrong + added.turned, 0U);
    }

    /// The largest value any input within 1.0 makes of a value of a crossover at rest, `frames` frames of
    /// its response.
    double at_rest(std::size_t order, const wide_gs& g, watched what, std::size_t frames) {
        double sum = 0.0;
        for (const double w : weights_at_rest(order, g, what, frames)) {
            sum += std::fabs(w);
        }
        return sum;
    }

    // At rest: within 1.0 nothing clips but the sum of many bands of order 8; at 16.0 a band clips at its
    // port and the sum passes the format at two, and the kernel holds nothing in either.
    //
    // @relation(CAT-CROSSOVER-053, CAT-CROSSOVER-055, CAT-BAND-SUM-006, scope=function)
    TEST(crossover_fixed_limits, AtRestABandAndTheSumCanPassTheFormat) {
        const moves       two    = {4, {{4396234}}, {0}}; // 1 kHz at 48 kHz
        const std::size_t frames = 2000;
        const double      band   = at_rest(4, two.g[0], {part::band, 1}, frames);
        const double      sum    = at_rest(4, two.g[0], {part::sum, 0}, frames);
        std::printf("[ crossover fixed ] at rest, 2 bands of order 4 at 1 kHz: a band to %.2f and the sum to %.2f of "
                    "the input's peak\n",
                    band, sum);
        EXPECT_NEAR(band, 2.63, 0.01);
        EXPECT_NEAR(sum, 3.36, 0.01);
        EXPECT_NEAR(at_rest(8, two.g[0], {part::sum, 0}, frames), 4.26, 0.01);
        const played within = play<2, 4, redesign::steps>(two, {part::band, 1}, frames, peak_one, 100);
        EXPECT_NEAR(within.met.most_band, band, 1e-3);
        EXPECT_EQ(within.met.bands + within.met.joints + within.met.states, 0U);
        const played filled = play<2, 4, redesign::steps>(two, {part::band, 1}, frames, peak_full, 100);
        EXPECT_GT(filled.met.bands, 0U);
        EXPECT_EQ(filled.met.joints + filled.met.states + filled.off + filled.wrong, 0U);
        if constexpr (!emulated) {
            // Ten bands of order 8 whose sum comes to 16.6, played for it.
            const gs_of<10> g =
                filter_of<q4_27, 10, 8>(
                    crossover_spec<q4_27, 10>{{0.0001f, 0.0002610604f, 0.0006129476f, 0.00144129f, 0.003430101f,
                                               0.008093681f, 0.01897324f, 0.04435542f, 0.1059527f}})
                    .g();
            const std::vector<double> weights = weights_at_rest(8, wide_of(g), {part::sum, 0}, 60000);
            rig<crossover<q4_27, 1, 10, 8, redesign::steps>> mine(table_of<8>(g));
            std::vector<std::int32_t>                        in(weights.size());
            double                                           total = 0.0;
            for (std::size_t n = 0; n < in.size(); ++n) {
                in[n] = weights[n] < 0.0 ? -peak_one : peak_one;
                total += std::fabs(weights[n]);
            }
            const std::vector<std::int32_t> out     = mine.run(in);
            std::int64_t                    exact   = 0;
            std::int64_t                    loudest = 0;
            for (std::size_t b = 0; b < 10; ++b) {
                const std::int64_t v = out[(in.size() - 1) * 10 + b];
                exact += v;
                loudest = std::max(loudest, std::abs(v));
            }
            std::printf("[ crossover fixed ] at rest, 10 bands of order 8: the sum to %.2f, played %.2f, the loudest "
                        "band then %.2f\n",
                        total, static_cast<double>(exact) / 134217728.0, static_cast<double>(loudest) / 134217728.0);
            EXPECT_NEAR(total, 16.63, 0.05);
            EXPECT_GT(exact, std::int64_t{format_most});
            EXPECT_LT(static_cast<double>(loudest) / 134217728.0, 2.9);
            EXPECT_EQ((crossover_support::sum_of<10>(out.data() + (in.size() - 1) * 10)), format_most);
        }
    }

    // --- Against double --------------------------------------------------------------------------

    // @relation(CAT-CROSSOVER-056, scope=function)
    TEST(crossover_fixed_limits, ABandIsItsWordsInDoubleRounded) {
        const std::size_t frames = sized<std::size_t>(48000, 1500);
        const auto        check  = [](const char* what, const strayed& got, double sum) {
            std::printf("[ crossover fixed ] over its own words, %s: a band at most %.4f of the last bit off, the sum "
                                        "%.3f\n",
                                what, got.band, got.sum);
            EXPECT_LE(got.band, 0.51) << what;
            EXPECT_GT(got.band, 0.45) << what;
            EXPECT_LE(got.sum, 1.08 * sum) << what; // the most of this noise, and words a last bit away
            EXPECT_GE(got.sum, (emulated ? 0.5 : 0.92) * sum) << what;
        };
        check("2 bands, order 4", from_double<2, 4>({21083}, {60000}, 0, frames), 0.999);
        check("4 bands, order 8, over a ramp",
              from_double<4, 8>(filter_of<q4_27, 4, 8>(layout::wide).g(), filter_of<q4_27, 4, 8>(layout::third).g(),
                                480, frames),
              1.857);
        if constexpr (!emulated) {
            check("10 bands, order 8, over a ramp",
                  from_double<10, 8>(filter_of<q4_27, 10, 8>(layout::wide).g(),
                                     filter_of<q4_27, 10, 8>(layout::low_third).g(), 4800, frames),
                  3.754);
            check("16 bands, order 4",
                  from_double<16, 4>(filter_of<q4_27, 16, 4>(layout::wide).g(),
                                     filter_of<q4_27, 16, 4>(layout::low_third).g(), 0, frames),
                  4.777);
        }
    }

    // The words' own rounding is what is left against the corners' closed form: next to none in the middle
    // of the range, and the most at its top.
    //
    // @relation(CAT-CROSSOVER-056, CAT-CROSSOVER-006, CAT-CROSSOVER-007, scope=function)
    TEST(crossover_fixed_limits, TheBandsAreTheirClosedFormAndSumFlat) {
        flatness met;
        flatness top;
        for (const double hertz : {50.0, 300.0, 1000.0, 5000.0, 15000.0}) {
            met.take(filter_of<q4_27, 3, 4>(layout::third), hertz / rate);
            if constexpr (!emulated) {
                met.take(filter_of<q4_27, 2, 4>(layout::wide), hertz / rate);
                met.take(filter_of<q4_27, 8, 4>(layout::octave), hertz / rate);
                met.take(filter_of<q4_27, 5, 8>(layout::wide), hertz / rate);
                met.take(filter_of<q4_27, 10, 8>(layout::octave), hertz / rate);
            }
        }
        std::printf("[ crossover fixed ] 2 to 10 bands from 40 Hz to 12 kHz: the sum within %.3g dB of the input's "
                    "level, and each band within %.3g of its closed form\n",
                    met.level, met.off);
        EXPECT_LT(met.level, 1e-5);
        EXPECT_LT(met.off, 2e-6);
        top.take(table_of<8>(gs_of<2>{g_high}), 0.49);
        std::printf("[ crossover fixed ] one crossover of order 8 at 0.49 of the rate: the sum within %.3g dB there\n",
                    top.level);
        EXPECT_LT(top.level, 7e-4);
        EXPECT_GT(top.level, 3e-4);
    }

    // @relation(CAT-CROSSOVER-008, scope=function)
    TEST(crossover_fixed_limits, NeighboursAreInPhaseWhereTheyCross) {
        double far = 0.0;
        for (const layout which : {layout::third, layout::wide, layout::octave}) {
            if (!emulated || which == layout::third) {
                far = std::max({far, angle_at_the_crossings<4>(which), angle_at_the_crossings<8>(which)});
            }
        }
        std::printf("[ crossover fixed ] neighbours where they cross, 4 bands: within %.3g degrees\n", far);
        EXPECT_LT(far, 2e-4);
    }

    // @relation(CAT-CROSSOVER-009, scope=function)
    TEST(crossover_fixed_limits, TheSumStaysWithinTheRangeOfTheBandsGains) {
        const double up = std::pow(10.0, 12.0 / 20.0);
        gains_are_the_sums_bounds(4, levels_at_gains<4>(1.0, up), levels_at_gains<4>(0.0, 1.0));
        if constexpr (!emulated) {
            gains_are_the_sums_bounds(8, levels_at_gains<8>(1.0, up), levels_at_gains<8>(0.0, 1.0));
        }
    }

    // The tone that float loses beside a constant.
    //
    // @relation(CAT-CROSSOVER-056, scope=function)
    TEST(crossover_fixed_limits, AQuietLowToneOnAConstantPasses) {
        constexpr std::size_t                           period = 2400; // 20 Hz at 48 kHz
        constexpr double                                quiet  = 1e-6; // -120 dB
        rig<crossover<q4_27, 1, 4, 4, redesign::steps>> mine(
            filter_of<q4_27, 4, 4>(spec_of<q4_27, 4>(std::vector<double>{100.0, 894.427191, 8000.0})));
        const std::size_t settle = sized<std::size_t>(20, 3) * period;
        const std::size_t kept   = sized<std::size_t>(20, 4) * period;
        double            xs = 0.0, xc = 0.0, ys = 0.0, yc = 0.0;
        for (std::size_t n = 0; n < settle + kept; ++n) {
            const double turn =
                2.0 * crossover_support::pi * static_cast<double>(n % period) / static_cast<double>(period);
            const auto                  x = crossover_support::value_of<q4_27>(0.5 + quiet * std::sin(turn));
            std::array<std::int32_t, 4> bands{};
            mine.run(&x, 1, bands.data());
            if (n >= settle) {
                const double y = static_cast<double>(crossover_support::sum_of<4>(bands.data()) - peak_one / 2);
                const double v = static_cast<double>(x - peak_one / 2);
                xs += v * std::sin(turn);
                xc += v * std::cos(turn);
                ys += y * std::sin(turn);
                yc += y * std::cos(turn);
            }
        }
        const double gain = decibels(std::hypot(ys, yc) / std::hypot(xs, xc));
        std::printf("[ crossover fixed ] 20 Hz at -120 dB on a constant of 0.5, 4 bands of order 4: %.4f dB\n", gain);
        EXPECT_NEAR(gain, -0.013, 0.003);
    }

} // namespace
