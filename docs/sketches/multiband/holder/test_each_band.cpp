// Copyright 2026 Timothy Place

/// @file test_each_band.cpp
/// @brief `each_band`: its channels, its alignment, its counts and tails, in place, its lookup, its
/// backings, and that it is nested `parallel`s bit for bit.
///
/// Throwaway (docs/sketches/multiband).

#include <array>
#include <cstdio>
#include <cstring>
#include <tuple>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/delay_line.h"
#include "catenae/fir.h"
#include "catenae/interleave.h"
#include "catenae/named.h"
#include "catenae/resample.h"
#include "catenae/steady.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/stages.h"
#include "holder_support.h"

namespace {

    using catenae::align;
    using catenae::delay;
    using catenae::gain;
    using catenae::mix;
    using catenae::name;
    using catenae::named;
    using catenae::port;
    using catenae::ratio;
    using catenae::operator|;
    using holder_test::channels;
    using holder_test::later;
    using holder_test::level;
    using holder_test::matrix;
    using holder_test::nested;
    using holder_test::nested_by_caller;
    using holder_test::noise;
    using holder_test::run_stage;
    using holder_test::same_bits;
    using sketch::each_band;
    using sketch::each_band_by_caller;

    constexpr bool same_terms(ratio a, ratio b) noexcept {
        return a.up == b.up && a.down == b.down;
    }

    // What the traits publish is the bands side by side.
    TEST(each_band, PortsAreTheBandsSideBySide) {
        using three = each_band<gain<float, 2>, mix<float, 3, 1>, delay<float, 1, 5>>;
        static_assert(std::is_same<three::input_port, port<float, 6>>::value, "2 + 3 + 1");
        static_assert(std::is_same<three::output_port, port<float, 4>>::value, "2 + 1 + 1");
        static_assert(three::bands == 3 && three::input_channel(1) == 2 && three::input_channel(2) == 5
                          && three::output_channel(1) == 2 && three::output_channel(2) == 3,
                      "where each starts");
        static_assert(
            std::is_same<decltype(each_band{level<float, 2>(1.0), matrix<float, 3, 1>(), delay<float, 1, 5>{}}),
                         three>::value,
            "each_band{a, b, c} deduces its bands");

        // Each band reads its own channels and writes its own, as it does alone, later by its wait.
        const three stage{level<float, 2>(0.5), mix<float, 3, 1>({0.25f, -0.5f, 0.75f}, 0), delay<float, 1, 5>{}};
        const auto  in  = noise<float>(700, 6);
        const auto  out = run_stage(stage, in, 37);
        const auto  a   = run_stage(level<float, 2>(0.5), channels(in, 6, 0, 2), 700);
        const auto  b   = run_stage(mix<float, 3, 1>({0.25f, -0.5f, 0.75f}, 0), channels(in, 6, 2, 3), 700);
        const auto  c   = run_stage(delay<float, 1, 5>{}, channels(in, 6, 5, 1), 700);
        EXPECT_TRUE(same_bits(channels(out, 4, 0, 2), later(a, 2, 5)));
        EXPECT_TRUE(same_bits(channels(out, 4, 2, 1), later(b, 1, 5)));
        EXPECT_TRUE(same_bits(channels(out, 4, 3, 1), c));
    }

    // One band is that stage.
    TEST(each_band, OfOneIsItsStage) {
        const each_band<gain<float, 2>> one{level<float, 2>(0.3)};
        const auto                      in = noise<float>(500, 2);
        EXPECT_TRUE(same_bits(run_stage(one, in, 91), run_stage(level<float, 2>(0.3), in, 91)));
    }

    // Every band waits for the latest, and the holder's latency is that one's, exactly.
    TEST(each_band, ByTypeEveryBandWaitsForTheLatest) {
        using four = each_band<delay<float, 1, 3>, gain<float, 2>, delay<float, 1, 70>, delay<float, 2, 69>>;
        static_assert(four::has_exact_latency && same_terms(four::exact_latency, ratio{70, 1}), "the latest's");
        const four stage{delay<float, 1, 3>{}, level<float, 2>(0.5), delay<float, 1, 70>{}, delay<float, 2, 69>{}};
        EXPECT_EQ(stage.latency().nominal, 70.0f);
        EXPECT_EQ(stage.latency().deviation, 0.0f);
        EXPECT_EQ(stage.tail_frames(), 70u);
        EXPECT_EQ(stage.practical_tail_frames(), 70u);
        const auto in  = noise<float>(900, 6);
        const auto out = run_stage(stage, in, 53);
        EXPECT_TRUE(same_bits(channels(out, 6, 0, 1), later(channels(in, 6, 0, 1), 1, 70)));
        EXPECT_TRUE(same_bits(channels(out, 6, 1, 2),
                              later(run_stage(level<float, 2>(0.5), channels(in, 6, 1, 2), 900), 2, 70)));
        EXPECT_TRUE(same_bits(channels(out, 6, 3, 1), later(channels(in, 6, 3, 1), 1, 70)));
        EXPECT_TRUE(same_bits(channels(out, 6, 4, 2), later(channels(in, 6, 4, 2), 2, 70)));
    }

    // By the caller nothing waits: the latency is the latest's nominal, its deviation down to the
    // earliest's, as nested parallels say it.
    TEST(each_band, ByCallerNoBandWaits) {
        using three = each_band_by_caller<delay<float, 1, 5>, gain<float, 1>, delay<float, 1, 9>>;
        static_assert(!three::has_exact_latency && same_terms(three::exact_latency, ratio{0, 1}), "not exact");
        const three stage{delay<float, 1, 5>{}, level<float, 1>(0.25), delay<float, 1, 9>{}};
        EXPECT_EQ(stage.latency().nominal, 9.0f);
        EXPECT_EQ(stage.latency().deviation, 9.0f);
        const auto in  = noise<float>(400, 3);
        const auto out = run_stage(stage, in, 50);
        EXPECT_TRUE(same_bits(channels(out, 3, 0, 1), later(channels(in, 3, 0, 1), 1, 5)));
        EXPECT_TRUE(same_bits(channels(out, 3, 1, 1), run_stage(level<float, 1>(0.25), channels(in, 3, 1, 1), 400)));
        EXPECT_TRUE(same_bits(channels(out, 3, 2, 1), later(channels(in, 3, 2, 1), 1, 9)));

        // The widest deviation, whichever band's, reaching the earliest.
        const auto low = catenae::biquad<float, 1>::from_spec(catenae::biquad_spec{}.with_frequency(0.01)).value();
        ASSERT_GT(low.latency().deviation, 0.0f);
        const each_band_by_caller<gain<float, 1>, catenae::biquad<float, 1>, gain<float, 1>> filtered{
            level<float, 1>(1.0), low, level<float, 1>(1.0)};
        EXPECT_EQ(filtered.latency().nominal, low.latency().nominal);
        EXPECT_EQ(filtered.latency().deviation, low.latency().deviation + low.latency().nominal);
    }

    // Counts at 1:2, where a band's latency is half a frame, and the tail in input frames of a delay
    // counted in output frames.
    TEST(each_band, CountsAndTailsAtARatio) {
        using up   = catenae_fixtures::up2_toy<1>;
        using pair = each_band_by_caller<up, catenae_fixtures::up2_toy<2>>;
        static_assert(same_terms(pair::rate_ratio, ratio{2, 1}) && pair::output_quantum == 2 && !pair::is_in_place,
                      "2:1");
        EXPECT_EQ(pair::outputs_for(pair::state{}, 10), 20u);
        EXPECT_EQ(pair::frames_needed(pair::state{}, 7), 4u);
        EXPECT_EQ(pair::max_outputs_for(3), 6u);
        const auto in  = noise<float>(300, 3);
        const auto out = run_stage(pair{up{}, catenae_fixtures::up2_toy<2>{}}, in, 17);
        ASSERT_EQ(out.size(), 3u * 600u);
        EXPECT_TRUE(
            same_bits(channels(out, 3, 1, 2), run_stage(catenae_fixtures::up2_toy<2>{}, channels(in, 3, 1, 2), 300)));

        // Each band a chain that starts at 1:1 with a delay, then 1:2 with its half frame made whole.
        const auto whole_a = up{} | delay<float, 1, 2>{};
        const auto whole_b = up{} | delay<float, 1, 7>{};
        using a_t          = std::remove_const_t<decltype(whole_a)>;
        using b_t          = std::remove_const_t<decltype(whole_b)>;
        const each_band_by_caller<a_t, b_t> uneven{whole_a, whole_b};
        EXPECT_EQ(uneven.tail_frames(), std::max(whole_a.tail_frames(), whole_b.tail_frames()));
        EXPECT_EQ(uneven.latency().nominal, 7.5f);
        EXPECT_EQ(uneven.latency().deviation, 5.0f);
    }

    // A band that waits and whose own tail is the longest: its wait is added to it. A FIR of 31 taps, 15
    // late with a tail of 30, waits 5 for a delay of 20; at 1:2 an up2 waits an odd count for a stage of a
    // short tail, and the half input frame is counted as one.
    TEST(each_band, ATailCountsTheWait) {
        std::array<float, 31> taps{};
        taps[15]          = 1.0f;
        const auto fir    = catenae::fir<float, 1, 31>(catenae::fir_design<float, 31>::from_table(taps));
        const auto beside = each_band{fir, delay<float, 1, 20>{}};
        EXPECT_EQ(fir.tail_frames(), 30u);
        EXPECT_EQ(beside.tail_frames(), 35u);
        EXPECT_EQ(beside.practical_tail_frames(), 35u);

        // Whole at 1:2: the fixture's half frame and a two-tap FIR's, and a delay of the rest.
        using up_t                  = catenae::up2<float, 1>;
        constexpr std::size_t whole = up_t::exact_latency.up;
        const auto            up    = up_t{};
        const auto halves = catenae::fir<float, 1, 2>(catenae::fir_design<float, 2>::from_table({{0.5f, 0.5f}}));
        const auto last   = catenae_fixtures::up2_toy<1>{} | halves | delay<float, 1, whole + 6>{};
        const auto twice  = each_band{last, up};
        static_assert(same_terms(decltype(twice)::exact_latency, ratio{whole + 7, 1}), "it waits 7 output frames");
        ASSERT_GT(up.tail_frames() + 4, last.tail_frames());
        EXPECT_EQ(twice.tail_frames(), up.tail_frames() + 4);
        EXPECT_EQ(twice.practical_tail_frames(), up.practical_tail_frames() + 4);
    }

    // Aligned by type at 1:2, where a wait is counted in output frames and the tail in input frames: an
    // up2 waits 7 output frames for the band that is 7 later, which are 4 of the input's.
    TEST(each_band, AWaitAtARatioIsCountedInInputFrames) {
        const auto up   = catenae::up2<float, 1>{};
        const auto late = up | delay<float, 1, 7>{};
        const auto flat = each_band{up, late, up};
        const auto deep = nested(up, late, up);
        using up_t      = catenae::up2<float, 1>;
        static_assert(up_t::exact_latency.down == 1, "a whole count");
        static_assert(same_terms(decltype(flat)::exact_latency, ratio{up_t::exact_latency.up + 7, 1}), "the latest's");
        EXPECT_EQ(flat.tail_frames(), std::max(up.tail_frames() + 4, late.tail_frames()));
        EXPECT_EQ(flat.practical_tail_frames(), std::max(up.practical_tail_frames() + 4, late.practical_tail_frames()));
        const auto in = noise<float>(400, 3);
        EXPECT_TRUE(same_bits(run_stage(flat, in, 29), run_stage(deep, in, 29)));
        EXPECT_TRUE(same_bits(channels(run_stage(flat, in, 29), 3, 0, 1),
                              later(run_stage(up, channels(in, 3, 0, 1), 400), 1, 7)));
    }

    // In place only where every band keeps its channels: equal totals are not enough, because each
    // band is written before the next is read.
    TEST(each_band, InPlaceWhereEveryBandKeepsItsChannels) {
        static_assert(each_band<gain<float, 2>, delay<float, 1, 3>>::is_in_place, "one port");
        using crossed = each_band<mix<float, 1, 2>, mix<float, 2, 1>>;
        static_assert(std::is_same<crossed::input_port, crossed::output_port>::value && !crossed::is_in_place,
                      "one port of three channels, and a band that would write over the next one's input");
        static_assert(each_band<mix<float, 2, 2>, gain<float, 1>>::is_in_place,
                      "a band that is not in place is gathered");

        const each_band<mix<float, 2, 2>, delay<float, 1, 40>, gain<float, 2>> stage{
            mix<float, 2, 2>({0.5f, -0.25f, 0.125f, 1.0f}, 0), delay<float, 1, 40>{}, level<float, 2>(0.7)};
        using stage_t   = std::remove_const_t<decltype(stage)>;
        const auto in   = noise<float>(500, 5);
        const auto want = run_stage(stage, in, 500);
        auto       m    = std::make_unique<catenae::memory_of<stage_t>>();
        auto       over = in;
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, catenae::span<const float>(over), catenae::span<float>(over)),
                  500u);
        EXPECT_TRUE(same_bits(over, want));
    }

    // The residue is the largest and the view follows any band's.
    TEST(each_band, ResidueAndViewsFollowTheBands) {
        static_assert(!catenae::holds_view<each_band<gain<float, 1>, delay<float, 1, 2>>>::value, "none");
        static_assert(catenae::holds_view<each_band<gain<float, 1>, catenae_fixtures::table_gain<1>>>::value,
                      "the second's");
        static_assert(catenae::holds_view<each_band_by_caller<gain<float, 1>, catenae_fixtures::table_gain<1>>>::value,
                      "either way");
        const auto low = catenae::biquad<float, 1>::from_spec(catenae::biquad_spec{}.with_frequency(0.01)).value();
        const each_band_by_caller<gain<float, 1>, catenae::biquad<float, 1>, gain<float, 1>> stage{
            level<float, 1>(1.0), low, level<float, 1>(1.0)};
        const float residue = stage.flush_residue();
        const float own     = low.flush_residue();
        EXPECT_EQ(std::memcmp(&residue, &own, sizeof own), 0);
        EXPECT_EQ(stage.practical_tail_frames(), low.practical_tail_frames());
        EXPECT_EQ(stage.tail_frames(), low.tail_frames());
    }

    // A band found by position, by type and by name, in the configuration and in the state, by the
    // members and by the library's free functions.
    TEST(each_band, ABandIsFoundAsAChainsStageIs) {
        struct low;
        struct mid;
        struct high;
        using trim = gain<float, 2>;
        // Three bands of one type, each with a name.
        auto stage = each_band{name<low>(trim(0.1f, 0)), name<mid>(trim(0.2f, 0)), name<high>(trim(0.3f, 0))};
        static_assert(
            std::is_same<decltype(stage), each_band<named<low, trim>, named<mid, trim>, named<high, trim>>>::value, "");
        EXPECT_EQ(stage.stage<mid>().design().level, 0.2f);
        EXPECT_EQ(stage.stage<2>().design().level, 0.3f);
        EXPECT_EQ(catenae::stage<low>(stage).design().level, 0.1f);
        catenae::apply_design<high>(stage, trim::design_type{}.with_level(0.9f));
        catenae::apply_design<0>(stage, trim::design_type{}.with_level(0.8f));
        EXPECT_EQ(stage.stage<high>().design().level, 0.9f);
        EXPECT_EQ(stage.stage<low>().design().level, 0.8f);

        // By type where one band is of it, in a chain two hops down, and its state.
        using filter     = catenae::biquad<float, 2>;
        const auto shape = filter::from_spec(catenae::biquad_spec{}.with_frequency(0.02)).value();
        auto       c     = gain<float, 4>(1.0f, 0) | each_band_by_caller<filter, trim>{shape, trim(0.5f, 0)};
        catenae::apply_design<trim>(catenae::stage<1>(c), trim::design_type{}.with_level(0.75f));
        EXPECT_EQ(c.stage<1>().stage<1>().design().level, 0.75f);
        using holder = each_band_by_caller<filter, trim>;
        typename decltype(c)::state st{};
        c.reset(st);
        auto& held = decltype(c)::stage_state<1>(st);
        static_assert(std::is_same<decltype(holder::stage_state<filter>(held)), catenae::state_of<filter>&>::value,
                      "its state");
        EXPECT_EQ(static_cast<const void*>(&holder::stage_state<filter>(held)),
                  static_cast<const void*>(&holder::stage_state<0>(held)));
        const auto& still = held;
        EXPECT_EQ(static_cast<const void*>(&holder::stage_state<trim>(still)),
                  static_cast<const void*>(&holder::stage_state<1>(still)));
    }

    // Planar ports, each side alone and both, over spans the bands read and write themselves.
    TEST(each_band, CarriesPlanarPorts) {
        using to_planar = each_band<catenae::deinterleave<float, 2>, catenae::deinterleave<float, 1>>;
        using to_frames = each_band<catenae::interleave<float, 2>, catenae::interleave<float, 1>>;
        static_assert(std::is_same<to_planar::output_port, port<float, 3, catenae::layout::planar>>::value, "planar");
        static_assert(std::is_same<to_frames::input_port, port<float, 3, catenae::layout::planar>>::value, "planar");
        const auto round = to_planar{catenae::deinterleave<float, 2>{}, catenae::deinterleave<float, 1>{}}
                           | to_frames{catenae::interleave<float, 2>{}, catenae::interleave<float, 1>{}};
        const auto in = noise<float>(300, 3);
        EXPECT_TRUE(same_bits(holder_test::run(round, in, 71), in));

        // Both sides planar, the bands of unlike latency: against nested parallels.
        const auto late = catenae::interleave<float, 1>{} | delay<float, 1, 6>{} | catenae::deinterleave<float, 1>{};
        const auto pair = catenae::interleave<float, 2>{} | level<float, 2>(0.5) | delay<float, 2, 2>{}
                          | catenae::deinterleave<float, 2>{};
        const auto wrap = [](const auto& stage) {
            return catenae::deinterleave<float, 3>{} | stage | catenae::interleave<float, 3>{};
        };
        const auto flat = holder_test::run(wrap(each_band{pair, late}), in, 71);
        EXPECT_TRUE(same_bits(flat, holder_test::run(wrap(nested(pair, late)), in, 71)));
        EXPECT_TRUE(same_bits(channels(flat, 3, 0, 2),
                              later(run_stage(level<float, 2>(0.5), channels(in, 3, 0, 2), 300), 2, 6)));
        EXPECT_TRUE(same_bits(channels(flat, 3, 2, 1), later(channels(in, 3, 2, 1), 1, 6)));

        // A planar output at 1:2, over one call of more than a chunk, which a chain would never hand it: its
        // place counts output frames.
        const auto up_planar                   = catenae::up2<float, 1>{} | catenae::deinterleave<float, 1>{};
        const auto up_flat                     = each_band{up_planar, up_planar, up_planar};
        using up_flat_t                        = std::remove_const_t<decltype(up_flat)>;
        auto                                um = std::make_unique<catenae::memory_of<up_flat_t>>();
        std::vector<float>                  wide(3 * 600);
        std::array<catenae::span<float>, 3> wide_to{};
        for (std::size_t c = 0; c < 3; ++c) {
            wide_to[c] = catenae::span<float>(wide.data() + c * 600, 600);
        }
        up_flat.reset(um->state);
        EXPECT_EQ(up_flat.run(um->state, um->workspace, catenae::span<const float>(in.data(), in.size()), wide_to),
                  600u);
        for (std::size_t c = 0; c < 3; ++c) {
            const std::vector<float> one(wide.begin() + static_cast<std::ptrdiff_t>(c * 600),
                                         wide.begin() + static_cast<std::ptrdiff_t>((c + 1) * 600));
            EXPECT_TRUE(same_bits(one, run_stage(catenae::up2<float, 1>{}, channels(in, 3, c, 1), 300))) << c;
        }

        // In place where every band is: over the spans themselves.
        using inplace = each_band<holder_test::planar_scale<1>, holder_test::planar_scale<2>>;
        static_assert(inplace::is_in_place, "planar, every band in place");
        static_assert(!each_band<holder_test::planar_scale<1>, std::remove_const_t<decltype(late)>>::is_in_place,
                      "a planar band is not gathered, so one that is not in place cannot be made to be");
        const inplace      scale{holder_test::planar_scale<1>(0.5f), holder_test::planar_scale<2>(0.25f)};
        std::vector<float> x      = noise<float>(3, 150);
        const auto         before = x;
        std::array<catenae::span<const float>, 3> from{};
        std::array<catenae::span<float>, 3>       to{};
        for (std::size_t c = 0; c < 3; ++c) {
            from[c] = catenae::span<const float>(x.data() + c * 150, 150);
            to[c]   = catenae::span<float>(x.data() + c * 150, 150);
        }
        auto m = std::make_unique<catenae::memory_of<inplace>>();
        scale.reset(m->state);
        EXPECT_EQ(scale.run(m->state, m->workspace, from, to), 150u);
        for (std::size_t i = 0; i < x.size(); ++i) {
            ASSERT_EQ(x[i], before[i] * (i < 150 ? 0.5f : 0.25f)) << i;
        }
    }

    // Each backing reaches the band that names it, sized in the bands' order.
    TEST(each_band, CarriesBackings) {
        struct near;
        struct far;
        using lag = catenae_fixtures::lagged<float, 2>;
        const lag  a({30, 100});
        const lag  b({480, 1000});
        const auto stage = each_band_by_caller{name<near>(a), level<float, 1>(0.5), name<far>(b)};
        const auto same  = nested_by_caller(name<near>(a), level<float, 1>(0.5), name<far>(b));
        using traits     = catenae::stage_traits<std::remove_const_t<decltype(stage)>>;
        static_assert(traits::has_backing && !traits::owns_backing && traits::backings::size == 2, "the members'");
        static_assert(
            std::is_same<traits::backings,
                         typename catenae::stage_traits<std::remove_const_t<decltype(same)>>::backings>::value,
            "as nested parallels publish them");
        const auto sizes = stage.backing_sizes();
        ASSERT_EQ(sizes.size(), 2u);
        EXPECT_EQ(sizes[0], a.backing_size());
        EXPECT_EQ(sizes[1], b.backing_size());
        std::vector<float> one(a.backing_size(), 1.0f);
        std::vector<float> two(b.backing_size(), 1.0f);
        const auto         in = noise<float>(1500, 5);
        // In either order at the chain's reset.
        const auto out = run_stage(stage, in, 77, catenae::backing<far>(two), catenae::backing<near>(one));
        EXPECT_TRUE(same_bits(channels(out, 5, 0, 2), later(channels(in, 5, 0, 2), 2, 30)));
        EXPECT_TRUE(same_bits(channels(out, 5, 3, 2), later(channels(in, 5, 3, 2), 2, 480)));
        EXPECT_TRUE(same_bits(out, run_stage(same, in, 77, catenae::backing<near>(one), catenae::backing<far>(two))));
    }

    // Nested parallels bit for bit: every count of bands from 2 to 8, bands of unlike stages, in one,
    // two and three channels, aligned by type.
    template <typename S, std::size_t Ch, std::size_t I>
    constexpr auto exact_band() {
        if constexpr (I % 4 == 0) {
            return level<S, Ch>(0.5 + static_cast<double>(I) / 16.0);
        }
        else if constexpr (I % 4 == 1) {
            return delay<S, Ch, 3 + 2 * I>{};
        }
        else if constexpr (I % 4 == 2) {
            return level<S, Ch>(-0.75) | delay<S, Ch, 70 - I>{};
        }
        else {
            return matrix<S, Ch, Ch>();
        }
    }

    template <typename S, std::size_t Ch, std::size_t... I>
    void against_nested(std::index_sequence<I...>) {
        SCOPED_TRACE(::testing::Message() << sizeof...(I) << " bands of " << Ch);
        const auto flat = each_band{exact_band<S, Ch, I>()...};
        const auto deep = nested(exact_band<S, Ch, I>()...);
        static_assert(std::is_same<typename decltype(flat)::input_port, typename decltype(deep)::input_port>::value,
                      "one port");
        static_assert(same_terms(decltype(flat)::exact_latency, decltype(deep)::exact_latency), "one latency");
        EXPECT_EQ(flat.tail_frames(), deep.tail_frames());
        EXPECT_EQ(flat.practical_tail_frames(), deep.practical_tail_frames());
        const auto in = noise<S>(700, Ch * sizeof...(I));
        for (const std::size_t call : {std::size_t{1}, std::size_t{37}, std::size_t{64}, std::size_t{700}}) {
            EXPECT_TRUE(same_bits(run_stage(flat, in, call), run_stage(deep, in, call))) << call;
        }
    }

    // The same through calls of random lengths, some empty, over storage full of 0xA5, to the end of a
    // flush, at two chunks of the chain's; in every format; and with values that are not finite.
    template <typename S, std::size_t Ch, std::size_t... I>
    void to_the_end(std::index_sequence<I...>) {
        const auto flat = catenae::chain(each_band{exact_band<S, Ch, I>()...});
        const auto deep = catenae::chain(nested(exact_band<S, Ch, I>()...));
        using value     = typename decltype(flat)::input_port::value_type;
        auto in         = noise<value>(1311, Ch * sizeof...(I));
        if constexpr (std::is_floating_point<value>::value) {
            in[10]              = value{-0.0};
            in[701]             = std::numeric_limits<value>::quiet_NaN();
            in[in.size() - 900] = std::numeric_limits<value>::infinity();
        }
        const auto want = holder_test::run_to_the_end(deep, in, 1, 200);
        EXPECT_EQ(want.size(), (1311 + flat.tail_frames()) * Ch * sizeof...(I));
        EXPECT_TRUE(same_bits(holder_test::run_to_the_end(flat, in, 2, 90), want));
        EXPECT_TRUE(same_bits(holder_test::run_to_the_end(catenae::with_chunk<7>(flat), in, 3, 200), want));
        EXPECT_TRUE(same_bits(holder_test::run_to_the_end(catenae::with_chunk<300>(flat), in, 4, 900), want));
    }

    TEST(each_band, IsNestedParallelsToTheEndOfAFlush) {
        to_the_end<float, 1>(std::make_index_sequence<2>{});
        to_the_end<float, 2>(std::make_index_sequence<5>{});
        to_the_end<double, 3>(std::make_index_sequence<8>{});
        to_the_end<catenae::q15, 1>(std::make_index_sequence<7>{});
        to_the_end<catenae::q31, 2>(std::make_index_sequence<6>{});
        to_the_end<catenae::q4_27, 2>(std::make_index_sequence<7>{});
        to_the_end<float, 1>(std::make_index_sequence<20>{});
        std::printf(
            "[ holder ] and to the end of a flush: float, double, q15, q31 and Q4.27, chunks of 7, 64 and 300, 2 to "
            "20 bands: the same bits\n");
    }

    template <typename S, std::size_t Ch>
    void against_nested_2_to_8() {
        against_nested<S, Ch>(std::make_index_sequence<2>{});
        against_nested<S, Ch>(std::make_index_sequence<3>{});
        against_nested<S, Ch>(std::make_index_sequence<4>{});
        against_nested<S, Ch>(std::make_index_sequence<5>{});
        against_nested<S, Ch>(std::make_index_sequence<6>{});
        against_nested<S, Ch>(std::make_index_sequence<7>{});
        against_nested<S, Ch>(std::make_index_sequence<8>{});
    }

    TEST(each_band, IsNestedParallelsBitForBit) {
        against_nested_2_to_8<float, 1>();
        against_nested_2_to_8<float, 2>();
        against_nested_2_to_8<double, 2>();
        against_nested_2_to_8<float, 3>();
        std::printf("[ holder ] each_band against nested parallel: 2 to 8 bands, 1 to 3 channels, calls of 1, 37, 64 "
                    "and 700: the same bits\n");
    }

} // namespace
