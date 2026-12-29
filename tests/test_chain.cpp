/// @file test_chain.cpp
/// @brief The chain's contract (include/catenae/chain.h, docs/contracts/chain.md).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/convert.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/interleave.h"
#include "catenae/map.h"
#include "catenae/one_to_one.h"
#include "catenae/parallel.h"
#include "catenae/unit.h"
#include "catenae_fixtures/backed.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/keyed.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"

/// Stages that state a residue and do nothing else, a copy of their input: one whose residue is
/// its type's, N of float's smallest positive value, and one whose residue is its object's.
/// Named, not anonymous: `is_stage` is specialised for them.
namespace chain_residue {

    /// What both share: mono, a copy, with no latency and no tail.
    class copy : public catenae::one_to_one_immediate {
      public:
        using input_port  = catenae::port<float, 1>;
        using output_port = catenae::port<float, 1>;

        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            std::copy(in.begin(), in.end(), out.begin());
            return in.size();
        }
    };

    /// N of float's smallest positive value, as a double stage's residue is stated: a constant,
    /// so that no thread computes it, where one that flushes to zero would make it zero.
    template <int N>
    inline constexpr float k_smallest = static_cast<float>(N) * std::numeric_limits<float>::denorm_min();

    /// A residue that is the type's: a static member, read in a constant expression.
    template <int N>
    class of_type : public copy {
      public:
        static constexpr float flush_residue() noexcept {
            return k_smallest<N>;
        }
    };

    /// A residue that is the object's, as a biquad's is its design's.
    class of_object : public copy {
      public:
        constexpr of_object() noexcept = default;

        explicit constexpr of_object(float residue) noexcept
        : m_residue(residue) {}

        float flush_residue() const noexcept {
            return m_residue;
        }

      private:
        float m_residue = 0.0f;
    };

    /// A residue that is the type's, but not a constant expression: read as an object's is.
    class of_a_call : public copy {
      public:
        static float flush_residue() noexcept {
            return k_smallest<5>;
        }
    };

} // namespace chain_residue


namespace catenae {

    template <int N>
    struct is_stage<chain_residue::of_type<N>> : std::true_type {};

    template <>
    struct is_stage<chain_residue::of_object> : std::true_type {};

    template <>
    struct is_stage<chain_residue::of_a_call> : std::true_type {};

} // namespace catenae


namespace {

    using catenae::chain;
    using catenae::ratio;
    using catenae::stage_traits;
    using catenae::operator|;
    using catenae_fixtures::down2_first;
    using catenae_fixtures::down2_last;
    using catenae_fixtures::segmented_stage;
    using catenae_fixtures::up2_toy;

    template <typename C>
    using traits_of = stage_traits<std::remove_cv_t<C>>;

    struct halve {
        constexpr float operator()(float x) const noexcept {
            return x * 0.5f;
        }
    };

    constexpr bool same_terms(ratio a, ratio b) noexcept {
        return a.up == b.up && a.down == b.down;
    }

    /// Runs a chain over `in` in calls of `call` frames (its last call shorter), from reset.
    template <typename C>
    std::vector<float> run_in_calls(const C& c, const std::vector<float>& in, std::size_t call) {
        constexpr std::size_t in_ch  = C::input_port::values_per_frame;
        constexpr std::size_t out_ch = C::output_port::values_per_frame;
        auto                  m      = std::make_unique<catenae::memory_of<C>>();
        c.reset(m->state);
        std::vector<float> out;
        const std::size_t  frames = in.size() / in_ch;
        for (std::size_t at = 0; at < frames; at += call) {
            const std::size_t  n = std::min(call, frames - at);
            std::vector<float> part(C::max_outputs_for(n) * out_ch);
            const std::size_t  made = c.process(*m, catenae::span<const float>(in.data() + at * in_ch, n * in_ch),
                                                catenae::span<float>(part));
            out.insert(out.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(made * out_ch));
        }
        return out;
    }

    std::vector<float> ramp_input(std::size_t values) {
        std::vector<float> in(values);
        for (std::size_t i = 0; i < values; ++i) {
            in[i] = static_cast<float>(i % 97) * 0.01f - 0.4f;
        }
        return in;
    }

    // @relation(CAT-CHAIN-001, scope=function)
    TEST(chain, PipeFlattensAndKeepsABlockedChainWhole) {
        constexpr auto a  = up2_toy<1>{} | down2_first<1>{};
        constexpr auto b  = segmented_stage<1, 4>{} | down2_last<1>{};
        constexpr auto ab = a | b;
        static_assert(std::is_same<std::remove_cv_t<decltype(ab)>,
                                   chain<up2_toy<1>, down2_first<1>, segmented_stage<1, 4>, down2_last<1>>>::value,
                      "(a | b) | (c | d) is chain<a, b, c, d>");
        static_assert(std::is_same<std::remove_cv_t<decltype(chain(a))>, std::remove_cv_t<decltype(a)>>::value,
                      "chain of a chain is that chain");
        static_assert(std::is_same<decltype(chain(up2_toy<1>{})), chain<up2_toy<1>>>::value,
                      "chain(s) is a chain of one");
        constexpr auto blocked = catenae::with_chunk<16>(a) | b;
        static_assert(std::is_same<std::remove_cv_t<decltype(blocked)>,
                                   chain<catenae::chunked_chain<16, up2_toy<1>, down2_first<1>>, segmented_stage<1, 4>,
                                         down2_last<1>>>::value,
                      "a blocked chain is one stage to |");
        static_assert(catenae::is_chain<decltype(blocked)>::value && catenae::is_stage<decltype(blocked)>::value,
                      "a chain is a stage and a chain");
        static_assert(traits_of<decltype(ab)>::opted_in, "the traits read a chain");
        SUCCEED();
    }

    // @relation(CAT-CHAIN-002, CAT-STAGE-004, scope=function)
    TEST(chain, ArrivalNumbersCompose) {
        using lead_only  = decltype(down2_first<1>{} | up2_toy<1>{});
        using trail_only = decltype(down2_last<1>{} | up2_toy<1>{});
        static_assert(lead_only::input_group == 2 && same_terms(lead_only::max_lead, ratio{1, 1})
                          && same_terms(lead_only::max_shortfall, ratio{0, 1}),
                      "down by 2 writing on a pair's first frame, then up by 2: group 2, a frame ahead");
        static_assert(trail_only::input_group == 2 && same_terms(trail_only::max_shortfall, ratio{1, 1})
                          && same_terms(trail_only::max_lead, ratio{0, 1}),
                      "writing on its last: a frame behind");
        using up_down = decltype(up2_toy<1>{} | down2_first<1>{});
        static_assert(up_down::input_group == 1 && up_down::is_in_place == false, "up then down: group 1");
        static_assert(up_down::is_frame_synchronous && !lead_only::is_frame_synchronous
                          && stage_traits<lead_only>::is_frame_synchronous == lead_only::is_frame_synchronous,
                      "a chain's own flag is derived from its composed group, as the traits derive it");
        static_assert(same_terms(up_down::rate_ratio, ratio{1, 1}), "1:1");
        using b96_128  = decltype(segmented_stage<1, 96>{} | segmented_stage<1, 128>{});
        using b480_512 = decltype(segmented_stage<1, 480>{} | segmented_stage<1, 512>{});
        using b7_5     = decltype(segmented_stage<1, 7>{} | segmented_stage<1, 5>{});
        static_assert(same_terms(b96_128::max_shortfall, ratio{191, 1}) && b96_128::input_group == 384,
                      "96 before 128 trails by 191");
        static_assert(same_terms(b480_512::max_shortfall, ratio{959, 1}), "480 before 512 by 959");
        static_assert(same_terms(b7_5::max_shortfall, ratio{10, 1}) && b7_5::input_group == 35, "7 before 5 by 10");
        static_assert(b96_128::output_quantum == 128, "the quantum leaving the last stage");
        // A nested chain is composed through: the same numbers as the flat one.
        using nested = chain<chain<segmented_stage<1, 96>>, segmented_stage<1, 128>>;
        static_assert(same_terms(nested::max_shortfall, b96_128::max_shortfall)
                          && nested::input_group == b96_128::input_group,
                      "a nested chain is not a leaf");
        using decimate4 = decltype(down2_first<1>{} | down2_first<1>{});
        static_assert(same_terms(decimate4::rate_ratio, ratio{1, 4}) && decimate4::input_group == 4, "by 4");
        SUCCEED();
    }

    // @relation(CAT-CHAIN-003, scope=function)
    TEST(chain, ChainsPassTheGenericTests) {
        constexpr auto lead_only = down2_first<2>{} | up2_toy<2>{};
        constexpr auto blocks    = segmented_stage<1, 7>{} | segmented_stage<1, 5>{};
        constexpr auto mixed     = up2_toy<1>{} | segmented_stage<1, 3>{} | down2_last<1>{};
        constexpr auto stages =
            catenae::gain<float, 2>{0.5f, 8} | catenae::delay<float, 2, 5>{} | catenae::map<float, 2, halve>{halve{}};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(lead_only));
        EXPECT_TRUE(catenae_test::counts_are_exact(lead_only));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(lead_only, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(lead_only));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(blocks));
        EXPECT_TRUE(catenae_test::counts_are_exact(blocks));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(blocks, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(blocks));
        EXPECT_TRUE(catenae_test::counts_are_exact(mixed));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(mixed, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(mixed));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stages));
        EXPECT_TRUE(catenae_test::counts_are_exact(stages));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stages, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stages));
    }

    // @relation(CAT-CHAIN-004, scope=function)
    TEST(chain, ProcessChecksTheCallersBuffers) {
        constexpr auto c = catenae::gain<float, 2>{1.0f, 0} | segmented_stage<2, 4>{};
        auto           m = std::make_unique<catenae::memory_of<decltype(c)>>();
        c.reset(m->state);
        std::array<float, 16> in{};
        std::array<float, 16> out{};
        CATENAE_EXPECT_CHECK(
            catenae::check::input_not_whole_frames,
            static_cast<void>(c.process(*m, catenae::span<const float>(in.data(), 7), catenae::span<float>(out))));
        CATENAE_EXPECT_CHECK(catenae::check::output_too_small,
                             static_cast<void>(c.process(*m, catenae::span<const float>(in.data(), 8),
                                                         catenae::span<float>(out.data(), 6))));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            c.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out.data(), 8))));
        // Three frames in write nothing yet, so an output of no room is enough.
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            c.process(*m, catenae::span<const float>(in.data(), 6), catenae::span<float>(out.data(), 0))));
        auto never_reset = std::make_unique<catenae::memory_of<decltype(c)>>();
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(catenae::check::state_not_reset,
                                 static_cast<void>(c.process(*never_reset, catenae::span<const float>(in.data(), 8),
                                                             catenae::span<float>(out))));
        }
        // The trusted run checks nothing.
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            c.run(m->state, m->workspace, catenae::span<const float>(in.data(), 8), catenae::span<float>(out))));
    }

    // @relation(CAT-CHAIN-005, scope=function)
    TEST(chain, InPlaceStagesShareOneBuffer) {
        using all_in_place = decltype(catenae::gain<float, 2>{1.0f, 0} | catenae::delay<float, 2, 3>{}
                                      | catenae::gain<float, 2>{2.0f, 0});
        static_assert(all_in_place::is_in_place, "a chain of in-place stages is in place");
        static_assert(std::is_same<decltype(all_in_place::workspace::buffers), catenae::detail::pack<>>::value,
                      "and holds no buffer: the first writes the caller's output, the rest over it");
        using burst_then_run =
            decltype(segmented_stage<2, 4>{} | catenae::gain<float, 2>{1.0f, 0} | catenae::delay<float, 2, 3>{});
        static_assert(std::is_same<decltype(burst_then_run::workspace::buffers), catenae::detail::pack<>>::value,
                      "a trailing run of in-place stages writes over the caller's output");
        using run_between = decltype(segmented_stage<2, 4>{} | catenae::gain<float, 2>{1.0f, 0}
                                     | catenae::gain<float, 2>{1.0f, 0} | segmented_stage<2, 4>{});
        static_assert(std::is_same<decltype(run_between::workspace::buffers),
                                   catenae::detail::pack<std::array<float, 64 * 2>>>::value,
                      "a run of in-place stages between two others shares the buffer its input is in");
        // In place, the caller's input and output the same values: the same output.
        constexpr all_in_place   c{catenae::gain<float, 2>{0.5f, 0}, catenae::delay<float, 2, 3>{},
                                 catenae::gain<float, 2>{2.0f, 0}};
        const std::vector<float> in       = ramp_input(2 * 200);
        const std::vector<float> separate = run_in_calls(c, in, 64);
        std::vector<float>       same     = in;
        auto                     m        = std::make_unique<catenae::memory_of<all_in_place>>();
        c.reset(m->state);
        const std::size_t made = c.process(*m, catenae::span<const float>(same), catenae::span<float>(same));
        EXPECT_EQ(made, 200u);
        EXPECT_EQ(std::memcmp(same.data(), separate.data(), same.size() * sizeof(float)), 0);
        // The run between shares, and writes what four separate buffers would.
        constexpr run_between r{segmented_stage<2, 4>{}, catenae::gain<float, 2>{0.25f, 0},
                                catenae::gain<float, 2>{4.0f, 0}, segmented_stage<2, 4>{}};
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(r));
        const std::vector<float> through = run_in_calls(r, in, 64);
        ASSERT_EQ(through.size(), in.size());
        EXPECT_EQ(std::memcmp(through.data(), in.data(), in.size() * sizeof(float)), 0);
    }

    // @relation(CAT-CHAIN-006, scope=function)
    TEST(chain, FlushIsResumableZeroPadding) {
        constexpr auto c =
            segmented_stage<1, 4>{} | catenae::delay<float, 1, 5>{} | up2_toy<1>{} | segmented_stage<1, 3>{};
        using chain_t                 = decltype(c);
        const std::size_t        tail = c.practical_tail_frames();
        const std::vector<float> in   = ramp_input(37);
        // The reference: the input padded with the tail's zeros, run straight through.
        std::vector<float> padded = in;
        padded.resize(in.size() + tail, 0.0f);
        const std::vector<float> straight = run_in_calls(c, padded, 1000);
        // The same input, then a flush into an output of one burst at a time.
        auto m = std::make_unique<catenae::memory_of<chain_t>>();
        c.reset(m->state);
        std::vector<float> got(chain_t::max_outputs_for(in.size()));
        std::size_t        made = c.process(*m, catenae::span<const float>(in), catenae::span<float>(got));
        got.resize(made);
        EXPECT_EQ(c.flush_remaining(m->state), tail);
        std::vector<float> burst(chain_t::max_outputs_for(1));
        std::size_t        calls = 0;
        while (c.flush_remaining(m->state) > 0) {
            const std::size_t n = c.flush(*m, catenae::span<float>(burst));
            got.insert(got.end(), burst.begin(), burst.begin() + static_cast<std::ptrdiff_t>(n));
            ASSERT_LT(++calls, 10000u);
        }
        ASSERT_EQ(got.size(), straight.size());
        EXPECT_EQ(std::memcmp(got.data(), straight.data(), got.size() * sizeof(float)), 0);
        EXPECT_GT(calls, 1u);
        // After the tail, more zeros write only silence: no residue.
        std::vector<float>       more(chain_t::max_outputs_for(64));
        const std::vector<float> zeros(64, 0.0f);
        const std::size_t        extra = c.process(*m, catenae::span<const float>(zeros), catenae::span<float>(more));
        for (std::size_t i = 0; i < extra; ++i) {
            EXPECT_EQ(std::memcmp(&more[i], &zeros[0], sizeof(float)), 0) << i;
        }
        // A process after a partial flush carries on as after that many zeros, and reset clears.
        c.reset(m->state);
        std::vector<float> partial(chain_t::max_outputs_for(in.size()));
        made = c.process(*m, catenae::span<const float>(in), catenae::span<float>(partial));
        partial.resize(made);
        const std::size_t first = c.flush(*m, catenae::span<float>(burst));
        partial.insert(partial.end(), burst.begin(), burst.begin() + static_cast<std::ptrdiff_t>(first));
        const std::size_t fed = tail - c.flush_remaining(m->state);
        EXPECT_GT(fed, 0u);
        const std::vector<float> after = ramp_input(11);
        std::vector<float>       rest(chain_t::max_outputs_for(after.size()));
        made = c.process(*m, catenae::span<const float>(after), catenae::span<float>(rest));
        partial.insert(partial.end(), rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(made));
        EXPECT_EQ(c.flush_remaining(m->state), tail);
        std::vector<float> zero_padded = in;
        zero_padded.resize(in.size() + fed, 0.0f);
        zero_padded.insert(zero_padded.end(), after.begin(), after.end());
        const std::vector<float> expect = run_in_calls(c, zero_padded, 1000);
        ASSERT_EQ(partial.size(), expect.size());
        EXPECT_EQ(std::memcmp(partial.data(), expect.data(), partial.size() * sizeof(float)), 0);
        c.reset(m->state);
        EXPECT_EQ(c.flush_remaining(m->state), tail);
        CATENAE_EXPECT_CHECK(catenae::check::flush_output_too_small,
                             static_cast<void>(c.flush(*m, catenae::span<float>(burst.data(), 0))));
    }

    // @relation(CAT-CHAIN-007, scope=function)
    TEST(chain, StagesAndTheirStatesByPosition) {
        auto c = catenae::gain<float, 2>{1.0f, 4} | catenae::delay<float, 2, 2>{};
        auto m = std::make_unique<catenae::memory_of<decltype(c)>>();
        c.reset(m->state);
        EXPECT_FLOAT_EQ(c.stage<0>().level(), 1.0f);
        c.stage<0>().set_design(c.stage<0>().design().with_level(0.5f));
        std::array<float, 16> in{};
        in.fill(1.0f);
        std::array<float, 16> out{};
        c.process(*m, in, out);
        const auto& g = decltype(c)::stage_state<0>(m->state);
        EXPECT_FLOAT_EQ(g.current, 0.5f);
        EXPECT_EQ(g.remaining, 0u);
        EXPECT_FLOAT_EQ(out[4], 1.0f - 0.5f / 4.0f); // frame 2 out is frame 0 in, the ramp's first
        EXPECT_EQ(decltype(c)::stage_state<1>(m->state).write, 0u);
    }

    // @relation(CAT-CHAIN-016, scope=function)
    TEST(chain, StagesAndTheirStatesByType) {
        using gain_t  = catenae::gain<float, 2>;
        using delay_t = catenae::delay<float, 2, 2>;
        auto c        = gain_t{1.0f, 4} | delay_t{} | catenae::delay<float, 2, 3>{};
        auto m        = std::make_unique<catenae::memory_of<decltype(c)>>();
        c.reset(m->state);
        // The same objects that position reaches.
        EXPECT_EQ(&c.stage<gain_t>(), &c.stage<0>());
        EXPECT_EQ(&c.stage<delay_t>(), &c.stage<1>());
        EXPECT_EQ(&decltype(c)::stage_state<gain_t>(m->state), &decltype(c)::stage_state<0>(m->state));
        EXPECT_EQ(&decltype(c)::stage_state<delay_t>(m->state), &decltype(c)::stage_state<1>(m->state));
        // To change a parameter between calls, and to read a state after one.
        c.stage<gain_t>().set_design(c.stage<gain_t>().design().with_level(0.5f).with_ramp_frames(0));
        std::array<float, 16> in{};
        in.fill(1.0f);
        std::array<float, 16> out{};
        c.process(*m, in, out);
        EXPECT_FLOAT_EQ(decltype(c)::stage_state<gain_t>(m->state).current, 0.5f);
        EXPECT_FLOAT_EQ(out[15], 0.5f);
        // From a constant chain, in a constant expression.
        constexpr auto k = gain_t{0.25f, 0} | delay_t{};
        static_assert(k.stage<gain_t>().design().ramp_frames == 0, "read at compile time");
        const auto&                      const_state = *m;
        const catenae::state_of<gain_t>& read_only   = decltype(c)::stage_state<gain_t>(const_state.state);
        EXPECT_EQ(read_only.remaining, 0u);
    }

    /// What a caller's own template holds: a chain whose type is its parameter, where the
    /// members are written `m_chain.template stage<T>()` and the functions as they are here.
    template <typename Chain>
    class holder {
      public:
        explicit constexpr holder(const Chain& chain) noexcept
        : m_chain(chain) {}

        template <typename Name>
        constexpr float level() const noexcept {
            return catenae::stage<Name>(m_chain).design().level;
        }

        constexpr float first_level() const noexcept {
            return catenae::stage<0>(m_chain).design().level;
        }

        constexpr std::size_t first_ramp_frames() const noexcept {
            return catenae::stage<0>(m_chain).design().ramp_frames;
        }

        template <typename Name>
        void set_level(float level) noexcept {
            catenae::apply_design<Name>(m_chain, catenae::stage<Name>(m_chain).design().with_level(level));
        }

        void set_first_level(float level) noexcept {
            catenae::apply_design<0>(m_chain, catenae::stage<0>(m_chain).design().with_level(level));
        }

        const Chain& chain() const noexcept {
            return m_chain;
        }

      private:
        Chain m_chain;
    };

    // @relation(CAT-CHAIN-020, scope=function)
    TEST(chain, StagesAndDesignsThroughFunctionsOfTheNamespace) {
        using gain_t  = catenae::gain<float, 2>;
        using delay_t = catenae::delay<float, 2, 2>;
        auto c        = gain_t{1.0f, 0} | delay_t{};
        // The objects the members reach, by position and by type, const from a const chain.
        EXPECT_EQ(&catenae::stage<0>(c), &c.stage<0>());
        EXPECT_EQ(&catenae::stage<gain_t>(c), &c.stage<gain_t>());
        EXPECT_EQ(&catenae::stage<delay_t>(c), &c.stage<1>());
        const auto& read_only = c;
        static_assert(std::is_same<decltype(catenae::stage<0>(c)), gain_t&>::value
                          && std::is_same<decltype(catenae::stage<gain_t>(c)), gain_t&>::value
                          && std::is_same<decltype(catenae::stage<0>(read_only)), const gain_t&>::value
                          && std::is_same<decltype(catenae::stage<gain_t>(read_only)), const gain_t&>::value,
                      "the member's type");
        EXPECT_EQ(&catenae::stage<gain_t>(read_only), &c.stage<0>());
        // From a constant chain, in a constant expression.
        constexpr auto k = gain_t{0.25f, 3} | delay_t{};
        static_assert(catenae::stage<gain_t>(k).design().ramp_frames == 3
                          && catenae::stage<0>(k).design().ramp_frames == 3,
                      "read at compile time");

        // A design, by position and by type: the stage's own set_design.
        catenae::apply_design<0>(c, c.stage<0>().design().with_level(0.5f));
        EXPECT_FLOAT_EQ(c.stage<0>().design().level, 0.5f);
        catenae::apply_design<gain_t>(c, catenae::gain_design<float>{}.with_level(0.125f));
        EXPECT_FLOAT_EQ(c.stage<0>().design().level, 0.125f);

        // In a template of the caller's, where the chain's type is its parameter: no `template`.
        holder<decltype(c)> held{c};
        EXPECT_FLOAT_EQ(held.level<gain_t>(), 0.125f);
        held.set_level<gain_t>(0.75f);
        EXPECT_FLOAT_EQ(held.first_level(), 0.75f);
        held.set_first_level(0.25f);
        EXPECT_FLOAT_EQ(held.level<gain_t>(), 0.25f);
        EXPECT_FLOAT_EQ(held.chain().stage<0>().design().level, 0.25f);
        constexpr holder<decltype(c)> constant{k};
        static_assert(constant.first_ramp_frames() == 3, "and in a constant expression");
    }

    // @relation(CAT-CHAIN-017, scope=function)
    TEST(chain, ItsTypeIsReadThroughDecltype) {
        constexpr auto strip = catenae::gain<float, 2>{1.0f, 4} | catenae::delay<float, 2, 2>{};
        using const_t        = decltype(strip);
        using plain_t        = std::remove_const_t<const_t>;
        static_assert(std::is_const<const_t>::value, "a constexpr object's type is const");
        static_assert(catenae::is_stage<const_t>::value && catenae::is_chain<const_t>::value, "a stage and a chain");
        static_assert(catenae::is_size_exempt<const_t>::value && catenae::is_size_exempt<plain_t>::value,
                      "its stages are held to the 512 bytes, and it is not");
        static_assert(catenae::holds_view<const_t>::value == catenae::holds_view<plain_t>::value, "no view either way");
        static_assert(catenae::stage_traits<const_t>::opted_in
                          && catenae::stage_traits<const_t>::exact_latency
                                 == catenae::stage_traits<plain_t>::exact_latency
                          && catenae::stage_traits<const_t>::input_group == plain_t::input_group,
                      "the traits of the chain");
        static_assert(std::is_same<catenae::state_of<const_t>, plain_t::state>::value
                          && std::is_same<catenae::workspace_of<const_t>, plain_t::workspace>::value
                          && std::is_same<catenae::memory_of<const_t>, catenae::memory_of<plain_t>>::value,
                      "its memory");
        static_assert(const_t::exact_latency == (catenae::ratio{2, 1}) && const_t::is_frame_synchronous, "its numbers");
        // A const stage that is not a chain reads the same way.
        constexpr catenae::gain<float, 2> level{1.0f, 0};
        static_assert(catenae::is_stage<decltype(level)>::value && !catenae::is_chain<decltype(level)>::value
                          && !catenae::is_size_exempt<decltype(level)>::value
                          && catenae::stage_traits<decltype(level)>::is_in_place,
                      "a const gain");
        static_assert(!catenae::is_stage<const int>::value, "and what is no stage is none");
        SUCCEED();
    }

    /// What `state::chain_type` names, for a chain's type or a const one.
    template <typename Chain>
    using named_by_state = typename catenae::state_of<Chain>::chain_type;

    /// The frame a chain's delay writes next, from a state alone: the chain is the state's to name,
    /// and nothing here deduces it.
    template <typename State>
    std::uint32_t delay_write_of(const State& state) {
        return State::chain_type::template stage_state<catenae::delay<float, 2, 5>>(state).write;
    }

    // @relation(CAT-CHAIN-035, scope=function)
    TEST(chain, ItsStateNamesIt) {
        using gain_t = catenae::gain<float, 2>;
        using late_t = catenae::delay<float, 2, 5>;
        using c_t    = chain<gain_t, late_t>;
        static_assert(std::is_same<named_by_state<c_t>, c_t>::value, "the chain it is the state of");
        static_assert(std::is_same<named_by_state<const c_t>, c_t>::value, "and not the const type of a constant one");
        static_assert(std::is_same<named_by_state<chain<gain_t>>, chain<gain_t>>::value, "of one stage too");
        static_assert(std::is_same<named_by_state<decltype(gain_t{1.0f, 0} | (gain_t{1.0f, 0} | late_t{}))>,
                                   chain<gain_t, gain_t, late_t>>::value,
                      "composed, it is of the stages laid out flat");

        // Through a function given the state alone: 7 frames leave a line of 5 at its frame 2.
        const auto c = gain_t{0.5f, 0} | late_t{};
        auto       m = std::make_unique<catenae::memory_of<decltype(c)>>();
        c.reset(m->state);
        EXPECT_EQ(delay_write_of(m->state), 0u);
        const std::vector<float> in = ramp_input(2 * 7);
        std::array<float, 14>    out{};
        EXPECT_EQ(c.process(*m, in, out), 7u);
        EXPECT_EQ(delay_write_of(m->state), 2u);
        EXPECT_EQ(&decltype(m->state)::chain_type::stage_state<1>(m->state), &decltype(c)::stage_state<1>(m->state));
    }

    // A chain of its own chunk is named with it. At the default chunk the plain chain's name stands
    // for both: the two have one state, so what either finds in it is the same.
    // @relation(CAT-CHAIN-035, scope=function)
    TEST(chain, TheStateOfAChainOfItsOwnChunkNamesTheChunk) {
        using gain_t           = catenae::gain<float, 2>;
        using late_t           = catenae::delay<float, 2, 5>;
        constexpr auto c       = gain_t{0.5f, 0} | late_t{};
        constexpr auto by_8    = catenae::with_chunk<8>(c);
        constexpr auto by_64   = catenae::with_chunk<catenae::default_chunk>(c);
        constexpr auto by_8_64 = catenae::with_chunk<catenae::default_chunk>(by_8);
        static_assert(std::is_same<named_by_state<decltype(by_8)>, catenae::chunked_chain<8, gain_t, late_t>>::value,
                      "the chain and its chunk");
        static_assert(std::is_same<std::remove_const_t<decltype(by_64)>,
                                   catenae::chunked_chain<catenae::default_chunk, gain_t, late_t>>::value,
                      "a type of its own");
        static_assert(std::is_same<named_by_state<decltype(by_64)>, chain<gain_t, late_t>>::value,
                      "whose state names the plain chain");
        static_assert(std::is_same<named_by_state<decltype(by_8_64)>, chain<gain_t, late_t>>::value,
                      "and so when the chunk was another's first");
        static_assert(std::is_same<catenae::state_of<decltype(by_64)>, catenae::state_of<decltype(c)>>::value,
                      "and is its state");

        const auto read_after = [](const auto& chunked) {
            auto m = std::make_unique<catenae::memory_of<std::remove_reference_t<decltype(chunked)>>>();
            chunked.reset(m->state);
            const std::vector<float> in = ramp_input(2 * 7);
            std::array<float, 14>    out{};
            EXPECT_EQ(chunked.process(*m, in, out), 7u);
            return delay_write_of(m->state);
        };
        EXPECT_EQ(read_after(by_8), 2u);
        EXPECT_EQ(read_after(by_64), 2u);
    }

    // A chain that holds a backing records its size and place at the audit level, in a state of
    // another type there, which names its chain as the plain one does.
    // @relation(CAT-CHAIN-035, scope=function)
    TEST(chain, TheStateOfAChainWithABackingNamesIt) {
        using lag_t  = catenae_fixtures::lagged<float, 2>;
        using late_t = catenae::delay<float, 2, 5>;
        using c_t    = chain<lag_t, late_t>;
        static_assert(std::is_same<named_by_state<c_t>, c_t>::value, "the chain it is the state of");
        static_assert(std::is_same<named_by_state<catenae::chunked_chain<8, lag_t, late_t>>,
                                   catenae::chunked_chain<8, lag_t, late_t>>::value,
                      "and its chunk");
        static_assert(
            std::is_same<named_by_state<catenae::chunked_chain<catenae::default_chunk, lag_t, late_t>>, c_t>::value,
            "the default chunk's by the plain chain");

        const auto         c = lag_t{catenae_fixtures::lagged_design{4, 8}} | late_t{};
        auto               m = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<float> line(18, 0.0f);
        c.reset(m->state, catenae::backing<lag_t>(line));
        const std::vector<float> in = ramp_input(2 * 7);
        std::array<float, 14>    out{};
        EXPECT_EQ(c.process(*m, in, out), 7u);
        EXPECT_EQ(delay_write_of(m->state), 2u);
        EXPECT_EQ(decltype(m->state)::chain_type::stage_state<lag_t>(m->state).line, line.data());
    }

    // @relation(CAT-CHAIN-014, scope=function)
    TEST(chain, ADefaultChainWhenEveryStageHasOne) {
        using c_t = chain<catenae::delay<float, 2, 3>, up2_toy<2>, catenae::delay<float, 2, 5>>;
        constexpr c_t c{}; // constexpr: the stages' defaults are
        static_assert(std::is_default_constructible<catenae::chunked_chain<32, catenae::delay<float, 2, 3>>>::value,
                      "a blocked chain too");
        static_assert(
            !std::is_default_constructible<chain<catenae::gain<float, 2>, catenae::delay<float, 2, 3>>>::value,
            "a gain has no default level, so its chain has no default");
        // The chain of the stages' default configurations.
        constexpr auto           spelled = catenae::delay<float, 2, 3>{} | up2_toy<2>{} | catenae::delay<float, 2, 5>{};
        const std::vector<float> in      = ramp_input(2 * 200);
        const std::vector<float> a       = run_in_calls(c, in, 64);
        const std::vector<float> b       = run_in_calls(spelled, in, 64);
        ASSERT_EQ(a.size(), b.size());
        EXPECT_EQ(std::memcmp(a.data(), b.data(), a.size() * sizeof(float)), 0);
    }

    // @relation(CAT-CHAIN-008, scope=function)
    TEST(chain, LatencyComposesAtTheOutputRate) {
        constexpr auto c = catenae::delay<float, 1, 3>{} | up2_toy<1>{} | catenae::delay<float, 1, 5>{};
        using c_t        = decltype(c);
        static_assert(c_t::has_exact_latency && same_terms(c_t::exact_latency, ratio{23, 2}),
                      "3 frames at the input rate are 6 at the output, then 1/2, then 5");
        EXPECT_FLOAT_EQ(c.latency().nominal, 11.5f);
        EXPECT_FLOAT_EQ(c.latency().deviation, 0.0f);
        using mixed = decltype(catenae::delay<float, 1, 3>{} | catenae_fixtures::segmented_stage<1, 2>{});
        static_assert(mixed::has_exact_latency, "block stages here state an exact latency of 0");
    }

    // @relation(CAT-CHAIN-009, scope=function)
    TEST(chain, TailComposesBackward) {
        constexpr auto c = catenae::delay<float, 1, 3>{} | up2_toy<1>{} | catenae::delay<float, 1, 5>{};
        // delay 5: 5; up2: 0 + ceil(5 / 2) = 3; delay 3: 3 + 3 = 6.
        EXPECT_EQ(c.tail_frames(), 6u);
        EXPECT_EQ(c.practical_tail_frames(), 6u);
        EXPECT_FLOAT_EQ(c.flush_residue(), 0.0f);
        constexpr auto blocks = segmented_stage<1, 4>{} | catenae::delay<float, 1, 2>{} | segmented_stage<1, 3>{};
        // the group of 3: 2; delay 2: 2 + 2 = 4; the group of 4: 3 + (4 + 3, its shortfall) = 10.
        EXPECT_EQ(blocks.tail_frames(), 10u);
        // A random input then that many zeros: whatever comes after is silence.
        using b_t = decltype(blocks);
        for (std::size_t length = 1; length < 30; ++length) {
            auto m = std::make_unique<catenae::memory_of<b_t>>();
            blocks.reset(m->state);
            std::vector<float> in = ramp_input(length);
            in.resize(length + blocks.tail_frames(), 0.0f);
            std::vector<float> out(b_t::max_outputs_for(in.size()));
            static_cast<void>(blocks.process(*m, catenae::span<const float>(in), catenae::span<float>(out)));
            const std::vector<float> zeros(48, 0.0f);
            std::vector<float>       after(b_t::max_outputs_for(48));
            const std::size_t made = blocks.process(*m, catenae::span<const float>(zeros), catenae::span<float>(after));
            for (std::size_t i = 0; i < made; ++i) {
                ASSERT_EQ(std::memcmp(&after[i], &zeros[0], sizeof(float)), 0) << length << " " << i;
            }
        }
    }

    /// A float's bits, read back through a volatile: what a residue is compared by where the
    /// thread flushes to zero. The floating-point unit reads a subnormal there as zero, and a
    /// compiler that knows the integer is a float's bits may compare the floats in its place.
    std::uint32_t bits_of(float x) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &x, sizeof bits);
        volatile std::uint32_t held = bits;
        return held;
    }

    /// The float of these bits, n of float's smallest positive value for a small n: made with no
    /// arithmetic, and from a value the compiler cannot have read, so that what compares it does
    /// so when the test runs.
    float of_bits(std::uint32_t n) noexcept {
        volatile std::uint32_t held = n;
        const std::uint32_t    bits = held;
        float                  x    = 0.0f;
        std::memcpy(&x, &bits, sizeof x);
        return x;
    }

    // The largest of the stages' residues, each a subnormal as a double stage's is stated, with
    // the thread's flush-to-zero bits set and clear.
    // @relation(CAT-CHAIN-018, scope=function)
    TEST(chain, TheResidueIsTheStagesLargestWhateverTheFlushToZero) {
        using chain_residue::of_a_call;
        using chain_residue::of_object;
        using chain_residue::of_type;
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            // Every residue its type's: no comparison is left to the run.
            constexpr auto typed = of_type<1>{} | of_type<3>{} | of_type<2>{};
            EXPECT_EQ(bits_of(typed.flush_residue()), 3u) << flushed;
            // Every residue its object's, the largest first, in the middle and last.
            for (std::uint32_t at = 0; at < 3; ++at) {
                const auto held = of_object{of_bits(at == 0 ? 4u : 0u)} | of_object{of_bits(at == 1 ? 4u : 1u)}
                                  | of_object{of_bits(at == 2 ? 4u : 0u)};
                EXPECT_EQ(bits_of(held.flush_residue()), 4u) << flushed << " " << at;
            }
            // One alone, against no residue: the comparison a compiler most readily makes a
            // floating-point one.
            const auto alone = catenae::chain(of_object{of_bits(1u)});
            EXPECT_EQ(bits_of(alone.flush_residue()), 1u) << flushed;
            // Both kinds, either the larger, and a static member that is no constant expression.
            const auto type_larger = of_object{of_bits(2u)} | of_type<3>{} | of_object{};
            EXPECT_EQ(bits_of(type_larger.flush_residue()), 3u) << flushed;
            const auto object_larger = of_type<3>{} | of_object{of_bits(7u)} | of_type<1>{};
            EXPECT_EQ(bits_of(object_larger.flush_residue()), 7u) << flushed;
            const auto called = of_type<3>{} | of_a_call{} | of_object{};
            EXPECT_EQ(bits_of(called.flush_residue()), 5u) << flushed;
            // A normal residue (a float recursion's) is larger than any subnormal one, and no
            // residue is none.
            const float normal_residue = 3e-36f;
            const auto  normal = of_type<3>{} | of_object{of_bits(bits_of(normal_residue))} | of_object{of_bits(9u)};
            EXPECT_EQ(bits_of(normal.flush_residue()), bits_of(normal_residue)) << flushed;
            const auto none = of_object{} | of_type<0>{} | of_object{of_bits(0u)};
            EXPECT_EQ(bits_of(none.flush_residue()), 0u) << flushed;
            // A chain in a chain reads the inner one's answer as an object's.
            const auto nested = catenae::chain(of_object{}) | typed | of_object{of_bits(2u)};
            EXPECT_EQ(bits_of(nested.flush_residue()), 3u) << flushed;
        }
    }

    // A parallel's residue: the larger arm's, either arm, by the same reading.
    // @relation(CAT-PARALLEL-004, scope=function)
    TEST(chain, AParallelsResidueIsTheLargerArmsWhateverTheFlushToZero) {
        using chain_residue::of_object;
        using chain_residue::of_type;
        using pair = catenae::parallel<of_object, of_type<3>>;
        using both = catenae::parallel<of_object, of_object>;
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            const pair                              first{of_object{of_bits(6u)}, of_type<3>{}};
            EXPECT_EQ(bits_of(first.flush_residue()), 6u) << flushed;
            const pair second{of_object{of_bits(1u)}, of_type<3>{}};
            EXPECT_EQ(bits_of(second.flush_residue()), 3u) << flushed;
            const pair none{of_object{of_bits(0u)}, of_type<3>{}};
            EXPECT_EQ(bits_of(none.flush_residue()), 3u) << flushed;
            // Both arms' residues their objects', one of them none.
            const both objects{of_object{of_bits(2u)}, of_object{of_bits(0u)}};
            EXPECT_EQ(bits_of(objects.flush_residue()), 2u) << flushed;
            // And a chain that holds one.
            const auto held = catenae::chain(second) | catenae::gain<float, 2>{0.5f, 0};
            EXPECT_EQ(bits_of(held.flush_residue()), 3u) << flushed;
        }
    }

    // @relation(CAT-CHAIN-010, scope=function)
    TEST(chain, ABlockedChainWorksInItsBlock) {
        constexpr auto c       = segmented_stage<2, 4>{} | catenae::gain<float, 2>{0.5f, 3} | up2_toy<2>{};
        constexpr auto blocked = catenae::with_chunk<7>(c);
        using chunked_t        = decltype(blocked);
        static_assert(chunked_t::chunk == 7 && decltype(c)::chunk == 64, "its own chunk");
        static_assert(sizeof(chunked_t::workspace) < sizeof(decltype(c)::workspace), "buffers sized from the block");
        const std::vector<float> in = ramp_input(2 * 301);
        EXPECT_EQ(run_in_calls(blocked, in, 300), run_in_calls(c, in, 300));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(blocked));
        constexpr auto rebased = catenae::with_chunk<64>(blocked);
        static_assert(decltype(rebased)::chunk == 64, "and back");
    }

    struct plain_memory {
        using strip = decltype(catenae::gain<float, 2>{1.0f, 96} | catenae::delay<float, 2, 32>{});
        static catenae::memory_of<strip> s_memory;
    };

    CATENAE_CONSTINIT catenae::memory_of<plain_memory::strip> plain_memory::s_memory{};

    // @relation(CAT-CHAIN-011, scope=function)
    TEST(chain, MemoryIsPlainStorage) {
        using strip = plain_memory::strip;
        static_assert(catenae::detail::k_is_plain_storage<strip::state>, "a chain's state is plain storage");
        static_assert(catenae::detail::k_is_plain_storage<strip::workspace>, "its workspace is too");
        static_assert(std::is_trivially_copyable<strip>::value, "its configuration is a plain value");
        EXPECT_EQ(plain_memory::s_memory.state.ready, 0u); // zero: not yet reset
    }

    // @relation(CAT-CHAIN-012, scope=function)
    TEST(chain, PlanarPortsPassThrough) {
        constexpr auto split        = catenae::deinterleave<float, 3>{} | chain(catenae::interleave<float, 3>{});
        constexpr auto to_plane     = chain(catenae::deinterleave<float, 3>{});
        using plane_t               = decltype(to_plane);
        const std::vector<float> in = ramp_input(3 * 150);
        const std::vector<float> round_trip = run_in_calls(split, in, 70);
        ASSERT_EQ(round_trip.size(), in.size());
        EXPECT_EQ(std::memcmp(round_trip.data(), in.data(), in.size() * sizeof(float)), 0);
        static_assert(std::is_same<decltype(std::remove_cv_t<decltype(split)>::workspace::buffers),
                                   catenae::detail::pack<std::array<float, 64 * 3>>>::value,
                      "a planar buffer between the two, its channels end to end");
        auto m = std::make_unique<catenae::memory_of<plane_t>>();
        to_plane.reset(m->state);
        std::array<std::array<float, 150>, 3> planes{};
        std::array<catenae::span<float>, 3>   out{planes[0], planes[1], planes[2]};
        EXPECT_EQ(to_plane.process(*m, catenae::span<const float>(in), out), 150u);
        EXPECT_FLOAT_EQ(planes[2][149], in[3 * 149 + 2]);
        EXPECT_FLOAT_EQ(planes[1][0], in[1]);
        std::array<catenae::span<float>, 3> uneven{planes[0], planes[1], catenae::span<float>(planes[2].data(), 10)};
        CATENAE_EXPECT_CHECK(catenae::check::output_too_small,
                             static_cast<void>(to_plane.process(*m, catenae::span<const float>(in), uneven)));
    }


    /// A host's buffer: its channels in a class derived from `std::array`, each a container.
    struct host_channels : std::array<std::vector<float>, 2> {};


    // @relation(CAT-CHAIN-019, scope=function)
    TEST(chain, APlanarChainTakesTheCallersOwnChannels) {
        constexpr auto strip =
            catenae::interleave<float, 2>{} | catenae::gain<float, 2>{0.5f, 0} | catenae::deinterleave<float, 2>{};
        using channel_strip_t = decltype(strip);
        auto by_spans         = std::make_unique<catenae::memory_of<channel_strip_t>>();
        auto by_channels      = std::make_unique<catenae::memory_of<channel_strip_t>>();
        strip.reset(by_spans->state);
        strip.reset(by_channels->state);
        const std::vector<float>          ramp = ramp_input(2 * 150);
        host_channels                     in{};
        host_channels                     out{};
        std::array<std::vector<float>, 2> expected{};
        for (std::size_t c = 0; c < 2; ++c) {
            in[c].assign(ramp.begin() + static_cast<std::ptrdiff_t>(c * 150),
                         ramp.begin() + static_cast<std::ptrdiff_t>((c + 1) * 150));
            out[c].resize(150);
            expected[c].resize(150);
        }
        const std::array<catenae::span<const float>, 2> in_spans{in[0], in[1]};
        const std::array<catenae::span<float>, 2>       out_spans{expected[0], expected[1]};
        EXPECT_EQ(strip.process(*by_spans, in_spans, out_spans), 150u);
        EXPECT_EQ(strip.process(*by_channels, in, out), 150u);
        for (std::size_t c = 0; c < 2; ++c) {
            EXPECT_EQ(std::memcmp(out[c].data(), expected[c].data(), 150 * sizeof(float)), 0) << "channel " << c;
        }
        out[1].resize(10);
        CATENAE_EXPECT_CHECK(catenae::check::output_too_small, static_cast<void>(strip.process(*by_channels, in, out)));
        out[1].resize(150);
        in[1].resize(10);
        CATENAE_EXPECT_CHECK(catenae::check::input_not_whole_frames,
                             static_cast<void>(strip.process(*by_channels, in, out)));
    }

    /// A host's view of one channel, of its own type: a pointer and a count.
    template <typename T>
    struct host_view {
        T*          first;
        std::size_t count;

        T* data() const noexcept {
            return first;
        }

        std::size_t size() const noexcept {
            return count;
        }
    };


    /// A host's stream: its views in a class derived from `std::array`.
    template <typename T>
    struct host_stream : std::array<host_view<T>, 2> {};


    // @relation(CAT-CHAIN-019, scope=function)
    TEST(chain, APlanarChainTakesAConstOrTemporaryOutputOfViews) {
        constexpr auto strip =
            catenae::interleave<float, 2>{} | catenae::gain<float, 2>{0.5f, 0} | catenae::deinterleave<float, 2>{};
        auto                              m    = std::make_unique<catenae::memory_of<decltype(strip)>>();
        const std::vector<float>          ramp = ramp_input(2 * 150);
        std::array<std::vector<float>, 2> in{};
        std::array<std::vector<float>, 2> expected{};
        std::array<std::vector<float>, 2> written{};
        for (std::size_t c = 0; c < 2; ++c) {
            in[c].assign(ramp.begin() + static_cast<std::ptrdiff_t>(c * 150),
                         ramp.begin() + static_cast<std::ptrdiff_t>((c + 1) * 150));
            expected[c].resize(150);
            written[c].resize(150);
        }
        strip.reset(m->state);
        EXPECT_EQ(strip.process(*m, {in[0], in[1]}, {expected[0], expected[1]}), 150u);
        // What each call below wrote is what the entry over spans wrote, and is cleared for the next.
        const auto as_expected = [&written, &expected]() {
            bool same = true;
            for (std::size_t c = 0; c < 2; ++c) {
                same = same && std::memcmp(written[c].data(), expected[c].data(), 150 * sizeof(float)) == 0;
                std::fill(written[c].begin(), written[c].end(), 0.0f);
            }
            return same;
        };
        // A const stream of the host's own views, as a host hands its output to a callback.
        host_stream<float> views{};
        views[0]                              = {written[0].data(), 150};
        views[1]                              = {written[1].data(), 150};
        const host_stream<float>& const_views = views;
        strip.reset(m->state);
        EXPECT_EQ(strip.process(*m, in, const_views), 150u);
        EXPECT_TRUE(as_expected());
        strip.reset(m->state);
        EXPECT_EQ(strip.process(m->state, m->workspace, in, const_views), 150u);
        EXPECT_TRUE(as_expected());
        // A const array of the library's own spans, the input still the caller's containers.
        const std::array<catenae::span<float>, 2> spans{written[0], written[1]};
        strip.reset(m->state);
        EXPECT_EQ(strip.process(*m, in, spans), 150u);
        EXPECT_TRUE(as_expected());
        // And a temporary.
        strip.reset(m->state);
        EXPECT_EQ(strip.process(*m, in, std::array<catenae::span<float>, 2>{written[0], written[1]}), 150u);
        EXPECT_TRUE(as_expected());
        strip.reset(m->state);
        EXPECT_EQ(strip.process(*m, in, host_stream<float>(views)), 150u);
        EXPECT_TRUE(as_expected());
        // The checks are the boundary's still.
        views[1].count = 10;
        CATENAE_EXPECT_CHECK(catenae::check::output_too_small, static_cast<void>(strip.process(*m, in, const_views)));
    }

    // @relation(CAT-CHAIN-019, scope=function)
    TEST(chain, AChainFlushesIntoTheCallersOwnChannels) {
        // Planar at its output alone: a flush has no input.
        constexpr auto strip                       = catenae::delay<float, 2, 32>{} | catenae::deinterleave<float, 2>{};
        using channel_strip_t                      = decltype(strip);
        auto                              by_spans = std::make_unique<catenae::memory_of<channel_strip_t>>();
        auto                              by_channels = std::make_unique<catenae::memory_of<channel_strip_t>>();
        auto                              by_views    = std::make_unique<catenae::memory_of<channel_strip_t>>();
        const std::vector<float>          in          = ramp_input(2 * 150);
        host_channels                     out{};
        std::array<std::vector<float>, 2> expected{};
        std::array<std::vector<float>, 2> viewed{};
        for (std::size_t c = 0; c < 2; ++c) {
            out[c].resize(150);
            expected[c].resize(150);
            viewed[c].resize(150);
        }
        for (auto* m : {by_spans.get(), by_channels.get(), by_views.get()}) {
            strip.reset(m->state);
            EXPECT_EQ(strip.process(*m, in, {expected[0], expected[1]}), 150u);
        }
        const std::size_t tail = strip.flush(*by_spans, {expected[0], expected[1]});
        EXPECT_EQ(tail, 32u);
        EXPECT_EQ(strip.flush(*by_channels, out), tail);
        EXPECT_EQ(strip.flush_remaining(by_channels->state), 0u);
        // A const stream of views, by the state and the workspace and with the tail named.
        host_stream<float> views{};
        views[0]                              = {viewed[0].data(), 150};
        views[1]                              = {viewed[1].data(), 150};
        const host_stream<float>& const_views = views;
        EXPECT_EQ(strip.flush(by_views->state, by_views->workspace, const_views, catenae::tail::exact), tail);
        for (std::size_t c = 0; c < 2; ++c) {
            EXPECT_EQ(std::memcmp(out[c].data(), expected[c].data(), tail * sizeof(float)), 0) << "channel " << c;
            EXPECT_EQ(std::memcmp(viewed[c].data(), expected[c].data(), tail * sizeof(float)), 0) << "channel " << c;
        }
        // The check is the boundary's: a channel with no room for one burst.
        out[1].resize(0);
        CATENAE_EXPECT_CHECK(catenae::check::flush_output_too_small, static_cast<void>(strip.flush(*by_channels, out)));
    }


    /// A host's buffer with a conversion of its own to the chain's view: its valid frames alone.
    struct valid_frames : std::array<std::vector<float>, 2> {
        std::size_t valid = 0;

        operator std::array<catenae::span<const float>, 2>() const noexcept {
            return {catenae::span<const float>((*this)[0].data(), valid),
                    catenae::span<const float>((*this)[1].data(), valid)};
        }
    };


    // @relation(CAT-CHAIN-019, scope=function)
    TEST(chain, TheEntryOverSpansIsChosenWhereverItTakesTheArguments) {
        constexpr auto strip =
            catenae::interleave<float, 2>{} | catenae::gain<float, 2>{0.5f, 0} | catenae::deinterleave<float, 2>{};
        auto m = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        // The host's own conversion is used, as it was before the chain took containers: 4 frames,
        // not the 8 and 6 its vectors hold, which are not whole frames.
        valid_frames in{};
        in[0].assign(8, 1.0f);
        in[1].assign(6, 1.0f);
        in.valid = 4;
        std::array<std::vector<float>, 2>   written{std::vector<float>(8), std::vector<float>(8)};
        std::array<catenae::span<float>, 2> out{written[0], written[1]};
        EXPECT_EQ(strip.process(*m, in, out), 4u);
        EXPECT_EQ(written[1][3], 0.5f);
        EXPECT_EQ(written[1][4], 0.0f);
    }

    // @relation(CAT-CHAIN-015, scope=function)
    TEST(chain, AFixedBlockThroughAFrameSynchronousChainReturnsNothing) {
        // Frame-synchronous, up by 2: 8 frames in are 16 out, by the types, whatever came before.
        constexpr auto up = catenae::gain<float, 1>{0.5f, 0} | up2_toy<1>{};
        using up_t        = decltype(up);
        static_assert(up_t::is_frame_synchronous, "input group 1");
        auto fixed   = std::make_unique<catenae::memory_of<up_t>>();
        auto dynamic = std::make_unique<catenae::memory_of<up_t>>();
        up.reset(fixed->state);
        up.reset(dynamic->state);
        std::array<float, 8> in{};
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = static_cast<float>(i + 1);
        }
        std::array<float, 16> out{};
        std::array<float, 16> counted{};
        float                 raw_in[8]   = {};
        float                 raw_out[16] = {};
        static_assert(std::is_void<decltype(up.process(*fixed, in, out))>::value, "an array over memory");
        static_assert(std::is_void<decltype(up.process(fixed->state, fixed->workspace, in, out))>::value, "an array");
        static_assert(std::is_void<decltype(up.process(fixed->state, fixed->workspace, raw_in, raw_out))>::value,
                      "a built-in array");
        static_assert(
            std::is_void<decltype(up.process(fixed->state, fixed->workspace, catenae::span<const float, 8>(in),
                                             catenae::span<float, 16>(out)))>::value,
            "a span of static extent");
        // The dynamic entry still returns the count, and it is the fixed extent's size.
        static_assert(
            std::is_same<decltype(up.process(*dynamic, catenae::span<const float>(in), catenae::span<float>(counted))),
                         std::size_t>::value,
            "a span of dynamic extent");
        up.process(*fixed, in, out);
        EXPECT_EQ(up.process(*dynamic, catenae::span<const float>(in), catenae::span<float>(counted)), 16u);
        EXPECT_EQ(out, counted);
        // A chain that is not frame-synchronous keeps its count: what a fixed extent writes
        // depends on where the calls before it left the state.
        constexpr auto down = chain(down2_last<1>{});
        using down_t        = decltype(down);
        static_assert(!down_t::is_frame_synchronous, "input group 2");
        auto                 dm = std::make_unique<catenae::memory_of<down_t>>();
        std::array<float, 4> halved{};
        static_assert(std::is_same<decltype(down.process(*dm, in, halved)), std::size_t>::value, "its count");
        down.reset(dm->state);
        EXPECT_EQ(down.process(*dm, in, halved), 4u);
    }

    /// The code of the check `statement` fails, or -1 where it fails none.
    template <typename F>
    int code_of(F statement) {
        if (catenae_test::fails_a_check(&catenae_test::invoke<F>, &statement)) {
            return static_cast<int>(catenae_test::trap().code);
        }
        return -1;
    }

    /// The code `check_call` stops with for a call, or -1: it left the state's bytes and the
    /// output as they were, and `process` of the same arguments, over a copy of the memory, stops
    /// with the same code or with none.
    template <typename C, typename... Cs>
    int checked(const C& c, const catenae::memory_of<C>& m, catenae::span<const float> in, catenae::span<float> out,
                const Cs&... cs) {
        static_assert(std::is_void<decltype(c.check_call(m.state, in, out, cs...))>::value, "it returns nothing");
        std::vector<unsigned char> before(sizeof(m.state));
        std::memcpy(before.data(), &m.state, sizeof(m.state));
        const std::vector<float> held(out.begin(), out.end());
        const int                code = code_of([&] { c.check_call(m.state, in, out, cs...); });
        EXPECT_EQ(std::memcmp(before.data(), &m.state, sizeof(m.state)), 0) << "the state is as it was";
        EXPECT_TRUE(held.empty() || std::memcmp(held.data(), out.data(), held.size() * sizeof(float)) == 0)
            << "the output is as it was";
        auto      twin    = std::make_unique<catenae::memory_of<C>>(m);
        const int through = code_of([&] { static_cast<void>(c.process(*twin, in, out, cs...)); });
        EXPECT_EQ(code, through) << "process stops with the same code, or with none";
        return code;
    }

    constexpr int k_no_check = -1;
    constexpr int k_whole    = static_cast<int>(catenae::check::input_not_whole_frames);
    constexpr int k_room     = static_cast<int>(catenae::check::output_too_small);
    constexpr int k_length   = static_cast<int>(catenae::check::control_length);
    constexpr int k_key      = static_cast<int>(catenae::check::key_length);
    constexpr int k_reset    = static_cast<int>(catenae::check::state_not_reset);
    constexpr int k_overlap  = static_cast<int>(catenae::check::buffers_overlap);
    constexpr int k_changed  = static_cast<int>(catenae::check::backing_changed);

    // Each call below is given the code the chain's contract names for it, written here, and
    // `checked` compares it with what `process` does of the same call. The stereo chain takes
    // its frames four at a time, so its output's room depends on what its state holds.
    // @relation(CAT-CHAIN-033, scope=function)
    TEST(chain, CheckCallMakesTheEntrysChecksInItsOrderAndRunsNothing) {
        constexpr auto c = catenae::gain<float, 2>{1.0f, 0} | segmented_stage<2, 4>{};
        using c_t        = std::remove_const_t<decltype(c)>;
        auto m           = std::make_unique<catenae::memory_of<c_t>>();
        c.reset(m->state);
        const std::vector<float> in = ramp_input(16);
        std::array<float, 16>    out{};
        out.fill(77.0f);
        const auto call = [&](std::size_t values_in, std::size_t values_out) {
            return checked(c, *m, catenae::span<const float>(in.data(), values_in),
                           catenae::span<float>(out.data(), values_out));
        };
        EXPECT_EQ(call(7, 16), k_whole);   // three frames and a half
        EXPECT_EQ(call(8, 6), k_room);     // four frames in write four, and three have room
        EXPECT_EQ(call(7, 6), k_whole);    // wrong twice: the input's check is first
        EXPECT_EQ(call(8, 8), k_no_check); // four frames in, four out
        EXPECT_EQ(call(16, 14), k_room);   // eight in write eight
        EXPECT_EQ(call(6, 0), k_no_check); // three frames in write nothing yet
        EXPECT_EQ(call(0, 0), k_no_check); // a call of no frames
        // Three frames held: the fourth writes four, so the room is the state's to say.
        ASSERT_EQ(c.process(*m, catenae::span<const float>(in.data(), 6), catenae::span<float>(out.data(), 0)), 0u);
        EXPECT_EQ(call(2, 6), k_room);
        EXPECT_EQ(call(2, 8), k_no_check);
        EXPECT_EQ(call(0, 0), k_no_check);

        // A state never reset: at the audit level alone, a call of no frames too, and after the
        // checks of every build.
        auto       never = std::make_unique<catenae::memory_of<c_t>>();
        const auto bare  = [&](std::size_t values_in, std::size_t values_out) {
            return code_of([&] {
                c.check_call(never->state, catenae::span<const float>(in.data(), values_in),
                              catenae::span<float>(out.data(), values_out));
            });
        };
        EXPECT_EQ(bare(7, 16), k_whole);
        EXPECT_EQ(bare(8, 6), k_room);
        EXPECT_EQ(bare(8, 8), catenae::detail::k_audit_level ? k_reset : k_no_check);
        EXPECT_EQ(bare(0, 0), catenae::detail::k_audit_level ? k_reset : k_no_check);
    }

    // A control's length and a key's, each by its own values a frame, before the output's room;
    // at the audit level a control or a key over the output.
    // @relation(CAT-CHAIN-033, scope=function)
    TEST(chain, CheckCallChecksEachControlAndTheKeyAsProcessDoes) {
        namespace unit = catenae::unit;
        using swept_t  = catenae_fixtures::swept<1>;
        const auto c   = catenae::gain<float, 1>{1.0f, 0} | swept_t{};
        using c_t      = std::remove_const_t<decltype(c)>;
        auto m         = std::make_unique<catenae::memory_of<c_t>>();
        c.reset(m->state);
        const std::vector<float> in(64, 0.5f);
        std::vector<float>       store(164, 0.25f); // a control in 0 to 63, an output in 36 to 99 or in 100 to 163
        const auto               call = [&](std::size_t frames, std::size_t values, std::size_t room, std::size_t at) {
            return checked(c, *m, catenae::span<const float>(in.data(), frames),
                                         catenae::span<float>(store.data() + at, room),
                                         catenae::control<swept_t, unit::level>(catenae::span<const float>(store.data(), values)));
        };
        EXPECT_EQ(call(64, 64, 64, 100), k_no_check);
        EXPECT_EQ(call(64, 63, 64, 100), k_length);
        EXPECT_EQ(call(64, 65, 64, 100), k_length);
        EXPECT_EQ(call(64, 64, 63, 100), k_room);
        EXPECT_EQ(call(64, 63, 63, 100), k_length); // wrong twice: the control's length is first
        EXPECT_EQ(call(0, 1, 0, 100), k_length);    // a call of no frames takes a control of no values
        EXPECT_EQ(call(0, 0, 0, 100), k_no_check);
        // The control's values 0 to 63 and the output's 36 to 99 are one array's.
        EXPECT_EQ(call(64, 64, 64, 36), catenae::detail::k_audit_level ? k_overlap : k_no_check);
        EXPECT_EQ(call(64, 64, 63, 36), k_room); // the checks of every build are first

        using ducked_t = catenae_fixtures::ducked<2, 2>;
        const auto d   = catenae::chain(ducked_t{});
        using d_t      = std::remove_const_t<decltype(d)>;
        auto dm        = std::make_unique<catenae::memory_of<d_t>>();
        d.reset(dm->state);
        const std::vector<float> stereo(128, 0.5f);
        const std::vector<float> level(64, 1.0f);
        std::vector<float>       keyed(328, 0.25f); // a key in 0 to 127, an output in 100 to 227 or in 200 to 327
        const auto               key_call = [&](std::size_t values, std::size_t at) {
            return checked(d, *dm, catenae::span<const float>(stereo), catenae::span<float>(keyed.data() + at, 128),
                                         catenae::key<ducked_t>(catenae::span<const float>(keyed.data(), values)),
                                         catenae::control<ducked_t, unit::level>(level));
        };
        EXPECT_EQ(key_call(128, 200), k_no_check); // two values a frame
        EXPECT_EQ(key_call(127, 200), k_key);
        EXPECT_EQ(key_call(64, 200), k_key); // the control's count is not the key's
        EXPECT_EQ(key_call(128, 100), catenae::detail::k_audit_level ? k_overlap : k_no_check);
    }

    // The audit level's checks of a backing: its size against its stage's design, and its place
    // against the call's input and output.
    // @relation(CAT-CHAIN-033, scope=function)
    TEST(chain, CheckCallChecksTheBackingsAtTheAuditLevel) {
        using lag_t          = catenae_fixtures::lagged<float, 1>;
        auto c               = lag_t{catenae_fixtures::lagged_design{4, 8}} | catenae::gain<float, 1>{0.5f, 0};
        using c_t            = decltype(c);
        auto               m = std::make_unique<catenae::memory_of<c_t>>();
        std::vector<float> store(300, 0.0f); // the line in 0 to 8, an input in 100 to 163, an output in 200 to 263
        c.reset(m->state, catenae::backing<lag_t>(catenae::span<float>(store.data(), 9)));
        const auto call = [&](std::size_t in_at, std::size_t out_at) {
            return checked(c, *m, catenae::span<const float>(store.data() + in_at, 64),
                           catenae::span<float>(store.data() + out_at, 64));
        };
        EXPECT_EQ(call(100, 200), k_no_check);
        // The line is values 0 to 8: an input or an output that begins at 8 shares one value with it.
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(call(8, 200), k_overlap);
            EXPECT_EQ(call(100, 8), k_overlap);
            EXPECT_EQ(call(9, 200), k_no_check);
        }
        // A design that asks a longer line than the one bound.
        catenae::apply_design<lag_t>(c, catenae_fixtures::lagged_design{4, 16});
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(call(100, 200), k_changed);
            EXPECT_EQ(code_of([&] { c.check_call(m->state, catenae::span<const float>(), catenae::span<float>()); }),
                      k_changed); // a call of no frames too
        }
    }

    // A chain that takes a control makes its checks by the entry's other branch: the audit
    // level's checks of the state, of a backing's size and of a backing's place are made there
    // too. One array holds the line in its values 0 to 8, an input from 100, an output from 200
    // and the control from 300.
    // @relation(CAT-CHAIN-033, scope=function)
    TEST(chain, CheckCallOfAChainThatTakesAControlChecksItsStateAndItsBackings) {
        using lag_t          = catenae_fixtures::lagged<float, 1>;
        using swept_t        = catenae_fixtures::swept<1>;
        auto c               = lag_t{catenae_fixtures::lagged_design{4, 8}} | swept_t{};
        using c_t            = decltype(c);
        auto               m = std::make_unique<catenae::memory_of<c_t>>();
        std::vector<float> store(400, 0.0f);
        const auto         call = [&](std::size_t in_at, std::size_t out_at) {
            return checked(
                c, *m, catenae::span<const float>(store.data() + in_at, 64),
                catenae::span<float>(store.data() + out_at, 64),
                catenae::control<swept_t, catenae::unit::level>(catenae::span<const float>(store.data() + 300, 64)));
        };
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(call(100, 200), k_reset); // never reset, no line bound
        }
        c.reset(m->state, catenae::backing<lag_t>(catenae::span<float>(store.data(), 9)));
        EXPECT_EQ(call(100, 200), k_no_check);
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(call(8, 200), k_overlap); // the input over the line's last value
            EXPECT_EQ(call(100, 8), k_overlap); // the output over it
            EXPECT_EQ(call(9, 200), k_no_check);
        }
        // A design that asks a longer line than the one bound.
        catenae::apply_design<lag_t>(c, catenae_fixtures::lagged_design{4, 16});
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(call(100, 200), k_changed);
        }
    }

    // One call run whole by `process`, and the same call checked once and run in parts by
    // `run_call`, an empty part among them, the control cut at the same frames: the same output,
    // bit for bit, and the same state after, read by what each does next. The delay's three frames
    // and the fixture's one are a tail of four, so a flush counts what the state remembers of the
    // input.
    // @relation(CAT-CHAIN-034, scope=function)
    TEST(chain, RunCallRunsACheckedCallInPartsAsProcessRunsItWhole) {
        namespace unit = catenae::unit;
        using swept_t  = catenae_fixtures::swept<1>;
        const auto c   = catenae::gain<float, 1>{0.5f, 0} | catenae::delay<float, 1, 3>{} | swept_t{};
        using c_t      = std::remove_const_t<decltype(c)>;
        auto whole     = std::make_unique<catenae::memory_of<c_t>>();
        auto parts     = std::make_unique<catenae::memory_of<c_t>>();
        c.reset(whole->state);
        c.reset(parts->state);
        const std::vector<float> in = ramp_input(64);
        std::vector<float>       level(64);
        for (std::size_t i = 0; i < level.size(); ++i) {
            level[i] = 0.25f + (static_cast<float>(i) / 128.0f);
        }
        std::vector<float> expected(64, 0.0f);
        std::vector<float> got(64, 0.0f);
        const auto         control_of = [&](std::size_t from, std::size_t count) {
            return catenae::control<swept_t, unit::level>(catenae::span<const float>(level.data() + from, count));
        };
        ASSERT_EQ(c.process(*whole, catenae::span<const float>(in), catenae::span<float>(expected), control_of(0, 64)),
                  64u);
        CATENAE_EXPECT_NO_CHECK(
            c.check_call(parts->state, catenae::span<const float>(in), catenae::span<float>(got), control_of(0, 64)));
        const std::array<std::size_t, 5> cuts{0, 5, 5, 37, 64};
        std::size_t                      written = 0;
        for (std::size_t i = 0; i + 1 < cuts.size(); ++i) {
            const std::size_t from  = cuts[i];
            const std::size_t count = cuts[i + 1] - from;
            written +=
                c.run_call(parts->state, parts->workspace, catenae::span<const float>(in.data() + from, count),
                           catenae::span<float>(got.data() + written, got.size() - written), control_of(from, count));
        }
        EXPECT_EQ(written, 64u);
        EXPECT_EQ(std::memcmp(got.data(), expected.data(), got.size() * sizeof(float)), 0);

        // A flush's progress: two frames of the tail's four flushed, a call of no frames keeps
        // them flushed, and new input starts the tail again, by `run_call` as by `process`.
        std::array<float, 8> tail_whole{};
        std::array<float, 8> tail_parts{};
        EXPECT_EQ(c.flush(*whole, catenae::span<float>(tail_whole.data(), 2)), 2u);
        EXPECT_EQ(c.flush(*parts, catenae::span<float>(tail_parts.data(), 2)), 2u);
        EXPECT_EQ(tail_whole, tail_parts);
        EXPECT_EQ(c.process(*whole, catenae::span<const float>(), catenae::span<float>(), control_of(0, 0)), 0u);
        EXPECT_EQ(c.run_call(parts->state, parts->workspace, catenae::span<const float>(), catenae::span<float>(),
                             control_of(0, 0)),
                  0u);
        EXPECT_EQ(c.flush(*whole, catenae::span<float>(tail_whole)), 2u);
        EXPECT_EQ(c.flush(*parts, catenae::span<float>(tail_parts)), 2u);
        EXPECT_EQ(tail_whole, tail_parts);
        std::array<float, 1> one_whole{};
        std::array<float, 1> one_parts{};
        EXPECT_EQ(c.process(*whole, catenae::span<const float>(in.data(), 1), catenae::span<float>(one_whole),
                            control_of(0, 1)),
                  1u);
        EXPECT_EQ(c.run_call(parts->state, parts->workspace, catenae::span<const float>(in.data(), 1),
                             catenae::span<float>(one_parts), control_of(0, 1)),
                  1u);
        EXPECT_EQ(one_whole, one_parts);
        EXPECT_EQ(c.flush(*whole, catenae::span<float>(tail_whole)), 4u);
        EXPECT_EQ(c.flush(*parts, catenae::span<float>(tail_parts)), 4u);
        EXPECT_EQ(tail_whole, tail_parts);
    }

    // A chain with no control, whose `run_call` is the entry's other branch: new input starts a
    // flush's tail again there too, and a part of no frames does not. The tail is the delay's
    // three frames: one flushed leaves two, and a frame of input makes it three again.
    // @relation(CAT-CHAIN-034, scope=function)
    TEST(chain, RunCallOfAChainWithNoControlStartsAFlushAgain) {
        const auto c = catenae::gain<float, 1>{0.5f, 0} | catenae::delay<float, 1, 3>{};
        using c_t    = std::remove_const_t<decltype(c)>;
        auto m       = std::make_unique<catenae::memory_of<c_t>>();
        c.reset(m->state);
        const std::vector<float> in = ramp_input(8);
        std::array<float, 8>     out{};
        EXPECT_EQ(c.run_call(m->state, m->workspace, catenae::span<const float>(in), catenae::span<float>(out)), 8u);
        EXPECT_EQ(c.flush_remaining(m->state), 3u);
        EXPECT_EQ(c.flush(*m, catenae::span<float>(out.data(), 1)), 1u);
        EXPECT_EQ(c.flush_remaining(m->state), 2u);
        EXPECT_EQ(c.run_call(m->state, m->workspace, catenae::span<const float>(), catenae::span<float>()), 0u);
        EXPECT_EQ(c.flush_remaining(m->state), 2u);
        EXPECT_EQ(c.run_call(m->state, m->workspace, catenae::span<const float>(in.data(), 1),
                             catenae::span<float>(out.data(), 1)),
                  1u);
        EXPECT_EQ(c.flush_remaining(m->state), 3u);
    }

    // `run_call` trusts its caller for the checks of every build, where `process` makes them: an
    // input of three frames and a half is run as three, and at the boundary level three frames are
    // written to a view of two (its array has the room). At the audit level it still makes the
    // checks of the state, of a backing and of a control over the output.
    // @relation(CAT-CHAIN-034, scope=function)
    TEST(chain, RunCallMakesNoCheckOfTheCallersBuffersAndKeepsTheAuditLevels) {
        namespace unit   = catenae::unit;
        constexpr auto c = catenae::chain(catenae::gain<float, 2>{0.5f, 0});
        using c_t        = std::remove_const_t<decltype(c)>;
        auto m           = std::make_unique<catenae::memory_of<c_t>>();
        auto twin        = std::make_unique<catenae::memory_of<c_t>>();
        c.reset(m->state);
        c.reset(twin->state);
        const std::vector<float>         in = ramp_input(8);
        std::array<float, 16>            out{};
        std::array<float, 16>            other{};
        const catenae::span<const float> ragged(in.data(), 7);
        const catenae::span<const float> three(in.data(), 6);
        EXPECT_EQ(code_of([&] { static_cast<void>(c.process(*twin, ragged, catenae::span<float>(other))); }), k_whole);
        EXPECT_EQ(code_of([&] { static_cast<void>(c.process(*twin, three, catenae::span<float>(other.data(), 4))); }),
                  k_room);
        std::size_t made = 0;
        EXPECT_EQ(code_of([&] { made = c.run_call(m->state, m->workspace, ragged, catenae::span<float>(out)); }),
                  k_no_check);
        EXPECT_EQ(made, 3u);
        for (std::size_t i = 0; i < 6; ++i) {
            EXPECT_EQ(out[i], 0.5f * in[i]) << "value " << i;
        }
        // A view short of the room: the check of every build is not made. The audit level's own
        // checks of a span's subrange would stop the stage's write, so only the boundary level
        // runs it.
        if constexpr (!catenae::detail::k_audit_level) {
            out.fill(0.0f);
            const int code =
                code_of([&] { made = c.run_call(m->state, m->workspace, three, catenae::span<float>(out.data(), 4)); });
            EXPECT_EQ(code, k_no_check);
            EXPECT_EQ(made, 3u);
            EXPECT_EQ(out[5], 0.5f * in[5]);
        }

        if constexpr (catenae::detail::k_audit_level) {
            auto never = std::make_unique<catenae::memory_of<c_t>>();
            EXPECT_EQ(code_of([&] {
                          static_cast<void>(
                              c.run_call(never->state, never->workspace, three, catenae::span<float>(out)));
                      }),
                      k_reset);

            using swept_t = catenae_fixtures::swept<1>;
            const auto s  = catenae::chain(swept_t{});
            using s_t     = std::remove_const_t<decltype(s)>;
            auto sm       = std::make_unique<catenae::memory_of<s_t>>();
            s.reset(sm->state);
            std::vector<float> store(100, 0.25f);
            EXPECT_EQ(code_of([&] {
                          static_cast<void>(s.run_call(
                              sm->state, sm->workspace, catenae::span<const float>(in.data(), 8),
                              catenae::span<float>(store.data() + 4, 8),
                              catenae::control<swept_t, unit::level>(catenae::span<const float>(store.data(), 8))));
                      }),
                      k_overlap);

            using lag_t           = catenae_fixtures::lagged<float, 1>;
            auto l                = lag_t{catenae_fixtures::lagged_design{4, 8}} | catenae::gain<float, 1>{0.5f, 0};
            using l_t             = decltype(l);
            auto               lm = std::make_unique<catenae::memory_of<l_t>>();
            std::vector<float> line(9, 0.0f);
            l.reset(lm->state, catenae::backing<lag_t>(line));
            catenae::apply_design<lag_t>(l, catenae_fixtures::lagged_design{4, 16});
            EXPECT_EQ(code_of([&] {
                          static_cast<void>(l.run_call(lm->state, lm->workspace,
                                                       catenae::span<const float>(in.data(), 8),
                                                       catenae::span<float>(out.data(), 8)));
                      }),
                      k_changed);
        }
    }

    // With a control `run_call` is the entry's other branch: at the audit level it makes the same
    // checks there, of the state, of a backing's place and of a backing's size as a design set
    // between two parts has left it. One array holds the line in its values 0 to 8, a part's
    // input from 100, its output from 200 and its control from 300. The state never reset is a
    // chain's with no backing, so that a library with no such check runs a gain and fails the
    // expectation, where a line never bound would stop the image.
    // @relation(CAT-CHAIN-034, scope=function)
    TEST(chain, RunCallOfAChainThatTakesAControlKeepsTheAuditLevelsChecks) {
        using lag_t   = catenae_fixtures::lagged<float, 1>;
        using swept_t = catenae_fixtures::swept<1>;
        std::vector<float> store(400, 0.0f);
        const auto         part_of = [&](const auto& chain, auto& mem, std::size_t in_at) {
            return code_of([&] {
                static_cast<void>(chain.run_call(mem.state, mem.workspace,
                                                         catenae::span<const float>(store.data() + in_at, 8),
                                                         catenae::span<float>(store.data() + 200, 8),
                                                         catenae::control<swept_t, catenae::unit::level>(
                                                     catenae::span<const float>(store.data() + 300, 8))));
            });
        };
        const auto g = catenae::gain<float, 1>{1.0f, 0} | swept_t{};
        using g_t    = std::remove_const_t<decltype(g)>;
        auto never   = std::make_unique<catenae::memory_of<g_t>>();
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(part_of(g, *never, 100), k_reset);
        }
        g.reset(never->state);
        EXPECT_EQ(part_of(g, *never, 100), k_no_check);

        auto c    = lag_t{catenae_fixtures::lagged_design{4, 8}} | swept_t{};
        using c_t = decltype(c);
        auto m    = std::make_unique<catenae::memory_of<c_t>>();
        c.reset(m->state, catenae::backing<lag_t>(catenae::span<float>(store.data(), 9)));
        EXPECT_EQ(part_of(c, *m, 100), k_no_check);
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(part_of(c, *m, 8), k_overlap); // the part's input over the line's last value
            EXPECT_EQ(part_of(c, *m, 9), k_no_check);
        }
        // A design set between two parts that asks a longer line than the one bound.
        catenae::apply_design<lag_t>(c, catenae_fixtures::lagged_design{4, 16});
        if constexpr (catenae::detail::k_audit_level) {
            EXPECT_EQ(part_of(c, *m, 100), k_changed);
        }
    }

} // namespace
