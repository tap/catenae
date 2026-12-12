/// @file test_generator_controls.cpp
/// @brief A generator's controls, and `emit` and `overlay` carrying them (include/catenae/
/// generator_traits.h, emit.h, overlay.h; docs/contracts/generator.md).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/emit.h"
#include "catenae/gain.h"
#include "catenae/impulse_train.h"
#include "catenae/named.h"
#include "catenae/noise.h"
#include "catenae/overlay.h"
#include "catenae/pink_noise.h"
#include "catenae/tone.h"
#include "catenae/unit.h"
#include "catenae_fixtures/controlled.h"
#include "catenae_test/harness.h"

namespace {

    using catenae_fixtures::counted;
    using catenae_fixtures::counter;
    using catenae_fixtures::leveled;
    using catenae_fixtures::sloped;
    namespace unit = catenae::unit;

    using level_port = catenae::control_port<float, unit::level>;
    using phase_port = catenae::control_port<float, unit::phase>;

    /// Whether a type declares a `controls` member of its own.
    template <typename T>
    constexpr bool k_declares_controls = catenae::detail::k_is_detected<catenae::detail::controls_op, T>;

    /// A control that moves every frame, no two neighbouring frames alike, inside [0, 4].
    float moving(std::size_t i) {
        return 2.0f + 1.5f * std::sin(0.37f * static_cast<float>(i)) + 0.001f * static_cast<float>(i % 7);
    }

    /// A control that leaves the range both ways, and is not a number at some frames.
    float wild(std::size_t i) {
        switch (i % 5) {
        case 0:
            return -3.0f;
        case 1:
            return 9.0f;
        case 2:
            return std::numeric_limits<float>::quiet_NaN();
        case 3:
            return std::numeric_limits<float>::infinity();
        default:
            return moving(i);
        }
    }

    const auto k_moving = catenae_test::signals(moving);
    const auto k_steady = catenae_test::signals([](std::size_t) { return 2.5f; });
    const auto k_rest   = catenae_test::signals([](std::size_t) { return 1.0f; });
    const auto k_clamp  = std::make_tuple(catenae_fixtures::swept_clamp);

    /// The input of a test: frames of Ch channels, each value distinct.
    std::vector<float> ramp_input(std::size_t frames, std::size_t ch) {
        std::vector<float> in(frames * ch);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] = 0.25f + 0.001f * static_cast<float>(i % 997) - 0.0007f * static_cast<float>(i % 13);
        }
        return in;
    }

    /// `frames` values of `f`.
    template <typename F>
    std::vector<float> values(std::size_t frames, F f) {
        std::vector<float> v(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            v[i] = f(i);
        }
        return v;
    }


    // @relation(CAT-GENERATOR-004, scope=function)
    TEST(generator_traits, ReadsAGeneratorsControls) {
        using one = catenae::generator_traits<leveled<2>>;
        static_assert(one::has_controls && std::is_same<one::controls, catenae::control_list<level_port>>::value,
                      "its control port, as it declares it");
        using two = catenae::generator_traits<sloped<2>>;
        static_assert(std::is_same<two::controls, catenae::control_list<level_port, phase_port>>::value,
                      "in the order generate takes their views");
        using none = catenae::generator_traits<counter<2>>;
        static_assert(!none::has_controls && std::is_same<none::controls, catenae::control_list<>>::value,
                      "none without a controls member");
        static_assert(!catenae::generator_traits<catenae::tone<float, 2>>::has_controls
                          && !catenae::generator_traits<catenae::noise<float, 2>>::has_controls
                          && !catenae::generator_traits<catenae::pink_noise<float, 2>>::has_controls
                          && !catenae::generator_traits<catenae::impulse_train<float, 2>>::has_controls,
                      "the library's generators take none");
        SUCCEED();
    }


    // @relation(CAT-EMIT-004, CAT-GENERATOR-005, scope=function)
    TEST(emit, CarriesItsGeneratorsControls) {
        using emit_t = catenae::emit<2, leveled<2>>;
        static_assert(std::is_same<emit_t::controls, catenae::control_list<level_port>>::value,
                      "its generator's ports, as its own");
        static_assert(std::is_same<catenae::stage_traits<emit_t>::controls,
                                   catenae::control_list<catenae::control_at<emit_t, level_port>>>::value,
                      "a stage that runs, to the traits");
        static_assert(!k_declares_controls<catenae::emit<2, counter<2>>>, "no controls member without one");
        static_assert(sizeof(catenae::emit<2, counter<2>>) == sizeof(counter<2>), "and nothing more held");
        const emit_t e{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(e, 1000, k_moving));
        EXPECT_TRUE(catenae_test::counts_are_exact(e, 2000, k_moving));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(e, true, 64, k_moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e, 1500, k_moving));
        EXPECT_TRUE(catenae_test::steady_control_is_its_design(e, k_steady,
                                                               catenae::emit<2, counted<2>>{counted<2>{2.5f}}, 0.0));
        EXPECT_TRUE(catenae_test::held_is_run_repeating(e, k_moving, k_rest));
        EXPECT_TRUE(catenae_test::wild_control_is_clamped(e, catenae_test::signals(wild), k_clamp));
        // Each frame's level is derived once, for every channel.
        const std::vector<float> in    = ramp_input(300, 2);
        const std::vector<float> level = values(300, moving);
        std::vector<float>       out(in.size());
        emit_t::state            st{};
        catenae::no_workspace    ws{};
        e.reset(st);
        EXPECT_EQ(
            e.run(st, ws, catenae::span<const float>(in), catenae::span<float>(out), catenae::span<const float>(level)),
            300u);
        EXPECT_EQ(st.derivations, 300u);
        for (std::size_t n = 0; n < 300; ++n) {
            ASSERT_EQ(out[2 * n], level[n] * static_cast<float>(n)) << n;
            ASSERT_EQ(out[2 * n + 1], out[2 * n]) << n;
        }
    }


    // @relation(CAT-OVERLAY-004, CAT-GENERATOR-005, scope=function)
    TEST(overlay, GivesEachBlockItsPartOfEveryControl) {
        using overlay7 = catenae::overlay<2, leveled<2>, 7>;
        static_assert(std::is_same<overlay7::controls, catenae::control_list<level_port>>::value,
                      "its generator's ports, as its own");
        static_assert(!k_declares_controls<catenae::overlay<2, counter<2>>>, "no controls member without one");
        const overlay7 j{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(j, 1000, k_moving));
        EXPECT_TRUE(catenae_test::counts_are_exact(j, 2000, k_moving));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(j, true, 64, k_moving));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(j, 1500, k_moving));
        EXPECT_TRUE(catenae_test::held_is_run_repeating(j, k_moving, k_rest));
        EXPECT_TRUE(catenae_test::wild_control_is_clamped(j, catenae_test::signals(wild), k_clamp));
        // A chunk of 7 does not divide 300 frames: each frame's level is still its own.
        const std::vector<float> in    = ramp_input(300, 2);
        const std::vector<float> level = values(300, moving);
        std::vector<float>       out(in.size());
        overlay7::state          st{};
        overlay7::workspace      ws{};
        j.reset(st);
        EXPECT_EQ(
            j.run(st, ws, catenae::span<const float>(in), catenae::span<float>(out), catenae::span<const float>(level)),
            300u);
        for (std::size_t n = 0; n < 300; ++n) {
            ASSERT_EQ(out[2 * n], in[2 * n] + level[n] * static_cast<float>(n)) << n;
            ASSERT_EQ(out[2 * n + 1], in[2 * n + 1] + level[n] * static_cast<float>(n)) << n;
        }
    }


    // The order of a generator's controls and of generate's views is what the traits cannot tell
    // apart: each control is given by name, in the other order, and moves its own parameter.
    // @relation(CAT-EMIT-004, CAT-OVERLAY-004, CAT-GENERATOR-004, scope=function)
    TEST(emit, AChainGivesEachControlToItsOwnParameter) {
        struct voice;
        constexpr auto           lead   = catenae::chain(catenae::name<voice>(catenae::emit{sloped<2>{}}));
        const std::size_t        frames = 200;
        const std::vector<float> a      = values(frames, [](std::size_t i) { return 2.0f + 0.25f * (i % 3 == 0); });
        const std::vector<float> b      = values(frames, [](std::size_t i) { return 0.5f - 0.125f * (i % 5 == 0); });
        std::vector<float>       buffer(frames * 2, 7.0f);
        auto                     m = std::make_unique<catenae::memory_of<decltype(lead)>>();
        lead.reset(m->state);
        EXPECT_EQ(lead.process(*m, catenae::span<const float>(buffer), catenae::span<float>(buffer),
                               catenae::control<voice, unit::phase>(b), catenae::control<voice, unit::level>(a)),
                  frames);
        for (std::size_t n = 0; n < frames; ++n) {
            ASSERT_EQ(buffer[2 * n], a[n] * static_cast<float>(n) + b[n]) << n;
        }
        // The same through an overlay behind a gain.
        constexpr auto under = catenae::gain<float, 2>{1.0f, 0} | catenae::name<voice>(catenae::overlay{sloped<2>{}});
        const std::vector<float> in = ramp_input(frames, 2);
        std::vector<float>       out(in.size());
        auto                     u = std::make_unique<catenae::memory_of<decltype(under)>>();
        under.reset(u->state);
        EXPECT_EQ(under.process(*u, catenae::span<const float>(in), catenae::span<float>(out),
                                catenae::control<voice, unit::level>(a), catenae::control<voice, unit::phase>(b)),
                  frames);
        for (std::size_t n = 0; n < frames; ++n) {
            ASSERT_EQ(out[2 * n + 1], in[2 * n + 1] + (a[n] * static_cast<float>(n) + b[n])) << n;
        }
    }


    // @relation(CAT-GENERATOR-006, CAT-EMIT-004, scope=function)
    TEST(emit, AFlushHoldsItsGeneratorsControlsAtTheirLastValueOrTheirRest) {
        struct voice;
        constexpr auto strip = catenae::delay<float, 1, 2>{} | catenae::name<voice>(catenae::emit{leveled<1>{0.5f}});
        auto           m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        std::array<float, 4> in{};
        std::array<float, 4> out{};
        std::array<float, 4> level{1.0f, 2.0f, 2.5f, 3.0f};
        std::array<float, 2> tail{};
        strip.reset(m->state);
        strip.process(*m, in, out, catenae::control<voice, unit::level>(level));
        EXPECT_EQ(out, (std::array<float, 4>{0.0f, 2.0f, 5.0f, 9.0f}));
        ASSERT_EQ(strip.flush(*m, catenae::span<float>(tail)), 2u);
        EXPECT_EQ(tail, (std::array<float, 2>{12.0f, 15.0f})); // the last value, held
        // Before any frame, the rest the generator's design gives.
        auto fresh = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(fresh->state);
        ASSERT_EQ(strip.flush(*fresh, catenae::span<float>(tail)), 2u);
        EXPECT_EQ(tail, (std::array<float, 2>{0.0f, 0.5f}));
        // A design set after a reset and before any frame is the one whose rest is held.
        catenae::emit<1, leveled<1>>        e{leveled<1>{0.5f}};
        catenae::emit<1, leveled<1>>::state st{};
        catenae::no_workspace               ws{};
        e.reset(st);
        e.generator() = leveled<1>{3.0f};
        EXPECT_EQ(e.run_held(st, ws, catenae::span<const float>(in), catenae::span<float>(out)), 4u);
        EXPECT_EQ(out, (std::array<float, 4>{0.0f, 3.0f, 6.0f, 9.0f}));
    }

} // namespace
