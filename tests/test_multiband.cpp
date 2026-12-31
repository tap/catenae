/// @file test_multiband.cpp
/// @brief The multiband: that it is the chain of its three stages, that bands left alone are its
/// crossover's sum bit for bit, what may stand first in it, why it is refused, bands aligned by the
/// caller, a redesign of the crossover and of a band inside it, a constant one, a band's backing, and
/// its pins (include/catenae/multiband.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/band_sum.h"
#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/convert.h"
#include "catenae/crossover.h"
#include "catenae/delay.h"
#include "catenae/delay_line.h"
#include "catenae/each_band.h"
#include "catenae/fir.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "catenae/mix.h"
#include "catenae/multiband.h"
#include "catenae/named.h"
#include "catenae/resample.h"
#include "catenae/splits_into_bands.h"
#include "catenae/stage.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/keyed.h"
#include "catenae_fixtures/stages.h"
#include "crossover_support.h"
#include "each_band_support.h"
#include "multiband_fingerprints.h"
#include "multiband_support.h"
#include "three_bands_tables.h"

namespace {

    using catenae::align;
    using catenae::apply_design;
    using catenae::band_sum;
    using catenae::crossover;
    using catenae::delay;
    using catenae::each_band;
    using catenae::each_band_by_caller;
    using catenae::gain;
    using catenae::multiband;
    using catenae::multiband_by_caller;
    using catenae::multiband_of;
    using catenae::name;
    using catenae::named;
    using catenae::q4_27;
    using catenae::redesign;
    using catenae::splits_into_bands;
    using catenae::operator|;
    using each_band_support::alike;
    using each_band_support::channels;
    using each_band_support::crossed;
    using each_band_support::later;
    using each_band_support::level;
    using each_band_support::noise;
    using each_band_support::run;
    using each_band_support::run_between;
    using each_band_support::run_stage;
    using each_band_support::run_to_the_end;
    using each_band_support::same_bits;
    using each_band_support::splits;
    using multiband_support::plain;
    using multiband_support::shaped;
    using multiband_support::shares;
    using multiband_support::stages_in;

    template <typename S, typename... Stages, std::size_t... B>
    std::vector<S> by_hand(const std::vector<S>& bands, std::size_t ch, std::index_sequence<B...>,
                           const Stages&... stages) {
        constexpr std::size_t             n    = sizeof...(Stages);
        const std::vector<std::vector<S>> each = {run_stage(stages, channels(bands, n * ch, ch * B, ch), 500)...};
        std::vector<S>                    sum  = each[0];
        for (std::size_t i = 1; i < n; ++i) {
            for (std::size_t k = 0; k < sum.size(); ++k) {
                sum[k] += each[i][k];
            }
        }
        return sum;
    }

    /// The bands of a crossover's output, of `ch` channels each, through a stage each, run alone, and their
    /// sum from the lowest up: what a multiband of those stages is.
    template <typename S, typename... Stages>
    std::vector<S> by_hand(const std::vector<S>& bands, std::size_t ch, const Stages&... stages) {
        return by_hand(bands, ch, std::index_sequence_for<Stages...>{}, stages...);
    }

    // --- What it is ------------------------------------------------------------------------------

    // The alias, the maker and the chain written by hand are one type, which `|` flattens into another.
    //
    // @relation(CAT-MULTIBAND-001, scope=function)
    TEST(multiband, IsTheChainOfItsThreeStages) {
        using split    = crossover<float, 2, 3, 4, redesign::steps>;
        using trim     = gain<float, 2>;
        using late     = delay<float, 2, 7>;
        using bands    = each_band<trim, late, trim>;
        const auto x   = crossed<split>();
        const auto g   = level<float, 2>(0.5);
        const auto h   = level<float, 2>(-2.0);
        const auto d   = late{};
        const auto mb  = multiband_of(x, g, d, h);
        const auto out = x | each_band{g, d, h} | band_sum<float, 2, 3>{};
        using made     = plain<decltype(mb)>;
        static_assert(std::is_same<made, catenae::chain<split, bands, band_sum<float, 2, 3>>>::value, "the chain");
        static_assert(std::is_same<made, multiband<split, trim, late, trim>>::value, "which the alias names");
        static_assert(std::is_same<made, plain<decltype(out)>>::value, "as it is written out");
        static_assert(stages_in<plain<decltype(g | mb | g)>> == 5, "flattened");
        static_assert(std::is_same<made::input_port, split::input_port>::value
                          && std::is_same<made::output_port, split::input_port>::value,
                      "the crossover's input port, in and out");
        const std::vector<float> in = noise<float>(900, 2);
        const std::vector<float> want =
            by_hand(run_stage(x, in, 900), 2, g | delay<float, 2, 7>{}, d, h | delay<float, 2, 7>{});
        EXPECT_TRUE(same_bits(run(mb, in, 77), want)) << "each band's own stage, the two that are early held back";
        EXPECT_TRUE(same_bits(run(out, in, 900), want));
    }

    // Its latency is the crossover's and the latest band's, its tail the crossover's and the longest band's.
    // A stage 48 frames late in one band is the multiband of bands left alone, 48 frames later.
    //
    // @relation(CAT-MULTIBAND-001, scope=function)
    TEST(multiband, ItsNumbersAreTheChains) {
        const auto x  = crossed<crossover<float, 1, 3>>(200.0, 20.0);
        const auto u  = level<float, 1>(1.0);
        const auto mb = multiband_of(x, u, delay<float, 1, 48>{}, u);
        static_assert(!decltype(multiband_of(x, u, u, u))::has_exact_latency, "a crossover's is not exact");
        EXPECT_EQ(mb.latency().nominal, x.latency().nominal + 48.0f);
        EXPECT_EQ(mb.latency().deviation, x.latency().deviation);
        EXPECT_EQ(mb.tail_frames(), x.tail_frames() + 48);
        EXPECT_EQ(mb.practical_tail_frames(), x.practical_tail_frames() + 48);
        EXPECT_EQ(crossover_support::residue_of(mb.flush_residue()), crossover_support::residue_of(x.flush_residue()));
        const std::vector<float> in = noise<float>(700, 1);
        EXPECT_TRUE(same_bits(run(mb, in, 64), later(run(alike(x, u), in, 64), 1, 48)));
        // A band that rings a frame past its own latency, and waits 47 frames, ends a frame after the latest.
        using three     = catenae::fir<float, 1, 3>;
        const auto ring = three{three::design_type::from_table({0.25f, 0.5f, 0.25f})};
        EXPECT_EQ(multiband_of(x, u, delay<float, 1, 48>{}, ring).tail_frames(), x.tail_frames() + 49);
    }

    // Bands that change the rate, by one ratio: the output is the bands' ratio's.
    //
    // @relation(CAT-MULTIBAND-001, scope=function)
    TEST(multiband, ItsBandsMayRaiseTheRate) {
        using split   = crossover<float, 2, 2, 4, redesign::steps>;
        const auto x  = crossed<split>(1000.0);
        const auto up = catenae::up2<float, 2>{};
        const auto mb = multiband_of(x, up, up);
        using made    = plain<decltype(mb)>;
        static_assert(made::rate_ratio == catenae::ratio{2, 1}, "two frames out for each in");
        static_assert(std::is_same<made::output_port, catenae::port<float, 2>>::value, "of the same port");
        const std::vector<float> in  = noise<float>(400, 2);
        const std::vector<float> got = run(mb, in, 33);
        EXPECT_EQ(got.size(), 2 * in.size());
        EXPECT_TRUE(same_bits(got, by_hand(run_stage(x, in, 400), 2, up, up)));
    }

    // Recombining is optional: without the sum the bands leave side by side.
    //
    // @relation(CAT-MULTIBAND-001, scope=function)
    TEST(multiband, WithoutTheSumTheBandsLeaveSideBySide) {
        const auto x     = crossed<crossover<float, 2, 3>>();
        const auto apart = x | each_band{level<float, 2>(0.5), level<float, 2>(1.0), level<float, 2>(2.0)};
        static_assert(std::is_same<plain<decltype(apart)>::output_port, catenae::port<float, 6>>::value,
                      "3 bands of 2");
        const std::vector<float> in   = noise<float>(500, 2);
        const std::vector<float> bare = run_stage(x, in, 500);
        const std::vector<float> out  = run(apart, in, 61);
        EXPECT_TRUE(same_bits(channels(out, 6, 0, 2), run_stage(level<float, 2>(0.5), channels(bare, 6, 0, 2), 500)));
        EXPECT_TRUE(same_bits(channels(out, 6, 2, 2), channels(bare, 6, 2, 2)));
        EXPECT_TRUE(same_bits(channels(out, 6, 4, 2), run_stage(level<float, 2>(2.0), channels(bare, 6, 4, 2), 500)));
    }

    // --- Bands left alone ------------------------------------------------------------------------

    /// Bands left alone against the crossover and the sum alone, by calls of two splits and then through a
    /// flush, from storage of any bytes.
    template <typename Split>
    void left_alone() {
        using form              = crossover_support::shape_of<Split>;
        using value             = typename form::sample;
        constexpr std::size_t n = form::bands;
        SCOPED_TRACE(::testing::Message() << crossover_support::name_of<typename form::format>() << ", "
                                          << crossover_support::name_of(form::form) << ", " << n << " bands of "
                                          << form::ch << ", order " << form::order);
        const auto               x    = crossed<Split>();
        const auto               mb   = alike(x, level<typename form::format, form::ch>(1.0));
        const auto               sum  = x | band_sum<typename form::format, form::ch, n>{};
        const std::vector<value> in   = noise<value>(crossover_support::sized<std::size_t>(1500, 400), form::ch);
        const std::vector<value> want = run(sum, in, in.size());
        EXPECT_TRUE(same_bits(run(mb, in, 83), want));
        EXPECT_TRUE(same_bits(run(mb, in, 1), want));
        if constexpr (!crossover_support::emulated) { // a crossover's flush is its exact tail, thousands of frames
            const std::vector<value> flushed = run_to_the_end(mb, in, 5, 200);
            EXPECT_GT(flushed.size(), want.size());
            EXPECT_TRUE(same_bits(flushed, run_to_the_end(sum, in, 6, 37)));
        }
    }

    template <std::size_t Bands>
    void left_alone_at() {
        left_alone<crossover<float, 2, Bands, 4, redesign::ramps>>();
        left_alone<crossover<double, 1, Bands, 4, redesign::steps>>();
        if constexpr (!crossover_support::emulated) { // a board's image holds the code of each
            left_alone<crossover<float, 2, Bands, 4, redesign::steps>>();
            left_alone<crossover<double, 1, Bands, 4, redesign::ramps>>();
            left_alone<crossover<float, 1, Bands, 8, redesign::steps>>();
            left_alone<crossover<float, 1, Bands, 8, redesign::ramps>>();
            left_alone<crossover<double, 2, Bands, 8, redesign::steps>>();
        }
    }

    // @relation(CAT-MULTIBAND-002, scope=function)
    TEST(multiband, BandsLeftAloneAreTheCrossoversSumBitForBit) {
        left_alone_at<2>();
        left_alone_at<3>();
        left_alone_at<4>();
        left_alone_at<5>();
        left_alone_at<8>();
        left_alone<crossover<float, 1, 3, 8, redesign::ramps>>();
        left_alone<crossover<q4_27, 2, 3, 4, redesign::ramps>>();
        if constexpr (!crossover_support::emulated) {
            left_alone<crossover<q4_27, 1, 2, 8, redesign::steps>>();
            left_alone<crossover<q4_27, 2, 6, 8, redesign::ramps>>();
            // An odd order, and one whose high side is inverted.
            left_alone<crossover<float, 2, 3, 3, redesign::ramps>>();
            left_alone<crossover<double, 1, 4, 2, redesign::steps>>();
        }
    }

    // --- What may stand first --------------------------------------------------------------------

    // A crossover, one with a name, and a splitter from outside the library that says it splits: the count of
    // stages and the sum are the count it says.
    //
    // @relation(CAT-MULTIBAND-003, scope=function)
    TEST(multiband, AnyStageThatSaysItSplitsMayStandFirst) {
        struct divide;
        using trim = gain<float, 2>;
        static_assert(std::is_same<multiband<shares<2>, trim, trim>,
                                   catenae::chain<shares<2>, each_band<trim, trim>, band_sum<float, 2, 2>>>::value,
                      "an outside one, the chain written out");
        using cross = named<divide, crossover<float, 2, 5>>;
        static_assert(splits_into_bands<cross>::value == 5, "one with a name");
        static_assert(
            std::is_same<multiband<cross, trim, trim, trim, trim, trim>,
                         catenae::chain<cross, each_band<trim, trim, trim, trim, trim>, band_sum<float, 2, 5>>>::value,
            "of its stage's bands");
        const auto               a    = level<float, 2>(0.5);
        const auto               b    = level<float, 2>(-3.0);
        const std::vector<float> in   = noise<float>(100, 2);
        std::vector<float>       want = in;
        for (float& v : want) {
            const float low = 0.25f * v;
            v               = low * 0.5f + (v - low) * -3.0f;
        }
        EXPECT_TRUE(same_bits(run(multiband_of(shares<2>{}, a, b), in, 33), want));
        EXPECT_TRUE(same_bits(run(multiband_of(name<divide>(shares<2>{}), a, b), in, 100), want));
    }

    // What says nothing, and what says a count its widths do not have, may not: among them stages that have
    // the widths of one, and a chain that ends in a crossover.
    //
    // @relation(CAT-MULTIBAND-003, CAT-MULTIBAND-004, scope=function)
    TEST(multiband, NothingElseMay) {
        using catenae::detail::multiband_refusal;
        using catenae::detail::refusal_of;
        using trim             = gain<float, 2>;
        constexpr auto as_type = align::by_type;
        constexpr auto as_call = align::by_caller;
        constexpr auto why     = multiband_refusal::crossover;
        using copy             = catenae::mix<float, 1, 2>;
        using tripled          = catenae::mix<float, 2, 6>;
        static_assert(refusal_of<as_type, trim, trim>() == why, "a stage that splits nothing");
        static_assert(refusal_of<as_type, tripled, trim, trim, trim>() == why, "of a splitter's widths");
        static_assert(refusal_of<as_type, each_band<copy, copy>, trim, trim>() == why, "two stages side by side");
        static_assert(refusal_of<as_type, catenae::chain<trim, crossover<float, 2, 2>>, trim, trim>() == why,
                      "a chain that ends in a crossover");
        static_assert(refusal_of<as_type, multiband_support::boaster, trim, trim>() == why, "widths of another count");
        static_assert(refusal_of<as_type, multiband_support::of_spectra, trim, trim>() == why, "of spectra");
        static_assert(refusal_of<as_type, int, trim, trim>() == why, "no stage");
        static_assert(refusal_of<as_call, trim, trim>() == why, "by the caller too");
        // What the sum behind the bands would not take: bands of another layout, one band, bands of another
        // format than the input's, and a fixed-point format.
        using catenae::q31;
        using multiband_support::claims;
        using stereo = catenae::port<float, 2>;
        using planar = catenae::port<float, 4, catenae::layout::planar>;
        static_assert(refusal_of<as_type, claims<stereo, catenae::port<float, 4>, 2>, trim, trim>()
                          == multiband_refusal::none,
                      "the claim that is good");
        static_assert(refusal_of<as_type, claims<stereo, planar, 2>, trim, trim>() == why, "planar bands");
        static_assert(refusal_of<as_type, claims<stereo, stereo, 1>, trim>() == why, "one band");
        static_assert(refusal_of<as_type, claims<stereo, catenae::port<double, 4>, 2>, trim, trim>() == why,
                      "two formats");
        static_assert(
            refusal_of<as_type, claims<catenae::port<q31, 2>, catenae::port<q31, 4>, 2>, gain<q31, 2>, gain<q31, 2>>()
                == why,
            "fixed point");
        static_assert(refusal_of<as_type, shares<2>, trim, trim>() == multiband_refusal::none, "one that may");
    }

    // --- Why one is refused ----------------------------------------------------------------------

    /// Why three bands behind a stereo crossover are refused, asked of the alias's and the maker's own words.
    template <align Align, typename... Stages>
    constexpr catenae::detail::multiband_refusal why_refused() {
        return catenae::detail::refusal_of<Align, crossover<float, 2, 3, 4, redesign::steps>, Stages...>();
    }

    // Thirteen reasons, asked in order: each pair here has one reason and the next beside it, and the first is
    // the one given, whichever band has it. The messages are the compile-fail cases' to read.
    //
    // @relation(CAT-MULTIBAND-004, CAT-MULTIBAND-005, scope=function)
    TEST(multiband, IsRefusedForTheFirstReasonThatApplies) {
        using why             = catenae::detail::multiband_refusal;
        using trim            = gain<float, 2>;
        using keyed           = catenae_fixtures::added<float, 2, 1>;
        using controlled      = catenae_fixtures::two_controls<2>;
        using reads_mono      = catenae::mix<float, 1, 2>;
        using writes_mono     = catenae::mix<float, 2, 1>;
        using writes_q31      = catenae::convert<float, catenae::q31, 2>;
        using reads_q31       = catenae::convert<catenae::q31, float, 2>;
        using writes_planar   = catenae::deinterleave<float, 2>;
        using reads_planar    = catenae::interleave<float, 2>;
        using doubled         = catenae::up2<float, 2>;
        using bursts          = catenae_fixtures::segmented_stage<2, 16>;
        using not_exact       = catenae::biquad<float, 2>;
        using of_half_a_frame = catenae::fir<float, 2, 32>;
        constexpr align as_ty = align::by_type;
        constexpr align as_ca = align::by_caller;
        using split           = crossover<float, 2, 3, 4, redesign::steps>;
        static_assert(catenae::detail::refusal_of<as_ty, trim, trim, trim>() == why::crossover, "before the count");
        static_assert(why_refused<as_ty, trim, int>() == why::count, "one too few, before what is no stage");
        static_assert(why_refused<as_ty, trim, trim, trim, trim>() == why::count, "one too many");
        static_assert(why_refused<as_ty>() == why::count, "none");
        static_assert(why_refused<as_ty, keyed, trim, int>() == why::stage, "before a key");
        static_assert(why_refused<as_ty, controlled, trim, keyed>() == why::key, "before a control");
        static_assert(why_refused<as_ty, reads_mono, controlled, trim>() == why::control, "before the widths");
        static_assert(why_refused<as_ty, writes_mono, trim, reads_mono>() == why::reads, "in before out");
        static_assert(why_refused<as_ty, writes_q31, trim, writes_mono>() == why::writes, "before the format");
        static_assert(why_refused<as_ty, writes_planar, trim, writes_q31>() == why::format, "before the layout");
        static_assert(why_refused<as_ty, trim, reads_q31, trim>() == why::format, "read or written");
        static_assert(why_refused<as_ty, doubled, trim, writes_planar>() == why::layout, "before the ratio");
        static_assert(why_refused<as_ty, trim, reads_planar, trim>() == why::layout, "read or written");
        static_assert(why_refused<as_ty, bursts, trim, doubled>() == why::ratio, "before a bursting band");
        static_assert(why_refused<as_ty, doubled, trim, trim>() == why::ratio, "whichever is the other");
        static_assert(why_refused<as_ty, not_exact, trim, bursts>() == why::bursts, "before the latencies");
        static_assert(why_refused<as_ty, of_half_a_frame, trim, not_exact>() == why::latency, "not exact first");
        static_assert(why_refused<as_ty, trim, of_half_a_frame, trim>() == why::fraction, "then a fraction");
        static_assert(why_refused<as_ty, trim, delay<float, 2, 9>, trim>() == why::none, "and none");
        static_assert(why_refused<as_ty, trim, each_band_support::written_unreduced<2>, trim>() == why::none,
                      "8/2 frames are 4");
        // By the caller all but the last two, which it is for.
        static_assert(why_refused<as_ca, trim, trim>() == why::count
                          && why_refused<as_ca, trim, int, trim>() == why::stage
                          && why_refused<as_ca, trim, keyed, trim>() == why::key
                          && why_refused<as_ca, trim, controlled, trim>() == why::control
                          && why_refused<as_ca, trim, reads_mono, trim>() == why::reads
                          && why_refused<as_ca, trim, writes_mono, trim>() == why::writes
                          && why_refused<as_ca, trim, writes_q31, trim>() == why::format
                          && why_refused<as_ca, trim, writes_planar, trim>() == why::layout
                          && why_refused<as_ca, trim, doubled, trim>() == why::ratio
                          && why_refused<as_ca, trim, bursts, trim>() == why::bursts,
                      "by the caller too");
        static_assert(why_refused<as_ca, trim, not_exact, of_half_a_frame>() == why::none, "what the caller aligns");
        // The maker is refused where the alias is: what it returns then is no chain.
        using refused = catenae::detail::refused_multiband;
        static_assert(std::is_same<decltype(multiband_of(std::declval<split>(), std::declval<trim>())), refused>::value,
                      "too few");
        static_assert(std::is_same<decltype(multiband_of(std::declval<split>(), std::declval<trim>(),
                                                         std::declval<not_exact>(), std::declval<trim>())),
                                   refused>::value,
                      "a filter aligned by type");
    }

    // --- Aligned by the caller -------------------------------------------------------------------

    // A band whose latency is not exact, and one of half a frame, are the caller's to align: nothing waits,
    // and the holder's latency is then the latest nominal.
    //
    // @relation(CAT-MULTIBAND-006, scope=function)
    TEST(multiband, BandsOfNoExactLatencyAreAlignedByTheCaller) {
        using split     = crossover<float, 1, 3>;
        using half      = catenae::fir<float, 1, 4>;
        const auto x    = crossed<split>();
        const auto bell = catenae::biquad<float, 1>::from_spec(catenae::biquad_spec{}.with_frequency(0.01)).value();
        const auto even = half{half::design_type::from_table({0.125f, 0.375f, 0.375f, 0.125f})};
        const auto u    = level<float, 1>(1.0);
        const auto mb   = multiband_of<align::by_caller>(x, bell, u, even);
        const auto out  = x | each_band_by_caller{bell, u, even} | band_sum<float, 1, 3>{};
        using made      = plain<decltype(mb)>;
        static_assert(std::is_same<made, plain<decltype(out)>>::value, "as it is written out");
        static_assert(
            std::is_same<made, multiband_by_caller<split, plain<decltype(bell)>, gain<float, 1>, half>>::value,
            "which the alias names");
        const std::vector<float> in   = noise<float>(600, 1);
        const std::vector<float> want = by_hand(run_stage(x, in, 600), 1, bell, u, even);
        EXPECT_TRUE(same_bits(run(mb, in, 59), want));
        EXPECT_EQ(mb.stage<1>().latency().nominal, bell.latency().nominal > 1.5f ? bell.latency().nominal : 1.5f);
        // Bands of exact latencies are not aligned either, where the caller says so.
        const auto               d     = delay<float, 1, 9>{};
        const std::vector<float> loose = by_hand(run_stage(x, in, 600), 1, u, d, u);
        EXPECT_TRUE(same_bits(run(multiband_of<align::by_caller>(x, u, d, u), in, 59), loose));
        EXPECT_FALSE(same_bits(run(multiband_of(x, u, d, u), in, 59), loose));
    }

    // --- Redesigned between calls ----------------------------------------------------------------

    /// A redesign of the crossover inside a multiband of bands left alone after 500 frames, which is the
    /// redesign of the crossover alone: in steps from the next call, in ramps over its length.
    template <redesign Form, typename Change>
    void redesigned(Change change) {
        using split                 = crossover<float, 2, 3, 4, Form>;
        const auto               x  = crossed<split>(120.0, 8.0);
        const auto               s  = x | band_sum<float, 2, 3>{};
        const std::vector<float> in = noise<float>(2000, 2);
        const auto               at = [&](auto& c, std::size_t frame) {
            if (frame == 500) {
                change(c);
            }
        };
        const std::vector<float> got = run_between(alike(x, level<float, 2>(1.0)), in, 100, at);
        EXPECT_TRUE(same_bits(got, run_between(s, in, 100, at)));
        const std::vector<float> never = run(s, in, 100);
        EXPECT_FALSE(same_bits(got, never));
        EXPECT_TRUE(std::equal(got.begin(), got.begin() + 1000, never.begin())) << "the 500 frames before it";
    }

    // One hop: by its place, by its type and through the stage.
    //
    // @relation(CAT-MULTIBAND-007, scope=function)
    TEST(multiband, ItsCrossoverIsRedesignedInOneHop) {
        using stepped = crossover<float, 2, 3, 4, redesign::steps>;
        using ramped  = crossover<float, 2, 3, 4, redesign::ramps>;
        const auto to = splits<float, 3>(300.0, 12.0);
        redesigned<redesign::steps>([&](auto& c) { apply_design<0>(c, stepped::design_type::from_spec(to).value()); });
        redesigned<redesign::ramps>(
            [&](auto& c) { apply_design<ramped>(c, ramped::design_type::from_spec(to, 480).value()); });
        redesigned<redesign::ramps>([&](auto& c) {
            auto& split = catenae::stage<ramped>(c);
            split.set_design(split.design().with_ramp_frames(64));
            apply_design<0>(c, ramped::design_type::from_spec(to, 64).value());
        });
    }

    // Three stages of one type, each found by its name: the chain's hop to the holder and the holder's to the
    // band. A design set in one band is heard there alone.
    //
    // @relation(CAT-MULTIBAND-007, scope=function)
    TEST(multiband, ABandIsRedesignedInTwoHops) {
        struct low;
        struct mid;
        struct high;
        const auto x    = crossed<crossover<float, 2, 3>>();
        const auto unit = level<float, 2>(1.0);
        auto       mb   = multiband_of(x, name<low>(unit), name<mid>(unit), name<high>(unit));
        apply_design<mid>(catenae::stage<1>(mb), unit.design().with_level(0.25f));
        catenae::stage<high>(catenae::stage<1>(mb)).set_design(unit.design().with_level(0.0f));
        const std::vector<float> in = noise<float>(700, 2);
        EXPECT_TRUE(same_bits(run(mb, in, 64),
                              run(multiband_of(x, unit, level<float, 2>(0.25), level<float, 2>(0.0)), in, 64)));
        // What stands before the bands is the crossover, and a band's state is read by the same two hops.
        using chain_t = decltype(mb);
        using bands_t = plain<decltype(catenae::stage<1>(mb))>;
        EXPECT_EQ(mb.latency_before<bands_t>().nominal, x.latency().nominal);
        chain_t::state st{};
        mb.reset(st);
        const auto& holder = chain_t::stage_state<1>(st);
        EXPECT_EQ(&bands_t::stage_state<mid>(holder), &bands_t::stage_state<1>(holder));
    }

    // The header's lines: a crossover found by its name in one hop, a band in two.
    //
    // @relation(CAT-MULTIBAND-007, scope=function)
    TEST(multiband, TheHeadersExampleRuns) {
        struct split;
        struct low;
        struct mid;
        struct high;
        using cross        = crossover<float, 2, 3, 4, redesign::steps>;
        const auto spec    = splits<float, 3>(120.0, 8.0);
        const auto wider   = cross::design_type::from_spec(splits<float, 3>(80.0, 20.0)).value();
        const auto comp    = level<float, 2>(1.0);
        const auto gentler = level<float, 2>(0.5).design();

        const auto x  = cross::from_spec(spec).value();
        auto       mb = multiband_of(name<split>(x), name<low>(comp), name<mid>(comp), name<high>(comp));
        apply_design<split>(mb, wider);
        apply_design<low>(catenae::stage<1>(mb), gentler);

        const std::vector<float> in   = noise<float>(700, 2);
        const auto               want = multiband_of(cross{wider}, level<float, 2>(0.5), comp, comp);
        EXPECT_TRUE(same_bits(run(mb, in, 64), run(want, in, 700)));
        EXPECT_FALSE(same_bits(run(mb, in, 64), run(multiband_of(x, comp, comp, comp), in, 700)));
    }

    // In a longer chain a multiband's stages flatten and `stage<1>` is another: with two in one chain the
    // crossovers and the holders are found by their types, and a name on a multiband keeps it one stage.
    //
    // @relation(CAT-MULTIBAND-007, scope=function)
    TEST(multiband, InALongerChainByTypeOrAsANamedStage) {
        struct voice;
        struct music;
        struct low;
        struct high;
        struct deep;
        using split      = crossover<float, 1, 2, 4, redesign::steps>;
        const auto x     = crossed<split>(1000.0);
        const auto moved = split::design_type::from_spec(splits<float, 2>(3000.0, 2.0)).value();
        const auto still = level<float, 1>(1.0);
        const auto half  = still.design().with_level(0.5f);
        const auto one   = multiband_of(x, name<low>(still), name<high>(still));
        const auto in    = noise<float>(400, 1);

        // Each named: one stage of the chain, its crossover and its bands reached inside it.
        auto both = name<voice>(one) | name<music>(one);
        static_assert(stages_in<decltype(both)> == 2, "each is one stage");
        apply_design<low>(catenae::stage<1>(catenae::stage<music>(both)), half);
        apply_design<split>(catenae::stage<voice>(both), moved);
        const auto want = multiband_of(split{moved}, still, still) | multiband_of(x, level<float, 1>(0.5), still);
        EXPECT_TRUE(same_bits(run(both, in, 64), run(want, in, 64)));

        // Flattened: the second one's holder by its type, and its crossover by a name.
        struct second_split;
        const auto second = multiband_of(name<second_split>(x), name<deep>(still), name<high>(still));
        using holder      = plain<decltype(second.stage<1>())>;
        auto flat         = still | one | second;
        static_assert(stages_in<decltype(flat)> == 7, "flattened");
        apply_design<deep>(catenae::stage<holder>(flat), half);
        apply_design<split>(flat, moved);
        EXPECT_TRUE(same_bits(run(flat, in, 64), run(want, in, 64)));
        EXPECT_EQ(catenae::stage<second_split>(flat).design().g(), x.design().g());
    }

    // --- A constant ------------------------------------------------------------------------------

    // Its crossover a table and its bands constants, so nothing of it runs a designer.
    //
    // @relation(CAT-MULTIBAND-007, scope=function)
    TEST(multiband, AStaticOneIsAConstant) {
        using split               = crossover<float, 2, 3, 4, redesign::steps>;
        static constexpr auto rom = multiband_of(split{example::three_bands_design}, gain<float, 2>{0.5f, 0},
                                                 gain<float, 2>{1.0f, 0}, gain<float, 2>{2.0f, 0});
        static_assert(rom.stage<1>().stage<2>().design().level > 1.0f, "read in a constant expression");
        const std::vector<float> in    = noise<float>(300, 2);
        const std::vector<float> bands = run_stage(split{example::three_bands_design}, in, 300);
        EXPECT_TRUE(same_bits(run(rom, in, 300),
                              by_hand(bands, 2, level<float, 2>(0.5), level<float, 2>(1.0), level<float, 2>(2.0))));
    }

    // One that ramps, its length written with its table: given another table by `apply_design` it is the
    // crossover's own ramp of that length and not a jump.
    //
    // @relation(CAT-MULTIBAND-007, scope=function)
    TEST(multiband, ARampingOneIsAConstantOfTheLengthWritten) {
        using split             = crossover<float, 2, 3>;
        using design            = split::design_type;
        static constexpr auto x = split{example::three_bands_ramped};
        static constexpr auto rom =
            multiband_of(x, gain<float, 2>{1.0f, 0}, gain<float, 2>{1.0f, 0}, gain<float, 2>{1.0f, 0});
        static_assert(rom.stage<0>().design().ramp_frames == 480, "read in a constant expression");
        const std::vector<float> in    = noise<float>(2000, 2);
        const auto               moved = [](std::uint32_t frames) {
            return [frames](auto& c, std::size_t frame) {
                if (frame == 500) {
                    apply_design<0>(c, design::from_table({0.03f, 0.5f}, example::three_bands_numbers, frames));
                }
            };
        };
        const std::vector<float> got = run_between(rom, in, 100, moved(480));
        EXPECT_TRUE(same_bits(got, run_between(x | band_sum<float, 2, 3>{}, in, 100, moved(480))));
        EXPECT_FALSE(same_bits(got, run_between(rom, in, 100, moved(0))));
        EXPECT_FALSE(same_bits(got, run(rom, in, 100)));
    }

    // --- A band's backing ------------------------------------------------------------------------

    // A delay line in each of two bands over the caller's storage, given at the chain's reset in either
    // order, is that delay alone on its band.
    //
    // @relation(CAT-MULTIBAND-001, CAT-MULTIBAND-006, scope=function)
    TEST(multiband, CarriesItsBandsBackings) {
        struct low;
        struct high;
        using line      = catenae::delay_line<float, 2>;
        const auto spec = catenae::delay_line_spec<float>{}.with_longest_frames(500).with_frames(100);
        const auto a    = line::from_spec(spec).value();
        const auto b    = line::from_spec(spec.with_longest_frames(900).with_frames(333)).value();
        const auto x    = crossed<crossover<float, 2, 2>>(1000.0);
        const auto mb   = multiband_of<align::by_caller>(x, name<low>(a), name<high>(b));
        const auto held = mb.backing_sizes();
        ASSERT_EQ(held.size(), 2U);
        EXPECT_EQ(held[0], a.backing_size());
        EXPECT_EQ(held[1], b.backing_size());
        std::vector<float>       one(held[0], 7.0f);
        std::vector<float>       two(held[1], 7.0f);
        const std::vector<float> in    = noise<float>(2000, 2);
        const std::vector<float> got   = run(mb, in, 61, catenae::backing<high>(two), catenae::backing<low>(one));
        const std::vector<float> back  = run(mb, in, 61, catenae::backing<low>(one), catenae::backing<high>(two));
        const std::vector<float> bands = run_stage(x, in, 2000);
        std::vector<float>       want  = run_stage(a, channels(bands, 4, 0, 2), 9, catenae::backing<line>(one));
        const std::vector<float> other = run_stage(b, channels(bands, 4, 2, 2), 700, catenae::backing<line>(two));
        for (std::size_t i = 0; i < want.size(); ++i) {
            want[i] += other[i];
        }
        EXPECT_TRUE(same_bits(got, want));
        EXPECT_TRUE(same_bits(back, want));
    }

    // --- The pins --------------------------------------------------------------------------------

    /// The bits of a run: FNV-1a-64 over its sample words, one word a step.
    template <typename S>
    std::uint64_t fingerprint(const std::vector<S>& values) {
        std::uint64_t h = 0xCBF29CE484222325ull;
        for (const S v : values) {
            if constexpr (std::is_integral<S>::value) {
                h ^= static_cast<std::uint32_t>(v);
            }
            else {
                h ^= crossover_support::bits_of(v);
            }
            h *= 0x100000001B3ull;
        }
        return h;
    }

    /// The pinned run (multiband_fingerprints.h): the crossover at literal `g`, a new one after 300 frames that
    /// the moving form ramps to over 400, and the lowest band's level moved with it.
    template <typename S, redesign Form>
    std::uint64_t pinned() {
        using split  = crossover<S, 2, 3, 4, Form>;
        using filter = typename crossover_support::shape_of<split>::filter;
        // A `g` of the literal's own type, or the nearest Q5.26 to it.
        const auto word = [](double g) {
            using type = catenae::storage_t<S>;
            return static_cast<type>(std::is_integral<type>::value ? std::floor(g * 67108864.0 + 0.5) : g);
        };
        const auto at = [&word](double first, double second) {
            const auto words = filter::from_table({word(first), word(second)}, {});
            return crossover_support::design_for<split>(words, 400);
        };
        const auto mb =
            multiband_of(split{at(0.03, 0.36)}, level<S, 2>(0.5), level<S, 2>(3.0) | shaped<S, 2>(), delay<S, 2, 5>{});
        const auto change = [&](auto& c, std::size_t frame) {
            if (frame == 300) {
                apply_design<0>(c, at(0.05, 0.9));
                apply_design<0>(catenae::stage<1>(c), level<S, 2>(-0.75).design());
            }
        };
        return fingerprint(run_between(mb, noise<catenae::storage_t<S>>(1024, 2, 71), 100, change));
    }

    template <redesign Form>
    void holds_its_pins() {
        namespace pins          = catenae_test::multiband_fingerprints;
        const std::string   key = crossover_support::name_of(Form);
        const std::uint64_t f32 = pinned<float, Form>();
        const std::uint64_t f64 = pinned<double, Form>();
        const std::uint64_t q27 = pinned<q4_27, Form>();
        std::printf("[ pin multiband ] {\"%s\", 0x%016llxull, 0x%016llxull, 0x%016llxull},\n", key.c_str(),
                    static_cast<unsigned long long>(f32), static_cast<unsigned long long>(f64),
                    static_cast<unsigned long long>(q27));
        const pins::row* row = nullptr;
        for (const pins::row& r : pins::rows) {
            if (key == r.name) {
                row = &r;
            }
        }
        if (row == nullptr) {
            ADD_FAILURE() << key << " has no pin";
            return;
        }
        EXPECT_EQ(f32, row->f32) << key << ", in float";
        EXPECT_EQ(f64, row->f64) << key << ", in double";
        EXPECT_EQ(q27, row->q4_27) << key << ", in Q4.27";
    }

    // @relation(CAT-MULTIBAND-001, scope=function)
    TEST(multiband, ThePinsHold) {
        holds_its_pins<redesign::steps>();
        holds_its_pins<redesign::ramps>();
    }

} // namespace
