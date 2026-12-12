/// @file test_one_to_one.cpp
/// @brief What a frame-by-frame stage inherits by name: `one_to_one` and `one_to_one_immediate`
/// (include/catenae/one_to_one.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/compressor.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/sanitize.h"
#include "catenae/stage.h"
#include "catenae_test/harness.h"

/// Two stages written as a stage's author writes one: the ports, the state, `run`, how it rests,
/// and a base for the rest. Named, not anonymous: some members are read by type alone.
namespace one_to_one_test {

    /// The negative of its input: nothing remembered, no latency, no tail.
    template <std::size_t Ch>
    class negate : public catenae::one_to_one_immediate {
      public:
        using input_port  = catenae::port<float, Ch>;
        using output_port = catenae::port<float, Ch>;

        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                out[i] = -in[i];
            }
            return in.size() / Ch;
        }
    };

    /// Its input a frame late and scaled: the base's arrival numbers, a latency and a tail of
    /// its own, and a configuration of one number.
    class late : public catenae::one_to_one {
      public:
        using input_port  = catenae::port<float, 1>;
        using output_port = catenae::port<float, 1>;

        static constexpr bool           is_in_place       = true;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{1, 1};
        static constexpr bool           rests_at_zero = true;

        struct state {
            float previous;
        };

        using workspace = catenae::no_workspace;

        constexpr late() noexcept = default;

        explicit constexpr late(float scale) noexcept
        : m_scale(scale) {}

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t i = 0; i < in.size(); ++i) {
                const float x = in[i];
                out[i]        = st.previous * m_scale;
                st.previous   = x;
            }
            return in.size();
        }

        catenae::stage_latency latency() const noexcept {
            return {1.0f, 0.0f};
        }

        std::size_t tail_frames() const noexcept {
            return 1;
        }

        std::size_t practical_tail_frames() const noexcept {
            return 1;
        }

        float flush_residue() const noexcept {
            return 0.0f;
        }

      private:
        float m_scale = 1.0f;
    };

    /// A wrapper's layout, a gain its first member: one that declares the members itself, and
    /// one that derives from the base its member derives from as well.
    struct declaring_wrapper {
        catenae::gain<float, 2> inner;
    };

    struct deriving_wrapper : catenae::one_to_one_immediate {
        catenae::gain<float, 2> inner;
    };

} // namespace one_to_one_test


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<one_to_one_test::negate<Ch>> : std::true_type {};

    template <>
    struct is_stage<one_to_one_test::late> : std::true_type {};

} // namespace catenae


namespace {

    using one_to_one_test::late;
    using one_to_one_test::negate;

    // The members the base declares are read as the stage's own.
    // @relation(CAT-STAGE-016, scope=function)
    TEST(one_to_one, AStageThatNamesTheBaseMeetsTheContract) {
        using traits = catenae::stage_traits<negate<2>>;
        static_assert(traits::opted_in && traits::is_frame_synchronous, "a stage, n frames out for n in");
        static_assert(traits::rate_ratio == (catenae::ratio{1, 1}) && traits::input_group == 1, "1:1, frame by frame");
        static_assert(traits::max_shortfall == (catenae::ratio{0, 1}) && traits::max_lead == (catenae::ratio{0, 1}),
                      "never behind, never ahead");
        static_assert(traits::output_quantum == 1 && traits::has_exact_latency
                          && traits::exact_latency == (catenae::ratio{0, 1}),
                      "a frame at a time, with no latency");
        static_assert(negate<2>::max_outputs_for(7) == 7, "n, from any state");
        const negate<2>        stage{};
        const negate<2>::state st{};
        EXPECT_EQ(stage.outputs_for(st, 5), 5u);
        EXPECT_EQ(stage.frames_needed(st, 5), 5u);
        EXPECT_FLOAT_EQ(stage.latency().nominal, 0.0f);
        EXPECT_FLOAT_EQ(stage.latency().deviation, 0.0f);
        EXPECT_EQ(stage.tail_frames(), 0u);
        EXPECT_EQ(stage.practical_tail_frames(), 0u);
        EXPECT_FLOAT_EQ(stage.flush_residue(), 0.0f);
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));

        // In a chain it composes as any stage does.
        constexpr auto strip = negate<2>{} | catenae::gain<float, 2>{0.5f, 0} | negate<2>{};
        static_assert(decltype(strip)::is_frame_synchronous && decltype(strip)::is_in_place, "composed");
        catenae::memory_of<decltype(strip)> memory{};
        strip.reset(memory.state);
        const std::array<float, 4> in{1.0f, -2.0f, 3.0f, -4.0f};
        std::array<float, 4>       out{};
        strip.process(memory, in, out);
        EXPECT_FLOAT_EQ(out[0], 0.5f);
        EXPECT_FLOAT_EQ(out[3], -2.0f);
    }

    // What the stage declares itself is what is read.
    // @relation(CAT-STAGE-016, scope=function)
    TEST(one_to_one, AMemberTheStageDeclaresIsTheOneRead) {
        using traits = catenae::stage_traits<late>;
        static_assert(traits::opted_in && traits::is_frame_synchronous && traits::input_group == 1, "the base's");
        static_assert(traits::exact_latency == (catenae::ratio{1, 1}), "the stage's own latency");
        const late stage{2.0f};
        EXPECT_FLOAT_EQ(stage.latency().nominal, 1.0f);
        EXPECT_EQ(stage.tail_frames(), 1u);
        EXPECT_EQ(stage.outputs_for(late::state{}, 9), 9u);
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    // The base is empty, and adds no byte.
    // @relation(CAT-STAGE-016, scope=function)
    TEST(one_to_one, TheBaseAddsNoByte) {
        static_assert(std::is_empty<catenae::one_to_one>::value && std::is_empty<catenae::one_to_one_immediate>::value,
                      "both are empty");
        static_assert(std::is_empty<negate<2>>::value && sizeof(late) == sizeof(float), "a stage is its members");
        static_assert(std::is_trivially_copyable<late>::value && std::is_standard_layout<late>::value,
                      "and still a plain constant");
        // The library's own: a gain is its design, a compressor its design, a delay nothing.
        static_assert(std::is_base_of<catenae::one_to_one_immediate, catenae::gain<float, 2>>::value
                          && sizeof(catenae::gain<float, 2>) == sizeof(catenae::gain_design<float>),
                      "gain");
        static_assert(std::is_base_of<catenae::one_to_one_immediate, catenae::compressor<float, 2>>::value
                          && sizeof(catenae::compressor<float, 2>) == sizeof(catenae::compressor_design<float>),
                      "compressor");
        static_assert(std::is_base_of<catenae::one_to_one, catenae::delay<float, 2, 32>>::value
                          && std::is_empty<catenae::delay<float, 2, 32>>::value
                          && std::is_empty<catenae::sanitize<float, 2>>::value,
                      "delay and sanitize");
        static_assert(std::is_base_of<catenae::one_to_one, catenae::biquad<float, 2, 1>>::value
                          && sizeof(catenae::biquad<float, 2, 1>) == sizeof(catenae::biquad_design<float, 1>),
                      "biquad");
        // Two of one type side by side in a chain are still one byte each.
        static_assert(sizeof(catenae::chain<negate<2>, negate<2>, catenae::sanitize<float, 2>>) == 3,
                      "three empty stages");
        SUCCEED();
    }

    // @relation(CAT-STAGE-018, scope=function)
    TEST(one_to_one, AWrapperThatDerivesTooCostsItsMembersAlignment) {
        using inner_t = catenae::gain<float, 2>;
        using one_to_one_test::declaring_wrapper;
        static_assert(std::is_base_of<catenae::one_to_one_immediate, inner_t>::value, "a stage that derives");
        static_assert(sizeof(declaring_wrapper) == sizeof(inner_t), "declaring the members itself costs nothing");
        // MSVC's ABI lays empty bases out by rules of its own (Clang's Microsoft-ABI layout gives
        // the deriving wrapper its member's size), so the cost is pinned on the other legs.
#if !defined(_MSC_VER)
        using one_to_one_test::deriving_wrapper;
        static_assert(sizeof(deriving_wrapper) > sizeof(inner_t), "deriving too costs bytes");
        // The two bases of one type have two addresses: the member is placed one alignment in.
        const deriving_wrapper wrapper{{}, inner_t{1.0f, 0}};
        EXPECT_NE(static_cast<const catenae::one_to_one_immediate*>(&wrapper),
                  static_cast<const catenae::one_to_one_immediate*>(&wrapper.inner));
        EXPECT_EQ(sizeof(deriving_wrapper), sizeof(inner_t) + alignof(inner_t));
#endif
    }

} // namespace
