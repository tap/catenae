// Copyright 2026 Timothy Place

/// @file test_crossover.cpp
/// @brief The crossover and the band sum as stages: the tree's counts against the model's, the
/// traits of both forms, the generic harness over the band counts and orders, the chain with the
/// band sum, a stage found in a chain, the spec and the designer's refusals.
///
/// Throwaway (docs/sketches/multiband). A line that opens "[ crossover ]" is a number
/// crossover/README.md quotes.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/named.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "crossover_support.h"
#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace {

    using crossover_test::count;
    using sketch::band_sum;
    using sketch::crossover;
    using sketch::crossover_design;
    using sketch::crossover_spec;
    using sketch::ramped_crossover_design;
    using sketch::redesign;

    template <std::size_t Bands, std::size_t Order>
    constexpr std::size_t sections_of() {
        return crossover<float, 1, Bands, Order>::sections;
    }

    // The tree's sections a channel, 2 to 10 bands, against model/out/q2_tree.txt's section B.
    TEST(CrossoverPlan, SectionCountsAreTheModels) {
        const std::array<std::size_t, 9> order1 = {sections_of<2, 1>(), sections_of<3, 1>(), sections_of<4, 1>(),
                                                   sections_of<5, 1>(), sections_of<6, 1>(), sections_of<7, 1>(),
                                                   sections_of<8, 1>(), sections_of<9, 1>(), sections_of<10, 1>()};
        const std::array<std::size_t, 9> order3 = {sections_of<2, 3>(), sections_of<3, 3>(), sections_of<4, 3>(),
                                                   sections_of<5, 3>(), sections_of<6, 3>(), sections_of<7, 3>(),
                                                   sections_of<8, 3>(), sections_of<9, 3>(), sections_of<10, 3>()};
        const std::array<std::size_t, 9> lr2    = {sections_of<2, 2>(), sections_of<3, 2>(), sections_of<4, 2>(),
                                                   sections_of<5, 2>(), sections_of<6, 2>(), sections_of<7, 2>(),
                                                   sections_of<8, 2>(), sections_of<9, 2>(), sections_of<10, 2>()};
        const std::array<std::size_t, 9> lr4    = {sections_of<2, 4>(), sections_of<3, 4>(), sections_of<4, 4>(),
                                                   sections_of<5, 4>(), sections_of<6, 4>(), sections_of<7, 4>(),
                                                   sections_of<8, 4>(), sections_of<9, 4>(), sections_of<10, 4>()};
        const std::array<std::size_t, 9> lr8    = {sections_of<2, 8>(), sections_of<3, 8>(), sections_of<4, 8>(),
                                                   sections_of<5, 8>(), sections_of<6, 8>(), sections_of<7, 8>(),
                                                   sections_of<8, 8>(), sections_of<9, 8>(), sections_of<10, 8>()};
        EXPECT_EQ(order1, (std::array<std::size_t, 9>{1, 2, 3, 4, 5, 6, 7, 8, 9}));
        EXPECT_EQ(order3, (std::array<std::size_t, 9>{3, 7, 11, 16, 21, 26, 31, 37, 43}));
        EXPECT_EQ(lr4, (std::array<std::size_t, 9>{3, 7, 11, 16, 21, 26, 31, 37, 43}));
        EXPECT_EQ(lr8, (std::array<std::size_t, 9>{7, 16, 25, 36, 47, 58, 69, 82, 95}));
        if (sketch::crossover_pairs_real_poles) {
            EXPECT_EQ(lr2, (std::array<std::size_t, 9>{1, 3, 5, 8, 11, 14, 17, 21, 25}));
        }
        else {
            EXPECT_EQ(lr2, (std::array<std::size_t, 9>{3, 7, 11, 16, 21, 26, 31, 37, 43}));
        }
        for (std::size_t n = 0; n < 9; ++n) {
            std::printf(
                "[ crossover ] sections a channel, %lu bands: order 1 %lu, LR2 %lu, order 3 %lu, LR4 %lu, LR8 %lu\n",
                count(n + 2), count(order1[n]), count(lr2[n]), count(order3[n]), count(lr4[n]), count(lr8[n]));
        }
    }

    template <typename S>
    class CrossoverStage : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(CrossoverStage, formats, );

    template <typename Stage>
    Stage made() {
        const auto stage = crossover_test::one_of<Stage>(typename Stage::spec_type{});
        EXPECT_TRUE(stage.has_value());
        return *stage;
    }

    template <typename Stage>
    void generic(const char* what) {
        SCOPED_TRACE(what);
        const Stage stage = made<Stage>();
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    TYPED_TEST(CrossoverStage, TraitsOfBothForms) {
        using S       = TypeParam;
        using stepped = crossover<S, 2, 3, 4, redesign::steps>;
        using ramped  = crossover<S, 2, 3>;
        static_assert(std::is_same<ramped, crossover<S, 2, 3, 4, redesign::ramps>>::value, "the default ramps at LR4");
        using st = catenae::stage_traits<stepped>;
        using rt = catenae::stage_traits<ramped>;
        static_assert(std::is_same<typename st::input_port, catenae::port<S, 2>>::value, "");
        static_assert(std::is_same<typename st::output_port, catenae::port<S, 6>>::value, "");
        static_assert(std::is_same<typename rt::output_port, catenae::port<S, 6>>::value, "");
        static_assert(std::is_same<typename stepped::design_type, crossover_design<S, 3, 4>>::value, "");
        static_assert(std::is_same<typename ramped::design_type, ramped_crossover_design<S, 3, 4>>::value, "");
        static_assert(stepped::rests_at_zero, "the static form rests at zero");
        static_assert(!st::has_exact_latency && !rt::has_exact_latency, "");
        static_assert(!stepped::is_in_place && !ramped::is_in_place, "");
        static_assert(std::is_trivially_copyable<stepped>::value && std::is_trivially_copyable<ramped>::value, "");
        static_assert(
            std::is_aggregate<typename stepped::state>::value && std::is_aggregate<typename ramped::state>::value, "");
        static_assert(sizeof(typename stepped::state) == 2 * 14 * sizeof(S), "the static form's state is memory alone");
        static_assert(catenae::is_stage<stepped>::value && catenae::is_stage<ramped>::value, "");
        SUCCEED();
    }

    // The orders the generic files leave: every order from 1 to 16 at three bands in the moving form,
    // and the static form at the highest.
    TYPED_TEST(CrossoverStage, GenericHarnessAtEveryOrder) {
        using S = TypeParam;
        generic<crossover<S, 1, 3, 5>>("order 5");
        generic<crossover<S, 2, 3, 6>>("LR6");
        generic<crossover<S, 1, 3, 7>>("order 7");
        generic<crossover<S, 1, 3, 9>>("order 9");
        generic<crossover<S, 2, 3, 10>>("LR10");
        generic<crossover<S, 1, 3, 11>>("order 11");
        generic<crossover<S, 1, 3, 12>>("LR12");
        generic<crossover<S, 1, 3, 13>>("order 13");
        generic<crossover<S, 1, 3, 14>>("LR14");
        generic<crossover<S, 1, 3, 15>>("order 15");
        generic<crossover<S, 1, 3, 16>>("LR16");
        generic<crossover<S, 2, 2, 16, redesign::steps>>("LR16, steps");
    }

    // The most bands: 16 in float at LR4, both forms, and what 512 bytes hold in double.
    TEST(CrossoverStageLimits, GenericHarnessAtTheMostBands) {
        generic<crossover<float, 1, 16, 4, redesign::steps>>("float, 16 bands, LR4, steps");
        generic<crossover<float, 2, 16, 4>>("float, 16 bands, LR4, ramps");
        generic<crossover<double, 1, 16, 4>>("double, 16 bands, LR4, ramps");
        generic<crossover<double, 1, 12, 8>>("double, 12 bands, LR8, ramps");
    }

    // The band sum, and the two as a chain: the generic harness, and the chain's numbers the
    // crossover's own.
    TYPED_TEST(CrossoverStage, TheBandSumAndTheChainWithIt) {
        using S = TypeParam;
        const band_sum<S, 2, 3> sum{};
        static_assert(band_sum<S, 2, 3>::rests_at_zero && !band_sum<S, 2, 3>::is_in_place, "");
        static_assert(
            std::is_same<typename catenae::stage_traits<band_sum<S, 2, 3>>::input_port, catenae::port<S, 6>>::value,
            "");
        static_assert(
            std::is_same<typename catenae::stage_traits<band_sum<S, 2, 3>>::output_port, catenae::port<S, 2>>::value,
            "");
        static_assert(catenae::stage_traits<band_sum<S, 2, 3>>::has_exact_latency, "");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(sum));
        EXPECT_TRUE(catenae_test::counts_are_exact(sum));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(sum, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(sum));
        EXPECT_EQ(sum.tail_frames(), 0U);

        const auto stepped = catenae::chain(made<crossover<S, 2, 3, 4, redesign::steps>>()) | band_sum<S, 2, 3>{};
        const auto ramped  = catenae::chain(made<crossover<S, 2, 3>>()) | band_sum<S, 2, 3>{};
        const auto mono    = catenae::chain(made<crossover<S, 1, 5, 8>>()) | band_sum<S, 1, 5>{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stepped));
        EXPECT_TRUE(catenae_test::counts_are_exact(stepped));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stepped, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stepped));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(ramped));
        EXPECT_TRUE(catenae_test::counts_are_exact(ramped));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(ramped, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(ramped));
        EXPECT_TRUE(catenae_test::counts_are_exact(mono));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(mono));
        EXPECT_EQ(stepped.tail_frames(), stepped.template stage<0>().tail_frames());
        EXPECT_EQ(ramped.tail_frames(), stepped.tail_frames());
        EXPECT_EQ(ramped.practical_tail_frames(), stepped.practical_tail_frames());
    }

    // The band sum's output is every band's, added from band 0 up: on bands that are each a power of
    // two times the channel's number, so that a band left out or taken twice shows, and after a
    // crossover in a chain against the crossover's own bands added here, bit for bit.
    TYPED_TEST(CrossoverStage, TheBandSumIsEveryBandAdded) {
        using S = TypeParam;
        {
            constexpr std::size_t                  bands  = 5;
            constexpr std::size_t                  ch     = 2;
            constexpr std::size_t                  frames = 3;
            const band_sum<S, ch, bands>           sum{};
            typename band_sum<S, ch, bands>::state st{};
            catenae::no_workspace                  ws{};
            std::vector<S>                         in(frames * bands * ch);
            std::vector<S>                         out(frames * ch);
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t b = 0; b < bands; ++b) {
                    for (std::size_t c = 0; c < ch; ++c) {
                        in[(f * bands + b) * ch + c] = static_cast<S>((std::size_t{1} << b) * (c + 1) * (f + 1));
                    }
                }
            }
            EXPECT_EQ(
                sum.run(st, ws, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size())),
                frames);
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < ch; ++c) {
                    const S every = static_cast<S>(31 * (c + 1) * (f + 1));
                    EXPECT_EQ(crossover_test::differing(&every, &out[f * ch + c], 1), 0U)
                        << "frame " << f << ", channel " << c;
                }
            }
        }
        {
            constexpr std::size_t bands  = 4;
            constexpr std::size_t ch     = 2;
            constexpr std::size_t frames = 600;
            const auto            split  = made<crossover<S, ch, bands, 4, redesign::steps>>();
            const auto            both   = catenae::chain(split) | band_sum<S, ch, bands>{};
            const auto            in     = crossover_test::noise_of<S>(frames * ch, 41);
            crossover_test::rig<S, ch, bands, 4, redesign::steps> alone(split);
            std::vector<S>                                        split_out(frames * bands * ch);
            alone.run(in.data(), frames, split_out.data());
            catenae::memory_of<decltype(both)> m{};
            both.reset(m);
            std::vector<S> out(frames * ch);
            EXPECT_EQ(
                both.process(m, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size())),
                frames);
            std::size_t wrong = 0;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < ch; ++c) {
                    S added = split_out[f * bands * ch + c];
                    for (std::size_t b = 1; b < bands; ++b) {
                        added += split_out[(f * bands + b) * ch + c];
                    }
                    wrong += crossover_test::differing(&added, &out[f * ch + c], 1);
                }
            }
            EXPECT_EQ(wrong, 0U);
        }
    }

    /// A chain's whole output of `in`, then its flush: every frame it writes, and how many the flush
    /// wrote.
    template <typename Chain, typename S>
    std::vector<S> with_its_flush(const Chain& c, const std::vector<S>& in, std::size_t ch, catenae::tail which,
                                  std::size_t& flushed) {
        catenae::memory_of<Chain> m{};
        c.reset(m);
        std::vector<S> out(in.size());
        EXPECT_EQ(c.process(m, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size())),
                  in.size() / ch);
        std::vector<S> piece(256 * ch);
        out.reserve(out.size() + (c.flush_remaining(m.state, which) + 256) * ch); // the M55 has 2 MB for three of these
        flushed = 0;
        while (c.flush_remaining(m.state, which) > 0) {
            const std::size_t n = c.flush(m, catenae::span<S>(piece.data(), piece.size()), which);
            out.insert(out.end(), piece.begin(), piece.begin() + static_cast<std::ptrdiff_t>(n * ch));
            flushed += n;
        }
        return out;
    }

    // A chain's flush is the same length and the same frames whichever form its crossover is, and a
    // ramp's length in the design does not lengthen it.
    TYPED_TEST(CrossoverStage, AChainsFlushIsTheSameInEitherForm) {
        using S         = TypeParam;
        using stepped_t = crossover<S, 2, 4, 4, redesign::steps>;
        using ramped_t  = crossover<S, 2, 4>;
        const auto spec = crossover_test::spec_of<S, 4>(crossover_test::layout::wide);
        const auto a    = stepped_t::from_spec(spec);
        const auto b    = ramped_t::from_spec(spec, 0);
        const auto c    = ramped_t::from_spec(spec, 48000);
        ASSERT_TRUE(a.has_value() && b.has_value() && c.has_value());
        const auto stepped = catenae::chain(*a) | band_sum<S, 2, 4>{};
        const auto ramped  = catenae::chain(*b) | band_sum<S, 2, 4>{};
        const auto slow    = catenae::chain(*c) | band_sum<S, 2, 4>{};
        const auto in      = crossover_test::noise_of<S>(2 * 1000, 31);
        for (const catenae::tail which : {catenae::tail::practical, catenae::tail::exact}) {
#if defined(CATENAE_TEST_EMULATED)
            // A board's memory does not hold three copies of a double's exact tail, 388549 frames.
            if (which == catenae::tail::exact && a->tail_frames() > 100000) {
                continue;
            }
#endif
            std::size_t n_stepped = 0;
            std::size_t n_ramped  = 0;
            std::size_t n_slow    = 0;
            const auto  x         = with_its_flush(stepped, in, 2, which, n_stepped);
            const auto  y         = with_its_flush(ramped, in, 2, which, n_ramped);
            const auto  z         = with_its_flush(slow, in, 2, which, n_slow);
            EXPECT_EQ(n_stepped, which == catenae::tail::exact ? a->tail_frames() : a->practical_tail_frames());
            EXPECT_EQ(n_ramped, n_stepped);
            EXPECT_EQ(n_slow, n_stepped);
            EXPECT_EQ(crossover_test::differing(x, y), 0U);
            EXPECT_EQ(crossover_test::differing(x, z), 0U);
            std::printf("[ crossover ] flush, %s, 4 bands, LR4, %s tail: %lu frames in either form\n",
                        crossover_test::name_of<S>(), which == catenae::tail::exact ? "exact" : "practical",
                        count(n_stepped));
        }
    }

    struct split_name;

    // A chain reaches its crossover by type and by a name, in either form, and a design applied
    // there is the stage's.
    TYPED_TEST(CrossoverStage, AChainFindsItByTypeAndByName) {
        using S           = TypeParam;
        using stepped_t   = crossover<S, 2, 3, 4, redesign::steps>;
        using ramped_t    = crossover<S, 2, 3>;
        const auto first  = crossover_test::spec_of<S, 3>(crossover_test::layout::wide);
        const auto second = crossover_test::spec_of<S, 3>(crossover_test::layout::third);
        const auto in     = crossover_test::noise_of<S>(2 * 500, 37);
        const auto run    = [&in](const auto& c) {
            catenae::memory_of<std::remove_const_t<std::remove_reference_t<decltype(c)>>> m{};
            c.reset(m);
            std::vector<S> out(in.size());
            static_cast<void>(
                c.process(m, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size())));
            return out;
        };
        {
            const auto a = stepped_t::from_spec(first);
            const auto b = stepped_t::from_spec(second);
            ASSERT_TRUE(a.has_value() && b.has_value());
            auto by_type = catenae::chain(*a) | band_sum<S, 2, 3>{};
            auto by_name = catenae::chain(catenae::name<split_name>(*a)) | band_sum<S, 2, 3>{};
            auto direct  = catenae::chain(*b) | band_sum<S, 2, 3>{};
            static_assert(std::is_same<decltype(by_type.template stage<stepped_t>()), stepped_t&>::value, "");
            EXPECT_EQ(&catenae::stage<stepped_t>(by_type), &by_type.template stage<0>());
            EXPECT_EQ(static_cast<const void*>(&catenae::stage<split_name>(by_name)),
                      static_cast<const void*>(&by_name.template stage<0>()));
            catenae::apply_design<stepped_t>(by_type, b->design());
            catenae::apply_design<split_name>(by_name, b->design());
            const auto want = run(direct);
            EXPECT_EQ(crossover_test::differing(run(by_type), want), 0U);
            EXPECT_EQ(crossover_test::differing(run(by_name), want), 0U);
        }
        {
            const auto a = ramped_t::from_spec(first, 0);
            const auto b = ramped_t::from_spec(second, 0);
            ASSERT_TRUE(a.has_value() && b.has_value());
            auto by_type = catenae::chain(*a) | band_sum<S, 2, 3>{};
            auto by_name = catenae::chain(catenae::name<split_name>(*a)) | band_sum<S, 2, 3>{};
            auto direct  = catenae::chain(*b) | band_sum<S, 2, 3>{};
            EXPECT_EQ(&catenae::stage<ramped_t>(by_type), &by_type.template stage<0>());
            // A design applied before the chain's first frame: a jump, since its length is 0.
            catenae::apply_design<ramped_t>(by_type, b->design());
            catenae::apply_design<split_name>(by_name, b->design());
            const auto want = run(direct);
            EXPECT_EQ(crossover_test::differing(run(by_type), want), 0U);
            EXPECT_EQ(crossover_test::differing(run(by_name), want), 0U);
            // The wrapped design is written by name, the filter and the length each its own member.
            catenae::apply_design<split_name>(by_name,
                                              catenae::stage<split_name>(by_name).design().with_ramp_frames(96));
            EXPECT_EQ(catenae::stage<split_name>(by_name).design().ramp_frames, 96U);
        }
    }

    // A crossover's words, against the seam's own functions: `g`, `G` where the split has a
    // first-order section, and `a1` and `a2` of each `k`.
    TYPED_TEST(CrossoverStage, TheWordsAreTheSeams) {
        using S         = TypeParam;
        const auto spec = crossover_test::spec_of<S, 3>(crossover_test::layout::wide);
        const auto lr4  = crossover_design<S, 3, 4>::from_spec(spec);
        const auto lr8  = crossover_design<S, 3, 8>::from_spec(spec);
        const auto o3   = crossover_design<S, 3, 3>::from_spec(spec);
        const auto o1   = crossover_design<S, 3, 1>::from_spec(spec);
        const auto lr2  = crossover_design<S, 3, 2>::from_spec(spec);
        ASSERT_TRUE(lr4.has_value() && lr8.has_value() && o3.has_value() && o1.has_value() && lr2.has_value());
        static_assert(sketch::crossover_words(4) == 3 && sketch::crossover_words(8) == 5
                          && sketch::crossover_words(3) == 4 && sketch::crossover_words(1) == 2,
                      "");
        std::size_t wrong = 0;
        const auto  same  = [&wrong](S a, S b) {
            wrong += crossover_test::bits_of(a) != crossover_test::bits_of(b) ? std::size_t{1} : std::size_t{0};
        };
        for (std::size_t s = 0; s < 2; ++s) {
            const S g = sketch::g_of(spec.frequency[s]);
            same(lr4->words()[s][0], g);
            const auto d4 = sketch::two_pole_derived(g, sketch::butterworth_k<S>(2, 0));
            same(lr4->words()[s][1], d4[0]);
            same(lr4->words()[s][2], d4[1]);
            same(lr8->words()[s][0], g);
            for (std::size_t i = 0; i < 2; ++i) {
                const auto d8 = sketch::two_pole_derived(g, sketch::butterworth_k<S>(4, i));
                same(lr8->words()[s][1 + 2 * i], d8[0]);
                same(lr8->words()[s][2 + 2 * i], d8[1]);
            }
            const auto d3 = sketch::two_pole_derived(g, sketch::butterworth_k<S>(3, 0));
            same(o3->words()[s][1], sketch::one_pole_derived(g));
            same(o3->words()[s][2], d3[0]);
            same(o3->words()[s][3], d3[1]);
            same(o1->words()[s][1], sketch::one_pole_derived(g));
            same(lr2->words()[s][1], sketch::one_pole_derived(g));
            if (sketch::crossover_pairs_real_poles) {
                const auto d2 = sketch::two_pole_derived(g, S{2});
                same(lr2->words()[s][2], d2[0]);
                same(lr2->words()[s][3], d2[1]);
            }
        }
        EXPECT_EQ(wrong, 0U);
        // A table of the same `g` words is the same design, made in a constant expression.
        const auto table = crossover_design<S, 3, 4>::from_table(lr4->g(), lr4->numbers());
        EXPECT_EQ(crossover_test::differing(table.words()[0].data(), lr4->words()[0].data(), 3), 0U);
        EXPECT_EQ(crossover_test::differing(table.words()[1].data(), lr4->words()[1].data(), 3), 0U);
        constexpr auto rom =
            crossover_design<S, 2, 4>::from_table({S(0.0655)}, catenae::svf_numbers{4.0f, 0.5f, 100, 50, 0.0f});
        static_assert(rom.tail_frames() == 100, "a design is a constant");
        EXPECT_EQ(crossover_test::bits_of(rom.g()[0]), crossover_test::bits_of(S(0.0655)));
    }

    // The moving form's length is the one written, whichever way its design is made: from a spec, from
    // a table as a constant, or of a filter; 0 is written as any other is; and a table's length above
    // the longest is refused as its words are.
    TYPED_TEST(CrossoverStage, TheRampsLengthIsTheOneWritten) {
        using S      = TypeParam;
        using design = ramped_crossover_design<S, 2>;
        using moving = crossover<S, 1, 2>;
        static_assert(!std::is_aggregate<design>::value && !std::is_default_constructible<design>::value,
                      "no design whose length nobody wrote");
        static_assert(std::is_trivially_copyable<design>::value, "");
        // What a filter alone does not make, a trait says it does: it reads the declaration, and the
        // refusal, in words, is in the body (crossover/README.md).
        static_assert(std::is_constructible<design, crossover_design<S, 2>>::value
                          && std::is_convertible<crossover_design<S, 2>, design>::value
                          && std::is_constructible<moving, crossover_design<S, 2>>::value,
                      "the traits do not see the refusal");
        constexpr catenae::svf_numbers numbers{4.0f, 0.5f, 100, 50, 0.0f};
        constexpr design               rom  = design::from_table({S(0.0655)}, numbers, 480);
        constexpr design               jump = design::from_table({S(0.0655)}, numbers, 0);
        static_assert(rom.ramp_frames == 480 && jump.ramp_frames == 0, "the length written, in a constant expression");
        static_assert(moving{rom}.design().ramp_frames == 480, "and a stage is a constant of it");
        static_assert(moving{rom.filter, 7}.design().ramp_frames == 7, "a filter and a length");
        static_assert(design{rom.filter, 0}.with_ramp_frames(9).ramp_frames == 9, "");
        static_assert(jump.with_ramp_frames(9).with_filter(rom.filter).ramp_frames == 9, "a filter alone changed");
        const auto filter = crossover_design<S, 2>::from_spec(crossover_spec<S, 2>{});
        ASSERT_TRUE(filter.has_value());
        for (const std::uint32_t frames : {std::uint32_t{0}, std::uint32_t{480}, sketch::crossover_max_ramp_frames}) {
            const auto made  = design::from_spec(crossover_spec<S, 2>{}, frames);
            const auto stage = moving::from_spec(crossover_spec<S, 2>{}, frames);
            ASSERT_TRUE(made.has_value() && stage.has_value());
            EXPECT_EQ(made->ramp_frames, frames);
            EXPECT_EQ(stage->design().ramp_frames, frames);
            EXPECT_EQ(design::from_table(filter->g(), filter->numbers(), frames).ramp_frames, frames);
        }
        EXPECT_EQ(
            crossover_test::differing_bytes(design::from_table(filter->g(), filter->numbers(), 480).filter.words(),
                                            design::from_spec(crossover_spec<S, 2>{}, 480)->filter.words()),
            0U);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design::from_table(filter->g(), filter->numbers(),
                                                                  sketch::crossover_max_ramp_frames + 1)));
    }

    // A default spec is made by its designer at every count of bands, and is what its comment says:
    // bands spaced evenly in the logarithm from 100 Hz to 10 kHz at 48 kHz, two crossing at 1 kHz.
    TYPED_TEST(CrossoverStage, ADefaultSpecIsMade) {
        using S = TypeParam;
        const crossover_spec<S, 2> two{};
        EXPECT_NEAR(static_cast<double>(two.frequency[0]) * 48000.0, 1000.0, 1e-3);
        EXPECT_TRUE((crossover<S, 1, 2>::from_spec(crossover_spec<S, 2>{}, 0).has_value()));
        EXPECT_TRUE((crossover<S, 1, 3, 8>::from_spec(crossover_spec<S, 3>{}, 0).has_value()));
        EXPECT_TRUE((crossover<S, 1, 10, 4>::from_spec(crossover_spec<S, 10>{}, 0).has_value()));
        EXPECT_TRUE((crossover<S, 1, 16, 4, redesign::steps>::from_spec(crossover_spec<S, 16>{}).has_value()));
        const crossover_spec<S, 4> four{};
        EXPECT_NEAR(static_cast<double>(four.frequency[0]) * 48000.0, 100.0 * std::pow(100.0, 1.0 / 6.0), 0.05);
        EXPECT_NEAR(static_cast<double>(four.frequency[2]) * 48000.0, 100.0 * std::pow(100.0, 5.0 / 6.0), 0.5);
        // Written by name, and from a list of bands.
        const auto moved = four.with_frequency(1, S(0.02));
        EXPECT_EQ(crossover_test::bits_of(moved.frequency[1]), crossover_test::bits_of(S(0.02)));
        EXPECT_EQ(crossover_test::bits_of(moved.frequency[0]), crossover_test::bits_of(four.frequency[0]));
        const auto list = sketch::spaced_bands<4, S>(S(100.0), S(10000.0));
        ASSERT_TRUE(list.has_value());
        const auto at = sketch::at_rate<S>(*list, 48000);
        ASSERT_TRUE(at.has_value());
        const auto from = crossover_spec<S, 4>::from_bands(*at);
        for (std::size_t i = 0; i < 3; ++i) {
            EXPECT_NEAR(static_cast<double>(from.frequency[i]), static_cast<double>(four.frequency[i]), 1e-7);
        }
    }

    /// Whether these are tails and a residue to use: a tail that is a count (the longest there is, LR16's at
    /// double's lowest corner, is 1.2e8 frames), and a residue under 1e-20.
    bool usable(const catenae::svf_numbers& n) {
        constexpr std::size_t most = std::size_t{1} << 28U;
        return n.tail_frames < most && n.practical_tail_frames < n.tail_frames && n.flush_residue < 1e-20f;
    }

    /// The default spec at one shape, where its design is within 512 bytes: made, and its numbers usable.
    template <typename S, std::size_t Bands, std::size_t Order>
    void default_at(std::size_t& shapes, std::size_t& longest, double& residue) {
        using moving = ramped_crossover_design<S, Bands, Order>;
#if defined(CATENAE_TEST_EMULATED)
        // A board's double is software, and its time an emulator's: float, at four counts.
        constexpr bool here = sizeof(S) == 4 && (Bands == 2 || Bands == 8 || Bands == 14 || Bands == 16);
#else
        constexpr bool here = true;
#endif
        if constexpr (here && sizeof(moving) <= catenae::max_configuration_bytes) {
            const auto made = moving::from_spec(crossover_spec<S, Bands>{}, 0);
            ASSERT_TRUE(made.has_value()) << Bands << " bands, order " << Order;
            const catenae::svf_numbers& n = made->filter.numbers();
            EXPECT_TRUE(usable(n)) << Bands << " bands, order " << Order << ": tails " << n.tail_frames << ", "
                                   << n.practical_tail_frames << ", residue " << n.flush_residue;
            ++shapes;
            longest = std::max(longest, n.tail_frames);
            residue = std::max(residue, static_cast<double>(n.flush_residue));
        }
    }

    template <typename S, std::size_t Bands, std::size_t... Orders>
    void default_at_every_order(std::size_t& shapes, std::size_t& longest, double& residue,
                                std::index_sequence<Orders...>) {
        (default_at<S, Bands, Orders + 1>(shapes, longest, residue), ...);
    }

    template <typename S, std::size_t... Bands>
    void default_at_every_count(std::size_t& shapes, std::size_t& longest, double& residue,
                                std::index_sequence<Bands...>) {
        (default_at_every_order<S, Bands + 2>(shapes, longest, residue, std::make_index_sequence<16>{}), ...);
    }

    // The default spec is made at every order and every count of bands whose design is within 512 bytes,
    // and what the designer reports of it is usable: tails that are counts, a residue near nothing.
    TYPED_TEST(CrossoverStage, ADefaultSpecIsMadeAtEveryShape) {
        using S             = TypeParam;
        std::size_t shapes  = 0;
        std::size_t longest = 0;
        double      residue = 0.0;
        default_at_every_count<S>(shapes, longest, residue, std::make_index_sequence<15>{});
#if defined(CATENAE_TEST_EMULATED)
        EXPECT_EQ(shapes > 0, sizeof(S) == 4);
#else
        EXPECT_GT(shapes, std::size_t{100});
#endif
        std::printf(
            "[ crossover ] default specs, %s: made at %lu shapes of 2 to 16 bands and orders 1 to 16, the longest exact "
            "tail %lu frames, the largest residue %.2g\n",
            crossover_test::name_of<S>(), count(shapes), count(longest), residue);
    }

    /// Corners from the lowest the format takes to the crossover's highest, at one order and two bands: how many are
    /// refused, or reported unusably.
    template <typename S, std::size_t Order>
    void corners_at(std::size_t& tried, std::size_t& refused, double& residue) {
#if defined(CATENAE_TEST_EMULATED)
        constexpr int steps = 8;
#else
        constexpr int steps = 400;
#endif
        const double low  = static_cast<double>(catenae::svf_min_frequency<S>);
        const double high = static_cast<double>(sketch::crossover_max_frequency<S>);
        for (int i = 0; i <= 2 * steps; ++i) {
            // Evenly in the logarithm from the bottom, then towards the top from a tenth below Nyquist.
            const double t = static_cast<double>(i % (steps + 1)) / steps;
            const double nu =
                i <= steps ? low * std::pow(high / low, t) : 0.5 - 0.05 * std::pow((0.5 - high) / 0.05, t);
            const S    at   = std::min(std::max(static_cast<S>(nu), catenae::svf_min_frequency<S>),
                                       sketch::crossover_max_frequency<S>);
            const auto made = crossover_design<S, 2, Order>::from_spec({{at}});
            ++tried;
            if (!made.has_value() || !usable(made->numbers())) {
                ++refused;
                continue;
            }
            residue = std::max(residue, static_cast<double>(made->flush_residue()));
        }
    }

    template <typename S, std::size_t... Orders>
    void corners_at_every_order(std::size_t& tried, std::size_t& refused, double& residue,
                                std::index_sequence<Orders...>) {
        (corners_at<S, Orders + 1>(tried, refused, residue), ...);
    }

    // Every corner of the card's range is taken, at every order: the card's refusals are all.
    TYPED_TEST(CrossoverStage, EveryCornerOfTheRangeIsTaken) {
        using S             = TypeParam;
        std::size_t tried   = 0;
        std::size_t refused = 0;
        double      residue = 0.0;
        corners_at_every_order<S>(tried, refused, residue, std::make_index_sequence<16>{});
        std::printf(
            "[ crossover ] corners, %s, 2 bands, orders 1 to 16: %lu tried from the format's lowest to 0.49, %lu "
            "refused; the largest residue %.2g\n",
            crossover_test::name_of<S>(), count(tried), count(refused), residue);
        EXPECT_EQ(refused, 0U);
    }

    // The highest corner is the S nearest 0.49: it is taken and the next S above it is refused, by the
    // designer in both forms and as a table, whose `g` may be a maths library's tangent or the fit's, at
    // run time and in a constant expression (the refusal there is compile_fail/table_above_the_highest_corner.cpp).
    TYPED_TEST(CrossoverStage, TheHighestCornerIsTakenAndTheNextAboveItIsNot) {
        using S             = TypeParam;
        using design        = crossover_design<S, 2>;
        using moving        = ramped_crossover_design<S, 2>;
        constexpr S    top  = sketch::crossover_max_frequency<S>;
        const S        up   = std::nextafter(top, S(1));
        constexpr auto most = sketch::detail::k_crossover_g_high<S>;
        static_assert(!(top < static_cast<S>(0.49)) && !(top > static_cast<S>(0.49)), "the S nearest 0.49");
        EXPECT_LE(std::fabs(static_cast<double>(top) - 0.49),
                  0.5 * (static_cast<double>(up) - static_cast<double>(top)));
        const auto made = design::from_spec({{top}});
        ASSERT_TRUE(made.has_value());
        EXPECT_TRUE(design::from_spec({{S(23520.0) / S(48000.0)}}).has_value());
        EXPECT_TRUE(moving::from_spec({{top}}, 480).has_value());
        const auto refused = design::from_spec({{up}});
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(refused.error(), catenae::status::out_of_range);
        const auto also = moving::from_spec({{up}}, 480);
        ASSERT_FALSE(also.has_value());
        EXPECT_EQ(also.error(), catenae::status::out_of_range);
        // As tables: the tangent of each, by the maths library and by the fit.
        constexpr catenae::svf_numbers none{};
        constexpr design               rom = design::from_table({{sketch::g_fit(top)}}, none);
        static_assert(rom.g()[0] <= most, "a constant of the highest corner");
        for (const S g : {sketch::g_of(top), sketch::g_fit(top), most}) {
            EXPECT_EQ(crossover_test::bits_of(design::from_table({{g}}, none).g()[0]), crossover_test::bits_of(g));
            EXPECT_EQ(moving::from_table({{g}}, none, 64).ramp_frames, 64U);
        }
        for (const S g : {sketch::g_of(up), sketch::g_fit(up), std::nextafter(most, S(100))}) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table({{g}}, none)));
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                                 static_cast<void>(moving::from_table({{g}}, none, 64)));
        }
        std::printf(
            "[ crossover ] the highest corner, %s: %.17g cycles per sample is taken, g %.17g by the tangent and "
            "%.17g by the fit; the next above it, %.17g, is refused, g %.17g and %.17g; the bound between them "
            "is %.17g\n",
            crossover_test::name_of<S>(), static_cast<double>(top), static_cast<double>(sketch::g_of(top)),
            static_cast<double>(sketch::g_fit(top)), static_cast<double>(up), static_cast<double>(sketch::g_of(up)),
            static_cast<double>(sketch::g_fit(up)), static_cast<double>(most));
    }

    // The scratch its designer holds is the longest band's path: 68 sections at the most a `float` design
    // holds. crossover/bounds.cpp walks every path against this count.
    TEST(CrossoverPlan, TheLongestPathIsTheShapesOwn) {
        static_assert(sketch::crossover_path_sections(2, 4) == 2, "two bands of LR4");
        static_assert(sketch::crossover_path_sections(4, 4) == 5, "a side, an all-pass and a side");
        static_assert(sketch::crossover_path_sections(16, 8) == 38, "");
        static_assert(sketch::crossover_path_sections(14, 16) == 68, "");
        static_assert(sizeof(sketch::detail::section_numbers<float>) == 44
                          && sizeof(sketch::detail::section_numbers<double>) == 88,
                      "what the card says a section costs");
        std::size_t most = 0;
        for (std::size_t order = 1; order <= sketch::max_order; ++order) {
            for (std::size_t bands = 2; bands <= sketch::crossover_max_bands; ++bands) {
                const std::size_t bytes =
                    (bands - 1) * sketch::crossover_words(order) * sizeof(float) + sizeof(catenae::svf_numbers);
                if (bytes <= catenae::max_configuration_bytes) {
                    most = std::max(most, sketch::crossover_path_sections(bands, order));
                }
            }
        }
        EXPECT_EQ(most, 68U);
    }

    /// A value that is not finite in one channel of either form: it stays in that channel's every band,
    /// past a new design, until a reset, and the other channel never sees it.
    template <typename S, redesign Form>
    void not_finite(S bad) {
        using stage_t     = crossover<S, 2, 4, 4, Form>;
        const auto first  = crossover_test::one_of<stage_t>(crossover_spec<S, 4>{});
        const auto second = crossover_test::one_of<stage_t>(crossover_spec<S, 4>{}.with_frequency(0, S(0.001)));
        ASSERT_TRUE(first.has_value() && second.has_value());
        crossover_test::rig<S, 2, 4, 4, Form> mine(*first);
        std::vector<S>                        in(2 * 1000, S(0.25));
        in[2 * 100]             = bad;
        const auto finite_bands = [](const std::vector<S>& out, std::size_t channel) {
            std::size_t n = 0;
            for (std::size_t b = 0; b < 4; ++b) {
                n += std::isfinite(out[out.size() - 8 + 2 * b + channel]) ? std::size_t{1} : std::size_t{0};
            }
            return n;
        };
        auto out = mine.run(in);
        EXPECT_EQ(finite_bands(out, 0), 0U);
        EXPECT_EQ(finite_bands(out, 1), 4U);
        in[2 * 100] = S(0.25);
        mine.stage.set_design(second->design());
        out = mine.run(in);
        EXPECT_EQ(finite_bands(out, 0), 0U);
        EXPECT_EQ(finite_bands(out, 1), 4U);
        catenae::stage_traits<stage_t>::reset(mine.stage, mine.st);
        out = mine.run(in);
        EXPECT_EQ(finite_bands(out, 0) + finite_bands(out, 1), 8U);
    }

    // A Limit, as `svf`'s and `biquad`'s: `sanitize` before the crossover is the remedy.
    TYPED_TEST(CrossoverStage, AValueThatIsNotFiniteStaysUntilAReset) {
        using S = TypeParam;
        for (const S bad : {std::numeric_limits<S>::quiet_NaN(), std::numeric_limits<S>::infinity()}) {
            not_finite<S, redesign::steps>(bad);
            not_finite<S, redesign::ramps>(bad);
        }
    }

    // What the designer refuses, each with its status.
    TYPED_TEST(CrossoverStage, TheDesignerRefuses) {
        using S      = TypeParam;
        using design = crossover_design<S, 3, 4>;
        const crossover_spec<S, 3> good{{S(0.01), S(0.1)}};
        ASSERT_TRUE(design::from_spec(good).has_value());
        // A status as its code, 0 for a design made.
        const auto status_of = [](const crossover_spec<S, 3>& spec) {
            const auto made = design::from_spec(spec);
            return made.has_value() ? 0 : static_cast<int>(made.error());
        };
        constexpr int invalid = static_cast<int>(catenae::status::invalid_argument);
        constexpr int outside = static_cast<int>(catenae::status::out_of_range);
        EXPECT_EQ(status_of({{std::numeric_limits<S>::quiet_NaN(), S(0.1)}}), invalid);
        EXPECT_EQ(status_of({{S(0.01), std::numeric_limits<S>::infinity()}}), invalid);
        EXPECT_EQ(status_of({{S(0.1), S(0.01)}}), invalid);
        EXPECT_EQ(status_of({{S(0.1), S(0.1)}}), invalid);
        EXPECT_EQ(status_of({{catenae::svf_min_frequency<S> / S(2), S(0.1)}}), outside);
        EXPECT_EQ(status_of({{S(0.0), S(0.1)}}), outside);
        EXPECT_EQ(status_of({{S(-0.1), S(0.1)}}), outside);
        EXPECT_EQ(status_of({{S(0.1), S(0.5)}}), outside);
        EXPECT_EQ(status_of({{catenae::svf_min_frequency<S>, sketch::crossover_max_frequency<S>}}), 0);
        EXPECT_EQ(status_of({{S(0.1), std::nextafter(sketch::crossover_max_frequency<S>, S(1))}}), outside);
        EXPECT_EQ(status_of({{S(0.1), catenae::svf_max_frequency<S>}}), outside);
        // Too close: two frequencies that ascend and whose `g` is one word. Searched for, so it is one.
        std::size_t found = 0;
        S           at    = S(0.01);
        for (int i = 0; i < 4000 && found == 0; ++i) {
            const S next = std::nextafter(at, S(1));
            if (crossover_test::bits_of(sketch::g_of(at)) == crossover_test::bits_of(sketch::g_of(next))) {
                EXPECT_EQ(status_of({{at, next}}), outside);
                std::printf(
                    "[ crossover ] too close, %s: %.17g and the next value above it are one g, %.17g: refused\n",
                    crossover_test::name_of<S>(), static_cast<double>(at), static_cast<double>(sketch::g_of(at)));
                ++found;
            }
            at = next;
        }
        EXPECT_EQ(found, 1U);
        // The static form's stage and the moving form's, and a ramp longer than the longest.
        EXPECT_EQ((crossover<S, 1, 3, 4, redesign::steps>::from_spec({{S(0.1), S(0.01)}}).error()),
                  catenae::status::invalid_argument);
        EXPECT_EQ((crossover<S, 1, 3>::from_spec({{S(0.1), S(0.01)}}, 64).error()), catenae::status::invalid_argument);
        EXPECT_EQ((crossover<S, 1, 3>::from_spec(good, sketch::crossover_max_ramp_frames + 1).error()),
                  catenae::status::out_of_range);
        EXPECT_TRUE((crossover<S, 1, 3>::from_spec(good, sketch::crossover_max_ramp_frames).has_value()));
    }

} // namespace
