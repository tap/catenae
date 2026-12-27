// Copyright 2026 Timothy Place

/// @file test_multiband.cpp
/// @brief The multiband: that it is the chain written out, that unity bands are the crossover's sum bit
/// for bit, a redesign inside it by either form, bands found by a name, and the two spellings.
///
/// Throwaway (docs/sketches/multiband).

#include <cstdio>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/feedback_delay.h"
#include "catenae/named.h"
#include "catenae/svf.h"
#include "multiband_class.h"
#include "multiband_support.h"
#include "sketch/filter_bank.h"

namespace {

    /// A stage of a caller's own that splits its input: every band is the input itself.
    struct sideways : catenae::one_to_one_immediate {
        using input_port                    = catenae::port<float, 2>;
        using output_port                   = catenae::port<float, 4>;
        using workspace                     = catenae::no_workspace;
        static constexpr bool is_in_place   = false;
        static constexpr bool rests_at_zero = true;

        struct state {};

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t f = 0; f < in.size() / 2; ++f) {
                for (std::size_t c = 0; c < 4; ++c) {
                    out[4 * f + c] = in[2 * f + c % 2];
                }
            }
            return in.size() / 2;
        }
    };

} // namespace


template <>
struct catenae::is_stage<sideways> : std::true_type {};

template <>
struct sketch::splits_into_bands<sideways> : std::integral_constant<std::size_t, 2> {};


namespace {

    using catenae::delay;
    using catenae::gain;
    using catenae::operator|;
    using holder_test::alike;
    using holder_test::crossed;
    using holder_test::level;
    using holder_test::noise;
    using holder_test::run;
    using holder_test::run_between;
    using holder_test::run_stage;
    using holder_test::same_bits;
    using sketch::band_sum;
    using sketch::crossover;
    using sketch::each_band;
    using sketch::multiband;
    using sketch::multiband_of;
    using sketch::redesign;

    template <typename T>
    using plain = std::remove_const_t<std::remove_reference_t<T>>;

    /// How many stages a chain is written of.
    template <typename C>
    inline constexpr std::size_t stages_in = 0;
    template <typename... Stages>
    inline constexpr std::size_t stages_in<catenae::chain<Stages...>> = sizeof...(Stages);

    // It is the three stages' chain, whose type the alias names, and `|` flattens it into another.
    TEST(multiband, IsAChainOfThreeStages) {
        using split    = crossover<float, 2, 3, 4, redesign::steps>;
        const auto x   = crossed<split>();
        const auto g   = level<float, 2>(0.5);
        const auto d   = delay<float, 2, 7>{};
        const auto mb  = multiband_of(x, g, d, g);
        const auto out = x | each_band{g, d, g} | band_sum<float, 2, 3>{};
        using bands    = each_band<gain<float, 2>, delay<float, 2, 7>, gain<float, 2>>;
        static_assert(std::is_same<plain<decltype(mb)>, catenae::chain<split, bands, band_sum<float, 2, 3>>>::value,
                      "the chain");
        static_assert(std::is_same<plain<decltype(mb)>,
                                   multiband<split, gain<float, 2>, delay<float, 2, 7>, gain<float, 2>>>::value,
                      "which the alias names");
        static_assert(std::is_same<plain<decltype(mb)>, plain<decltype(out)>>::value, "as it is written out");
        static_assert(stages_in<plain<decltype(g | mb | g)>> == 5, "flattened");
        const auto in = noise<float>(900, 2);
        EXPECT_TRUE(same_bits(run(mb, in, 77), run(out, in, 77)));
    }

    // Recombining is optional: the bands leave side by side.
    TEST(multiband, WithoutTheSumTheBandsLeaveSideBySide) {
        using split      = crossover<float, 2, 3>;
        const auto x     = crossed<split>();
        const auto apart = x | each_band{level<float, 2>(0.5), level<float, 2>(1.0), level<float, 2>(2.0)};
        static_assert(std::is_same<plain<decltype(apart)>::output_port, catenae::port<float, 6>>::value,
                      "3 bands of 2");
        const auto in   = noise<float>(500, 2);
        const auto bare = run_stage(x, in, 500);
        const auto out  = run(apart, in, 61);
        EXPECT_TRUE(same_bits(holder_test::channels(out, 6, 0, 2),
                              run_stage(level<float, 2>(0.5), holder_test::channels(bare, 6, 0, 2), 500)));
        EXPECT_TRUE(same_bits(holder_test::channels(out, 6, 2, 2), holder_test::channels(bare, 6, 2, 2)));
    }

    template <typename Split>
    void unity() {
        using value          = typename Split::input_port::value_type;
        constexpr auto ch    = Split::input_port::channels;
        constexpr auto bands = Split::bands;
        const auto     x     = crossed<Split>();
        const auto     in    = noise<value>(1500, ch);
        const auto     want  = run(x | band_sum<value, ch, bands>{}, in, 1500);
        EXPECT_TRUE(same_bits(run(alike(x, level<value, ch>(1.0)), in, 83), want)) << bands;
    }

    template <std::size_t Bands>
    void unity_at() {
        unity<crossover<float, 2, Bands, 4, redesign::ramps>>();
        unity<crossover<float, 2, Bands, 4, redesign::steps>>();
        unity<crossover<double, 1, Bands, 4, redesign::ramps>>();
        unity<crossover<float, 1, Bands, 8, redesign::steps>>();
    }

    TEST(multiband, UnityBandsAreTheCrossoversSumBitForBit) {
        unity_at<2>();
        unity_at<3>();
        unity_at<4>();
        unity_at<5>();
        unity_at<8>();
        std::printf(
            "[ holder ] a multiband of unity gains at 2, 3, 4, 5 and 8 bands, LR4 and LR8, either form: the bits of "
            "crossover | band_sum\n");
    }

    // A redesign of the crossover inside the multiband between calls is the redesign of the crossover
    // alone: in steps from the next call, in ramps over its length.
    template <redesign Form, typename Change>
    void redesigned(Change change) {
        using split   = crossover<float, 2, 3, 4, Form>;
        const auto x  = crossed<split>(120.0, 8.0);
        const auto in = noise<float>(2000, 2);
        const auto at = [&](auto& c, std::size_t frame) {
            if (frame == 500) {
                change(c);
            }
        };
        const auto got =
            run_between(multiband_of(x, level<float, 2>(1.0), level<float, 2>(1.0), level<float, 2>(1.0)), in, 100, at);
        EXPECT_TRUE(same_bits(got, run_between(x | band_sum<float, 2, 3>{}, in, 100, at)));
        EXPECT_FALSE(same_bits(got, run(x | band_sum<float, 2, 3>{}, in, 100)));
    }

    TEST(multiband, ItsCrossoverIsRedesignedByApplyDesign) {
        using stepped = crossover<float, 2, 3, 4, redesign::steps>;
        using ramped  = crossover<float, 2, 3, 4, redesign::ramps>;
        const auto to = holder_test::splits<float, 3>(300.0, 12.0);
        redesigned<redesign::steps>(
            [&](auto& c) { catenae::apply_design<0>(c, stepped::design_type::from_spec(to).value()); });
        redesigned<redesign::ramps>(
            [&](auto& c) { catenae::apply_design<ramped>(c, ramped::design_type::from_spec(to, 480).value()); });
    }

    // Three stages of one type, each found by its name: two hops, the chain's to the holder and the
    // holder's to the band. A design set in one band is heard there alone.
    TEST(multiband, ABandIsFoundByItsNameInTwoHops) {
        struct low;
        struct mid;
        struct high;
        using catenae::name;
        const auto x    = crossed<crossover<float, 2, 3>>();
        const auto unit = level<float, 2>(1.0);
        auto       mb   = multiband_of(x, name<low>(unit), name<mid>(unit), name<high>(unit));
        catenae::apply_design<mid>(catenae::stage<1>(mb), unit.design().with_level(0.25f));
        catenae::stage<high>(catenae::stage<1>(mb)).set_design(unit.design().with_level(0.0f));
        const auto in = noise<float>(700, 2);
        EXPECT_TRUE(same_bits(run(mb, in, 64),
                              run(multiband_of(x, unit, level<float, 2>(0.25), level<float, 2>(0.0)), in, 64)));
        // What stands before the bands, by the holder's type: the crossover's latency.
        EXPECT_EQ(mb.latency_before<plain<decltype(catenae::stage<1>(mb))>>().nominal, x.latency().nominal);
        // And its state, where a meter reads it.
        using chain_t = decltype(mb);
        using bands_t = plain<decltype(catenae::stage<1>(mb))>;
        chain_t::state st{};
        mb.reset(st);
        EXPECT_EQ(bands_t::template stage_state<low>(chain_t::template stage_state<1>(st)).remaining, 0u);
    }

    // README.md's example, the lines between the two marks its own (prove.sh compares them). A crossover
    // found by a name: `decltype(x)` of a constant is a const type, which no stage of the chain is of
    // (compile_fail/crossover_by_a_const_type.cpp).
    TEST(multiband, TheReadmesExampleRuns) {
        using catenae::apply_design;
        using catenae::name;
        const auto spec = holder_test::splits<float, 3>(120.0, 8.0);
        const auto wider =
            sketch::crossover_design<float, 3, 4>::from_spec(holder_test::splits<float, 3>(80.0, 20.0)).value();
        const auto comp    = level<float, 2>(1.0);
        const auto gentler = level<float, 2>(0.5).design();
        // clang-format off
        // [the example
        struct split;
        struct low;
        struct mid;
        struct high;

        const auto x  = crossover<float, 2, 3, 4, redesign::steps>::from_spec(spec).value();
        auto       mb = multiband_of(name<split>(x), name<low>(comp), name<mid>(comp), name<high>(comp));

        apply_design<split>(mb, wider);                    // the crossover's, one hop; or apply_design<0>
        apply_design<low>(catenae::stage<1>(mb), gentler); // a band's: the chain's hop, then the holder's
        // the example]
        // clang-format on
        const auto in = noise<float>(700, 2);
        const auto want =
            multiband_of(crossover<float, 2, 3, 4, redesign::steps>{wider}, level<float, 2>(0.5), comp, comp);
        EXPECT_TRUE(same_bits(run(mb, in, 64), run(want, in, 700)));
        EXPECT_FALSE(same_bits(run(mb, in, 64), run(multiband_of(x, comp, comp, comp), in, 700)));
    }

    // Backings through the whole: a feedback delay in each of two bands over the caller's lines, given at
    // the chain's reset in either order, is that delay alone on its band.
    TEST(multiband, CarriesItsBandsBackings) {
        struct low;
        struct high;
        using catenae::name;
        using echo       = catenae::feedback_delay<float, 2>;
        const auto spec  = catenae::feedback_delay_spec<float>{}.with_longest_frames(500).with_frames(100);
        const auto a     = echo::from_spec(spec).value();
        const auto b     = echo::from_spec(spec.with_longest_frames(900).with_frames(333)).value();
        const auto x     = crossed<crossover<float, 2, 2>>(1000.0);
        const auto mb    = multiband_of<catenae::align::by_caller>(x, name<low>(a), name<high>(b));
        const auto sizes = mb.backing_sizes();
        ASSERT_EQ(sizes.size(), 2u);
        EXPECT_EQ(sizes[0], a.backing_size());
        EXPECT_EQ(sizes[1], b.backing_size());
        std::vector<float> one(sizes[0], 7.0f);
        std::vector<float> two(sizes[1], 7.0f);
        const auto         in    = noise<float>(2000, 2);
        const auto         got   = run(mb, in, 61, catenae::backing<high>(two), catenae::backing<low>(one));
        const auto         bands = run_stage(x, in, 2000);
        auto               want  = run_stage(a, holder_test::channels(bands, 4, 0, 2), 9, catenae::backing<echo>(one));
        const auto other = run_stage(b, holder_test::channels(bands, 4, 2, 2), 700, catenae::backing<echo>(two));
        for (std::size_t i = 0; i < want.size(); ++i) {
            want[i] += other[i];
        }
        EXPECT_TRUE(same_bits(got, want));
    }

    // To the end of a flush too, by calls of random lengths: the bits of crossover | band_sum.
    TEST(multiband, UnityBandsToTheEndOfAFlush) {
        const auto x  = crossed<crossover<float, 2, 4, 8, redesign::ramps>>();
        const auto in = noise<float>(700, 2);
        EXPECT_TRUE(same_bits(holder_test::run_to_the_end(alike(x, level<float, 2>(1.0)), in, 5, 200),
                              holder_test::run_to_the_end(x | band_sum<float, 2, 4>{}, in, 6, 37)));
    }

    // A multiband flattens into a chain around it, so with two in one chain `stage<1>` is the first's holder.
    // A name on the multiband keeps it one stage of the chain, found by it; and a holder whose type is its own
    // is found by its type.
    TEST(multiband, WithTwoInAChainEachIsReachedByItsNameOrItsHoldersType) {
        struct voice;
        struct music;
        struct low;
        struct high;
        using catenae::name;
        using split      = crossover<float, 1, 2, 4, redesign::steps>;
        const auto x     = crossed<split>(1000.0);
        const auto still = level<float, 1>(1.0);
        const auto half  = still.design().with_level(0.5f);
        const auto one   = multiband_of(x, name<low>(still), name<high>(still));
        auto       both  = name<voice>(one) | name<music>(one);
        static_assert(stages_in<decltype(both)> == 2, "each is one stage");
        catenae::apply_design<low>(catenae::stage<1>(catenae::stage<music>(both)), half);
        EXPECT_EQ(catenae::stage<low>(catenae::stage<1>(catenae::stage<voice>(both))).design().level, 1.0f);
        EXPECT_EQ(catenae::stage<low>(catenae::stage<1>(catenae::stage<music>(both))).design().level, 0.5f);
        const auto in = noise<float>(400, 1);
        EXPECT_TRUE(same_bits(run(both, in, 64),
                              run(one | multiband_of(x, name<low>(level<float, 1>(0.5)), name<high>(still)), in, 64)));
        // By the holder's type, in a chain the multiband is flattened into.
        struct deep;
        const auto second = multiband_of(x, name<deep>(still), name<high>(still));
        using holder      = plain<decltype(second.stage<1>())>;
        auto flat         = still | one | second;
        static_assert(stages_in<decltype(flat)> == 7, "flattened");
        catenae::apply_design<deep>(catenae::stage<holder>(flat), half);
        EXPECT_EQ(catenae::stage<holder>(flat).stage<deep>().design().level, 0.5f);
    }

    // What a first part is asked is that it says it splits its input into bands, so a filter bank is
    // one, and a caller's own stage that says so, and either with a name: a vocoder's synthesis side is this chain. Its
    // unity sum is not its input's all-pass; nothing says so.
    TEST(multiband, AFilterBankMayStandInTheCrossoversPlace) {
        using bank = sketch::filter_bank<float, 2, 3>;
        using trim = gain<float, 2>;
        static_assert(std::is_same<multiband<bank, trim, trim, trim>,
                                   catenae::chain<bank, each_band<trim, trim, trim>, band_sum<float, 2, 3>>>::value,
                      "the chain written out");
        struct split;
        static_assert(sketch::splits_into_bands<catenae::named<split, bank>>::value == 3, "with a name");
        static_assert(sketch::splits_into_bands<const crossover<float, 1, 5>>::value == 5, "the crossover");
        static_assert(sketch::splits_into_bands<trim>::value == 0
                          && sketch::splits_into_bands<each_band<trim, trim>>::value == 0
                          && sketch::splits_into_bands<catenae::chain<trim, crossover<float, 2, 5>>>::value == 0,
                      "no other stage does, a chain that ends in one among them");
        // A caller's own.
        const auto one = multiband_of(sideways{}, level<float, 2>(0.5), level<float, 2>(2.0));
        const auto in  = noise<float>(100, 2);
        const auto out = run(one, in, 33);
        for (std::size_t i = 0; i < in.size(); ++i) {
            ASSERT_EQ(out[i], in[i] * 0.5f + in[i] * 2.0f);
        }
    }

    // A static multiband is a constant: its crossover a table, its bands constants.
    TEST(multiband, AStaticOneIsAConstant) {
        using split = crossover<float, 2, 2, 4, redesign::steps>;
        static constexpr auto rom =
            multiband_of(split{split::design_type::from_table({0.0655f}, {4.0f, 0.5f, 100, 50, 0.0f})},
                         gain<float, 2>{0.5f, 0}, gain<float, 2>{2.0f, 0});
        static_assert(rom.stage<1>().stage<1>().design().level > 1.0f, "read in a constant expression");
        const auto in   = noise<float>(300, 2);
        const auto made = split{split::design_type::from_table({0.0655f}, {4.0f, 0.5f, 100, 50, 0.0f})}
                          | each_band{level<float, 2>(0.5), level<float, 2>(2.0)} | band_sum<float, 2, 2>{};
        EXPECT_TRUE(same_bits(run(rom, in, 300), run(made, in, 300)));
    }

    // One that ramps is a constant too, its crossover a table whose length is written with it: given a new
    // table by `apply_design`, it is the crossover's own ramp and not a jump.
    TEST(multiband, ARampingOneIsAConstantOfTheLengthWritten) {
        using split  = crossover<float, 2, 2>;
        using design = split::design_type;
        constexpr catenae::svf_numbers numbers{4.0f, 0.5f, 100, 50, 0.0f};
        static constexpr auto          x   = split{design::from_table({0.0655f}, numbers, 480)};
        static constexpr auto          rom = multiband_of(x, gain<float, 2>{1.0f, 0}, gain<float, 2>{1.0f, 0});
        static_assert(rom.stage<0>().design().ramp_frames == 480, "read in a constant expression");
        const auto in    = noise<float>(2000, 2);
        const auto moved = [&](std::uint32_t frames) {
            return [=](auto& c, std::size_t frame) {
                if (frame == 500) {
                    catenae::apply_design<0>(c, design::from_table({0.131f}, numbers, frames));
                }
            };
        };
        const auto got = run_between(rom, in, 100, moved(480));
        EXPECT_TRUE(same_bits(got, run_between(x | band_sum<float, 2, 2>{}, in, 100, moved(480))));
        EXPECT_FALSE(same_bits(got, run_between(rom, in, 100, moved(0))));
    }

    // A band whose latency is not exact: aligned by the caller. The holder's latency is
    // then the latest nominal.
    TEST(multiband, BandsOfNoExactLatencyAreAlignedByTheCaller) {
        const auto x    = crossed<crossover<float, 1, 2>>();
        const auto bell = catenae::biquad<float, 1>::from_spec(catenae::biquad_spec{}.with_frequency(0.01)).value();
        const auto mb   = sketch::multiband_of<catenae::align::by_caller>(x, bell, level<float, 1>(1.0));
        const auto out  = x | sketch::each_band_by_caller{bell, level<float, 1>(1.0)} | band_sum<float, 1, 2>{};
        static_assert(std::is_same<decltype(mb), decltype(out)>::value, "as it is written out");
        const auto in   = noise<float>(600, 1);
        const auto both = run_stage(x, in, 600);
        auto       want = run_stage(bell, holder_test::channels(both, 2, 0, 1), 600);
        for (std::size_t i = 0; i < want.size(); ++i) {
            want[i] += both[2 * i + 1];
        }
        EXPECT_TRUE(same_bits(run(mb, in, 59), want));
        EXPECT_EQ(mb.stage<1>().latency().nominal, bell.latency().nominal);
    }

    // The class spelling is the same sound and the same memory; inside another chain it is one stage.
    TEST(multiband, TheClassSpellingIsTheSameSound) {
        using split       = crossover<float, 2, 3>;
        const auto x      = crossed<split>();
        const auto g      = level<float, 2>(0.5);
        const auto braces = holder_test::multiband_class{x, g, level<float, 2>(1.0), g};
        const auto parens = multiband_of(x, g, level<float, 2>(1.0), g);
        const auto in     = noise<float>(900, 2);
        EXPECT_TRUE(same_bits(run(braces, in, 91), run(parens, in, 91)));
        EXPECT_TRUE(same_bits(run(g | braces, in, 91), run(g | parens, in, 91)));
        static_assert(sizeof(braces) == sizeof(parens), "the same configuration");
        static_assert(sizeof(catenae::state_of<plain<decltype(braces)>>)
                          == sizeof(catenae::state_of<plain<decltype(parens)>>),
                      "state");
        static_assert(stages_in<plain<decltype(g | braces)>> == 2 && stages_in<plain<decltype(g | parens)>> == 4,
                      "whole, flattened");
    }

} // namespace
