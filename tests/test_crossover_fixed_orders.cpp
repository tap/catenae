/// @file test_crossover_fixed_orders.cpp
/// @brief The crossover in Q4.27 at orders 12 and 16 (include/catenae/crossover.h,
/// crossover_design.h): what test_crossover_fixed.cpp asks of orders 4 and 8, their pins, and their
/// limits, each played on the input that is worst for it at a peak that holds and at one that does not.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/band_sum.h"
#include "catenae/crossover.h"
#include "catenae/stage.h"
#include "crossover_fixed_checks.h"
#include "crossover_fixed_fingerprints.h"
#include "crossover_fixed_peaks.h"
#include "crossover_fixed_support.h"
#include "crossover_support.h"

namespace {

    using catenae::band_sum;
    using catenae::crossover;
    using catenae::crossover_design;
    using catenae::q4_27;
    using catenae::redesign;
    using catenae::svf_numbers;
    using crossover_fixed_checks::after_the_practical_tail;
    using crossover_fixed_checks::after_the_tail;
    using crossover_fixed_checks::angle_at_the_crossings;
    using crossover_fixed_checks::at_fractions;
    using crossover_fixed_checks::count;
    using crossover_fixed_checks::crowded_at_the_top;
    using crossover_fixed_checks::default_is_made;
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
    using crossover_fixed_checks::narrowed;
    using crossover_fixed_checks::play;
    using crossover_fixed_checks::play_on;
    using crossover_fixed_checks::played;
    using crossover_fixed_checks::say;
    using crossover_fixed_checks::strayed;
    using crossover_fixed_checks::table_of;
    using crossover_fixed_checks::wide_gs;
    using crossover_fixed_checks::words_are_the_requirements;
    using crossover_fixed_support::account;
    using crossover_fixed_support::kernel;
    using crossover_fixed_support::moves;
    using crossover_fixed_support::part;
    using crossover_fixed_support::path_of;
    using crossover_fixed_support::watched;
    using crossover_fixed_support::weights_along;
    using crossover_fixed_support::weights_at_rest;
    using crossover_fixed_support::weights_of;
    using crossover_fixed_support::words_of;
    using crossover_fixed_support::worst_of;
    using crossover_support::crossover_meets_the_contract;
    using crossover_support::emulated;
    using crossover_support::filter_of;
    using crossover_support::fits;
    using crossover_support::layout;
    using crossover_support::name_of;
    using crossover_support::noise_of;
    using crossover_support::rate;
    using crossover_support::rig;
    using crossover_support::sized;
    using crossover_support::spec_of;

    // --- The model -------------------------------------------------------------------------------

    // Both forms of a shape beside the model, sample for sample and their memory after every call, over
    // redesigns, ramps cut short, inputs of every kind and memories a move from the top leaves: all but one
    // of the shapes, and then the most bands a design holds at order 16, hosted alone.
    //
    // @relation(CAT-CROSSOVER-048, CAT-CROSSOVER-049, CAT-CROSSOVER-010, CAT-CROSSOVER-014, scope=function)
    TEST(crossover_fixed_orders, AreTheModelBitForBit) {
        account met{};
        if constexpr (emulated) {
            is_the_model<1, 2, 12>(31, 8, met);
            is_the_model<1, 2, 16>(37, 8, met);
        }
        else {
            is_the_model<1, 2, 12>(31, 150, met);
            is_the_model<2, 4, 12>(41, 60, met);
            is_the_model<1, 7, 12>(43, 40, met); // a subtree a function of its own from here on
            is_the_model<1, 2, 16>(37, 150, met);
            is_the_model<2, 3, 16>(47, 60, met);
            is_the_model<1, 4, 16>(53, 60, met);
        }
        std::printf("[ crossover fixed ] orders 12 and 16, the model: %lu values of memory, %lu joints and %lu bands "
                    "held at their limits\n",
                    count(met.states), count(met.joints), count(met.bands));
        EXPECT_GT(met.states, 0U);
        EXPECT_GT(met.joints, 0U);
        EXPECT_GT(met.bands, 0U);
    }

    // @relation(CAT-CROSSOVER-048, CAT-CROSSOVER-049, scope=function)
    TEST(crossover_fixed_orders, FourteenBandsOfOrder16AreTheModel) {
        if constexpr (!emulated) {
            account met{};
            is_the_model<1, 14, 16>(59, 12, met);
        }
    }

    // --- The pins and the contract ---------------------------------------------------------------

    /// Words from `g` up, each the one before it by `by` sixteenths.
    template <std::size_t Bands>
    gs_of<Bands> spread(std::int64_t g, std::int64_t by) {
        gs_of<Bands> out{};
        for (std::int32_t& word : out) {
            word = static_cast<std::int32_t>(g);
            g    = g * by / 16;
        }
        return out;
    }

    /// One pinned run of a form, FNV-1a-64 of its samples, a sample a step: noise that fills a half of 1.0,
    /// 1,024 frames from reset, a new design after 300, which the moving form ramps to over 400. The
    /// designs are tables of literal words, from 0.03 and 0.05 up, so neither a maths library nor a design's numbers
    /// are in it.
    template <std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form>
    std::uint64_t pinned() {
        const std::vector<std::int32_t>               in   = noise_of<q4_27>(1024 * Ch, 71);
        const std::size_t                             head = 300 * Ch;
        std::vector<std::int32_t>                     out(in.size() * Bands);
        rig<crossover<q4_27, Ch, Bands, Order, Form>> mine(table_of<Order>(spread<Bands>(2013266, 22)));
        mine.run(in.data(), 300, out.data());
        mine.set(table_of<Order>(spread<Bands>(3355443, 23)), 400);
        mine.run(in.data() + head, 724, out.data() + head * Bands);
        std::uint64_t h = 0xCBF29CE484222325ULL;
        for (const std::int32_t v : out) {
            h ^= static_cast<std::uint32_t>(v);
            h *= 0x100000001B3ULL;
        }
        return h;
    }

    /// Both forms of one shape, printed and held to their row.
    template <std::size_t Ch, std::size_t Bands, std::size_t Order>
    void holds_its_pins() {
        namespace pins = catenae_test::crossover_fixed_fingerprints;
        const std::string name =
            "lr" + std::to_string(Order) + "_" + std::to_string(Bands) + "_bands_" + std::to_string(Ch) + "_ch";
        const std::uint64_t steps = pinned<Ch, Bands, Order, redesign::steps>();
        const std::uint64_t ramps = pinned<Ch, Bands, Order, redesign::ramps>();
        std::printf("[ pin crossover fixed ] {\"%s\", 0x%016llxull, 0x%016llxull},\n", name.c_str(),
                    static_cast<unsigned long long>(steps), static_cast<unsigned long long>(ramps));
        std::size_t rows = 0;
        for (const pins::row& r : pins::rows) {
            if (name == r.name) {
                ++rows;
                EXPECT_EQ(steps, r.steps) << name << ", steps";
                EXPECT_EQ(ramps, r.ramps) << name << ", ramps";
            }
        }
        EXPECT_EQ(rows, 1U) << name << " has no pin, or two";
    }

    // @relation(CAT-CROSSOVER-011, CAT-CROSSOVER-048, CAT-CROSSOVER-049, scope=function)
    TEST(crossover_fixed_orders, ItsPinsHold) {
        holds_its_pins<1, 2, 12>();
        holds_its_pins<1, 2, 16>();
        if constexpr (!emulated) {
            holds_its_pins<2, 4, 12>();
            holds_its_pins<1, 7, 12>();
            holds_its_pins<2, 3, 16>();
            holds_its_pins<1, 4, 16>();
            holds_its_pins<1, 14, 16>();
        }
    }

    // Reset from any storage, exact counts, the arrival numbers and any split, over both forms, and over a
    // chain with the sum behind.
    //
    // @relation(CAT-CROSSOVER-002, CAT-BAND-SUM-007, scope=function)
    TEST(crossover_fixed_orders, MeetTheStageContract) {
        crossover_meets_the_contract<crossover<q4_27, 1, 2, 12, redesign::steps>>();
        crossover_meets_the_contract<crossover<q4_27, 1, 2, 16, redesign::ramps>>();
        if constexpr (!emulated) {
            crossover_meets_the_contract<crossover<q4_27, 2, 4, 12, redesign::ramps>>();
            crossover_meets_the_contract<crossover<q4_27, 1, 7, 12, redesign::steps>>();
            crossover_meets_the_contract<crossover<q4_27, 2, 3, 16, redesign::steps>>();
            crossover_meets_the_contract<crossover<q4_27, 1, 4, 16, redesign::ramps>>();
            crossover_support::meets_the_contract(
                catenae::chain(crossover_support::stage_of<crossover<q4_27, 1, 4, 16>>()) | band_sum<q4_27, 1, 4>{},
                false);
        }
    }

    // --- The design ------------------------------------------------------------------------------

    // @relation(CAT-CROSSOVER-DESIGN-027, scope=function)
    TEST(crossover_fixed_orders, TheirWordsAreIntegersOfTheFloatTangent) {
        EXPECT_EQ(crossover_fixed_support::ks_of(12), (wide_gs{129644370, 94906266, 34738104}));
        EXPECT_EQ(crossover_fixed_support::ks_of(16), (wide_gs{131638772, 111597962, 74567374, 26184580}));
        for (const layout which : crossover_support::every_layout) {
            words_are_the_requirements<4, 12>(spec_of<q4_27, 4>(which));
            words_are_the_requirements<4, 16>(spec_of<q4_27, 4>(which));
        }
        words_are_the_requirements<4, 12>(
            {{catenae::svf_min_frequency<float>, 0.25f, catenae::crossover_max_frequency<float>}});
        words_are_the_requirements<4, 16>(
            {{catenae::svf_min_frequency<float>, 0.25f, catenae::crossover_max_frequency<float>}});
    }

    /// A design of three crossovers, whose table is a constant.
    template <std::size_t Order>
    void a_table_is_its_design() {
        const auto     made  = filter_of<q4_27, 4, Order>(layout::wide);
        const auto     again = crossover_design<q4_27, 4, Order>::from_table(made.g(), made.numbers());
        constexpr auto held =
            crossover_design<q4_27, 3, Order>::from_table({21083, 67108864}, svf_numbers{0.0f, 0.0f, 0, 0, 0.0f});
        const auto at_run = table_of<Order>(gs_of<3>{21083, 67108864});
        EXPECT_EQ(again.words(), made.words());
        EXPECT_EQ(again.tail_frames(), made.tail_frames());
        EXPECT_EQ(held.words(), at_run.words());
    }

    // @relation(CAT-CROSSOVER-DESIGN-029, CAT-CROSSOVER-DESIGN-013, scope=function)
    TEST(crossover_fixed_orders, ATableIsItsDesignAndTheMostBandsFit) {
        a_table_is_its_design<12>();
        a_table_is_its_design<16>();
        static_assert(fits<q4_27, 16, 12, redesign::steps>() && fits<q4_27, 16, 12, redesign::ramps>(),
                      "16 bands at order 12");
        static_assert(fits<q4_27, 14, 16, redesign::steps>() && fits<q4_27, 14, 16, redesign::ramps>(),
                      "14 at order 16");
        static_assert(!fits<q4_27, 15, 16, redesign::steps>() && !fits<q4_27, 15, 16, redesign::ramps>(),
                      "and no more");
        default_is_made<16, 12>(4.0f);
        default_is_made<14, 16>(47.0f);
        if constexpr (!emulated) {
            default_is_made<2, 12>(0.0f);
            default_is_made<7, 12>(0.0f);
            default_is_made<2, 16>(0.0f);
            default_is_made<6, 16>(2.0f);
        }
    }

    // --- The tails, the residue, the latency and silence -----------------------------------------

    // @relation(CAT-CROSSOVER-DESIGN-021, scope=function)
    TEST(crossover_fixed_orders, TheirPracticalTailCoversTheDecay) {
        double worst = 0.0;
        for (const layout which : crossover_support::every_layout) {
            worst = std::max(worst, after_the_practical_tail<2, 12>(which));
            worst = std::max(worst, after_the_practical_tail<2, 16>(which));
            if constexpr (!emulated) {
                worst = std::max(worst, after_the_practical_tail<7, 12>(which));
                worst = std::max(worst, after_the_practical_tail<6, 16>(which));
            }
        }
        std::printf("[ crossover fixed ] orders 12 and 16, practical tail: from it on no band is above %.3g of the "
                    "response's peak\n",
                    worst);
        EXPECT_LE(worst, 1e-6);
    }

    // @relation(CAT-CROSSOVER-DESIGN-018, CAT-CROSSOVER-DESIGN-019, scope=function)
    TEST(crossover_fixed_orders, TheirLatencyIsTheClosedFormsDelay) {
        for (const layout which : crossover_support::every_layout) {
            latency_is_the_closed_forms(filter_of<q4_27, 3, 12>(which));
            latency_is_the_closed_forms(filter_of<q4_27, 6, 16>(which));
        }
    }

    // The exact tail and the residue of two bands and of more, and what is left once the one has run from a
    // memory anywhere within what the kernel holds: nothing, where the residue would allow some.
    //
    // @relation(CAT-CROSSOVER-DESIGN-030, CAT-CROSSOVER-DESIGN-031, CAT-CROSSOVER-DESIGN-020, scope=function)
    TEST(crossover_fixed_orders, AfterTheExactTailEveryBandIsZero) {
        const auto bits = [](const auto& design) { return static_cast<double>(design.flush_residue()) * 134217728.0; };
        const auto low_12    = at_fractions<2, 12>({1e-4f});
        const auto low_16    = at_fractions<2, 16>({1e-4f});
        std::int64_t largest = 0;
        const auto   run     = [&largest](const auto& design, std::uint32_t seed) {
            largest = std::max(largest, after_the_tail(design, seed));
        };
        EXPECT_NEAR(static_cast<double>(at_fractions<2, 12>({100.0f / 48000.0f}).tail_frames()), 15417.0, 15.0);
        EXPECT_NEAR(static_cast<double>(low_12.tail_frames()), 321142.0, 321.0);
        EXPECT_NEAR(static_cast<double>(at_fractions<2, 16>({100.0f / 48000.0f}).tail_frames()), 22987.0, 23.0);
        EXPECT_NEAR(static_cast<double>(low_16.tail_frames()), 478958.0, 479.0);
        run(filter_of<q4_27, 2, 12>(layout::wide), 79);
        run(filter_of<q4_27, 2, 16>(layout::wide), 83);
        if constexpr (!emulated) {
            run(filter_of<q4_27, 7, 12>(layout::octave), 89);
            run(filter_of<q4_27, 6, 16>(layout::wide), 97);
            run(low_12, 101);
            run(low_16, 103);
        }
        EXPECT_EQ(largest, 0);
        // What the kernel's roundings may hold a band at, in last bits: 2 and 7 bands of order 12, and 2 and 6 of 16.
        EXPECT_EQ(bits(low_12), 4.0);
        EXPECT_EQ(bits(low_16), 14.0);
        const auto residues = [&bits](layout which) {
            return std::array<double, 4>{bits(filter_of<q4_27, 2, 12>(which)), bits(filter_of<q4_27, 7, 12>(which)),
                                         bits(filter_of<q4_27, 2, 16>(which)), bits(filter_of<q4_27, 6, 16>(which))};
        };
        EXPECT_EQ(residues(layout::octave), (std::array<double, 4>{0.0, 2.0, 1.0, 19.0}));
        EXPECT_EQ(residues(layout::third), (std::array<double, 4>{0.0, 0.0, 0.0, 1.0}));
        EXPECT_EQ(residues(layout::low_third), (std::array<double, 4>{0.0, 16.0, 1.0, 149.0}));
        EXPECT_EQ(residues(layout::wide), (std::array<double, 4>{0.0, 1.0, 0.0, 8.0}));
    }

    // @relation(CAT-CROSSOVER-050, scope=function)
    TEST(crossover_fixed_orders, SilenceComesToZeroHoweverTheCornersMove) {
        double            rises  = 0.0;
        std::int64_t      left   = 0;
        const std::size_t frames = 20000;
        in_silence<crossover<q4_27, 1, 2, 16, redesign::ramps>>(7, 100, frames, rises, left);
        if constexpr (!emulated) {
            in_silence<crossover<q4_27, 1, 7, 12, redesign::steps>>(1, 0, frames, rises, left);
            in_silence<crossover<q4_27, 1, 4, 16, redesign::steps>>(7, 100, frames, rises, left);
        }
        std::printf("[ crossover fixed ] orders 12 and 16, silence: the first section's energy at most %.12f of the "
                    "frame before's, and the bands' integers at most %ld after %lu frames\n",
                    rises, static_cast<long>(left), count(frames));
        EXPECT_LE(rises, 1.0 + 1e-9);
        EXPECT_GT(rises, 0.99);
        EXPECT_EQ(left, 0);
    }

    // --- Moves from the top ----------------------------------------------------------------------

    /// What a move is met to come to: `figure` of the input's peak in `what`, `after` frames past the
    /// design's change, which `ramp_frames` reach.
    struct met_move {
        const char*   name;
        moves         move;
        watched       what;
        std::size_t   after;
        std::uint32_t ramp_frames;
        double        figure;
    };

    /// Such a move on its worst input, at a thousandth under the peak that keeps `what` within its limit,
    /// 16.0 for a band and 1,024 for a node, where nothing of its kind is held, and a thousandth over it,
    /// where one is; and what it then does within 1.0 and in 12,000 frames after.
    template <std::size_t Bands, std::size_t Order, redesign Form>
    played holds_to_its_peak(const met_move& m) {
        moves                         each = {Order, {m.move.g[0]}, {m.move.frames[0]}};
        crossover_fixed_support::ramp law(m.move.g[0]);
        for (std::uint32_t f = 0; f < std::max(m.ramp_frames, std::uint32_t{1}); ++f) {
            each.g.push_back(law.next(m.move.g[1], m.ramp_frames));
            each.frames.push_back(1);
        }
        const std::vector<double> weights = weights_of(each, m.what, m.move.frames[0] + m.after);
        const double              limit   = m.what.what == part::band ? 16.0 : 1024.0;
        const double              holds   = limit / worst_of(weights);
        const auto                at      = [&](double peak, std::size_t silence) {
            return play_on<Bands, Order, Form>(weights, m.move, crossover_support::value_of<q4_27>(peak), silence,
                                                                   m.ramp_frames);
        };
        const auto held  = [&m](const played& p) { return m.what.what == part::band ? p.met.bands : p.met.joints; };
        const auto under = at(0.999 * holds, 0);
        const auto over  = at(1.001 * holds, 0);
        std::printf("[ crossover fixed ] %s: %.2f by its weights, held from a peak of %.4f\n", m.name, under.worst,
                    holds);
        EXPECT_NEAR(under.worst, m.figure, 0.0005 * m.figure) << m.name;
        EXPECT_EQ(held(under), 0U) << m.name;
        EXPECT_GT(held(over), 0U) << m.name;
        EXPECT_EQ(under.wrong + over.wrong + under.turned + over.turned, 0U) << m.name;
        const auto within = at(1.0, 12000);
        say(m.name, within);
        return within;
    }

    // One step from the top at orders 12 and 16, and a ramp of 480 frames, each at a peak that holds and
    // one that does not. A band's port is passed in one step from two bands on; the kernel's limit, for an
    // input within 1.0, from 5 bands of order 12 and 4 of order 16. Over 480 frames nothing is held within
    // 1.0 at 4 bands of order 12 and 3 of 16, and a port is passed with one band more, the kernel holding
    // nothing.
    //
    // @relation(CAT-CROSSOVER-063, scope=function)
    TEST(crossover_fixed_orders, AStepAndARampFromTheTop) {
        constexpr redesign steps  = redesign::steps;
        const met_move     two_12 = {
            "order 12, 2 bands, one step", {12, {{2135434112}, {g_low}}, {1186}}, {part::band, 1}, 0, 0, 279.90};
        const met_move two_16 = {
            "order 16, 2 bands, one step", {16, {{2135427840}, {g_low}}, {1573}}, {part::band, 1}, 0, 0, 369.31};
        // Within 1.0: held at a port alone, held in the kernel as well with a band right all the same, and
        // held nowhere.
        const auto at_its_port = [](const played& p, double frames) {
            EXPECT_NEAR(static_cast<double>(p.met.bands), frames, 0.003 * frames);
            EXPECT_EQ(p.met.joints + p.met.states + p.off + p.wrong, 0U);
        };
        at_its_port(holds_to_its_peak<2, 12, steps>(two_12), 1662.0);
        at_its_port(holds_to_its_peak<2, 16, steps>(two_16), 5214.0);
#if !defined(CATENAE_TEST_EMULATED)
        constexpr redesign ramps     = redesign::ramps;
        const auto         in_a_node = [](const played& p) {
            EXPECT_GT(p.met.joints, 0U);
            EXPECT_EQ(p.met.states + p.off + p.wrong + p.turned, 0U);
        };
        const auto nowhere = [](const played& p) {
            EXPECT_EQ(p.met.bands + p.met.joints + p.met.states + p.off + p.wrong, 0U);
        };
        const wide_gs top_of_3 = {2135434112, 2135440768};
        const wide_gs top_of_4 = {2135427840, 2135434112, 2135440768};
        const wide_gs top_of_5 = {2135421440, 2135427840, 2135434112, 2135440768};
        // The last node of the tree, which the highest band is before its port.
        const auto last_node = [](std::size_t order, std::size_t bands) {
            kernel                    model(order, bands);
            std::vector<std::int32_t> out(bands);
            model.frame(words_of(order, crowded_at_the_top(bands - 1)), 0, out.data());
            return watched{part::node, model.joints.size() - 1};
        };
        met_move five = {"order 12, 5 bands, one step",
                         {12, {top_of_5, {21083, 21084, 21085, 21086}}, {2058}},
                         last_node(12, 5),
                         0,
                         0,
                         1054.27};
        met_move four = {"order 16, 4 bands, one step",
                         {16, {top_of_4, {21083, 21084, 21085}}, {2399}},
                         last_node(16, 4),
                         0,
                         0,
                         1056.76};
        in_a_node(holds_to_its_peak<5, 12, ramps>(five));
        in_a_node(holds_to_its_peak<4, 16, ramps>(four));

        const met_move eased_12 = {"order 12, 4 bands, 480 frames of ramp",
                                   {12, {top_of_4, {21083, 1052401, 1742761472}}, {1784}},
                                   {part::band, 2},
                                   495,
                                   480,
                                   13.94};
        const met_move eased_16 = {"order 16, 3 bands, 480 frames of ramp",
                                   {16, {top_of_3, {21083, 21084}}, {2034}},
                                   {part::band, 2},
                                   497,
                                   480,
                                   12.61};
        nowhere(holds_to_its_peak<4, 12, ramps>(eased_12));
        nowhere(holds_to_its_peak<3, 16, ramps>(eased_16));
        five = {"order 12, 5 bands, 480 frames of ramp", five.move, {part::band, 4}, 479, 480, 18.68};
        four = {"order 16, 4 bands, 480 frames of ramp",
                {16, {top_of_4, {21083, 21085, 21086}}, {2399}},
                {part::band, 3},
                479,
                480,
                20.71};
        at_its_port(holds_to_its_peak<5, 12, ramps>(five), 65.0);
        at_its_port(holds_to_its_peak<4, 16, ramps>(four), 153.0);
#endif
    }

    /// A crossover at rest on the input that is worst for one band, or for the sum, in its last frame.
    struct rested {
        double      value   = 0.0;   ///< what that frame's was, of 1.0: the sum's before it is held
        std::size_t clipped = 0;     ///< how many of every frame's bands stood at an end of the format
        bool        summed  = false; ///< whether `band_sum` gave that frame's sum, held to the format
    };

    /// `weights`' signs at `peak` through the static form, band `watched_band` or, past the last, the sum.
    template <std::size_t Bands, std::size_t Order>
    rested rest_on(const wide_gs& g, const std::vector<double>& weights, std::size_t watched_band, double peak) {
        rig<crossover<q4_27, 1, Bands, Order, redesign::steps>> mine(table_of<Order>(narrowed<Bands>(g)));
        const std::int32_t                                      x = crossover_support::value_of<q4_27>(peak);
        std::array<std::int32_t, 64>                            in{};
        std::array<std::int32_t, 64 * Bands>                    out{};
        std::size_t                                             frames = 0;
        rested                                                  met;
        for (std::size_t at = 0; at < weights.size(); at += frames) {
            frames = std::min(in.size(), weights.size() - at);
            for (std::size_t i = 0; i < frames; ++i) {
                in[i] = weights[at + i] < 0.0 ? -x : x;
            }
            mine.run(in.data(), frames, out.data());
            for (std::size_t i = 0; i < frames * Bands; ++i) {
                met.clipped += out[i] == format_most || out[i] == format_least ? 1U : 0U;
            }
        }
        const std::int32_t* const last  = out.data() + (frames - 1) * Bands;
        std::int64_t              exact = 0;
        for (std::size_t b = 0; b < Bands; ++b) {
            exact += last[b];
        }
        std::int32_t                              held = 0;
        const band_sum<q4_27, 1, Bands>           sum{};
        typename band_sum<q4_27, 1, Bands>::state st{};
        catenae::no_workspace                     ws{};
        sum.run(st, ws, catenae::span<const std::int32_t>(last, Bands), catenae::span<std::int32_t>(&held, 1));
        met.summed = held == std::min(std::max(exact, std::int64_t{format_least}), std::int64_t{format_most});
        met.value  = static_cast<double>(watched_band < Bands ? last[watched_band] : exact) / 134217728.0;
        return met;
    }

    /// One shape at rest whose band, or sum, comes to `figure` of the input's peak: at a thousandth under
    /// the peak that holds no band is held and it is within 16.0, and at a thousandth over, itself within
    /// 1.0, the band is held at the port, or the sum passes the format.
    template <std::size_t Bands, std::size_t Order>
    void passes_at_rest(const wide_gs& g, std::size_t watched_band, double figure) {
        const std::vector<double> weights = weights_along(path_of(Order, g, watched_band));
        const double              worst   = worst_of(weights);
        const double              holds   = 16.0 / worst;
        const bool                a_band  = watched_band < Bands;
        const rested              under   = rest_on<Bands, Order>(g, weights, watched_band, 0.999 * holds);
        const rested              over    = rest_on<Bands, Order>(g, weights, watched_band, 1.001 * holds);
        std::printf(
            "[ crossover fixed ] at rest, %lu bands of order %lu, %s to %.3f of the input's peak in %lu frames: "
            "%.3f at a peak of %.4f and %.3f at %.4f\n",
            count(Bands), count(Order), a_band ? "a band" : "the sum", worst, count(weights.size()), under.value,
            0.999 * holds, over.value, 1.001 * holds);
        EXPECT_NEAR(worst, figure, 0.001 * figure);
        EXPECT_LT(1.001 * holds, 1.0);
        EXPECT_NEAR(under.value, 0.999 * 16.0, 0.002);
        EXPECT_EQ(under.clipped, 0U);
        if (a_band) {
            EXPECT_EQ(over.value, static_cast<double>(format_most) / 134217728.0);
            EXPECT_GT(over.clipped, 0U);
        }
        else {
            EXPECT_NEAR(over.value, 1.001 * 16.0, 0.002);
            EXPECT_EQ(over.clipped, 0U);
        }
        EXPECT_TRUE(under.summed && over.summed);
    }

    // Corners in two crowds, one near the bottom and one at the top, which leave a band and the sum the
    // most: played at the fewest bands of each order a search met to pass, for some 200,000 frames, and at
    // the most bands of order 16, the lower crowd at 0.002 of the rate so that a board can play it.
    //
    // @relation(CAT-CROSSOVER-064, CAT-BAND-SUM-006, scope=function)
    TEST(crossover_fixed_orders, AtRestABandAndTheSumPassThePortWithinOne) {
        const wide_gs parted = {421663,     421664,     421665,     421666,     421667,     421668,    421669,
                                2135408768, 2135415168, 2135421568, 2135427968, 2135434368, 2135440768};
        passes_at_rest<14, 16>(parted, 7, 16.555);
        if constexpr (!emulated) {
            passes_at_rest<14, 16>(parted, 14, 21.549);
            passes_at_rest<12, 12>(
                {21085, 21086, 21087, 21088, 21089, 21090, 2135045888, 2135052160, 2135186048, 2135198720, 2135205120},
                6, 16.075);
            passes_at_rest<9, 16>({21083, 21084, 21086, 21087, 1362310528, 1362313088, 1362315648, 1362318464}, 4,
                                  16.069);
            passes_at_rest<7, 12>({21089, 21090, 150113, 698576, 3244612, 11130515}, 7, 16.700);
            passes_at_rest<6, 16>({21084, 21108, 305435, 1681394, 9740325}, 6, 17.363);
        }
    }

#if !defined(CATENAE_TEST_EMULATED)
    // The largest a search over corners met at each count of bands, each again from its words by the path
    // of the band or of the sum: the table of CAT-CROSSOVER-064, and what CAT-CROSSOVER-055 says of orders
    // 4 and 8. The path's weights are the whole tree's at a shape of each order.
    //
    // @relation(CAT-CROSSOVER-055, CAT-CROSSOVER-064, scope=function)
    TEST(crossover_fixed_orders, TheLargestMetAtRestByCountOfBands) {
        namespace peaks = catenae_test::crossover_fixed_peaks;
        for (const std::size_t order : {std::size_t{4}, std::size_t{8}, std::size_t{12}, std::size_t{16}}) {
            const wide_gs g = {1099511, 17895697, 67108864, 268435456, 536870912, 1073741824};
            for (std::size_t band = 0; band <= g.size() + 1; ++band) {
                const std::vector<double> alone = weights_along(path_of(order, g, band));
                const std::vector<double> whole =
                    weights_at_rest(order, g, {band > g.size() ? part::sum : part::band, band}, alone.size() - 1);
                double far = 0.0;
                for (std::size_t n = 0; n < alone.size(); ++n) {
                    far = std::max(far, std::fabs(alone[n] - whole[n]));
                }
                EXPECT_LT(far, band > g.size() ? 1e-6 : 1e-12) << "order " << order << ", band " << band;
            }
        }
        std::size_t rows = 0;
        for (const peaks::row& r : peaks::rows) {
            const auto    splits = static_cast<std::ptrdiff_t>(r.bands - 1);
            const wide_gs band(r.for_the_band.begin(), r.for_the_band.begin() + splits);
            const wide_gs sum(r.for_the_sum.begin(), r.for_the_sum.begin() + splits);
            const double  a = worst_of(weights_along(path_of(r.order, band, r.loudest)));
            const double  b = worst_of(weights_along(path_of(r.order, sum, r.bands)));
            std::printf("[ crossover fixed ] at rest, order %lu, %2lu bands: band %lu to %.3f, held to a peak of %.3f, "
                        "and the sum to %.3f, to %.3f\n",
                        count(r.order), count(r.bands), count(r.loudest), a, 16.0 / a, b, 16.0 / b);
            EXPECT_NEAR(a, r.band, 0.002);
            EXPECT_NEAR(b, r.sum, 0.002);
            ++rows;
        }
        EXPECT_EQ(rows, 32U); // four of orders 4 and 8, 2 to 16 bands of order 12 and 2 to 14 of 16
    }
#endif

    // --- Against double, and against the closed form ---------------------------------------------

    // The words are double's own of the same integers, so what is left is a rounding a band; and over tones
    // each band is its closed form and the sum is flat, but for what the words' rounding moves a corner.
    //
    // @relation(CAT-CROSSOVER-056, CAT-CROSSOVER-006, CAT-CROSSOVER-007, scope=function)
    TEST(crossover_fixed_orders, ABandIsItsWordsInDoubleRoundedAndTheSumIsFlat) {
        const std::size_t frames = sized<std::size_t>(48000, 1500);
        const auto        beside = [](const char* what, const strayed& got, double sum) {
            std::printf("[ crossover fixed ] over its own words, %s: a band at most %.4f of the last bit off, the sum "
                                      "%.3f\n",
                               what, got.band, got.sum);
            EXPECT_LE(got.band, 0.51) << what;
            EXPECT_GT(got.band, 0.45) << what;
            EXPECT_LE(got.sum, 1.08 * sum) << what; // the most of this noise, and words a last bit away
            EXPECT_GE(got.sum, (emulated ? 0.5 : 0.92) * sum) << what;
        };
        beside("2 bands, order 12", from_double<2, 12>({21083}, {60000}, 0, frames), 0.999);
        if constexpr (!emulated) {
            beside("7 bands, order 12, over a ramp",
                   from_double<7, 12>(filter_of<q4_27, 7, 12>(layout::wide).g(),
                                      filter_of<q4_27, 7, 12>(layout::octave).g(), 4800, frames),
                   2.811);
            beside("14 bands, order 16",
                   from_double<14, 16>(filter_of<q4_27, 14, 16>(layout::wide).g(),
                                       filter_of<q4_27, 14, 16>(layout::low_third).g(), 0, frames),
                   4.378);
        }
        flatness met;
        flatness top_12;
        flatness top_16;
        for (const double hertz : {50.0, 300.0, 1000.0, 5000.0, 15000.0}) {
            if (!emulated || hertz < 100.0) {
                met.take(filter_of<q4_27, 2, 12>(layout::wide), hertz / rate);
                met.take(filter_of<q4_27, 2, 16>(layout::wide), hertz / rate);
            }
            if constexpr (!emulated) {
                met.take(filter_of<q4_27, 7, 12>(layout::octave), hertz / rate);
                met.take(filter_of<q4_27, 10, 12>(layout::wide), hertz / rate);
                met.take(filter_of<q4_27, 6, 16>(layout::wide), hertz / rate);
            }
        }
        top_12.take(table_of<12>(gs_of<2>{g_high}), 0.49);
        top_16.take(table_of<16>(gs_of<2>{g_high}), 0.49);
        std::printf("[ crossover fixed ] orders 12 and 16, 2 to 10 bands: the sum within %.3g dB of the input's level "
                    "and each band within %.3g of its closed form; one crossover at 0.49 of the rate, the sum within "
                    "%.3g and %.3g dB\n",
                    met.level, met.off, top_12.level, top_16.level);
        EXPECT_LT(met.level, 2e-5);
        EXPECT_LT(met.off, 3e-6);
        EXPECT_NEAR(top_12.level, 0.0010, 0.0003);
        EXPECT_NEAR(top_16.level, 0.0015, 0.0004);
    }

    // @relation(CAT-CROSSOVER-008, CAT-CROSSOVER-009, scope=function)
    TEST(crossover_fixed_orders, NeighboursAreInPhaseAndGainsAreTheSumsBounds) {
        if constexpr (!emulated) {
            double angle = 0.0;
            for (const layout which : {layout::third, layout::wide, layout::octave}) {
                angle = std::max({angle, angle_at_the_crossings<12>(which), angle_at_the_crossings<16>(which)});
            }
            std::printf("[ crossover fixed ] orders 12 and 16, neighbours where they cross, 4 bands: within %.3g "
                        "degrees\n",
                        angle);
            EXPECT_LT(angle, 2e-4);
            const double up = std::pow(10.0, 12.0 / 20.0);
            gains_are_the_sums_bounds(12, levels_at_gains<12>(1.0, up), levels_at_gains<12>(0.0, 1.0));
            gains_are_the_sums_bounds(16, levels_at_gains<16>(1.0, up), levels_at_gains<16>(0.0, 1.0));
        }
    }

} // namespace
