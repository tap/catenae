/// @file test_control.cpp
/// @brief The control port, a stage's controls and the chain's entries that pass them
/// (include/catenae/unit.h, port.h, stage_traits.h, chain.h; docs/contracts/control.md).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/port.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/check_trap.h"

namespace {

    using catenae_fixtures::swept;
    using catenae_fixtures::two_controls;
    namespace unit = catenae::unit;

    /// The input of a test: frames of Ch channels, each value distinct.
    std::vector<float> ramp_input(std::size_t frames, std::size_t ch) {
        std::vector<float> in(frames * ch);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = 0.25f + 0.001f * static_cast<float>(i % 997) - 0.0007f * static_cast<float>(i % 13);
        }
        return in;
    }

    /// A control of `frames` values that moves every frame, inside [0, 4].
    std::vector<float> moving_control(std::size_t frames, float from) {
        std::vector<float> c(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            c[i] = from + 0.01f * static_cast<float>(i % 101);
        }
        return c;
    }

    bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
    }


    // @relation(CAT-UNIT-001, scope=function)
    TEST(control, EachUnitHasItsFormat) {
        static_assert(catenae::is_unit<unit::frequency>::value && catenae::is_unit<unit::octaves>::value
                          && catenae::is_unit<unit::level>::value && catenae::is_unit<unit::phase>::value
                          && catenae::is_unit<unit::frames>::value,
                      "the five units");
        static_assert(!catenae::is_unit<float>::value, "and nothing else");
        static_assert(std::is_same<catenae::control_format_t<catenae::q31, unit::frequency>, catenae::q31>::value,
                      "a frequency is q31");
        static_assert(std::is_same<catenae::control_format_t<catenae::q15, unit::octaves>,
                                   catenae::fixed<std::int32_t, 24>>::value,
                      "octaves are Q7.24, whatever the stage's fixed-point format");
        static_assert(std::is_same<catenae::control_format_t<catenae::q31, unit::level>, catenae::q4_27>::value,
                      "a level is Q4.27");
        static_assert(std::is_same<catenae::control_format_t<catenae::q4_27, unit::phase>, catenae::q31>::value,
                      "a phase is q31");
        static_assert(
            std::is_same<catenae::control_format_t<catenae::q15, unit::frames>, catenae::fixed<std::int32_t, 8>>::value,
            "frames are Q23.8, whatever the stage's fixed-point format");
    }


    // @relation(CAT-UNIT-002, scope=function)
    TEST(control, AFloatingStagesControlIsItsOwnFormat) {
        static_assert(std::is_same<catenae::control_format_t<float, unit::frequency>, float>::value, "float");
        static_assert(std::is_same<catenae::control_format_t<double, unit::octaves>, double>::value, "double");
        static_assert(std::is_same<catenae::control_port_for<double, unit::level>,
                                   catenae::control_port<double, unit::level>>::value,
                      "control_port_for names the port");
    }


    // @relation(CAT-PORT-004, scope=function)
    TEST(control, AControlPortIsOneChannelOfItsUnit) {
        using p = catenae::control_port<float, unit::frequency>;
        static_assert(p::kind == catenae::signal_kind::control && p::channels == 1 && p::values_per_frame == 1,
                      "one channel of a control");
        static_assert(std::is_same<p::unit_type, unit::frequency>::value, "of its unit");
        static_assert(std::is_same<p::input_view, catenae::span<const float>>::value, "read as a span");
        static_assert(catenae::is_port<p>::value, "a port");
        using fixed = catenae::control_port<catenae::q31, unit::frequency>;
        static_assert(std::is_same<fixed::value_type, std::int32_t>::value, "a fixed format's raw integers");
    }


    // @relation(CAT-PORT-004, scope=function)
    TEST(control, AControlJoinsItsUnitOrAPlainPortOfOneChannel) {
        using control = catenae::control_port<float, unit::level>;
        using plain   = catenae::port<float, 1>;
        static_assert(!catenae::joint<0, control, control>::control_joint, "its own type joins as any port does");
        static_assert(catenae::joint<0, plain, control>::control_joint, "a plain port of one channel feeds it");
        static_assert(catenae::joint<0, control, plain>::control_joint, "and it feeds one");
    }


    // @relation(CAT-STAGE-020, CAT-CONTROL-001, CAT-CONTROL-003, scope=function)
    TEST(control, TheTraitsReadAStagesControls) {
        using traits = catenae::stage_traits<swept<2>>;
        static_assert(traits::has_controls && !traits::publishes_members, "a stage that runs");
        static_assert(
            std::is_same<
                traits::controls,
                catenae::control_list<catenae::control_at<swept<2>, catenae::control_port<float, unit::level>>>>::value,
            "each of its ports, with the stage it drives");
        static_assert(!catenae::stage_traits<catenae::gain<float, 2>>::has_controls, "a stage without takes none");
        static_assert(
            std::is_same<catenae::stage_traits<catenae::gain<float, 2>>::controls, catenae::control_list<>>::value,
            "its list is empty");
        using strip = decltype(catenae::gain<float, 2>{1.0f, 0} | swept<2>{} | two_controls<2>{});
        static_assert(catenae::stage_traits<strip>::has_controls && catenae::stage_traits<strip>::publishes_members,
                      "a chain holds them");
        static_assert(strip::controls::size == 3, "and publishes its members' entries, in order");
    }


    // @relation(CAT-CHAIN-021, CAT-CONTROL-001, scope=function)
    TEST(control, ACallIsItsStagesRunInTurn) {
        constexpr auto    strip     = catenae::gain<float, 2>{0.5f, 0} | swept<2>{} | catenae::gain<float, 2>{2.0f, 0};
        const std::size_t frames    = 300;
        const std::vector<float> in = ramp_input(frames, 2);
        const std::vector<float> level = moving_control(frames, 0.5f);
        std::vector<float>       out(frames * 2);
        auto                     m = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        EXPECT_EQ(strip.process(*m, catenae::span<const float>(in), catenae::span<float>(out),
                                catenae::control<swept<2>, unit::level>(level)),
                  frames);
        // The same stages by hand.
        std::vector<float>             by_hand(frames * 2);
        swept<2>::state                st{};
        catenae::no_workspace          ws{};
        catenae::gain<float, 2>::state g{};
        const swept<2>                 s{};
        s.reset(st);
        for (std::size_t i = 0; i < in.size(); ++i) {
            by_hand[i] = in[i] * 0.5f;
        }
        s.run(st, ws, catenae::span<const float>(by_hand), catenae::span<float>(by_hand),
              catenae::span<const float>(level));
        for (float& v : by_hand) {
            v *= 2.0f;
        }
        static_cast<void>(g);
        EXPECT_TRUE(same_bits(out, by_hand));
    }


    // @relation(CAT-CHAIN-021, scope=function)
    TEST(control, ACallTakesItsControlsInAnyOrder) {
        constexpr auto           strip  = swept<2>{} | two_controls<2>{};
        const std::size_t        frames = 200;
        const std::vector<float> in     = ramp_input(frames, 2);
        const std::vector<float> a      = moving_control(frames, 0.25f);
        const std::vector<float> b      = moving_control(frames, 1.5f);
        const std::vector<float> p      = moving_control(frames, -0.5f);
        std::vector<float>       one(frames * 2);
        std::vector<float>       other(frames * 2);
        auto                     m = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        static_cast<void>(strip.process(
            *m, catenae::span<const float>(in), catenae::span<float>(one), catenae::control<swept<2>, unit::level>(a),
            catenae::control<two_controls<2>, unit::level>(b), catenae::control<two_controls<2>, unit::phase>(p)));
        strip.reset(m->state);
        static_cast<void>(strip.process(*m, catenae::span<const float>(in), catenae::span<float>(other),
                                        catenae::control<two_controls<2>, unit::phase>(p),
                                        catenae::control<swept<2>, unit::level>(a),
                                        catenae::control<two_controls<2>, unit::level>(b)));
        EXPECT_TRUE(same_bits(one, other));
        // Each control reached its own stage: the second stage's level and phase at frame 100.
        const float x = in[99 * 2] * a[100]; // swept is a frame late
        EXPECT_EQ(one[100 * 2], b[100] * x + p[100]);
    }


    // @relation(CAT-NAMED-004, CAT-CONTROL-003, scope=function)
    TEST(control, ANamedStagesControlIsFoundByItsName) {
        struct cutoff;
        using named_swept = catenae::named<cutoff, swept<2>>;
        static_assert(
            std::is_same<catenae::stage_traits<named_swept>::controls,
                         catenae::control_list<
                             catenae::control_at<named_swept, catenae::control_port<float, unit::level>>>>::value,
            "its entry carries the name");
        const auto               strip  = catenae::gain<float, 2>{1.0f, 0} | named_swept{} | swept<2>{};
        const std::size_t        frames = 100;
        const std::vector<float> in     = ramp_input(frames, 2);
        const std::vector<float> a      = moving_control(frames, 0.25f);
        const std::vector<float> b      = moving_control(frames, 2.0f);
        std::vector<float>       out(frames * 2);
        auto                     m = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        static_cast<void>(strip.process(*m, catenae::span<const float>(in), catenae::span<float>(out),
                                        catenae::control<swept<2>, unit::level>(b),
                                        catenae::control<cutoff, unit::level>(a)));
        // Two frames late, scaled by a then by b.
        EXPECT_EQ(out[50 * 2 + 1], b[50] * (a[49] * in[48 * 2 + 1]));
    }


    // @relation(CAT-CHAIN-021, scope=function)
    TEST(control, AControlOfAnotherLengthIsTheCallersError) {
        constexpr auto        strip = catenae::gain<float, 2>{1.0f, 0} | swept<2>{};
        auto                  m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::array<float, 16> in{};
        std::array<float, 16> out{};
        std::array<float, 8>  level{};
        strip.reset(m->state);
        CATENAE_EXPECT_CHECK(
            catenae::check::control_length,
            static_cast<void>(strip.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out),
                                            catenae::control<swept<2>, unit::level>(level))));
        CATENAE_EXPECT_CHECK(
            catenae::check::control_length,
            static_cast<void>(
                strip.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out),
                              catenae::control<swept<2>, unit::level>(catenae::span<const float>(level.data(), 3)))));
        // The input's frames are checked first, and the output's room after.
        CATENAE_EXPECT_CHECK(
            catenae::check::input_not_whole_frames,
            static_cast<void>(strip.process(*m, catenae::span<const float>(in.data(), 7), catenae::span<float>(out),
                                            catenae::control<swept<2>, unit::level>(level))));
        CATENAE_EXPECT_CHECK(catenae::check::control_length,
                             static_cast<void>(strip.process(*m, catenae::span<const float>(in.data(), 8),
                                                             catenae::span<float>(out.data(), 2),
                                                             catenae::control<swept<2>, unit::level>(level))));
        CATENAE_EXPECT_CHECK(
            catenae::check::output_too_small,
            static_cast<void>(
                strip.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out.data(), 2),
                              catenae::control<swept<2>, unit::level>(catenae::span<const float>(level.data(), 4)))));
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            strip.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out),
                          catenae::control<swept<2>, unit::level>(catenae::span<const float>(level.data(), 4)))));
        // A call of no frames takes controls of none.
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(
            strip.process(*m, catenae::span<const float>(in.data(), 0), catenae::span<float>(out),
                          catenae::control<swept<2>, unit::level>(catenae::span<const float>(level.data(), 0)))));
    }


    // @relation(CAT-CHAIN-024, scope=function)
    TEST(control, AControlOverTheOutputIsCaughtAtTheAuditLevel) {
        if constexpr (catenae::detail::k_audit_level) {
            constexpr auto strip = swept<1>{};
            auto           m     = std::make_unique<catenae::memory_of<decltype(catenae::chain(strip))>>();
            const auto     c     = catenae::chain(strip);
            c.reset(m->state);
            std::array<float, 16> in{};
            std::array<float, 16> out{};
            CATENAE_EXPECT_CHECK(
                catenae::check::buffers_overlap,
                static_cast<void>(
                    c.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out.data(), 8),
                              catenae::control<swept<1>, unit::level>(catenae::span<const float>(out.data() + 4, 8)))));
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(
                c.process(*m, catenae::span<const float>(in.data(), 8), catenae::span<float>(out.data(), 8),
                          catenae::control<swept<1>, unit::level>(catenae::span<const float>(out.data() + 8, 8)))));
        }
    }


    // @relation(CAT-CHAIN-015, scope=function)
    TEST(control, AFixedBlockTakesFixedControls) {
        constexpr auto        strip = catenae::gain<float, 2>{1.0f, 0} | swept<2>{};
        auto                  m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        auto                  n     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::array<float, 32> in{};
        std::array<float, 32> fixed_out{};
        std::vector<float>    spans_out(32);
        std::array<float, 16> level{};
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = static_cast<float>(i) * 0.125f;
        }
        for (std::size_t i = 0; i < level.size(); ++i) {
            level[i] = 0.5f + 0.0625f * static_cast<float>(i);
        }
        strip.reset(m->state);
        strip.reset(n->state);
        strip.process(*m, in, fixed_out, catenae::control<swept<2>, unit::level>(level));
        static_assert(std::is_void<decltype(strip.process(*m, in, fixed_out,
                                                          catenae::control<swept<2>, unit::level>(level)))>::value,
                      "a fixed block returns nothing: its count is its type's");
        static_cast<void>(strip.process(*n, catenae::span<const float>(in), catenae::span<float>(spans_out),
                                        catenae::control<swept<2>, unit::level>(level)));
        EXPECT_EQ(std::memcmp(fixed_out.data(), spans_out.data(), sizeof(fixed_out)), 0);
    }


    // @relation(CAT-CONTROL-007, scope=function)
    TEST(control, AFlushHoldsEveryControl) {
        constexpr auto       strip = catenae::gain<float, 1>{1.0f, 0} | swept<1>{};
        auto                 m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::array<float, 4> in{0.5f, 0.25f, 0.125f, 0.75f};
        std::array<float, 4> out{};
        std::array<float, 4> level{1.0f, 2.0f, 2.5f, 3.0f};
        std::array<float, 4> tail{};
        strip.reset(m->state);
        strip.process(*m, in, out, catenae::control<swept<1>, unit::level>(level));
        EXPECT_EQ(out[3], 2.5f * 0.125f * 3.0f / 2.5f);
        const std::size_t written = strip.flush(*m, catenae::span<float>(tail));
        ASSERT_EQ(written, 1u);
        EXPECT_EQ(tail[0], 3.0f * 0.75f); // the last value, held
        // Before any frame, the rest value.
        auto fresh = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(fresh->state);
        EXPECT_EQ(strip.flush(*fresh, catenae::span<float>(tail)), 1u);
        EXPECT_EQ(tail[0], 0.0f);
    }


    // @relation(CAT-CHAIN-023, CAT-CONTROL-002, scope=function)
    TEST(control, LatencyBeforeIsTheStagesAhead) {
        struct inner_name;
        struct cutoff;
        constexpr auto strip = catenae::delay<float, 2, 3>{} | swept<2>{} | catenae::delay<float, 2, 5>{};
        EXPECT_EQ(strip.latency_before<swept<2>>().nominal, 3.0f);
        EXPECT_EQ(strip.latency_before<swept<2>>().deviation, 0.0f);
        // Through a chain inside the chain, of its own chunk and named, and a named stage.
        constexpr auto inner = catenae::delay<float, 2, 2>{} | catenae::named<cutoff, swept<2>>{};
        constexpr auto outer =
            catenae::delay<float, 2, 7>{} | catenae::name<inner_name>(catenae::with_chunk<16>(inner));
        EXPECT_EQ(outer.latency_before<cutoff>().nominal, 9.0f);
        // Ahead of the stage the latency is nothing.
        constexpr auto first = swept<2>{} | catenae::delay<float, 2, 4>{};
        EXPECT_EQ(first.latency_before<swept<2>>().nominal, 0.0f);
    }


    // @relation(CAT-STAGE-022, scope=function)
    TEST(control, WhatAControlDeterminesIsDerivedOnceAFrame) {
        const auto count = [](auto stage) {
            using stage_t               = decltype(stage);
            constexpr std::size_t ch    = catenae::stage_traits<stage_t>::input_port::channels;
            const std::size_t     total = 333;
            const auto            strip = catenae::chain(stage);
            auto                  m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
            strip.reset(m->state);
            const std::vector<float> in = ramp_input(total, ch);
            const std::vector<float> c  = moving_control(total, 1.0f);
            std::vector<float>       out(total * ch);
            static_cast<void>(strip.process(*m, catenae::span<const float>(in), catenae::span<float>(out),
                                            catenae::control<stage_t, catenae::unit::level>(c)));
            return decltype(strip)::template stage_state<0>(m->state).derivations;
        };
        EXPECT_EQ(count(swept<1>{}), 333u);
        EXPECT_EQ(count(swept<2>{}), 333u);
        EXPECT_EQ(count(swept<8>{}), 333u);
    }

} // namespace
