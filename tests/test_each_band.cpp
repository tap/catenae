/// @file test_each_band.cpp
/// @brief The holder of bands (include/catenae/each_band.h): its channels, its two alignments, its
/// counts and tails, what it holds in its workspace and its state, in place, its lookups, the
/// backings and the events that reach a band, and that it is nested `parallel`s bit for bit.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/convert.h"
#include "catenae/delay.h"
#include "catenae/fir.h"
#include "catenae/interleave.h"
#include "catenae/named.h"
#include "catenae/overlay.h"
#include "catenae/peak_meter.h"
#include "catenae/resample.h"
#include "catenae/steady.h"
#include "catenae/svf.h"
#include "catenae/tap.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/harness.h"
#include "each_band_support.h"

// A named namespace: in an anonymous one, the members no test calls would be unneeded to clang.
namespace each_band_fixture {

    /// A copy that says its tail has no end, as a stage that rings for ever does.
    class endless : public catenae::one_to_one {
      public:
        using input_port                        = catenae::port<float, 1>;
        using output_port                       = catenae::port<float, 1>;
        static constexpr bool is_in_place       = true;
        static constexpr bool has_exact_latency = true;
        static constexpr bool rests_at_zero     = true;

        static constexpr catenae::ratio exact_latency{0, 1};

        struct state {};

        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            std::copy(in.begin(), in.end(), out.begin());
            return in.size();
        }

        catenae::stage_latency latency() const noexcept {
            return {0.0f, 0.0f};
        }

        std::size_t tail_frames() const noexcept {
            return std::numeric_limits<std::size_t>::max();
        }

        std::size_t practical_tail_frames() const noexcept {
            return std::numeric_limits<std::size_t>::max();
        }

        float flush_residue() const noexcept {
            return 0.0f;
        }
    };

} // namespace each_band_fixture


namespace catenae {

    template <>
    struct is_stage<each_band_fixture::endless> : std::true_type {};

} // namespace catenae


namespace {

    using catenae::delay;
    using catenae::each_band;
    using catenae::each_band_by_caller;
    using catenae::gain;
    using catenae::mix;
    using catenae::name;
    using catenae::named;
    using catenae::port;
    using catenae::ratio;
    using catenae::operator|;
    using each_band_support::channels;
    using each_band_support::later;
    using each_band_support::level;
    using each_band_support::matrix;
    using each_band_support::nested;
    using each_band_support::nested_by_caller;
    using each_band_support::noise;
    using each_band_support::planar_scale;
    using each_band_support::run_stage;
    using each_band_support::run_to_the_end;
    using each_band_support::same_bits;

    constexpr bool same_terms(ratio a, ratio b) noexcept {
        return a.up == b.up && a.down == b.down;
    }

    /// A holder's state, or its workspace, of `Stages` aligned by type.
    template <typename... Stages>
    using state_t = typename each_band<Stages...>::state;

    template <typename... Stages>
    using workspace_t = typename each_band<Stages...>::workspace;

    /// The low-pass the tests put in a band, its latency not exact: a cookbook section.
    template <typename S = float, std::size_t Ch = 1>
    catenae::biquad<S, Ch> low_pass(double frequency = 0.01) {
        return catenae::biquad<S, Ch>::from_spec(catenae::biquad_spec{}.with_frequency(frequency)).value();
    }

    /// A stage run once over the whole of interleaved `in`, longer than a chunk, which no chain asks of it.
    template <typename T, typename S>
    std::vector<S> run_once(const T& stage, const std::vector<S>& in) {
        const std::size_t frames = in.size() / T::input_port::channels;
        auto              m      = std::make_unique<catenae::memory_of<T>>();
        std::vector<S>    out(T::max_outputs_for(frames) * T::output_port::channels);
        catenae::stage_traits<T>::reset(stage, m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, catenae::span<const S>(in), catenae::span<S>(out)),
                  T::max_outputs_for(frames));
        return out;
    }

    // --- Each stage on its own channels ----------------------------------------------------------

    // What the traits publish is the bands side by side, and each reads and writes its own channels as it
    // does alone, later by its wait.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-002, scope=function)
    TEST(each_band, PortsAreTheBandsSideBySide) {
        using three = each_band<gain<float, 2>, mix<float, 3, 1>, delay<float, 1, 5>>;
        static_assert(std::is_same<three::input_port, port<float, 6>>::value, "2 + 3 + 1");
        static_assert(std::is_same<three::output_port, port<float, 4>>::value, "2 + 1 + 1");
        static_assert(three::bands == 3 && three::input_channel(0) == 0 && three::input_channel(1) == 2
                          && three::input_channel(2) == 5,
                      "where each band's input starts");
        static_assert(three::output_channel(0) == 0 && three::output_channel(1) == 2 && three::output_channel(2) == 3,
                      "and its output");
        static_assert(same_terms(three::rate_ratio, ratio{1, 1}) && three::input_group == 1
                          && three::output_quantum == 1 && same_terms(three::max_shortfall, ratio{0, 1})
                          && same_terms(three::max_lead, ratio{0, 1}),
                      "frame by frame");
        static_assert(
            std::is_same<decltype(each_band{level<float, 2>(1.0), matrix<float, 3, 1>(), delay<float, 1, 5>{}}),
                         three>::value,
            "each_band{a, b, c} deduces its bands");
        static_assert(std::is_same<decltype(each_band_by_caller{level<float, 2>(1.0), delay<float, 1, 5>{}}),
                                   each_band_by_caller<gain<float, 2>, delay<float, 1, 5>>>::value,
                      "and so does the other");

        const auto  sum = mix<float, 3, 1>({0.25f, -0.5f, 0.75f}, 0);
        const three stage{level<float, 2>(0.5), sum, delay<float, 1, 5>{}};
        const auto  in  = noise<float>(700, 6);
        const auto  out = run_stage(stage, in, 37);
        const auto  a   = run_stage(level<float, 2>(0.5), channels(in, 6, 0, 2), 700);
        const auto  b   = run_stage(sum, channels(in, 6, 2, 3), 700);
        const auto  c   = run_stage(delay<float, 1, 5>{}, channels(in, 6, 5, 1), 700);
        EXPECT_TRUE(same_bits(channels(out, 4, 0, 2), later(a, 2, 5)));
        EXPECT_TRUE(same_bits(channels(out, 4, 2, 1), later(b, 1, 5)));
        EXPECT_TRUE(same_bits(channels(out, 4, 3, 1), c));
        EXPECT_TRUE(same_bits(run_once(stage, in), out));
    }

    // One band is that stage.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-006, scope=function)
    TEST(each_band, OfOneIsItsStage) {
        const auto                      in = noise<float>(500, 2);
        const each_band<gain<float, 2>> one{level<float, 2>(0.3)};
        EXPECT_TRUE(same_bits(run_stage(one, in, 91), run_stage(level<float, 2>(0.3), in, 91)));

        // One that is not in place reads the input's buffer, which is its own width.
        const each_band<mix<float, 2, 2>> crossed{matrix<float, 2, 2>()};
        EXPECT_TRUE(same_bits(run_stage(crossed, in, 91), run_stage(matrix<float, 2, 2>(), in, 91)));
    }

    /// Band I of four unlike stages in turn, every latency exact.
    template <typename S, std::size_t Ch, std::size_t I>
    constexpr auto exact_band() {
        if constexpr (I % 4 == 0) {
            return level<S, Ch>(0.5 + static_cast<double>(I) / 64.0);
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

    /// The holder against nested `parallel`s: the numbers both publish; every bit from storage full of 0xA5
    /// to the end of a flush, the calls of either of lengths of their own, some empty; and every bit in one
    /// call. In floating point some of the input is not finite.
    template <typename S, std::size_t Ch, std::size_t... I>
    void against_nested(std::index_sequence<I...>) {
        SCOPED_TRACE(::testing::Message() << sizeof...(I) << " bands of " << Ch);
        constexpr std::size_t frames = 1311;
        constexpr std::size_t width  = Ch * sizeof...(I);
        const auto            flat   = each_band{exact_band<S, Ch, I>()...};
        const auto            deep   = nested(exact_band<S, Ch, I>()...);
        using flat_t                 = std::remove_const_t<decltype(flat)>;
        using deep_t                 = std::remove_const_t<decltype(deep)>;
        using value                  = typename flat_t::input_port::value_type;
        static_assert(std::is_same<typename flat_t::input_port, typename deep_t::input_port>::value
                          && std::is_same<typename flat_t::output_port, typename deep_t::output_port>::value,
                      "one port a side");
        static_assert(same_terms(flat_t::exact_latency, deep_t::exact_latency), "one latency");
        EXPECT_EQ(flat.tail_frames(), deep.tail_frames());
        EXPECT_EQ(flat.practical_tail_frames(), deep.practical_tail_frames());

        auto in = noise<value>(frames, width);
        if constexpr (std::is_floating_point<value>::value) {
            in[10]              = value{-0.0};
            in[701]             = std::numeric_limits<value>::quiet_NaN();
            in[in.size() - 900] = std::numeric_limits<value>::infinity();
        }
        const auto want = run_to_the_end(catenae::chain<deep_t>(deep), in, 1, 200);
        ASSERT_EQ(want.size(), (frames + flat.tail_frames()) * width);
        EXPECT_TRUE(same_bits(run_to_the_end(catenae::chain<flat_t>(flat), in, 2, 90), want));
        EXPECT_TRUE(
            same_bits(run_once(flat, in),
                      std::vector<value>(want.begin(), want.begin() + static_cast<std::ptrdiff_t>(frames * width))));
    }

    // Nested parallels bit for bit, in every format and at 2 to 20 bands.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-002, scope=function)
    TEST(each_band, IsNestedParallelsBitForBitInFloat) {
        against_nested<float, 1>(std::make_index_sequence<2>{});
        against_nested<float, 3>(std::make_index_sequence<3>{});
        against_nested<float, 2>(std::make_index_sequence<4>{});
        against_nested<float, 2>(std::make_index_sequence<5>{});
        against_nested<float, 1>(std::make_index_sequence<8>{});
        against_nested<float, 1>(std::make_index_sequence<20>{});
    }

    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-002, scope=function)
    TEST(each_band, IsNestedParallelsBitForBitInDouble) {
        against_nested<double, 2>(std::make_index_sequence<3>{});
        against_nested<double, 3>(std::make_index_sequence<8>{});
    }

    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-002, scope=function)
    TEST(each_band, IsNestedParallelsBitForBitInFixedPoint) {
        against_nested<catenae::q15, 1>(std::make_index_sequence<7>{});
        against_nested<catenae::q31, 2>(std::make_index_sequence<6>{});
        against_nested<catenae::q4_27, 2>(std::make_index_sequence<7>{});
    }

    // A value a stage would lose that is not finite stays in its band.
    // @relation(CAT-EACH-BAND-001, scope=function)
    TEST(each_band, ABandDoesNotHearAnother) {
        const auto stage = each_band_by_caller{low_pass(), level<float, 1>(0.5), low_pass(0.02)};
        auto       in    = noise<float>(400, 3);
        const auto clean = run_stage(stage, in, 57);
        in[3 * 100]      = std::numeric_limits<float>::quiet_NaN(); // the first band's
        const auto wild  = run_stage(stage, in, 57);
        EXPECT_FALSE(same_bits(channels(wild, 3, 0, 1), channels(clean, 3, 0, 1)));
        EXPECT_TRUE(same_bits(channels(wild, 3, 1, 2), channels(clean, 3, 1, 2)));
    }

    // --- Alignment -------------------------------------------------------------------------------

    // Every band waits for the latest, and the holder's latency is that one's, exactly.
    // @relation(CAT-EACH-BAND-004, CAT-EACH-BAND-008, scope=function)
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
        const auto two = run_stage(level<float, 2>(0.5), channels(in, 6, 1, 2), 900);
        EXPECT_TRUE(same_bits(channels(out, 6, 0, 1), later(channels(in, 6, 0, 1), 1, 70)));
        EXPECT_TRUE(same_bits(channels(out, 6, 1, 2), later(two, 2, 70)));
        EXPECT_TRUE(same_bits(channels(out, 6, 3, 1), later(channels(in, 6, 3, 1), 1, 70)));
        EXPECT_TRUE(same_bits(channels(out, 6, 4, 2), later(channels(in, 6, 4, 2), 2, 70)));
    }

    // A latency a stage writes unreduced is the frames it comes to.
    // @relation(CAT-EACH-BAND-004, scope=function)
    TEST(each_band, AWaitIsOfTheFramesALatencyComesTo) {
        using each_band_support::written_unreduced;
        using pair = each_band<written_unreduced<1>, gain<float, 1>>;
        static_assert(same_terms(pair::exact_latency, ratio{4, 1}), "4 frames, not 8");
        const pair stage{written_unreduced<1>{}, level<float, 1>(1.0)};
        const auto in  = noise<float>(200, 2);
        const auto out = run_stage(stage, in, 53);
        EXPECT_TRUE(same_bits(channels(out, 2, 0, 1), later(channels(in, 2, 0, 1), 1, 4)));
        EXPECT_TRUE(same_bits(channels(out, 2, 1, 1), later(channels(in, 2, 1, 1), 1, 4)));
    }

    // A holder of one band: `each_band{h}` is a copy of the holder h, and the type written holds it.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-009, scope=function)
    TEST(each_band, AHolderAsTheOneBandIsWrittenWithItsType) {
        const auto h      = each_band{level<float, 1>(0.5), delay<float, 1, 3>{}};
        using held_t      = std::remove_const_t<decltype(h)>;
        const auto copied = each_band{h};
        const auto one    = each_band<held_t>{h};
        static_assert(std::is_same<decltype(copied), const held_t>::value, "a copy");
        static_assert(one.bands == 1 && std::is_same<std::decay_t<decltype(one.stage<0>())>, held_t>::value, "held");
        const auto in = noise<float>(200, 2);
        EXPECT_TRUE(same_bits(run_stage(one, in, 53), run_stage(h, in, 64)));
    }

    // By the caller nothing waits: the latency is the latest's nominal, its deviation the widest band's and
    // the frames down to the earliest.
    // @relation(CAT-EACH-BAND-005, scope=function)
    TEST(each_band, ByCallerNoBandWaits) {
        using three = each_band_by_caller<delay<float, 1, 5>, gain<float, 1>, delay<float, 1, 9>>;
        static_assert(!three::has_exact_latency && same_terms(three::exact_latency, ratio{0, 1}), "not exact");
        static_assert(std::is_empty<decltype(three::state::lines)>::value, "no line");
        const three stage{delay<float, 1, 5>{}, level<float, 1>(0.25), delay<float, 1, 9>{}};
        EXPECT_EQ(stage.latency().nominal, 9.0f);
        EXPECT_EQ(stage.latency().deviation, 9.0f);
        EXPECT_EQ(stage.tail_frames(), 9u);
        const auto in  = noise<float>(400, 3);
        const auto out = run_stage(stage, in, 50);
        EXPECT_TRUE(same_bits(channels(out, 3, 0, 1), later(channels(in, 3, 0, 1), 1, 5)));
        EXPECT_TRUE(same_bits(channels(out, 3, 1, 1), run_stage(level<float, 1>(0.25), channels(in, 3, 1, 1), 400)));
        EXPECT_TRUE(same_bits(channels(out, 3, 2, 1), later(channels(in, 3, 2, 1), 1, 9)));

        // The widest deviation, whichever band's, reaching the earliest.
        const auto low = low_pass();
        ASSERT_GT(low.latency().deviation, 0.0f);
        const auto filtered = each_band_by_caller{level<float, 1>(1.0), low, level<float, 1>(1.0)};
        EXPECT_EQ(filtered.latency().nominal, low.latency().nominal);
        EXPECT_EQ(filtered.latency().deviation, low.latency().deviation + low.latency().nominal);

        // The earliest a band between, and the latest the first.
        const auto between = each_band_by_caller{delay<float, 1, 9>{}, delay<float, 1, 2>{}, delay<float, 1, 5>{}};
        EXPECT_EQ(between.latency().nominal, 9.0f);
        EXPECT_EQ(between.latency().deviation, 7.0f);
    }

    // The frames from the earliest band to the latest are counted once: nested parallels add a level's
    // spread to the one below's.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-005, scope=function)
    TEST(each_band, ByCallerTheDeviationReachesTheEarliestBandOnce) {
        const auto still = level<float, 1>(1.0);
        const auto three = each_band_by_caller{still, delay<float, 1, 10>{}, delay<float, 1, 20>{}};
        const auto pairs = nested_by_caller(still, delay<float, 1, 10>{}, delay<float, 1, 20>{});
        EXPECT_EQ(three.latency().nominal, 20.0f);
        EXPECT_EQ(three.latency().deviation, 20.0f);
        EXPECT_EQ(pairs.latency().deviation, 30.0f);
        const auto in = noise<float>(300, 3);
        EXPECT_TRUE(same_bits(run_stage(three, in, 41), run_stage(pairs, in, 41)));
    }

    // --- At a ratio ------------------------------------------------------------------------------

    // Counts at 1:2, where a band's latency is half a frame.
    // @relation(CAT-EACH-BAND-002, CAT-EACH-BAND-005, scope=function)
    TEST(each_band, CountsAtARatio) {
        using up   = catenae_fixtures::up2_toy<1>;
        using wide = catenae_fixtures::up2_toy<2>;
        using pair = each_band_by_caller<up, wide>;
        static_assert(same_terms(pair::rate_ratio, ratio{2, 1}) && pair::output_quantum == 2 && pair::input_group == 1
                          && !pair::is_in_place,
                      "2:1");
        EXPECT_EQ(pair::outputs_for(pair::state{}, 10), 20u);
        EXPECT_EQ(pair::frames_needed(pair::state{}, 7), 4u);
        EXPECT_EQ(pair::frames_needed(pair::state{}, 8), 4u);
        EXPECT_EQ(pair::max_outputs_for(3), 6u);
        const pair stage{up{}, wide{}};
        const auto in  = noise<float>(300, 3);
        const auto out = run_stage(stage, in, 17);
        ASSERT_EQ(out.size(), 3u * 600u);
        EXPECT_TRUE(same_bits(channels(out, 3, 0, 1), run_stage(up{}, channels(in, 3, 0, 1), 300)));
        EXPECT_TRUE(same_bits(channels(out, 3, 1, 2), run_stage(wide{}, channels(in, 3, 1, 2), 300)));
        EXPECT_TRUE(same_bits(run_once(stage, in), out)); // where a chunk is written counts output frames

        // Each band a chain, 1:2 and then a delay: the half frame counts in both numbers.
        const auto uneven = each_band_by_caller{up{} | delay<float, 1, 2>{}, up{} | delay<float, 1, 7>{}};
        EXPECT_EQ(uneven.tail_frames(),
                  std::max((up{} | delay<float, 1, 2>{}).tail_frames(), (up{} | delay<float, 1, 7>{}).tail_frames()));
        EXPECT_EQ(uneven.latency().nominal, 7.5f);
        EXPECT_EQ(uneven.latency().deviation, 5.0f);
    }

    // A band that waits and whose own tail is the longest: its wait is added to it. A FIR of 31 taps, 15
    // late with a tail of 30, waits 5 for a delay of 20; at 1:2 an up2 waits an odd count of output frames
    // for a stage of a short tail, and the half input frame is counted as one.
    // @relation(CAT-EACH-BAND-008, scope=function)
    TEST(each_band, ATailCountsTheWait) {
        std::array<float, 31> taps{};
        taps[15]          = 1.0f;
        const auto fir    = catenae::fir<float, 1, 31>(catenae::fir_design<float, 31>::from_table(taps));
        const auto beside = each_band{fir, delay<float, 1, 20>{}};
        EXPECT_EQ(fir.tail_frames(), 30u);
        EXPECT_EQ(beside.tail_frames(), 35u);
        EXPECT_EQ(beside.practical_tail_frames(), 35u);
        const auto first = each_band{delay<float, 1, 20>{}, fir}; // whichever band it is
        EXPECT_EQ(first.tail_frames(), 35u);
        EXPECT_EQ(first.practical_tail_frames(), 35u);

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

    // The two tails are each their own: a filter's practical tail is shorter than its exact one.
    // @relation(CAT-EACH-BAND-008, CAT-CHAIN-018, scope=function)
    TEST(each_band, TheTwoTailsAndTheResidueAreTheBands) {
        const auto low  = low_pass();
        const auto high = low_pass(0.2);
        ASSERT_GT(low.tail_frames(), low.practical_tail_frames());
        ASSERT_GT(low.practical_tail_frames(), high.practical_tail_frames());
        const auto stage = each_band_by_caller{level<float, 1>(1.0), low, high};
        EXPECT_EQ(stage.tail_frames(), std::max(low.tail_frames(), high.tail_frames()));
        EXPECT_EQ(stage.practical_tail_frames(), low.practical_tail_frames());

        // The largest residue, wherever it stands, told by its bits: a double stage's is a subnormal float,
        // which this thread reads as zero where it flushes to zero.
        const auto bits = catenae::detail::residue_bits;
        EXPECT_EQ(bits(stage.flush_residue()), std::max(bits(low.flush_residue()), bits(high.flush_residue())));
        const auto first = each_band_by_caller{low, level<float, 1>(1.0)};
        EXPECT_EQ(bits(first.flush_residue()), bits(low.flush_residue()));
        const auto wide = each_band_by_caller{low_pass<double, 1>(), level<double, 1>(1.0)};
        ASSERT_NE(bits(low_pass<double, 1>().flush_residue()), 0u);
        EXPECT_EQ(bits(wide.flush_residue()), bits(low_pass<double, 1>().flush_residue()));
    }

    // Aligned by type at 1:2, where a wait is counted in output frames and the tail in input frames: an
    // up2 waits 7 output frames for the band that is 7 later, which are 4 of the input's.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-004, CAT-EACH-BAND-008, scope=function)
    TEST(each_band, AWaitAtARatioIsCountedInInputFrames) {
        using up_t      = catenae::up2<float, 1>;
        const auto up   = up_t{};
        const auto late = up | delay<float, 1, 7>{};
        const auto flat = each_band{up, late, up};
        const auto deep = nested(up, late, up);
        static_assert(up_t::exact_latency.down == 1, "a whole count");
        static_assert(same_terms(decltype(flat)::exact_latency, ratio{up_t::exact_latency.up + 7, 1}), "the latest's");
        EXPECT_EQ(flat.tail_frames(), std::max(up.tail_frames() + 4, late.tail_frames()));
        EXPECT_EQ(flat.practical_tail_frames(), std::max(up.practical_tail_frames() + 4, late.practical_tail_frames()));
        const auto in  = noise<float>(400, 3);
        const auto out = run_stage(flat, in, 29);
        EXPECT_TRUE(same_bits(out, run_stage(deep, in, 29)));
        EXPECT_TRUE(same_bits(channels(out, 3, 0, 1), later(run_stage(up, channels(in, 3, 0, 1), 400), 1, 7)));
    }

    /// Bands of 1 frame in and L out: what the holder gives to the end of its flush is what nested
    /// parallels give, as far as it goes, and its tail is theirs or shorter.
    template <typename... Stages>
    void beside_nested_at_a_ratio(const Stages&... stages) {
        const auto flat = catenae::chain(each_band{stages...});
        const auto deep = catenae::chain(nested(stages...));
        using value     = typename decltype(flat)::input_port::value_type;
        const auto in   = noise<value>(1311, sizeof...(Stages));
        const auto a    = run_to_the_end(flat, in, 1, 200);
        const auto b    = run_to_the_end(deep, in, 2, 90);
        EXPECT_LE(flat.tail_frames(), deep.tail_frames());
        ASSERT_EQ(a.size(), 2 * (1311 + flat.tail_frames()) * sizeof...(Stages));
        ASSERT_LE(a.size(), b.size());
        EXPECT_TRUE(same_bits(a, std::vector<value>(b.begin(), b.begin() + static_cast<std::ptrdiff_t>(a.size()))));
        // What it leaves unsaid is silence.
        EXPECT_TRUE(std::all_of(b.begin() + static_cast<std::ptrdiff_t>(a.size()), b.end(),
                                [](value v) { return !(v < value{}) && !(value{} < v); }));
    }

    // At a ratio above 1:1 the holder rounds its wait to input frames once, where nested parallels round at
    // every level.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-008, scope=function)
    TEST(each_band, AtARatioItsFlushIsNestedParallelsAsFarAsItGoes) {
        const catenae::up2<float, 1> up{};
        const auto                   one   = up | delay<float, 1, 1>{};
        const auto                   two   = up | delay<float, 1, 2>{};
        const auto                   three = up | delay<float, 1, 3>{};
        beside_nested_at_a_ratio(two, up, one);
        beside_nested_at_a_ratio(three, two, up, one);
        beside_nested_at_a_ratio(up, one, two, three, up);
        const catenae::up2<catenae::q31, 1> up_q31{};
        beside_nested_at_a_ratio(up_q31, up_q31 | delay<catenae::q31, 1, 5>{}, up_q31);
    }

    // --- The workspace, the state and the configuration ------------------------------------------

    // One chunk of the widest band's output, and of the widest input among the bands that do not run in
    // place, whatever the count of bands; a planar side has none.
    // @relation(CAT-EACH-BAND-006, scope=function)
    TEST(each_band, TheWorkspaceHoldsTheWidestBandsChunk) {
        constexpr std::size_t chunk = catenae::default_chunk;
        using trim                  = gain<float, 2>;
        using light                 = workspace_t<trim, trim>;
        static_assert(std::is_empty<decltype(light::in)>::value, "bands in place read the output's buffer");
        static_assert(sizeof(light::out) == chunk * 2 * sizeof(float), "a chunk of a stereo band");
        using many = workspace_t<trim, trim, trim, trim, trim, trim, trim, trim>;
        static_assert(sizeof(many::out) == sizeof(light::out) && std::is_empty<decltype(many::in)>::value,
                      "of eight bands, the same");

        using unlike = workspace_t<gain<float, 5>, mix<float, 1, 2>, mix<float, 3, 1>>;
        static_assert(sizeof(unlike::in) == chunk * 3 * sizeof(float), "the widest that is not in place, the last");
        static_assert(sizeof(unlike::out) == chunk * 5 * sizeof(float), "the widest of all, the first");
        using wide_last = workspace_t<mix<float, 2, 1>, mix<float, 1, 4>, gain<float, 1>>;
        static_assert(sizeof(wide_last::in) == chunk * 2 * sizeof(float), "the first");
        static_assert(sizeof(wide_last::out) == chunk * 4 * sizeof(float), "the second");

        using up = workspace_t<catenae::up2<float, 1>, catenae::up2<float, 1>>;
        static_assert(sizeof(up::in) == chunk * sizeof(float) && sizeof(up::out) == chunk * 2 * sizeof(float),
                      "at 1:2 the output's is twice as long");

        using to_planar = workspace_t<catenae::deinterleave<float, 2>, catenae::deinterleave<float, 1>>;
        using to_frames = workspace_t<catenae::interleave<float, 2>, catenae::interleave<float, 1>>;
        static_assert(sizeof(to_planar::in) == chunk * 2 * sizeof(float)
                          && std::is_empty<decltype(to_planar::out)>::value,
                      "a planar output is written where it lies");
        static_assert(std::is_empty<decltype(to_frames::in)>::value
                          && sizeof(to_frames::out) == chunk * 2 * sizeof(float),
                      "a planar input is read where it lies");

        // A band that is not in place beside one that is, each wider than the other in its turn, over a call
        // of more than one chunk.
        const auto in    = noise<float>(500, 6);
        const auto stage = each_band{matrix<float, 1, 2>(), level<float, 2>(0.5), matrix<float, 3, 1>()};
        const auto out   = run_once(stage, in);
        EXPECT_TRUE(same_bits(channels(out, 5, 0, 2), run_stage(matrix<float, 1, 2>(), channels(in, 6, 0, 1), 500)));
        EXPECT_TRUE(same_bits(channels(out, 5, 2, 2), run_stage(level<float, 2>(0.5), channels(in, 6, 1, 2), 500)));
        EXPECT_TRUE(same_bits(channels(out, 5, 4, 1), run_stage(matrix<float, 3, 1>(), channels(in, 6, 3, 3), 500)));
    }

    // The state is the bands' states and the waits' lines, and nothing where none waits; every wait is in it,
    // its frames times its band's output channels.
    // @relation(CAT-EACH-BAND-007, CAT-EACH-BAND-012, scope=function)
    TEST(each_band, EveryWaitIsInTheState) {
        using even = state_t<gain<float, 2>, mix<float, 1, 3>>;
        static_assert(std::is_empty<decltype(even::lines)>::value && std::is_empty<decltype(even::write)>::value,
                      "none waits");

        // Two bands beside one 4800 frames late, a tenth of a second at 48 kHz: 4800 stereo frames and 4600
        // mono ones, 56,800 bytes of float, and a write position each.
        using late = state_t<gain<float, 2>, delay<float, 1, 4800>, delay<float, 1, 200>>;
        static_assert(sizeof(late::lines) == (4800 * 2 + 4600) * sizeof(float), "frames waited times output channels");
        static_assert(sizeof(late::write) == 2 * sizeof(std::uint32_t), "one each");
        static_assert(sizeof(late::bands) >= 5000 * sizeof(float), "beside the bands' own lines");

        // Counted at the output: bands that widen and that narrow, and frames at 1:2.
        using out_wide = state_t<mix<float, 1, 3>, delay<float, 1, 10>>;
        static_assert(sizeof(out_wide::lines) == 10 * 3 * sizeof(float), "its output's channels");
        using narrows = state_t<mix<float, 3, 1>, delay<float, 1, 10>>;
        static_assert(sizeof(narrows::lines) == 10 * sizeof(float), "one, of three it reads");
        using up       = catenae::up2<double, 1>;
        using up_late  = std::remove_const_t<decltype(up{} | delay<double, 1, 12>{})>;
        using at_ratio = state_t<up, up_late>;
        static_assert(sizeof(at_ratio::lines) == 12 * sizeof(double), "output frames");
        SUCCEED();
    }

    // A reset brings every band and every wait to rest, over any storage and after any use; and the
    // configuration is the stages and nothing else.
    // @relation(CAT-EACH-BAND-007, scope=function)
    TEST(each_band, AResetBringsEveryBandToRest) {
        const auto stage =
            each_band{delay<float, 1, 90>{}, level<float, 2>(0.5), delay<float, 1, 17>{}, delay<float, 1, 40>{}};
        using stage_t = std::remove_const_t<decltype(stage)>;
        static_assert(std::is_trivially_copyable<stage_t>::value, "a configuration");
        static_assert(sizeof(each_band<gain<float, 2>, gain<float, 2>, gain<float, 2>>) == 3 * sizeof(gain<float, 2>),
                      "its stages alone");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));

        // Run, stopped inside every line, reset and run again.
        const auto         in = noise<float>(331, 5);
        auto               m  = std::make_unique<catenae::memory_of<stage_t>>();
        std::vector<float> first(in.size());
        std::vector<float> again(in.size());
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, catenae::span<const float>(in), catenae::span<float>(first)), 331u);
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, catenae::span<const float>(in), catenae::span<float>(again)), 331u);
        EXPECT_TRUE(same_bits(first, again));
    }

    // In place only where every band keeps its channels: equal totals are not enough, because each
    // band is written before the next is read.
    // @relation(CAT-EACH-BAND-006, scope=function)
    TEST(each_band, InPlaceWhereEveryBandKeepsItsChannels) {
        static_assert(each_band<gain<float, 2>, delay<float, 1, 3>>::is_in_place, "one port");
        using crossed = each_band<mix<float, 1, 2>, mix<float, 2, 1>>;
        static_assert(std::is_same<crossed::input_port, crossed::output_port>::value && !crossed::is_in_place,
                      "one port of three channels, and a band that would write over the next one's input");
        static_assert(each_band<mix<float, 2, 2>, gain<float, 1>>::is_in_place,
                      "a band that is not in place is gathered");
        static_assert(!each_band<catenae::convert<float, catenae::q31, 1>>::is_in_place, "two formats");

        const auto matrixed = mix<float, 2, 2>({0.5f, -0.25f, 0.125f, 1.0f}, 0);
        const auto stage    = each_band{matrixed, delay<float, 1, 40>{}, level<float, 2>(0.7)};
        using stage_t       = std::remove_const_t<decltype(stage)>;
        const auto in       = noise<float>(500, 5);
        const auto want     = run_stage(stage, in, 500);
        auto       m        = std::make_unique<catenae::memory_of<stage_t>>();
        auto       over     = in;
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, catenae::span<const float>(over), catenae::span<float>(over)),
                  500u);
        EXPECT_TRUE(same_bits(over, want));
    }

    // --- Planar ports ----------------------------------------------------------------------------

    // Planar ports, each side alone and both, over spans the bands read and write themselves.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-002, CAT-EACH-BAND-004, scope=function)
    TEST(each_band, CarriesPlanarPorts) {
        using to_planar = each_band<catenae::deinterleave<float, 2>, catenae::deinterleave<float, 1>>;
        using to_frames = each_band<catenae::interleave<float, 2>, catenae::interleave<float, 1>>;
        static_assert(std::is_same<to_planar::output_port, port<float, 3, catenae::layout::planar>>::value, "planar");
        static_assert(std::is_same<to_frames::input_port, port<float, 3, catenae::layout::planar>>::value, "planar");
        const auto round = to_planar{catenae::deinterleave<float, 2>{}, catenae::deinterleave<float, 1>{}}
                           | to_frames{catenae::interleave<float, 2>{}, catenae::interleave<float, 1>{}};
        const auto in = noise<float>(300, 3);
        EXPECT_TRUE(same_bits(each_band_support::run(round, in, 71), in));

        // One side planar, a band of 6 frames beside one of none: the wait is on either kind of output.
        const auto spread =
            each_band{catenae::deinterleave<float, 1>{}, delay<float, 1, 6>{} | catenae::deinterleave<float, 1>{}}
            | catenae::interleave<float, 2>{};
        const auto gather =
            catenae::deinterleave<float, 2>{}
            | each_band{catenae::interleave<float, 1>{}, catenae::interleave<float, 1>{} | delay<float, 1, 6>{}};
        const auto two = noise<float>(300, 2);
        EXPECT_TRUE(same_bits(each_band_support::run(spread, two, 71), later(two, 2, 6)));
        EXPECT_TRUE(same_bits(each_band_support::run(gather, two, 71), later(two, 2, 6)));

        // Both sides planar, the bands of unlike latency: against nested parallels, to the end of a flush.
        const auto late = catenae::interleave<float, 1>{} | delay<float, 1, 6>{} | catenae::deinterleave<float, 1>{};
        const auto pair = catenae::interleave<float, 2>{} | level<float, 2>(0.5) | delay<float, 2, 2>{}
                          | catenae::deinterleave<float, 2>{};
        const auto wrap = [](const auto& stage) {
            return catenae::deinterleave<float, 3>{} | stage | catenae::interleave<float, 3>{};
        };
        const auto flat = run_to_the_end(wrap(each_band{pair, late}), in, 3, 71);
        EXPECT_TRUE(same_bits(flat, run_to_the_end(wrap(nested(pair, late)), in, 4, 130)));
        auto fed = in; // the flush's zero frames
        fed.resize(flat.size());
        const auto halved = run_stage(level<float, 2>(0.5), channels(fed, 3, 0, 2), 300);
        EXPECT_TRUE(same_bits(channels(flat, 3, 0, 2), later(halved, 2, 6)));
        EXPECT_TRUE(same_bits(channels(flat, 3, 2, 1), later(channels(fed, 3, 2, 1), 1, 6)));
    }

    // A planar output at 1:2, over one call of more than a chunk, which a chain would never hand it: its
    // place counts output frames.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-006, scope=function)
    TEST(each_band, APlanarOutputAtARatioIsWrittenWhereItLies) {
        const auto up                          = catenae::up2<float, 1>{} | catenae::deinterleave<float, 1>{};
        const auto stage                       = each_band{up, up, up};
        using stage_t                          = std::remove_const_t<decltype(stage)>;
        const auto                          in = noise<float>(300, 3);
        auto                                m  = std::make_unique<catenae::memory_of<stage_t>>();
        std::vector<float>                  wide(3 * 600);
        std::array<catenae::span<float>, 3> to{};
        for (std::size_t c = 0; c < 3; ++c) {
            to[c] = catenae::span<float>(wide.data() + c * 600, 600);
        }
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, catenae::span<const float>(in), to), 600u);
        for (std::size_t c = 0; c < 3; ++c) {
            const std::vector<float> one(wide.begin() + static_cast<std::ptrdiff_t>(c * 600),
                                         wide.begin() + static_cast<std::ptrdiff_t>((c + 1) * 600));
            EXPECT_TRUE(same_bits(one, run_stage(catenae::up2<float, 1>{}, channels(in, 3, c, 1), 300))) << c;
        }

        // And where a band widens, the next one's spans are past all it wrote.
        const auto widens = each_band{matrix<float, 1, 2>() | catenae::deinterleave<float, 2>{},
                                      level<float, 2>(0.5) | catenae::deinterleave<float, 2>{}}
                            | catenae::interleave<float, 4>{};
        const auto wider = each_band_support::run(widens, in, 71);
        EXPECT_TRUE(same_bits(channels(wider, 4, 0, 2), run_stage(matrix<float, 1, 2>(), channels(in, 3, 0, 1), 300)));
        EXPECT_TRUE(same_bits(channels(wider, 4, 2, 2), run_stage(level<float, 2>(0.5), channels(in, 3, 1, 2), 300)));
    }

    // A planar input at 1:2, over one call of more than a chunk: its place counts input frames.
    // @relation(CAT-EACH-BAND-001, CAT-EACH-BAND-006, scope=function)
    TEST(each_band, APlanarInputAtARatioIsReadWhereItLies) {
        const auto up                                = catenae::interleave<float, 1>{} | catenae::up2<float, 1>{};
        const auto stage                             = each_band{up, up};
        using stage_t                                = std::remove_const_t<decltype(stage)>;
        const auto                                in = noise<float>(2, 300); // channel after channel
        auto                                      m  = std::make_unique<catenae::memory_of<stage_t>>();
        std::vector<float>                        out(2 * 600);
        std::array<catenae::span<const float>, 2> from{};
        for (std::size_t c = 0; c < 2; ++c) {
            from[c] = catenae::span<const float>(in.data() + c * 300, 300);
        }
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, from, catenae::span<float>(out)), 600u);
        for (std::size_t c = 0; c < 2; ++c) {
            const std::vector<float> one(from[c].begin(), from[c].end());
            EXPECT_TRUE(same_bits(channels(out, 2, c, 1), run_stage(catenae::up2<float, 1>{}, one, 300))) << c;
        }
    }

    // In place where every planar band is: over the spans themselves, with no buffer.
    // @relation(CAT-EACH-BAND-006, scope=function)
    TEST(each_band, PlanarInPlaceWhereEveryBandIs) {
        using stage_t   = each_band<planar_scale<1>, planar_scale<2>>;
        const auto late = catenae::interleave<float, 1>{} | delay<float, 1, 6>{} | catenae::deinterleave<float, 1>{};
        static_assert(stage_t::is_in_place, "planar, every band in place");
        static_assert(!each_band<planar_scale<1>, std::remove_const_t<decltype(late)>>::is_in_place,
                      "a planar band is not gathered, so one that is not in place cannot be made to be");
        static_assert(std::is_empty<decltype(stage_t::workspace::in)>::value
                          && std::is_empty<decltype(stage_t::workspace::out)>::value,
                      "no copy either side");
        const stage_t                             stage{planar_scale<1>(0.5f), planar_scale<2>(0.25f)};
        std::vector<float>                        x      = noise<float>(3, 150);
        const auto                                before = x;
        std::array<catenae::span<const float>, 3> from{};
        std::array<catenae::span<float>, 3>       to{};
        for (std::size_t c = 0; c < 3; ++c) {
            from[c] = catenae::span<const float>(x.data() + c * 150, 150);
            to[c]   = catenae::span<float>(x.data() + c * 150, 150);
        }
        auto m = std::make_unique<catenae::memory_of<stage_t>>();
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, from, to), 150u);
        for (std::size_t i = 0; i < x.size(); ++i) {
            ASSERT_EQ(x[i], before[i] * (i < 150 ? 0.5f : 0.25f)) << i;
        }
    }

    // The two sides may differ in format: each band converts, and what it writes waits in the output's.
    // @relation(CAT-EACH-BAND-002, CAT-EACH-BAND-012, scope=function)
    TEST(each_band, TheTwoSidesMayDifferInFormat) {
        using to_q31     = catenae::convert<float, catenae::q31, 1>;
        using to_q31_two = catenae::convert<float, catenae::q31, 2>;
        const auto stage = each_band{to_q31{}, to_q31_two{} | delay<catenae::q31, 2, 11>{}};
        using stage_t    = std::remove_const_t<decltype(stage)>;
        static_assert(std::is_same<stage_t::input_port, port<float, 3>>::value
                          && std::is_same<stage_t::output_port, port<catenae::q31, 3>>::value,
                      "float in, q31 out");
        static_assert(sizeof(stage_t::state::lines) == 11 * sizeof(std::int32_t), "the first waits in q31");
        const auto                in = noise<float>(200, 3);
        std::vector<std::int32_t> out(in.size());
        auto                      m = std::make_unique<catenae::memory_of<stage_t>>();
        stage.reset(m->state);
        EXPECT_EQ(stage.run(m->state, m->workspace, catenae::span<const float>(in), catenae::span<std::int32_t>(out)),
                  200u);
        for (std::size_t i = 0; i < out.size(); ++i) {
            const std::int32_t want = i < 33 ? 0 : to_q31::value(in[i - 33]); // 11 frames of 3
            ASSERT_EQ(out[i], want) << i;
        }
    }

    // --- Reaching a band -------------------------------------------------------------------------

    // A band found by position, by type and by name, in the configuration and in the state, by the
    // members and by the library's free functions.
    // @relation(CAT-EACH-BAND-009, scope=function)
    TEST(each_band, ABandIsFoundAsAChainsStageIs) {
        struct low;
        struct mid;
        struct high;
        using trim = gain<float, 2>;
        // Three bands of one type, each with a name.
        auto stage = each_band{name<low>(trim(0.1f, 0)), name<mid>(trim(0.2f, 0)), name<high>(trim(0.3f, 0))};
        static_assert(
            std::is_same<decltype(stage), each_band<named<low, trim>, named<mid, trim>, named<high, trim>>>::value,
            "their names are in its type");
        EXPECT_EQ(stage.stage<mid>().design().level, 0.2f);
        EXPECT_EQ(stage.stage<2>().design().level, 0.3f);
        EXPECT_EQ(catenae::stage<low>(stage).design().level, 0.1f);
        catenae::apply_design<high>(stage, trim::design_type{}.with_level(0.9f));
        catenae::apply_design<0>(stage, trim::design_type{}.with_level(0.8f));
        const auto& still = stage;
        EXPECT_EQ(still.stage<high>().design().level, 0.9f);
        EXPECT_EQ(still.stage<low>().design().level, 0.8f);
        EXPECT_EQ(still.stage<1>().design().level, 0.2f);
        EXPECT_EQ(catenae::stage<2>(still).design().level, 0.9f);
        EXPECT_EQ(static_cast<const void*>(&still.stage<high>()), static_cast<const void*>(&stage.stage<2>()));
    }

    // In a chain a band is two hops down: the chain's own lookup ends at the holder, whose bands it does
    // not see, and a band's state is reached the same way.
    // @relation(CAT-EACH-BAND-009, scope=function)
    TEST(each_band, AChainsLookupEndsAtTheHolder) {
        using trim     = gain<float, 2>;
        using filter   = catenae::biquad<float, 2>;
        using holder   = each_band_by_caller<filter, trim, delay<float, 2, 3>>;
        const auto low = low_pass<float, 2>(0.02);
        auto       c   = delay<float, 6, 1>{} | holder{low, trim(0.5f, 0), delay<float, 2, 3>{}};
        catenae::apply_design<trim>(catenae::stage<1>(c), trim::design_type{}.with_level(0.75f));
        EXPECT_EQ(c.stage<1>().stage<1>().design().level, 0.75f);
        EXPECT_EQ(c.stage<holder>().stage<trim>().design().level, 0.75f);

        // A stage of a band's type before the holder is the only one the chain finds.
        auto beside = level<float, 2>(0.25) | each_band{level<float, 2>(0.5)};
        EXPECT_EQ(beside.stage<trim>().design().level, 0.25f);

        typename decltype(c)::state st{};
        c.reset(st);
        auto& held = decltype(c)::stage_state<1>(st);
        static_assert(std::is_same<decltype(holder::stage_state<filter>(held)), catenae::state_of<filter>&>::value,
                      "its state");
        EXPECT_EQ(static_cast<const void*>(&holder::stage_state<filter>(held)),
                  static_cast<const void*>(&holder::stage_state<0>(held)));
        const auto& still = held;
        static_assert(
            std::is_same<decltype(holder::stage_state<2>(still)), const catenae::state_of<delay<float, 2, 3>>&>::value,
            "a const one's is const");
        using late = delay<float, 2, 3>;
        EXPECT_EQ(static_cast<const void*>(&holder::stage_state<late>(still)),
                  static_cast<const void*>(&holder::stage_state<2>(held)));
        EXPECT_NE(static_cast<const void*>(&holder::stage_state<2>(still)),
                  static_cast<const void*>(&holder::stage_state<0>(still)));
    }

    // A band without a name is found by what it holds, as a chain's stage is: a `steady` by its segmented
    // stage's type or that stage's name, an `overlay` by its generator's type, a `tap` by its analyzer's.
    // @relation(CAT-EACH-BAND-009, scope=function)
    TEST(each_band, ABandIsFoundByWhatItHolds) {
        struct long_one;
        using trim      = gain<float, 1>;
        using segmented = catenae_fixtures::segmented_stage<1, 16>;
        auto stage      = each_band{catenae::steady{trim(0.5f, 0)}, catenae::steady{name<long_one>(segmented{})},
                               delay<float, 1, 3>{}};
        using bands     = decltype(stage);
        EXPECT_EQ(static_cast<const void*>(&stage.stage<trim>()), static_cast<const void*>(&stage.stage<0>()));
        EXPECT_EQ(static_cast<const void*>(&stage.stage<long_one>()), static_cast<const void*>(&stage.stage<1>()));
        static_assert(std::is_same<decltype(bands::stage_state<long_one>(std::declval<bands::state&>())),
                                   decltype(bands::stage_state<1>(std::declval<bands::state&>()))>::value,
                      "and its state");
        // Its design is the held stage's, set through the steady.
        catenae::apply_design<trim>(stage, trim::design_type{}.with_level(0.25f));
        EXPECT_EQ(stage.stage<trim>().inner().design().level, 0.25f);
        const auto in = noise<float>(500, 3);
        const auto same =
            each_band{catenae::steady{trim(0.25f, 0)}, catenae::steady{segmented{}}, delay<float, 1, 3>{}};
        EXPECT_TRUE(same_bits(run_stage(stage, in, 70), run_stage(same, in, 70)));

        // An overlay is found by its generator's type.
        using counter      = catenae_fixtures::counter<1>;
        const auto counted = each_band{trim(0.5f, 0), catenae::overlay{counter{}}};
        EXPECT_EQ(static_cast<const void*>(&counted.stage<counter>()), static_cast<const void*>(&counted.stage<1>()));

        // A meter in a band, read by its analyzer's type.
        using meter                 = catenae::peak_meter<float, 1, 2>;
        auto metered                = each_band{trim(0.5f, 0), catenae::tap{meter{}}};
        using watched               = decltype(metered);
        auto                 m      = std::make_unique<catenae::memory_of<watched>>();
        std::array<float, 4> frames = {0.125f, -0.75f, 0.25f, 0.5f}; // two frames: the meter's are the odd ones
        metered.reset(m->state);
        EXPECT_EQ(metered.run(m->state, m->workspace, catenae::span<const float>(frames), catenae::span<float>(frames)),
                  2u);
        EXPECT_EQ(metered.stage<meter>().result(watched::stage_state<meter>(m->state))[0], 0.75f);
    }

    // --- Size, views, backings and events --------------------------------------------------------

    /// A light band: two filters and a gain.
    auto shaped() {
        const auto f = catenae::svf<float, 2>::from_spec(catenae::svf_spec<float>{}).value();
        return f | f | level<float, 2>(0.5);
    }

    // The holder is as large as its bands and is not held to a stage's 512 bytes; a chain, a name and an arm
    // of a parallel hold one that is larger.
    // @relation(CAT-EACH-BAND-010, scope=function)
    TEST(each_band, FiveLightBandsPass512Bytes) {
        static_assert(catenae::is_size_exempt<each_band<gain<float, 1>>>::value
                          && catenae::is_size_exempt<each_band_by_caller<gain<float, 1>>>::value,
                      "either way, whatever its size");
        const auto band  = shaped();
        const auto bands = each_band_by_caller{band, band, band, band, band};
        using bands_t    = std::remove_const_t<decltype(bands)>;
        static_assert(sizeof(band) <= catenae::max_configuration_bytes, "a band is within a stage's size");
        static_assert(sizeof(bands_t) > catenae::max_configuration_bytes, "and five are past it");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(bands));
        EXPECT_TRUE(catenae_test::counts_are_exact(bands));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(bands, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(bands));

        // In a multiband, and that beside a dry gain, each arm as it is alone.
        const auto x    = each_band_support::crossed<catenae::crossover<float, 2, 5, 4, catenae::redesign::steps>>();
        const auto mb   = each_band_support::alike<catenae::align::by_caller>(x, band);
        using mb_t      = std::remove_const_t<decltype(mb)>;
        const auto arms = catenae::parallel<gain<float, 2>, mb_t, catenae::align::by_caller>(level<float, 2>(1.0), mb);
        using arms_t    = std::remove_const_t<decltype(arms)>;
        const auto wide = name<struct wide_one>(arms);
        static_assert(sizeof(mb_t) > catenae::max_configuration_bytes && catenae::is_size_exempt<arms_t>::value
                          && catenae::is_size_exempt<decltype(wide)>::value,
                      "past it, and exempt");
        const auto in  = noise<float>(700, 4);
        const auto out = each_band_support::run(catenae::chain(wide), in, 53);
        EXPECT_TRUE(same_bits(channels(out, 4, 0, 2), channels(in, 4, 0, 2)));
        EXPECT_TRUE(same_bits(channels(out, 4, 2, 2), each_band_support::run(mb, channels(in, 4, 2, 2), 700)));
    }

    // It holds a view where any band does.
    // @relation(CAT-EACH-BAND-010, CAT-TABLE-VIEW-003, scope=function)
    TEST(each_band, HoldsAViewWhereABandDoes) {
        using plain = gain<float, 1>;
        using view  = catenae_fixtures::table_gain<1>;
        static_assert(!catenae::holds_view<each_band<plain, delay<float, 1, 2>>>::value
                          && !catenae::holds_view<each_band_by_caller<plain, delay<float, 1, 2>>>::value,
                      "none");
        static_assert(catenae::holds_view<each_band<plain, view>>::value
                          && catenae::holds_view<each_band<view, plain>>::value,
                      "either band's");
        static_assert(catenae::holds_view<each_band_by_caller<plain, view>>::value
                          && catenae::holds_view<each_band_by_caller<view, plain>>::value,
                      "either way");
        SUCCEED();
    }

    // Each backing reaches the band that names it, sized in the bands' order.
    // @relation(CAT-EACH-BAND-011, CAT-CHAIN-030, CAT-CHAIN-031, scope=function)
    TEST(each_band, CarriesBackings) {
        struct near;
        struct far;
        using lag = catenae_fixtures::lagged<float, 2>;
        const lag  a({30, 100});
        const lag  b({480, 1000});
        const auto stage = each_band_by_caller{name<near>(a), level<float, 1>(0.5), name<far>(b)};
        const auto same  = nested_by_caller(name<near>(a), level<float, 1>(0.5), name<far>(b));
        using traits     = catenae::stage_traits<std::remove_const_t<decltype(stage)>>;
        using nested_t   = catenae::stage_traits<std::remove_const_t<decltype(same)>>;
        static_assert(traits::has_backing && !traits::owns_backing && traits::backings::size == 2, "the bands'");
        static_assert(std::is_same<traits::backings, nested_t::backings>::value, "as nested parallels publish them");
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

        // The one band of its type, by that type.
        const auto         single = each_band_by_caller{level<float, 1>(0.5), a};
        std::vector<float> line(a.backing_size(), 3.0f);
        const auto         mono = channels(in, 5, 0, 3);
        const auto         held = run_stage(single, mono, 77, catenae::backing<lag>(line));
        EXPECT_TRUE(same_bits(channels(held, 3, 1, 2), later(channels(mono, 3, 1, 2), 2, 30)));
    }

    // A name given to the holder binds the one backing inside it, and the band's own name still does.
    // @relation(CAT-EACH-BAND-011, scope=function)
    TEST(each_band, AHoldersNameBindsTheOneBackingInside) {
        struct bands;
        struct line;
        using lag = catenae_fixtures::lagged<float, 2>;
        const lag          a({30, 100});
        const auto         stage = name<bands>(each_band_by_caller{level<float, 1>(0.5), name<line>(a)});
        const auto         in    = noise<float>(700, 3);
        std::vector<float> one(a.backing_size(), 1.0f);
        std::vector<float> two(a.backing_size(), 2.0f);
        const auto         by_holder = run_stage(stage, in, 77, catenae::backing<bands>(one));
        EXPECT_TRUE(same_bits(channels(by_holder, 3, 1, 2), later(channels(in, 3, 1, 2), 2, 30)));
        EXPECT_TRUE(same_bits(by_holder, run_stage(stage, in, 700, catenae::backing<line>(two))));
        const auto c = catenae::chain(stage);
        EXPECT_EQ(c.stage<bands>().stage<line>().backing_size(), a.backing_size());
    }

    // An event reaches a band through the holder: the band's stage by `stage<T>()`, its state by
    // `stage_state<T>()`. Applied after a frame, the call split there, it is the same bits however the frames
    // either side are divided.
    // @relation(CAT-EACH-BAND-009, CAT-CONTROL-010, scope=function)
    TEST(each_band, AnEventReachesABand) {
        struct struck;
        using env          = catenae_fixtures::envelope<1>;
        using trim         = gain<float, 1>;
        const auto stage   = catenae::chain(each_band{trim(0.5f, 0), name<struck>(env{})});
        using chain_t      = std::remove_const_t<decltype(stage)>;
        using holder       = each_band<trim, named<struck, env>>;
        const auto trigger = [](const chain_t& c, chain_t::state& st) {
            c.stage<0>().stage<struck>().trigger(holder::stage_state<struck>(chain_t::stage_state<0>(st)));
        };
        EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(stage, std::make_tuple(trigger)));
        // And it is heard in that band alone, from the frame it is applied before.
        auto m = std::make_unique<catenae::memory_of<chain_t>>();
        stage.reset(m->state);
        const auto         in = noise<float>(16, 2);
        std::vector<float> before(32);
        std::vector<float> after(32);
        EXPECT_EQ(stage.process(*m, catenae::span<const float>(in), catenae::span<float>(before)), 16u);
        trigger(stage, m->state);
        EXPECT_EQ(stage.process(*m, catenae::span<const float>(in), catenae::span<float>(after)), 16u);
        EXPECT_TRUE(same_bits(channels(before, 2, 0, 1), channels(after, 2, 0, 1)));
        EXPECT_EQ(before[1], 0.0f);
        EXPECT_EQ(after[1], in[1]);
    }

    // --- A limit ---------------------------------------------------------------------------------

    // A tail with no end, the largest std::size_t, beside a wait: the sum wraps, and the holder says the
    // other band's tail, as parallel does. Where it waits for none it is said as it is.
    // @relation(CAT-EACH-BAND-013, scope=function)
    TEST(each_band, ATailWithNoEndWrapsBesideAWait) {
        const each_band_fixture::endless rings{};
        const auto                       late  = delay<float, 1, 5>{};
        const auto                       flat  = each_band{rings, late};
        const auto                       deep  = nested(rings, late);
        const auto                       alone = each_band{rings, level<float, 1>(1.0)};
        EXPECT_EQ(flat.tail_frames(), 5u); // the ringing band's own wraps to 4
        EXPECT_EQ(flat.practical_tail_frames(), 5u);
        EXPECT_EQ(flat.tail_frames(), deep.tail_frames());
        EXPECT_EQ(flat.practical_tail_frames(), deep.practical_tail_frames());
        EXPECT_EQ(alone.tail_frames(), std::numeric_limits<std::size_t>::max());
        const auto by_caller = each_band_by_caller{rings, late};
        EXPECT_EQ(by_caller.tail_frames(), std::numeric_limits<std::size_t>::max());
    }

} // namespace
