/// @file test_crossover.cpp
/// @brief The crossover and the band sum as stages: their ports, what a design and a state hold, the
/// tree against one worked by hand, both forms at rest, the reset, the pins, the generic harness, a
/// chain that holds one, the sum of its bands, what says that a stage writes bands, a value that is
/// not finite, and the audit level's checks (include/catenae/crossover.h, band_sum.h,
/// splits_into_bands.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/band_sum.h"
#include "catenae/chain.h"
#include "catenae/crossover.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/named.h"
#include "catenae/one_to_one.h"
#include "catenae/splits_into_bands.h"
#include "catenae/stage.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "crossover_fingerprints.h"
#include "crossover_support.h"

namespace crossover_stage_test {

    /// A split of an author's own, outside the library: two bands of a stereo input, each half of it.
    class halves : public catenae::one_to_one_immediate {
      public:
        using input_port  = catenae::port<float, 2>;
        using output_port = catenae::port<float, 4>;
        using workspace   = catenae::no_workspace;

        static constexpr bool is_in_place   = false;
        static constexpr bool rests_at_zero = true;

        struct state {};

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            const std::size_t frames = in.size() / 2;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < 2; ++c) {
                    out[4 * f + c]     = 0.5f * in[2 * f + c];
                    out[4 * f + 2 + c] = 0.5f * in[2 * f + c];
                }
            }
            return frames;
        }
    };

    struct split_name; ///< what a chain finds a crossover by
    struct outer_name; ///< a second name, over the first

} // namespace crossover_stage_test


namespace catenae {

    template <>
    struct is_stage<crossover_stage_test::halves> : std::true_type {};

    template <>
    struct splits_into_bands<crossover_stage_test::halves> : std::integral_constant<std::size_t, 2> {};

} // namespace catenae


namespace {

    using catenae::band_sum;
    using catenae::q4_27;
    using catenae::storage_t;
    using crossover_stage_test::halves;
    using crossover_stage_test::outer_name;
    using crossover_stage_test::split_name;
    using crossover_support::bits_of;
    using crossover_support::both_forms_meet_the_contract;
    using crossover_support::crossover;
    using crossover_support::crossover_design;
    using crossover_support::crossover_meets_the_contract;
    using crossover_support::crossover_spec;
    using crossover_support::differing;
    using crossover_support::differing_states;
    using crossover_support::emulated;
    using crossover_support::filter_of;
    using crossover_support::layout;
    using crossover_support::meets_the_contract;
    using crossover_support::name_of;
    using crossover_support::noise_of;
    using crossover_support::number_of;
    using crossover_support::over;
    using crossover_support::ramped_crossover_design;
    using crossover_support::redesign;
    using crossover_support::rig;
    using crossover_support::shape;
    using crossover_support::spec_of;
    using crossover_support::stage_of;
    using crossover_support::sums_of;
    using crossover_support::value_of;

    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    template <typename S>
    class crossover_stage : public ::testing::Test {};
    using formats = ::testing::Types<float, double, q4_27>;
    TYPED_TEST_SUITE(crossover_stage, formats, );

    template <typename S>
    class band_sum_stage : public ::testing::Test {};
    TYPED_TEST_SUITE(band_sum_stage, formats, );

    // What is of floating point alone; Q4.27's own is test_crossover_fixed.cpp's.
    using floating = ::testing::Types<float, double>;

    template <typename S>
    class crossover_stage_floating : public ::testing::Test {};
    TYPED_TEST_SUITE(crossover_stage_floating, floating, );

    template <typename S>
    class band_sum_stage_floating : public ::testing::Test {};
    TYPED_TEST_SUITE(band_sum_stage_floating, floating, );

    /// `f` of each count of bands the tests of the tree run at order 4, and at order 8: ranges of one
    /// crossover to seven, whose halves are even and uneven, and the most bands of either.
    template <std::size_t Order, typename F>
    void every_count(F f) {
#if defined(CATENAE_TEST_EMULATED)
        over<2, 3, 5, 8>(f); // a board's image holds a tree's code for each
#else
        if constexpr (Order == 4) {
            over<2, 3, 4, 5, 6, 7, 8, 16>(f);
        }
        else {
            over<2, 3, 4, 5, 6, 7, 8, 12>(f);
        }
#endif
    }

    // --- What it is ------------------------------------------------------------------------------

    /// What both forms publish, at two channels.
    template <typename Stage, typename S, std::size_t Bands, std::size_t Order>
    constexpr void publishes() {
        using traits = catenae::stage_traits<Stage>;
        static_assert(std::is_same<typename traits::input_port, catenae::port<S, 2>>::value, "Ch channels in");
        static_assert(std::is_same<typename traits::output_port, catenae::port<S, Bands * 2>>::value, "bands of them");
        static_assert(std::is_same<typename Stage::workspace, catenae::no_workspace>::value, "no workspace");
        static_assert(traits::rate_ratio == catenae::ratio{1, 1} && traits::input_group == 1, "a frame for a frame");
        static_assert(!traits::is_in_place && !traits::has_exact_latency, "not in place, and no exact latency");
        static_assert(Stage::bands == Bands && Stage::order == Order, "its counts");
        static_assert(catenae::is_stage<Stage>::value && std::is_trivially_copyable<Stage>::value, "a stage");
        static_assert(std::is_aggregate<typename Stage::state>::value, "its state is an aggregate");
    }

    // Its ports and counts, and where the bands lie: a constant on the first channel leaves by the lowest
    // band's first channel alone and a tone at Nyquist on the second by the highest band's second.
    //
    // @relation(CAT-CROSSOVER-001, scope=function)
    TYPED_TEST(crossover_stage, WhereItsBandsLie) {
        using format = TypeParam;
        using sample = storage_t<format>;
        publishes<crossover<format, 2, 3, 4, redesign::steps>, format, 3, 4>();
        publishes<crossover<format, 2, 3, 4, redesign::ramps>, format, 3, 4>();
        publishes<crossover<format, 2, 5, 8, redesign::steps>, format, 5, 8>();
        publishes<crossover<format, 2, 5, 8, redesign::ramps>, format, 5, 8>();
        static_assert(std::is_same<crossover<format, 2, 3>, crossover<format, 2, 3, 4, redesign::ramps>>::value,
                      "the defaults");
        const auto check = [](auto& mine) {
            constexpr std::size_t bands = std::decay_t<decltype(mine)>::bands;
            std::vector<sample>   in(2 * 8000);
            for (std::size_t f = 0; f < in.size() / 2; ++f) {
                in[2 * f]     = value_of<format>(0.5);
                in[2 * f + 1] = f % 2 == 0 ? value_of<format>(0.25) : value_of<format>(-0.25);
            }
            const std::vector<sample> out  = mine.run(in);
            const sample* const       last = out.data() + out.size() - 2 * bands; // an odd frame's, at -0.25
            for (std::size_t b = 0; b < bands; ++b) {
                EXPECT_NEAR(number_of<format>(last[2 * b]), b == 0 ? 0.5 : 0.0, 1e-4) << "band " << b;
                EXPECT_NEAR(number_of<format>(last[2 * b + 1]), b == bands - 1 ? -0.25 : 0.0, 1e-4) << "band " << b;
            }
        };
        rig<crossover<format, 2, 3, 4, redesign::steps>> stepped(filter_of<format, 3, 4>(crossover_spec<format, 3>{}));
        rig<crossover<format, 2, 5, 8, redesign::ramps>> ramped(filter_of<format, 5, 8>(crossover_spec<format, 5>{}));
        check(stepped);
        check(ramped);
    }


    /// A channel's sections, read from the static form's state.
    template <std::size_t Bands, std::size_t Order>
    constexpr std::size_t sections_of() {
        return sizeof(typename crossover<float, 1, Bands, Order, redesign::steps>::state) / (2 * sizeof(float));
    }

    /// Whether the states hold two values a section a channel and, in the moving form, each crossover's
    /// goal and step, its floor where S floats, and a count, with no more than their padding.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    constexpr bool states_hold_that() {
        using form                   = shape<S, Ch, Bands, Order>;
        constexpr bool        fixed  = std::is_same<S, q4_27>::value;
        constexpr std::size_t word   = fixed ? sizeof(std::int64_t) : sizeof(S); // a value of the memory
        constexpr std::size_t memory = 2 * sections_of<Bands, Order>() * Ch * word;
        constexpr std::size_t each   = fixed ? sizeof(std::int32_t) + sizeof(std::int64_t) : 3 * sizeof(S);
        constexpr std::size_t ramp   = (Bands - 1) * each + sizeof(std::uint32_t);
        constexpr std::size_t moving = sizeof(typename form::ramps::state);
        return sizeof(typename form::steps::state) == memory && moving >= memory + ramp
               && moving < memory + ramp + 2 * sizeof(std::int64_t)
               && sizeof(form::ramps::state::ic) == sizeof(form::steps::state::ic);
    }

    // A design within 512 bytes at the counts the card gives, and one band more not; and what a state
    // holds.
    //
    // @relation(CAT-CROSSOVER-003, scope=function)
    TEST(crossover_sizes, WhatADesignAndAStateHold) {
        constexpr redesign steps = redesign::steps;
        constexpr redesign ramps = redesign::ramps;
        static_assert(crossover_support::fits<float, 16, 4, steps>() && crossover_support::fits<float, 16, 4, ramps>()
                          && crossover_support::fits<float, 16, 8, steps>()
                          && crossover_support::fits<float, 16, 8, ramps>(),
                      "float, every count to 16");
        static_assert(crossover_support::fits<q4_27, 16, 4, steps>() && crossover_support::fits<q4_27, 16, 4, ramps>()
                          && crossover_support::fits<q4_27, 16, 8, steps>()
                          && crossover_support::fits<q4_27, 16, 8, ramps>(),
                      "Q4.27, every count to 16");
        static_assert(crossover_support::fits<double, 16, 4, steps>()
                          && crossover_support::fits<double, 16, 4, ramps>(),
                      "double at order 4, 16");
        static_assert(crossover_support::fits<double, 13, 8, steps>()
                          && crossover_support::fits<double, 12, 8, ramps>(),
                      "double at order 8, 13 and 12");
        static_assert(!crossover_support::fits<double, 14, 8, steps>(), "and no more");
        static_assert(sizeof(std::size_t) != 8 || !crossover_support::fits<double, 13, 8, ramps>(), "nor ramping");
        constexpr std::array<std::size_t, 9> lr4 = {sections_of<2, 4>(), sections_of<3, 4>(), sections_of<4, 4>(),
                                                    sections_of<5, 4>(), sections_of<6, 4>(), sections_of<7, 4>(),
                                                    sections_of<8, 4>(), sections_of<9, 4>(), sections_of<10, 4>()};
        constexpr std::array<std::size_t, 9> lr8 = {sections_of<2, 8>(), sections_of<3, 8>(), sections_of<4, 8>(),
                                                    sections_of<5, 8>(), sections_of<6, 8>(), sections_of<7, 8>(),
                                                    sections_of<8, 8>(), sections_of<9, 8>(), sections_of<10, 8>()};
        EXPECT_EQ(lr4, (std::array<std::size_t, 9>{3, 7, 11, 16, 21, 26, 31, 37, 43}));
        EXPECT_EQ(lr8, (std::array<std::size_t, 9>{7, 16, 25, 36, 47, 58, 69, 82, 95}));
        static_assert(states_hold_that<float, 1, 2, 4>() && states_hold_that<double, 1, 2, 4>(), "two bands");
        static_assert(states_hold_that<float, 2, 5, 8>() && states_hold_that<double, 2, 5, 8>(), "two channels");
        static_assert(states_hold_that<float, 3, 16, 4>() && states_hold_that<double, 3, 12, 8>(), "three");
        static_assert(states_hold_that<q4_27, 1, 2, 4>() && states_hold_that<q4_27, 2, 5, 8>()
                          && states_hold_that<q4_27, 3, 16, 4>(),
                      "Q4.27, whose memory and steps are 64 bits");
    }


    // --- The tree --------------------------------------------------------------------------------

    /// The tree worked by hand, section by section, from the card and the literature: any count of bands
    /// at order 4 or 8, its shape found as it runs. Its memory is taken in the order it is first met,
    /// which is the order a state's is promised in.
    template <typename S>
    class tree_by_hand {
      public:
        tree_by_hand(const std::vector<S>& g, std::size_t order)
        : m_g(g)
        , m_pairs(order / 4) {
            for (std::size_t i = 0; i < m_pairs; ++i) {
                m_k.push_back(catenae::detail::butterworth_k<S>(order / 2, i)); // the sharpest last
            }
        }

        /// One frame of one channel: its bands, the lowest first.
        std::vector<S> frame(S x) {
            m_at = 0;
            std::vector<S> out(m_g.size() + 1);
            range(0, m_g.size(), x, out);
            return out;
        }

        /// Two values a section, in the order the tree meets them.
        const std::vector<S>& memory() const {
            return m_memory;
        }

      private:
        struct nodes {
            S low;
            S high;
            S all;
        };

        /// The next section of the tree, at crossover `s` and of pair `i`: a trapezoidal state-variable
        /// section, its words derived from `g` here.
        nodes section(std::size_t s, std::size_t i, S x) {
            if (m_at == m_memory.size()) {
                m_memory.resize(m_at + 2, S(0));
            }
            S&      ic1 = m_memory[m_at];
            S&      ic2 = m_memory[m_at + 1];
            const S g   = m_g[s];
            const S k   = m_k[i];
            const S a1  = S(1) / (S(1) + g * (g + k));
            const S a2  = g * a1;
            const S v3  = x - ic2;
            const S v1  = a1 * ic1 + a2 * v3;
            const S v2  = ic2 + g * v1;
            ic1         = S(2) * v1 - ic1;
            ic2         = S(2) * v2 - ic2;
            m_at += 2;
            return {v2, (x - k * v1) - v2, x - (S(2) * k) * v1};
        }

        /// The all-pass of crossover `s`: the Butterworth's sections, each once.
        S allpass(std::size_t s, S x) {
            for (std::size_t i = 0; i < m_pairs; ++i) {
                x = section(s, i, x).all;
            }
            return x;
        }

        /// The crossovers `[lo, hi)`: the bands lo to hi of `x`.
        void range(std::size_t lo, std::size_t hi, S x, std::vector<S>& out) {
            if (lo == hi) {
                out[lo] = x;
                return;
            }
            const std::size_t between = hi - lo;
            const std::size_t mid     = between % 2 == 0 ? lo + between / 2 - 1 : lo + between / 2;
            const nodes       shared  = section(mid, 0, x);
            S                 low     = shared.low;
            S                 high    = shared.high;
            for (std::size_t j = 1; j < 2 * m_pairs; ++j) {
                low = section(mid, j % m_pairs, low).low; // the Butterworth twice
            }
            for (std::size_t j = 1; j < 2 * m_pairs; ++j) {
                high = section(mid, j % m_pairs, high).high;
            }
            for (std::size_t s = mid + 1; s < hi; ++s) {
                low = allpass(s, low);
            }
            for (std::size_t s = lo; s < mid; ++s) {
                high = allpass(s, high);
            }
            range(lo, mid, low, out);
            range(mid + 1, hi, high, out);
        }

        std::vector<S> m_g;
        std::size_t    m_pairs;
        std::vector<S> m_k;
        std::vector<S> m_memory;
        std::size_t    m_at = 0;
    };


    /// The static form of `Bands` bands against that tree, bit for bit: every band of every frame, and
    /// then the memory, value by value in its order.
    template <typename S, std::size_t Bands, std::size_t Order>
    void is_the_tree_by_hand() {
        const auto                                          filter = filter_of<S, Bands, Order>(layout::wide);
        rig<crossover<S, 1, Bands, Order, redesign::steps>> mine(filter);
        const auto                                          g = filter.g();
        tree_by_hand<S>                                     hand(std::vector<S>(g.begin(), g.end()), Order);
        const std::vector<S>                                in  = noise_of<S>(256, 61);
        const std::vector<S>                                out = mine.run(in);
        std::size_t                                         bad = 0;
        for (std::size_t f = 0; f < in.size(); ++f) {
            bad += differing(hand.frame(in[f]).data(), out.data() + f * Bands, Bands);
        }
        EXPECT_EQ(bad, 0U) << name_of<S>() << ", " << Bands << " bands, order " << Order;
        const auto& memory = mine.st.ic[0];
        ASSERT_EQ(hand.memory().size(), memory.size());
        EXPECT_EQ(differing(hand.memory().data(), memory.data(), memory.size()), 0U)
            << "the memory, " << name_of<S>() << ", " << Bands << " bands, order " << Order;
    }

    // @relation(CAT-CROSSOVER-004, CAT-CROSSOVER-005, scope=function)
    TYPED_TEST(crossover_stage_floating, IsTheTreeWorkedByHand) {
        every_count<4>([](auto n) { is_the_tree_by_hand<TypeParam, decltype(n)::value, 4>(); });
        every_count<8>([](auto n) { is_the_tree_by_hand<TypeParam, decltype(n)::value, 8>(); });
    }


    /// Three channels in one stage, at rest and through a new design, against each channel in a stage of
    /// one.
    template <typename S, std::size_t Bands, std::size_t Order, redesign Form>
    void channels_are_their_own() {
        using sample                     = storage_t<S>;
        constexpr std::size_t     ch     = 3;
        constexpr std::size_t     frames = 600;
        const auto                first  = filter_of<S, Bands, Order>(layout::wide);
        const auto                second = filter_of<S, Bands, Order>(layout::third);
        const std::vector<sample> in     = noise_of<S>(frames * ch, 67);
        const auto                played = [&](auto& mine, const std::vector<sample>& x) -> std::vector<sample> {
            const std::size_t   half = x.size() / 2;
            const auto          at   = x.begin() + static_cast<std::ptrdiff_t>(half);
            std::vector<sample> out  = mine.run(std::vector<sample>(x.begin(), at));
            mine.set(second, 100);
            const std::vector<sample> rest = mine.run(std::vector<sample>(at, x.end()));
            out.insert(out.end(), rest.begin(), rest.end());
            return out;
        };
        rig<crossover<S, ch, Bands, Order, Form>> together(first);
        const std::vector<sample>                 out = played(together, in);
        for (std::size_t c = 0; c < ch; ++c) {
            std::vector<sample> mine(frames);
            for (std::size_t f = 0; f < frames; ++f) {
                mine[f] = in[f * ch + c];
            }
            rig<crossover<S, 1, Bands, Order, Form>> alone(first);
            const std::vector<sample>                want = played(alone, mine);
            std::size_t                              bad  = 0;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t b = 0; b < Bands; ++b) {
                    bad += bits_of(want[f * Bands + b]) != bits_of(out[(f * Bands + b) * ch + c]) ? std::size_t{1}
                                                                                                  : std::size_t{0};
                }
            }
            EXPECT_EQ(bad, 0U) << name_of(Form) << ", channel " << c;
        }
    }

    // @relation(CAT-CROSSOVER-010, scope=function)
    TYPED_TEST(crossover_stage, EachChannelIsAStageOfItsOwn) {
        channels_are_their_own<TypeParam, 3, 4, redesign::steps>();
        channels_are_their_own<TypeParam, 3, 4, redesign::ramps>();
        channels_are_their_own<TypeParam, 5, 8, redesign::ramps>();
    }


    // --- The pins --------------------------------------------------------------------------------

    /// The bits of a run: FNV-1a-64 over its sample words, one word a step (a pin).
    template <typename S>
    std::uint64_t fingerprint(const std::vector<S>& values) {
        std::uint64_t h = 0xCBF29CE484222325ull;
        for (const S v : values) {
            h ^= bits_of(v);
            h *= 0x100000001B3ull;
        }
        return h;
    }

    /// The pinned designs' `g`, as literals, so that no maths library is in a pin: B - 1 of a list, taken
    /// evenly. No corner is so low that a value of the runs is subnormal.
    template <typename S, std::size_t Bands>
    typename crossover_design<S, Bands>::gs_type pinned_g(bool second) {
        constexpr std::array<std::array<double, 15>, 2> lists = {
            {{{0.03, 0.043, 0.061, 0.087, 0.12, 0.18, 0.25, 0.36, 0.51, 0.73, 1.0, 1.5, 2.1, 3.0, 4.3}},
             {{0.05, 0.07, 0.1, 0.11, 0.2, 0.21, 0.3, 0.5, 0.52, 0.9, 1.4, 1.6, 2.9, 3.1, 6.5}}}};
        typename crossover_design<S, Bands>::gs_type g{};
        for (std::size_t s = 0; s < Bands - 1; ++s) {
            const double one = lists[second ? 1 : 0][Bands == 2 ? 7 : s * 14 / (Bands - 2)];
            if constexpr (std::is_same<S, q4_27>::value) {
                g[s] = static_cast<std::int32_t>(one * 67108864.0 + 0.5); // Q5.26, rounded
            }
            else {
                g[s] = static_cast<S>(one);
            }
        }
        return g;
    }

    /// One pinned run, 1,024 frames from reset: the first design for 300 and then the second, which the
    /// moving form ramps to over 400 and rests at for the last 324.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, redesign Form>
    std::uint64_t pinned() {
        using filter                                   = crossover_design<S, Bands, Order>;
        constexpr std::size_t                     head = 300 * Ch;
        const std::vector<storage_t<S>>           in   = noise_of<S>(1024 * Ch, 71);
        std::vector<storage_t<S>>                 out(in.size() * Bands);
        rig<crossover<S, Ch, Bands, Order, Form>> mine(filter::from_table(pinned_g<S, Bands>(false), {}));
        mine.run(in.data(), 300, out.data());
        mine.set(filter::from_table(pinned_g<S, Bands>(true), {}), 400);
        mine.run(in.data() + head, 724, out.data() + head * Bands);
        return fingerprint(out);
    }

    /// One shape in both forms and every format, printed and held to its row.
    template <std::size_t Order, std::size_t Bands, std::size_t Ch>
    void holds_its_pins() {
        namespace pins = catenae_test::crossover_fingerprints;
        const std::string name =
            "lr" + std::to_string(Order) + "_" + std::to_string(Bands) + "_bands_" + std::to_string(Ch) + "_ch";
        const std::uint64_t steps_f32   = pinned<float, Ch, Bands, Order, redesign::steps>();
        const std::uint64_t steps_f64   = pinned<double, Ch, Bands, Order, redesign::steps>();
        const std::uint64_t ramps_f32   = pinned<float, Ch, Bands, Order, redesign::ramps>();
        const std::uint64_t ramps_f64   = pinned<double, Ch, Bands, Order, redesign::ramps>();
        const std::uint64_t steps_q4_27 = pinned<q4_27, Ch, Bands, Order, redesign::steps>();
        const std::uint64_t ramps_q4_27 = pinned<q4_27, Ch, Bands, Order, redesign::ramps>();
        std::printf("[ pin crossover ] {\"%s\", 0x%016llxull, 0x%016llxull, 0x%016llxull, 0x%016llxull, 0x%016llxull, "
                    "0x%016llxull},\n",
                    name.c_str(), static_cast<unsigned long long>(steps_f32),
                    static_cast<unsigned long long>(steps_f64), static_cast<unsigned long long>(ramps_f32),
                    static_cast<unsigned long long>(ramps_f64), static_cast<unsigned long long>(steps_q4_27),
                    static_cast<unsigned long long>(ramps_q4_27));
        const pins::row* row = nullptr;
        for (const pins::row& r : pins::rows) {
            if (name == r.name) {
                row = &r;
            }
        }
        if (row == nullptr) {
            ADD_FAILURE() << name << " has no pin";
            return;
        }
        EXPECT_EQ(steps_f32, row->steps_f32) << name << ", steps in float";
        EXPECT_EQ(steps_f64, row->steps_f64) << name << ", steps in double";
        EXPECT_EQ(ramps_f32, row->ramps_f32) << name << ", ramps in float";
        EXPECT_EQ(ramps_f64, row->ramps_f64) << name << ", ramps in double";
        EXPECT_EQ(steps_q4_27, row->steps_q4_27) << name << ", steps in Q4.27";
        EXPECT_EQ(ramps_q4_27, row->ramps_q4_27) << name << ", ramps in Q4.27";
    }

    // @relation(CAT-CROSSOVER-011, scope=function)
    TEST(crossover_pins, ThePinsHold) {
        holds_its_pins<4, 2, 1>();
        holds_its_pins<4, 3, 2>();
        holds_its_pins<4, 5, 1>();
        holds_its_pins<4, 8, 1>();
        holds_its_pins<4, 16, 1>();
        holds_its_pins<8, 2, 1>();
        holds_its_pins<8, 3, 2>();
        holds_its_pins<8, 5, 1>();
        holds_its_pins<8, 12, 1>();
    }


    // --- The two forms ---------------------------------------------------------------------------

    // A new design runs from the next frame over the memory the old one left, and the state is that
    // memory alone.
    //
    // @relation(CAT-CROSSOVER-012, scope=function)
    TYPED_TEST(crossover_stage, TheStaticFormRunsANewDesignOverItsMemory) {
        using format = TypeParam;
        using sample = storage_t<format>;
        using form   = shape<format, 2, 4, 8>;
        using stage  = typename form::steps;
        using traits = catenae::stage_traits<stage>;
        static_assert(std::is_same<typename stage::design_type, crossover_design<format, 4, 8>>::value, "its design");
        static_assert(traits::rests_at_zero, "it rests at zero");
        static_assert(sizeof(typename stage::state) == sizeof(stage::state::ic), "its memory alone");
        const auto                first  = filter_of<format, 4, 8>(layout::wide);
        const auto                second = filter_of<format, 4, 8>(layout::octave);
        const std::vector<sample> in     = noise_of<format>(2 * 400, 73);
        rig<stage>                mine(first);
        static_cast<void>(mine.run(in));
        rig<stage> other(second);
        other.st = mine.st;
        mine.set(second);
        EXPECT_EQ(differing(mine.st.ic, other.st.ic), 0U) << "set_design() leaves the memory";
        const std::vector<sample> got = mine.run(in, {1, 64, 7});
        EXPECT_EQ(differing(got, other.run(in)), 0U);
        EXPECT_EQ(differing(mine.st.ic, other.st.ic), 0U);
        rig<stage> fresh(second);
        EXPECT_GT(differing(got, fresh.run(in)), 0U) << "the memory is the old design's, not a reset's";
    }


    /// The moving form with no ramp running against the static one, output and memory: from reset at a
    /// design that holds `length`, then behind a ramp of it to another design.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    void rests_as_the_static_form(std::uint32_t length) {
        using form = shape<S, Ch, Bands, Order>;
        SCOPED_TRACE(::testing::Message()
                     << name_of<S>() << ", " << Bands << " bands, order " << Order << ", " << length << " frames");
        const auto                      first  = filter_of<S, Bands, Order>(layout::wide);
        const auto                      second = filter_of<S, Bands, Order>(layout::low_third);
        const std::vector<storage_t<S>> in     = noise_of<S>(300 * Ch, 79);
        const std::vector<std::size_t>  split  = {1, 13, 0, 64, 2, 100};
        rig<typename form::ramps>       moving(typename form::ramps(first, length));
        rig<typename form::steps>       still(first);
        EXPECT_EQ(differing(moving.run(in, split), still.run(in)), 0U) << "from reset";
        EXPECT_EQ(differing(moving.st.ic, still.st.ic), 0U) << "from reset, the memory";
        if (length > 1000) {
            return; // no test waits for the longest ramp's end
        }
        moving.set(second, length);
        moving.hold(value_of<S>(0.25), length + 1);
        still.set(second);
        still.st.ic = moving.st.ic;
        EXPECT_EQ(differing(moving.run(in, split), still.run(in)), 0U) << "after a ramp";
        EXPECT_EQ(differing(moving.st.ic, still.st.ic), 0U) << "after a ramp, the memory";
    }

    // @relation(CAT-CROSSOVER-005, CAT-CROSSOVER-013, scope=function)
    TYPED_TEST(crossover_stage, TheMovingFormAtRestIsTheStaticForm) {
        using format = TypeParam;
        if constexpr (std::is_same<format, q4_27>::value) { // the wider counts are test_crossover_fixed.cpp's
            rests_as_the_static_form<format, 1, 4, 4>(480);
            rests_as_the_static_form<format, 1, 3, 8>(64);
        }
        else {
            every_count<4>([](auto n) { rests_as_the_static_form<format, 1, decltype(n)::value, 4>(480); });
            every_count<8>([](auto n) { rests_as_the_static_form<format, 1, decltype(n)::value, 8>(64); });
        }
        for (const std::uint32_t length : {std::uint32_t{0}, std::uint32_t{1}, std::uint32_t{480},
                                           std::uint32_t{1} << 24U, std::numeric_limits<std::uint32_t>::max()}) {
            rests_as_the_static_form<format, 2, 3, 4>(length);
        }
    }


    // A reset leaves the design's `g`, no ramp and no memory whatever the storage held, a ramp half way
    // through included; and it is what a design set before the first frame is ramped to from.
    //
    // @relation(CAT-CROSSOVER-014, scope=function)
    TYPED_TEST(crossover_stage, TheMovingFormsReset) {
        using format                     = TypeParam;
        using sample                     = storage_t<format>;
        using stage                      = typename shape<format, 2, 3, 4>::ramps;
        const auto                first  = filter_of<format, 3, 4>(layout::wide);
        const auto                second = filter_of<format, 3, 4>(layout::octave);
        const auto                third  = filter_of<format, 3, 4>(layout::third);
        const std::vector<sample> in     = noise_of<format>(2 * 200, 83);
        const auto                at     = [](const rig<stage>& mine, const crossover_design<format, 3, 4>& filter) {
            EXPECT_EQ(differing(mine.st.goal, filter.g()), 0U);
            EXPECT_EQ(mine.st.remaining, 0U);
            for (const auto& memory : mine.st.ic) {
                for (const auto v : memory) {
                    EXPECT_EQ(bits_of(v), std::uint64_t{0});
                }
            }
        };
        for (const int garbage : {0x00, 0xA5, 0x5A, 0xFF}) {
            rig<stage> mine(first);
            rig<stage> clean(first);
            std::memset(&mine.st, garbage, sizeof mine.st);
            mine.reset();
            at(mine, first);
            EXPECT_EQ(differing_states<stage>(mine.st, clean.st), 0U) << garbage;
            EXPECT_EQ(differing(mine.run(in), clean.run(in)), 0U) << garbage;
        }
        rig<stage> mid(first);
        mid.set(second, 1000);
        static_cast<void>(mid.run(in));
        ASSERT_GT(mid.st.remaining, 0U);
        mid.reset(); // at the design it holds, which it had not reached
        at(mid, second);
        rig<stage> at_second(second);
        EXPECT_EQ(differing(mid.run(in), at_second.run(in)), 0U);
        // Silence through a stage at rest moves nothing, so a ramp behind some of it starts where one
        // behind a reset does: at the first design, whatever was set between.
        rig<stage> ran(first);
        ran.hold(value_of<format>(0), 100);
        ran.set(second, 150);
        rig<stage> set(first);
        set.set(third, 7);
        static_cast<void>(set.run(std::vector<sample>{})); // a call of no frame starts no ramp
        set.set(second, 150);
        const std::vector<sample> ramped = set.run(in);
        EXPECT_EQ(differing(ramped, ran.run(in)), 0U);
        rig<stage> jumped(second);
        EXPECT_GT(differing(ramped, jumped.run(in)), 0U) << "a ramp, not a jump";
    }


    // --- Its design and its numbers --------------------------------------------------------------

    /// Whether two latencies are the same.
    bool same_latency(const catenae::stage_latency& a, const catenae::stage_latency& b) {
        return bits_of(a.nominal) == bits_of(b.nominal) && bits_of(a.deviation) == bits_of(b.deviation);
    }

    /// Whether two designs' numbers are the same.
    bool same_numbers(const catenae::svf_numbers& a, const catenae::svf_numbers& b) {
        return bits_of(a.nominal_latency) == bits_of(b.nominal_latency)
               && bits_of(a.latency_deviation) == bits_of(b.latency_deviation) && a.tail_frames == b.tail_frames
               && a.practical_tail_frames == b.practical_tail_frames
               && bits_of(a.flush_residue) == bits_of(b.flush_residue);
    }

    /// Whether two filters are the same words and numbers.
    template <typename S, std::size_t Bands, std::size_t Order>
    bool same_filter(const crossover_design<S, Bands, Order>& a, const crossover_design<S, Bands, Order>& b) {
        return differing(a.words(), b.words()) == 0 && same_numbers(a.numbers(), b.numbers());
    }

    // Each form's design, its makers and its setter.
    //
    // @relation(CAT-CROSSOVER-026, scope=function)
    TYPED_TEST(crossover_stage, ItIsConfiguredByItsDesign) {
        using format  = TypeParam;
        using form    = shape<format, 2, 4, 4>;
        using stepped = typename form::steps;
        using moving  = typename form::ramps;
        static_assert(std::is_same<typename stepped::design_type, crossover_design<format, 4, 4>>::value, "the filter");
        static_assert(std::is_same<typename moving::design_type, ramped_crossover_design<format, 4, 4>>::value,
                      "a length");
        static_assert(std::is_same<typename stepped::spec_type, crossover_spec<format, 4>>::value, "its spec");
        static_assert(std::is_same<typename moving::spec_type, crossover_spec<format, 4>>::value, "its spec");
        const auto spec   = spec_of<format, 4>(layout::octave);
        const auto filter = filter_of<format, 4, 4>(spec);
        const auto other  = filter_of<format, 4, 4>(layout::third);
        {
            const auto made = stepped::from_spec(spec);
            ASSERT_TRUE(made.has_value());
            EXPECT_TRUE(same_filter(made->design(), filter));
            stepped stage(other);
            EXPECT_TRUE(same_filter(stage.design(), other));
            stage.set_design(filter);
            EXPECT_TRUE(same_filter(stage.design(), filter));
        }
        {
            const auto made = moving::from_spec(spec, 96);
            ASSERT_TRUE(made.has_value());
            EXPECT_TRUE(same_filter(made->design().filter, filter));
            EXPECT_EQ(made->design().ramp_frames, 96U);
            moving stage(other, 7);
            EXPECT_TRUE(same_filter(stage.design().filter, other));
            EXPECT_EQ(stage.design().ramp_frames, 7U);
            stage.set_design(made->design());
            EXPECT_TRUE(same_filter(stage.design().filter, filter));
            EXPECT_EQ(stage.design().ramp_frames, 96U);
            const moving whole(typename moving::design_type(other, 11));
            EXPECT_TRUE(same_filter(whole.design().filter, other));
            EXPECT_EQ(whole.design().ramp_frames, 11U);
        }
        // The design's maker's status, whichever it is.
        const auto falling = spec.with_frequency(1, spec.frequency[0]);
        const auto high    = spec.with_frequency(2, typename form::spec::real(0.4999));
        for (const auto& refused : {falling, high}) {
            const auto why = crossover_design<format, 4, 4>::from_spec(refused);
            ASSERT_FALSE(why.has_value());
            const auto stage = stepped::from_spec(refused);
            ASSERT_FALSE(stage.has_value());
            EXPECT_EQ(stage.error(), why.error());
            const auto ramped = moving::from_spec(refused, 96);
            ASSERT_FALSE(ramped.has_value());
            EXPECT_EQ(ramped.error(), why.error());
        }
        const auto longest = moving::from_spec(spec, (std::uint32_t{1} << 24U) + 1);
        ASSERT_FALSE(longest.has_value());
        EXPECT_EQ(longest.error(), catenae::status::out_of_range);
    }


    /// A chain with its memory, played `in` from its reset.
    template <typename Chain, typename V>
    struct played {
        const Chain&              chain;
        catenae::memory_of<Chain> memory{};

        played(const Chain& c, const std::vector<V>& in, std::vector<V>& out)
        : chain(c) {
            chain.reset(memory);
            EXPECT_EQ(chain.process(memory, catenae::span<const V>(in), catenae::span<V>(out)), in.size() / 2);
        }
    };

    /// The flush of three chains of a crossover and its sum in lockstep, a piece at a time: how many
    /// frames it wrote, and that the three wrote the same ones.
    template <typename S, typename A, typename B>
    std::size_t flushed_alike(const A& steps, const B& ramps, const B& slow, catenae::tail which) {
        using sample                 = storage_t<S>;
        const std::vector<sample> in = noise_of<S>(2 * 1000, 31);
        std::vector<sample>       x(in.size());
        std::vector<sample>       y(in.size());
        std::vector<sample>       z(in.size());
        played<A, sample>         a(steps, in, x);
        played<B, sample>         b(ramps, in, y);
        played<B, sample>         c(slow, in, z);
        EXPECT_EQ(differing(x, y) + differing(x, z), 0U);
        std::size_t frames = 0;
        std::size_t bad    = 0;
        while (steps.flush_remaining(a.memory.state, which) > 0) {
            const std::size_t n = steps.flush(a.memory, catenae::span<sample>(x), which);
            EXPECT_EQ(ramps.flush(b.memory, catenae::span<sample>(y), which), n);
            EXPECT_EQ(slow.flush(c.memory, catenae::span<sample>(z), which), n);
            bad += differing(x.data(), y.data(), 2 * n) + differing(x.data(), z.data(), 2 * n);
            frames += n;
        }
        EXPECT_EQ(ramps.flush_remaining(b.memory.state, which) + slow.flush_remaining(c.memory.state, which), 0U);
        EXPECT_EQ(bad, 0U);
        return frames;
    }

    // Its numbers are its design's in either form and at any length, and a chain behind one at rest
    // flushes the same frames whichever form it holds. The counts pinned come from logarithms the maths
    // library takes, so they are held to a thousandth.
    //
    // @relation(CAT-CROSSOVER-027, scope=function)
    TYPED_TEST(crossover_stage, ItsNumbersAreItsDesignsAndAChainsFlushIsTheSame) {
        using format      = TypeParam;
        using form        = shape<format, 2, 4, 4>;
        const auto filter = filter_of<format, 4, 4>(layout::wide);
        const auto is_its = [&filter](const auto& stage) {
            EXPECT_TRUE(same_latency(stage.latency(), filter.latency()));
            EXPECT_EQ(stage.tail_frames(), filter.tail_frames());
            EXPECT_EQ(stage.practical_tail_frames(), filter.practical_tail_frames());
            EXPECT_EQ(bits_of(stage.flush_residue()), bits_of(filter.flush_residue()));
        };
        is_its(typename form::steps(filter));
        for (const std::uint32_t length : {std::uint32_t{0}, std::uint32_t{48000}, std::uint32_t{1} << 24U}) {
            is_its(typename form::ramps(filter, length));
        }
        const auto steps = catenae::chain(typename form::steps(filter)) | band_sum<format, 2, 4>{};
        const auto ramps = catenae::chain(typename form::ramps(filter, 0)) | band_sum<format, 2, 4>{};
        const auto slow  = catenae::chain(typename form::ramps(filter, 48000)) | band_sum<format, 2, 4>{};
        const auto check = [&](catenae::tail which, std::size_t tail, double pinned) {
            const std::size_t frames = flushed_alike<format>(steps, ramps, slow, which);
            EXPECT_EQ(frames, tail);
            EXPECT_NEAR(static_cast<double>(frames), pinned, pinned * 1e-3);
            std::printf("[ crossover ] flush, %s, 4 bands, order 4, 40 Hz to 12 kHz, %s tail: %lu frames\n",
                        name_of<format>(), which == catenae::tail::exact ? "exact" : "practical", count(frames));
        };
        check(catenae::tail::practical, filter.practical_tail_frames(), 7832.0);
        constexpr bool   is_double = std::is_same<format, double>::value;
        constexpr double exact     = is_double ? 388549.0 : (std::is_same<format, float>::value ? 51639.0 : 13478.0);
        if constexpr (emulated && is_double) {
            // A board in software double would run for a minute; the count is held all the same.
            EXPECT_NEAR(static_cast<double>(filter.tail_frames()), exact, exact * 1e-3);
        }
        else {
            check(catenae::tail::exact, filter.tail_frames(), exact);
        }
    }


    // --- In a chain ------------------------------------------------------------------------------

    /// What a chain gives of `in` from a reset, 2 channels in and `wide` out.
    template <typename Chain, typename V>
    std::vector<V> from_reset(const Chain& c, const std::vector<V>& in, std::size_t wide = 2) {
        catenae::memory_of<Chain> memory{};
        c.reset(memory);
        std::vector<V> out(in.size() / 2 * wide);
        EXPECT_EQ(c.process(memory, catenae::span<const V>(in), catenae::span<V>(out)), in.size() / 2);
        return out;
    }

    /// A gain of a half on two channels, its level in the type a gain of S takes.
    template <typename S>
    catenae::gain<S, 2> halving() {
        using level = decltype(catenae::gain_design<S>::level);
        if constexpr (std::is_integral<level>::value) {
            return catenae::gain<S, 2>(value_of<S>(0.5), 0); // Q4.27's level is a Q4.27 word
        }
        else {
            return catenae::gain<S, 2>(level(0.5), 0);
        }
    }

    /// A chain that holds one of `first`, found by its type and by a name and given `second`, against the
    /// chain made with `second`.
    template <typename Stage, typename S>
    void is_found_and_given_a_design(const typename Stage::design_type& first,
                                     const typename Stage::design_type& second) {
        constexpr std::size_t bands   = Stage::bands;
        const auto            in      = noise_of<S>(2 * 500, 37);
        const auto            half    = halving<S>();
        const auto            made    = half | Stage(second) | band_sum<S, 2, bands>{};
        const auto            want    = from_reset(made, in);
        auto                  by_type = half | Stage(first) | band_sum<S, 2, bands>{};
        auto                  by_name = half | catenae::name<split_name>(Stage(first)) | band_sum<S, 2, bands>{};
        static_assert(std::is_same<decltype(catenae::stage<Stage>(by_type)), Stage&>::value, "the stage itself");
        EXPECT_EQ(static_cast<const void*>(&catenae::stage<Stage>(by_type)),
                  static_cast<const void*>(&catenae::stage<1>(by_type)));
        EXPECT_EQ(static_cast<const void*>(&catenae::stage<split_name>(by_name)),
                  static_cast<const void*>(&catenae::stage<1>(by_name)));
        EXPECT_GT(differing(from_reset(by_type, in), want), 0U) << "another design's output";
        catenae::apply_design<Stage>(by_type, second);
        catenae::apply_design<split_name>(by_name, second);
        EXPECT_EQ(differing(from_reset(by_type, in), want), 0U) << "by its type";
        EXPECT_EQ(differing(from_reset(by_name, in), want), 0U) << "by its name";
    }

    // The design is given before the chain's reset, so a moving form of any length starts at it; and one
    // of length 0 jumps to a design given after it.
    //
    // @relation(CAT-CROSSOVER-028, scope=function)
    TYPED_TEST(crossover_stage, AChainFindsItAndGivesItADesign) {
        using format      = TypeParam;
        using sample      = storage_t<format>;
        using form        = shape<format, 2, 3, 4>;
        using moving      = typename form::ramps;
        const auto first  = filter_of<format, 3, 4>(layout::wide);
        const auto second = filter_of<format, 3, 4>(layout::third);
        is_found_and_given_a_design<typename form::steps, format>(first, second);
        is_found_and_given_a_design<moving, format>({first, 480}, {second, 480});
        const std::vector<sample>           in    = noise_of<format>(2 * 500, 41);
        auto                                strip = moving(first, 480) | band_sum<format, 2, 3>{};
        catenae::memory_of<decltype(strip)> memory{};
        strip.reset(memory);
        catenae::apply_design<moving>(strip, typename moving::design_type(second, 0));
        std::vector<sample> out(in.size());
        EXPECT_EQ(strip.process(memory, catenae::span<const sample>(in), catenae::span<sample>(out)), in.size() / 2);
        EXPECT_EQ(differing(out, from_reset(moving(second, 0) | band_sum<format, 2, 3>{}, in)), 0U);
    }


    // --- The generic harness ---------------------------------------------------------------------

    // Reset from any storage, exact counts, the arrival numbers and any split, over both forms at every
    // order and the most bands of each, and over a chain with the sum behind.
    //
    // @relation(CAT-CROSSOVER-002, scope=function)
    TYPED_TEST(crossover_stage, MeetsTheStageContract) {
        using format = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        both_forms_meet_the_contract<format, 4, 3>(); // a board's image holds the harness's code for each
        both_forms_meet_the_contract<format, 8, 2>();
#else
        if constexpr (std::is_same<format, q4_27>::value) { // from 7 bands its subtrees are functions
            both_forms_meet_the_contract<format, 4, 2, 3, 8>();
            both_forms_meet_the_contract<format, 8, 2, 7>();
        }
        else {
            both_forms_meet_the_contract<format, 4, 2, 3, 4, 5, 8, 16>();
            both_forms_meet_the_contract<format, 8, 2, 3, 6, 12>();
        }
#endif
        using moving      = crossover<format, 2, 3>;
        const auto ramped = catenae::chain(stage_of<moving>({}, 64)) | band_sum<format, 2, 3>{};
        static_assert(!catenae::stage_traits<decltype(ramped)>::has_exact_latency, "nor is the chain's exact");
        meets_the_contract(ramped, false);
#if !defined(CATENAE_TEST_EMULATED)
        const auto stepped =
            catenae::chain(stage_of<crossover<format, 1, 5, 8, redesign::steps>>()) | band_sum<format, 1, 5>{};
        meets_the_contract(stepped, false);
#endif
    }


    // --- What is not finite ----------------------------------------------------------------------

    /// One value `bad` in the first of two channels of either form.
    template <typename S, redesign Form>
    void stays_until_a_reset(S bad) {
        constexpr std::size_t bands  = 4;
        const auto            first  = filter_of<S, bands, 4>(layout::wide);
        const auto            second = filter_of<S, bands, 4>(layout::third);
        std::vector<S>        in(2 * 300, S(0.25));
        in[2 * 100] = bad;
        rig<crossover<S, 2, bands, 4, Form>> mine(first);
        const auto                           finite = [](const std::vector<S>& out, std::size_t from, std::size_t c) {
            std::size_t n = 0;
            for (std::size_t i = from * bands; i < out.size() / 2; ++i) {
                n += std::isfinite(out[2 * i + c]) ? std::size_t{1} : std::size_t{0};
            }
            return n;
        };
        const std::vector<S> out = mine.run(in);
        EXPECT_EQ(finite(out, 0, 0), 100 * bands) << "every band, from that frame on";
        EXPECT_EQ(finite(out, 0, 1), 300 * bands) << "and the other channel never";
        const std::vector<S> calm(2 * 300, S(0.25));
        for (const std::uint32_t length : {std::uint32_t{0}, std::uint32_t{64}}) {
            mine.set(length == 0 ? second : first, length);
            const std::vector<S> after = mine.run(calm);
            EXPECT_EQ(finite(after, 0, 0), 0U) << "a new design does not clear it";
            EXPECT_EQ(finite(after, 0, 1), 300 * bands);
        }
        mine.reset();
        const std::vector<S> cleared = mine.run(calm);
        EXPECT_EQ(finite(cleared, 0, 0) + finite(cleared, 0, 1), 2 * 300 * bands) << "a reset does";
    }

    // @relation(CAT-CROSSOVER-047, scope=function)
    TYPED_TEST(crossover_stage_floating, AValueThatIsNotFiniteStaysUntilAReset) {
        using sample = TypeParam;
        for (const sample bad : {std::numeric_limits<sample>::quiet_NaN(), std::numeric_limits<sample>::infinity(),
                                 -std::numeric_limits<sample>::infinity()}) {
            stays_until_a_reset<sample, redesign::steps>(bad);
            stays_until_a_reset<sample, redesign::ramps>(bad);
        }
    }


    // --- The audit level -------------------------------------------------------------------------

    /// The two checks of one form, whose design is new, so that a ramp would start in the call: at audit a
    /// call that fails one reaches the handler with nothing written and no state moved.
    template <typename S, redesign Form>
    void checks_a_call() {
        using stage = crossover<S, 2, 3, 4, Form>;
        rig<stage> mine(filter_of<S, 3, 4>(layout::wide));
        mine.set(filter_of<S, 3, 4>(layout::third), 100);
        using sample = storage_t<S>;
        const std::vector<sample>   in(8 * 2, value_of<S>(0.5));
        [[maybe_unused]] const auto is_refused = [&](std::size_t values, catenae::check expected) {
            std::vector<sample>         out(8 * 2 * 3, value_of<S>(7));
            const typename stage::state before = mine.st;
            catenae::no_workspace       ws{};
            CATENAE_EXPECT_CHECK(expected,
                                 static_cast<void>(mine.stage.run(mine.st, ws, catenae::span<const sample>(in),
                                                                  catenae::span<sample>(out.data(), values))));
            EXPECT_EQ(differing(out, std::vector<sample>(out.size(), value_of<S>(7))), 0U) << "a value was written";
            EXPECT_EQ(differing_states<stage>(mine.st, before), 0U) << "the state moved";
        };
        if constexpr (catenae::detail::k_audit_level) {
            is_refused(8 * 2 * 3 - 1, catenae::check::index_out_of_range);
            is_refused(0, catenae::check::index_out_of_range);
        }
        if constexpr (catenae::detail::k_subnormal_control<S>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            if constexpr (catenae::detail::k_audit_level) {
                is_refused(8 * 2 * 3, catenae::check::flush_to_zero);
            }
            else {
                static_cast<void>(mine.run(in)); // at the boundary level nothing is read
            }
        }
        else {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(mine.run(in))); // integers do not ask
        }
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(mine.run(in))); // the battery's setting is the build's
    }

    // @relation(CAT-CROSSOVER-031, scope=function)
    TYPED_TEST(crossover_stage, WhatACallChecksAtTheAuditLevel) {
        checks_a_call<TypeParam, redesign::steps>();
        checks_a_call<TypeParam, redesign::ramps>();
    }


    // --- The band sum ----------------------------------------------------------------------------

    // @relation(CAT-BAND-SUM-001, scope=function)
    TYPED_TEST(band_sum_stage, MeetsTheStageContract) {
        using format = TypeParam;
        using stage  = band_sum<format, 2, 3>;
        using traits = catenae::stage_traits<stage>;
        static_assert(std::is_same<typename traits::input_port, catenae::port<format, 6>>::value, "the bands in");
        static_assert(std::is_same<typename traits::output_port, catenae::port<format, 2>>::value, "one port out");
        static_assert(std::is_same<typename stage::workspace, catenae::no_workspace>::value, "no workspace");
        static_assert(traits::rate_ratio == catenae::ratio{1, 1} && traits::input_group == 1, "a frame for a frame");
        static_assert(!traits::is_in_place && traits::rests_at_zero, "not in place, and at rest at zero");
        static_assert(traits::has_exact_latency && traits::exact_latency == catenae::ratio{0, 1}, "0, exactly");
        static_assert(std::is_empty<stage>::value && std::is_empty<typename stage::state>::value, "both empty");
        const stage sum{};
        EXPECT_EQ(sum.tail_frames(), 0U);
        EXPECT_EQ(sum.practical_tail_frames(), 0U);
        EXPECT_EQ(bits_of(sum.flush_residue()), bits_of(0.0f));
        meets_the_contract(sum, true);
        meets_the_contract(band_sum<format, 1, 2>{}, true);
    }

    /// One frame through a sum.
    template <typename S, std::size_t Ch, std::size_t Bands>
    std::array<storage_t<S>, Ch> summed(const std::array<storage_t<S>, Bands * Ch>& bands) {
        const band_sum<S, Ch, Bands>           sum{};
        typename band_sum<S, Ch, Bands>::state st{};
        catenae::no_workspace                  ws{};
        std::array<storage_t<S>, Ch>           out{};
        EXPECT_EQ(sum.run(st, ws, catenae::span<const storage_t<S>>(bands), catenae::span<storage_t<S>>(out)), 1U);
        return out;
    }

    // Every band once and with no gain, on bands of powers of two; and from band 0 up, where any other
    // order rounds otherwise.
    //
    // @relation(CAT-BAND-SUM-002, scope=function)
    TYPED_TEST(band_sum_stage_floating, IsEveryBandFromTheLowestUp) {
        using sample                              = TypeParam;
        const std::vector<sample>              in = {sample(1), sample(100), sample(2),  sample(200),
                                                     sample(4), sample(400), sample(8),  sample(800), // two frames
                                                     sample(3), sample(-5),  sample(6),  sample(-10),
                                                     sample(9), sample(-15), sample(12), sample(-20)};
        std::vector<sample>                    out(4);
        const band_sum<sample, 2, 4>           sum{};
        typename band_sum<sample, 2, 4>::state st{};
        catenae::no_workspace                  ws{};
        EXPECT_EQ(sum.run(st, ws, catenae::span<const sample>(in), catenae::span<sample>(out)), 2U);
        EXPECT_EQ(differing(out, std::vector<sample>{sample(15), sample(1500), sample(30), sample(-50)}), 0U);
        // 1 is lost beside `large`, half a unit of whose last bit it is, so the order shows.
        const sample large = sample(2) / std::numeric_limits<sample>::epsilon();
        const auto   one   = summed<sample, 1, 4>({sample(1), large, -large, sample(1)});
        EXPECT_EQ(bits_of(one[0]), bits_of(sample(1))) << "((1 + large) - large) + 1";
        const auto none = summed<sample, 1, 4>({large, sample(1), sample(1), -large});
        EXPECT_EQ(bits_of(none[0]), bits_of(sample(0))) << "((large + 1) + 1) - large";
        // No zero is added to them: bands that are each a negative zero sum to one.
        const sample minus = -sample(0);
        EXPECT_EQ(bits_of(summed<sample, 1, 4>({minus, minus, minus, minus})[0]), bits_of(minus));
        // And over noise, against the sum written out.
        const std::vector<sample>              bands = noise_of<sample>(300 * 2 * 5, 89);
        std::vector<sample>                    got(300 * 2);
        const band_sum<sample, 2, 5>           five{};
        typename band_sum<sample, 2, 5>::state nothing{};
        EXPECT_EQ(five.run(nothing, ws, catenae::span<const sample>(bands), catenae::span<sample>(got)), 300U);
        std::size_t bad = 0;
        for (std::size_t f = 0; f < 300; ++f) {
            for (std::size_t c = 0; c < 2; ++c) {
                const sample* const b    = bands.data() + 10 * f + c;
                const sample        want = (((b[0] + b[2]) + b[4]) + b[6]) + b[8];
                bad += bits_of(got[2 * f + c]) != bits_of(want) ? std::size_t{1} : std::size_t{0};
            }
        }
        EXPECT_EQ(bad, 0U);
    }

    /// A crossover of either form and the sum behind it in a chain, at rest and through a new design,
    /// against that crossover's own bands added here.
    template <typename Stage, typename S>
    void adds_the_crossovers_bands(const crossover_design<S, 4, 4>& first, const crossover_design<S, 4, 4>& second) {
        using sample                          = storage_t<S>;
        const std::vector<sample>          in = noise_of<S>(2 * 300, 97);
        rig<Stage>                         alone(first);
        auto                               both = catenae::chain(alone.stage) | band_sum<S, 2, 4>{};
        catenae::memory_of<decltype(both)> memory{};
        both.reset(memory);
        std::vector<sample> out(in.size());
        EXPECT_EQ(both.process(memory, catenae::span<const sample>(in), catenae::span<sample>(out)), 300U);
        EXPECT_EQ(differing(out, sums_of<4, 2>(alone.run(in))), 0U);
        alone.set(second, 200);
        catenae::apply_design<Stage>(both, alone.stage.design());
        EXPECT_EQ(both.process(memory, catenae::span<const sample>(in), catenae::span<sample>(out)), 300U);
        EXPECT_EQ(differing(out, sums_of<4, 2>(alone.run(in))), 0U) << "through a new design";
        EXPECT_TRUE(same_latency(both.latency(), alone.stage.latency()));
        EXPECT_EQ(both.tail_frames(), alone.stage.tail_frames());
        EXPECT_EQ(both.practical_tail_frames(), alone.stage.practical_tail_frames());
    }

    // @relation(CAT-BAND-SUM-003, scope=function)
    TYPED_TEST(band_sum_stage, BehindACrossoverIsItsBandsAdded) {
        using format      = TypeParam;
        using form        = shape<format, 2, 4, 4>;
        const auto first  = filter_of<format, 4, 4>(layout::wide);
        const auto second = filter_of<format, 4, 4>(layout::third);
        adds_the_crossovers_bands<typename form::steps, format>(first, second);
        adds_the_crossovers_bands<typename form::ramps, format>(first, second);
    }

    // @relation(CAT-BAND-SUM-004, scope=function)
    TYPED_TEST(band_sum_stage, AnOutputTooShortIsCaughtAtAudit) {
        using format = TypeParam;
        using sample = storage_t<format>;
        const std::vector<sample>              in(8 * 2 * 3, value_of<format>(0.5));
        std::vector<sample>                    out(8 * 2, value_of<format>(7));
        const band_sum<format, 2, 3>           sum{};
        typename band_sum<format, 2, 3>::state st{};
        catenae::no_workspace                  ws{};
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(catenae::check::index_out_of_range,
                                 static_cast<void>(sum.run(st, ws, catenae::span<const sample>(in),
                                                           catenae::span<sample>(out.data(), out.size() - 1))));
        }
        CATENAE_EXPECT_NO_CHECK(
            static_cast<void>(sum.run(st, ws, catenae::span<const sample>(in), catenae::span<sample>(out))));
        EXPECT_EQ(differing(out, std::vector<sample>(out.size(), value_of<format>(1.5))), 0U);
    }

    // Bands within full scale sum past it: each at 1 to their count, a crossover's of a square wave to
    // more than its peak, and to more again with a band turned up.
    //
    // @relation(CAT-BAND-SUM-006, scope=function)
    TYPED_TEST(band_sum_stage, MakesNoHeadroom) {
        using format      = TypeParam;
        using sample      = storage_t<format>;
        const sample one  = value_of<format>(1);
        const auto   ones = summed<format, 1, 6>({one, one, one, one, one, one});
        EXPECT_EQ(bits_of(ones[0]), bits_of(value_of<format>(6)));
        std::vector<sample> square(4000);
        for (std::size_t f = 0; f < square.size(); ++f) {
            square[f] = f / 100 % 2 == 0 ? value_of<format>(1) : value_of<format>(-1);
        }
        rig<crossover<format, 1, 3, 4, redesign::steps>> mine(filter_of<format, 3, 4>(crossover_spec<format, 3>{}));
        std::vector<sample>                              bands = mine.run(square);
        const auto                                       peak  = [&bands] {
            const band_sum<format, 1, 3>           sum{};
            typename band_sum<format, 1, 3>::state st{};
            catenae::no_workspace                  ws{};
            std::vector<sample>                    out(bands.size() / 3);
            EXPECT_EQ(sum.run(st, ws, catenae::span<const sample>(bands), catenae::span<sample>(out)), out.size());
            double most = 0.0;
            for (const sample v : out) {
                most = std::max(most, std::fabs(number_of<format>(v)));
            }
            return most;
        };
        const double unity = peak();
        for (std::size_t i = 0; i < bands.size(); i += 3) {
            bands[i] = value_of<format>(2.0 * number_of<format>(bands[i])); // the lowest band 6 dB up
        }
        const double raised = peak();
        std::printf("[ crossover ] headroom, %s: a square wave of peak 1 through three bands sums to %.4f, and to %.4f "
                    "with the lowest doubled\n",
                    name_of<format>(), unity, raised);
        EXPECT_GT(unity, 1.2);
        EXPECT_GT(raised, unity + 0.5);
    }


    // --- Which stages write bands ----------------------------------------------------------------

    // @relation(CAT-SPLITS-INTO-BANDS-001, scope=function)
    TEST(splits_into_bands, AStageWritesNoneUnlessItSaysSo) {
        using catenae::splits_into_bands;
        static_assert(std::is_same<typename splits_into_bands<float>::value_type, std::size_t>::value, "a count");
        static_assert(splits_into_bands<band_sum<float, 2, 3>>::value == 0, "a sum of bands");
        static_assert(splits_into_bands<catenae::mix<float, 2, 6>>::value == 0, "a stage three times as wide");
        static_assert(splits_into_bands<catenae::gain<double, 2>>::value == 0, "any other stage");
        static_assert(splits_into_bands<int>::value == 0, "a type that is no stage");
        SUCCEED();
    }

    // @relation(CAT-SPLITS-INTO-BANDS-002, CAT-SPLITS-INTO-BANDS-003, scope=function)
    TEST(splits_into_bands, ACrossoversAreItsCount) {
        using catenae::splits_into_bands;
        using stepped = crossover<float, 1, 2, 8, redesign::steps>;
        using moving  = crossover<double, 2, 5>;
        static_assert(splits_into_bands<stepped>::value == 2 && splits_into_bands<moving>::value == 5, "either form");
        static_assert(splits_into_bands<crossover<float, 3, 5, 4, redesign::steps>>::value == 5, "any channels");
        static_assert(splits_into_bands<crossover<float, 1, 16, 8>>::value == 16, "at most 16");
        using named = catenae::named<split_name, moving>;
        static_assert(splits_into_bands<named>::value == 5, "a name");
        static_assert(splits_into_bands<catenae::named<outer_name, named>>::value == 5, "a name over a name");
        static_assert(splits_into_bands<const moving>::value == 5 && splits_into_bands<const named>::value == 5,
                      "a const type");
        static_assert(splits_into_bands<catenae::named<split_name, catenae::gain<float, 2>>>::value == 0, "of none");
        SUCCEED();
    }

    // The author's count, and what it says of the output: the sum of its two bands is its input.
    //
    // @relation(CAT-SPLITS-INTO-BANDS-004, scope=function)
    TEST(splits_into_bands, AStageOutsideSaysItsOwn) {
        using catenae::splits_into_bands;
        static_assert(splits_into_bands<halves>::value == 2, "the count it says");
        static_assert(splits_into_bands<const halves>::value == 2, "const");
        static_assert(splits_into_bands<catenae::named<split_name, halves>>::value == 2, "with a name");
        static_assert(catenae::stage_traits<halves>::output_port::channels
                          == splits_into_bands<halves>::value * catenae::stage_traits<halves>::input_port::channels,
                      "its output is that many times its input's channels");
        const std::vector<float> in = noise_of<float>(2 * 64, 101);
        EXPECT_EQ(differing(from_reset(catenae::chain(halves{}) | band_sum<float, 2, 2>{}, in), in), 0U);
    }

    // @relation(CAT-SPLITS-INTO-BANDS-005, scope=function)
    TEST(splits_into_bands, AChainWritesNone) {
        using catenae::splits_into_bands;
        const auto split = stage_of<crossover<float, 2, 3>>();
        const auto alone = catenae::chain(split);
        const auto last  = catenae::gain<float, 2>(0.5f, 0) | split;
        const auto named = catenae::name<split_name>(last);
        static_assert(splits_into_bands<decltype(alone)>::value == 0, "a crossover alone");
        static_assert(splits_into_bands<decltype(last)>::value == 0, "one that ends in a crossover");
        static_assert(splits_into_bands<decltype(named)>::value == 0, "nor with a name");
        // The crossover still answers for itself where it is a stage of a longer chain.
        const auto whole = last | band_sum<float, 2, 3>{};
        static_assert(splits_into_bands<std::decay_t<decltype(catenae::stage<1>(whole))>>::value == 3, "its stage");
        SUCCEED();
    }

} // namespace
