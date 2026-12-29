/// @file test_emit.cpp
/// @brief emit's and overlay's contracts (include/catenae/emit.h, include/catenae/overlay.h).
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/noise.h"
#include "catenae/overlay.h"
#include "catenae/tone.h"
#include "catenae_test/harness.h"
#include "generator_support.h"

namespace emit_test {

    /// A generator that reads a table it does not own, and says so.
    struct table_reader {
        using output_port = catenae::port<float, 1>;

        struct state {};

        static constexpr bool rests_at_zero = true;

        void generate(state&, catenae::span<float> out) const noexcept {
            for (float& y : out) {
                y = table[0];
            }
        }

        catenae::table_view<float, 4> table; ///< the caller's
    };

} // namespace emit_test


namespace catenae {

    template <>
    struct is_generator<emit_test::table_reader> : std::true_type {};

    template <>
    struct holds_view<emit_test::table_reader> : std::true_type {};

} // namespace catenae


namespace {

    using ramp      = generator_test::ramp<float, 2>;
    using ramp_emit = catenae::emit<2, ramp>;

    // @relation(CAT-EMIT-001, scope=function)
    TEST(emit, ItsOutputIsItsGeneratorsWhateverArrives) {
        static_assert(std::is_same<ramp_emit::input_port, catenae::port<float, 2>>::value
                          && std::is_same<ramp_emit::output_port, catenae::port<float, 2>>::value,
                      "the generator's port, in and out");
        using traits = catenae::stage_traits<ramp_emit>;
        static_assert(traits::opted_in && traits::is_frame_synchronous && traits::is_in_place, "1:1, in place");
        static_assert(traits::has_exact_latency && traits::exact_latency == (catenae::ratio{0, 1}), "no latency");
        const ramp_emit e{ramp{1.0f, 0.25f}};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(e));
        EXPECT_TRUE(catenae_test::counts_are_exact(e));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(e, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e));
        // Out of place over one input, in place over another: the generator's frames both times.
        const std::vector<float> expected = generator_test::run(ramp{1.0f, 0.25f}, 300);
        const std::vector<float> in       = catenae_test::input_for<ramp_emit>(300, 9);
        std::vector<float>       out(in.size());
        std::vector<float>       buffer(in.size(), 123.0f);
        ramp_emit::state         a{};
        ramp_emit::state         b{};
        e.reset(a);
        e.reset(b);
        catenae::no_workspace ws{};
        EXPECT_EQ(e.run(a, ws, catenae::span<const float>(in), catenae::span<float>(out)), 300u);
        EXPECT_EQ(e.run(b, ws, catenae::span<const float>(buffer), catenae::span<float>(buffer)), 300u);
        EXPECT_EQ(out, expected);
        EXPECT_EQ(buffer, expected);
        EXPECT_EQ(e.latency().nominal, 0.0f);
        EXPECT_EQ(e.tail_frames(), 0u);
        EXPECT_EQ(e.practical_tail_frames(), 0u);
    }

    // @relation(CAT-EMIT-002, scope=function)
    TEST(emit, DeducesItsChannelCountFromItsGenerator) {
        constexpr auto e = catenae::emit{catenae::tone<float, 2>{0.01, 0.5f}};
        static_assert(std::is_same<std::remove_cv_t<decltype(e)>, catenae::emit<2, catenae::tone<float, 2>>>::value,
                      "emit{generator} is emit<Ch, Generator>");
        constexpr auto i = catenae::overlay{catenae::noise<double, 3>{}};
        static_assert(
            std::is_same<std::remove_cv_t<decltype(i)>, catenae::overlay<3, catenae::noise<double, 3>>>::value,
            "overlay{generator} is overlay<Ch, Generator> at the default block");
        EXPECT_EQ(e.generator().amplitude(), 0.5f);
    }

    // @relation(CAT-EMIT-003, scope=function)
    TEST(emit, HeadsAChainRunInPlaceAndResetsAsItsGenerator) {
        // A tone at the head of a chain, then a gain: the chain is in place, so it runs over the
        // buffer it fills, and what the buffer held is never read.
        constexpr auto strip  = catenae::emit{catenae::tone<float, 2>{0.01, 0.5f}} | catenae::gain<float, 2>{0.5f, 0};
        using channel_strip_t = decltype(strip);
        static_assert(channel_strip_t::is_in_place && channel_strip_t::is_frame_synchronous,
                      "a generator's chain keeps both");
        auto memory = std::make_unique<catenae::memory_of<channel_strip_t>>();
        strip.reset(memory->state);
        std::vector<float> buffer(2 * 256, 99.0f);
        EXPECT_EQ(strip.process(*memory, catenae::span<const float>(buffer), catenae::span<float>(buffer)), 256u);
        const std::vector<float> tone = generator_test::run(catenae::tone<float, 2>{0.01, 0.5f}, 256);
        for (std::size_t i = 0; i < buffer.size(); ++i) {
            ASSERT_EQ(buffer[i], tone[i] * 0.5f) << i;
        }
        // Reset again, the same frames again.
        std::vector<float> again(2 * 256, -3.0f);
        strip.reset(memory->state);
        EXPECT_EQ(strip.process(*memory, catenae::span<const float>(again), catenae::span<float>(again)), 256u);
        EXPECT_EQ(again, buffer);
    }

    // @relation(CAT-OVERLAY-001, scope=function)
    TEST(overlay, AddsItsGeneratorsFramesToItsInput) {
        using overlay7 = catenae::overlay<2, ramp, 7>;
        using traits   = catenae::stage_traits<overlay7>;
        static_assert(traits::opted_in && traits::is_frame_synchronous && traits::is_in_place, "1:1, in place");
        static_assert(traits::has_exact_latency && traits::exact_latency == (catenae::ratio{0, 1}), "no latency");
        const overlay7 j{ramp{1.0f, 0.25f}};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(j));
        EXPECT_TRUE(catenae_test::counts_are_exact(j));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(j, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(j));
        const std::vector<float> generated = generator_test::run(ramp{1.0f, 0.25f}, 300);
        const std::vector<float> in        = catenae_test::input_for<overlay7>(300, 21);
        // Out of place at a chunk of 7, in place at the default chunk of 64: the same sums.
        std::vector<float>  out(in.size());
        overlay7::state     a{};
        overlay7::workspace wa{};
        j.reset(a);
        EXPECT_EQ(j.run(a, wa, catenae::span<const float>(in), catenae::span<float>(out)), 300u);
        const catenae::overlay<2, ramp>      wide{ramp{1.0f, 0.25f}};
        std::vector<float>                   buffer = in;
        catenae::overlay<2, ramp>::state     b{};
        catenae::overlay<2, ramp>::workspace wb{};
        wide.reset(b);
        EXPECT_EQ(wide.run(b, wb, catenae::span<const float>(buffer), catenae::span<float>(buffer)), 300u);
        for (std::size_t i = 0; i < in.size(); ++i) {
            ASSERT_EQ(out[i], in[i] + generated[i]) << i;
            ASSERT_EQ(buffer[i], out[i]) << i;
        }
        EXPECT_EQ(j.tail_frames(), 0u);
    }

    // @relation(CAT-OVERLAY-002, scope=function)
    TEST(overlay, SaturatesInAFixedFormat) {
        using q15_ramp                         = generator_test::ramp<catenae::q15, 1>;
        constexpr std::int16_t          top    = std::numeric_limits<std::int16_t>::max();
        constexpr std::int16_t          bottom = std::numeric_limits<std::int16_t>::min();
        const std::vector<std::int16_t> in     = {top, 100, bottom, -100, 0};
        std::vector<std::int16_t>       out(in.size());
        {
            const catenae::overlay<1, q15_ramp>      up{q15_ramp{1000, 0}};
            catenae::overlay<1, q15_ramp>::state     st{};
            catenae::overlay<1, q15_ramp>::workspace ws{};
            up.reset(st);
            static_cast<void>(up.run(st, ws, catenae::span<const std::int16_t>(in), catenae::span<std::int16_t>(out)));
            EXPECT_EQ(out, (std::vector<std::int16_t>{top, 1100, static_cast<std::int16_t>(bottom + 1000), 900, 1000}));
        }
        {
            const catenae::overlay<1, q15_ramp>      down{q15_ramp{-1000, 0}};
            catenae::overlay<1, q15_ramp>::state     st{};
            catenae::overlay<1, q15_ramp>::workspace ws{};
            down.reset(st);
            static_cast<void>(
                down.run(st, ws, catenae::span<const std::int16_t>(in), catenae::span<std::int16_t>(out)));
            EXPECT_EQ(out,
                      (std::vector<std::int16_t>{static_cast<std::int16_t>(top - 1000), -900, bottom, -1100, -1000}));
        }
    }

    // @relation(CAT-EMIT-007, CAT-OVERLAY-007, scope=function)
    TEST(emit, HoldsAViewWhenItsGeneratorDoes) {
        using catenae::holds_view;
        using emit_test::table_reader;
        using toned = catenae::tone<float, 1>;
        static_assert(!holds_view<catenae::emit<1, toned>>::value && !holds_view<catenae::overlay<1, toned>>::value,
                      "a tone owns its numbers");
        static_assert(holds_view<catenae::emit<1, table_reader>>::value, "an emit of one that reads a table");
        static_assert(holds_view<catenae::overlay<1, table_reader>>::value
                          && holds_view<catenae::overlay<1, table_reader, 16>>::value,
                      "an overlay of it, at any chunk");
        static_assert(holds_view<catenae::chain<catenae::emit<1, table_reader>, catenae::gain<float, 1>>>::value,
                      "and a chain of it");
    }

} // namespace
