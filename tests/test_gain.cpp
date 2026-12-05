/// @file test_gain.cpp
/// @brief gain's contract (include/catenae/gain.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/gain.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"

namespace {

    template <typename T>
    class gain_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(gain_formats, formats, ); // the empty name generator: Clang asks for the third argument

    template <typename T>
    std::vector<T> ones(std::size_t values) {
        return std::vector<T>(values, T{1});
    }

    // @relation(CAT-GAIN-001, scope=function)
    TYPED_TEST(gain_formats, AtRestEveryFrameTimesTheLevel) {
        using g_t = catenae::gain<TypeParam, 3>;
        constexpr g_t           g{static_cast<TypeParam>(0.25), 16};
        typename g_t::state     st;
        typename g_t::workspace ws{};
        std::memset(&st, 0xA5, sizeof st);
        catenae::stage_traits<g_t>::reset(g, st);
        const std::vector<TypeParam> in = {
            TypeParam{1}, TypeParam{-2}, TypeParam{4}, TypeParam{8}, static_cast<TypeParam>(0.5), TypeParam{-1}};
        std::vector<TypeParam> out(in.size());
        EXPECT_EQ(g.run(st, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(out)), 2u);
        for (std::size_t i = 0; i < in.size(); ++i) {
            EXPECT_EQ(out[i], in[i] * static_cast<TypeParam>(0.25)) << i;
        }
        std::vector<TypeParam> same = in;
        EXPECT_EQ(g.run(st, ws, catenae::span<const TypeParam>(same), catenae::span<TypeParam>(same)), 2u);
        EXPECT_EQ(std::memcmp(same.data(), out.data(), same.size() * sizeof(TypeParam)), 0);
    }

    // The steady level is applied in runs of 16 samples with a remainder, by one loop when the
    // buffers are one and by another when they are apart: every length up to three runs, both
    // ways, and nothing written past the frames given.
    // @relation(CAT-GAIN-001, scope=function)
    TYPED_TEST(gain_formats, EveryLengthIsExactInPlaceAndApart) {
        using g_t = catenae::gain<TypeParam, 3>;
        constexpr g_t           g{static_cast<TypeParam>(0.75), 0};
        typename g_t::workspace ws{};
        const TypeParam         untouched = TypeParam{-99};
        for (std::size_t frames = 0; frames <= 17; ++frames) {
            const std::size_t      samples = 3 * frames;
            std::vector<TypeParam> in(samples + 1, untouched);
            for (std::size_t i = 0; i < samples; ++i) {
                in[i] = static_cast<TypeParam>(i) - TypeParam{7};
            }
            std::vector<TypeParam> apart(samples + 1, untouched);
            std::vector<TypeParam> same = in;
            typename g_t::state    a{};
            typename g_t::state    b{};
            catenae::stage_traits<g_t>::reset(g, a);
            catenae::stage_traits<g_t>::reset(g, b);
            EXPECT_EQ(g.run(a, ws, catenae::span<const TypeParam>(in.data(), samples),
                            catenae::span<TypeParam>(apart.data(), samples)),
                      frames);
            EXPECT_EQ(g.run(b, ws, catenae::span<const TypeParam>(same.data(), samples),
                            catenae::span<TypeParam>(same.data(), samples)),
                      frames);
            for (std::size_t i = 0; i < samples; ++i) {
                EXPECT_EQ(apart[i], in[i] * static_cast<TypeParam>(0.75)) << frames << " frames, sample " << i;
            }
            EXPECT_EQ(std::memcmp(same.data(), apart.data(), (samples + 1) * sizeof(TypeParam)), 0) << frames;
            EXPECT_EQ(apart[samples], untouched) << frames;
        }
    }

    // @relation(CAT-GAIN-002, scope=function)
    TYPED_TEST(gain_formats, ANewLevelIsReachedOverTheRamp) {
        using g_t = catenae::gain<TypeParam, 1>;
        g_t                     g{TypeParam{1}, 8};
        typename g_t::state     st{};
        typename g_t::workspace ws{};
        catenae::stage_traits<g_t>::reset(g, st);
        g.set_design(g.design().with_level(static_cast<TypeParam>(0.2)));
        const std::vector<TypeParam> in = ones<TypeParam>(12);
        std::vector<TypeParam>       out(12);
        static_cast<void>(g.run(st, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(out)));
        const TypeParam step = (static_cast<TypeParam>(0.2) - TypeParam{1}) / TypeParam{8};
        for (std::uint32_t k = 1; k <= 8; ++k) {
            EXPECT_EQ(out[k - 1], static_cast<TypeParam>(0.2) - step * static_cast<TypeParam>(8 - k)) << k;
        }
        EXPECT_EQ(out[7], static_cast<TypeParam>(0.2)); // the goal, exactly
        for (std::size_t k = 1; k < 8; ++k) {
            EXPECT_LT(out[k], out[k - 1]); // monotonic
        }
        EXPECT_EQ(out[11], static_cast<TypeParam>(0.2));
        // A ramp of no frames jumps.
        g_t jump{TypeParam{1}, 0};
        catenae::stage_traits<g_t>::reset(jump, st);
        jump.set_design(jump.design().with_level(TypeParam{3}));
        static_cast<void>(jump.run(st, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(out)));
        EXPECT_EQ(out[0], TypeParam{3});
    }

    // A ramp that ends inside a call hands over to the steady level in the same call: the ramp's
    // frames by the formula, every later frame at the goal exactly, and the same in place as apart.
    // @relation(CAT-GAIN-002, scope=function)
    TYPED_TEST(gain_formats, ARampThatEndsInsideACallMeetsTheGoal) {
        using g_t = catenae::gain<TypeParam, 2>;
        g_t                     g{TypeParam{1}, 5};
        typename g_t::workspace ws{};
        typename g_t::state     a{};
        typename g_t::state     b{};
        catenae::stage_traits<g_t>::reset(g, a);
        catenae::stage_traits<g_t>::reset(g, b);
        g.set_design(g.design().with_level(static_cast<TypeParam>(0.25)));
        const std::vector<TypeParam> in = ones<TypeParam>(2 * 40);
        std::vector<TypeParam>       apart(in.size());
        std::vector<TypeParam>       same = in;
        static_cast<void>(g.run(a, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(apart)));
        static_cast<void>(g.run(b, ws, catenae::span<const TypeParam>(same), catenae::span<TypeParam>(same)));
        const TypeParam step = (static_cast<TypeParam>(0.25) - TypeParam{1}) / TypeParam{5};
        for (std::uint32_t k = 1; k <= 40; ++k) {
            const TypeParam level = k <= 5 ? static_cast<TypeParam>(0.25) - step * static_cast<TypeParam>(5 - k)
                                           : static_cast<TypeParam>(0.25);
            EXPECT_EQ(apart[2 * (k - 1)], level) << k;
            EXPECT_EQ(apart[2 * (k - 1) + 1], level) << k;
        }
        EXPECT_EQ(std::memcmp(same.data(), apart.data(), apart.size() * sizeof(TypeParam)), 0);
    }

    // @relation(CAT-GAIN-006, CAT-GAIN-008, scope=function)
    TYPED_TEST(gain_formats, ItsDesignIsItsLevelAndItsRamp) {
        using g_t      = catenae::gain<TypeParam, 1>;
        using design_t = catenae::gain_design<TypeParam>;
        static_assert(std::is_same<typename g_t::design_type, design_t>::value, "the design it names");
        constexpr design_t d = design_t{}.with_level(TypeParam{2}).with_ramp_frames(8);
        static_assert(d.ramp_frames == 8 && design_t{}.ramp_frames == 0, "a setter returns a copy");
        g_t g{d};
        EXPECT_EQ(g.design().level, TypeParam{2});
        EXPECT_EQ(g.design().ramp_frames, 8u);
        EXPECT_EQ(g.level(), TypeParam{2});
        EXPECT_EQ(g.ramp_frames(), 8u);
        // The gain made from the design is the one made from its level and its length.
        g_t                          plain{TypeParam{2}, 8};
        typename g_t::workspace      ws{};
        typename g_t::state          a{};
        typename g_t::state          b{};
        const std::vector<TypeParam> in = ones<TypeParam>(12);
        std::vector<TypeParam>       from_design(12);
        std::vector<TypeParam>       from_numbers(12);
        g.reset(a);
        plain.reset(b);
        g.set_design(g.design().with_level(TypeParam{1}));
        plain.set_design(design_t{TypeParam{1}, 8});
        static_cast<void>(g.run(a, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(from_design)));
        static_cast<void>(plain.run(b, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(from_numbers)));
        EXPECT_EQ(from_design, from_numbers);
        EXPECT_EQ(from_design[7], TypeParam{1}); // 8 frames to the goal
        EXPECT_NE(from_design[6], TypeParam{1});
        // A new length with the level unchanged starts no ramp ...
        g.set_design(g.design().with_ramp_frames(4));
        static_cast<void>(g.run(a, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(from_design)));
        EXPECT_EQ(from_design, in);
        EXPECT_EQ(a.remaining, 0u);
        // ... and is the next change of level's.
        g.set_design(g.design().with_level(TypeParam{3}));
        static_cast<void>(g.run(a, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(from_design)));
        EXPECT_NE(from_design[2], TypeParam{3});
        EXPECT_EQ(from_design[3], TypeParam{3}); // 4 frames to the goal
    }

    // @relation(CAT-GAIN-003, scope=function)
    TYPED_TEST(gain_formats, ARampIsTheSameInAnyChunking) {
        using g_t = catenae::gain<TypeParam, 2>;
        // The level differs from what reset leaves only if it changes after reset; a changed
        // configuration copied into the harness's driver starts a ramp at its first run.
        g_t g{TypeParam{1}, 37};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(g));
        EXPECT_TRUE(catenae_test::counts_are_exact(g));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(g, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(g));
        // A ramp across calls: one run of 100 against calls of 1 to 9.
        typename g_t::workspace      ws{};
        const std::vector<TypeParam> in = ones<TypeParam>(2 * 100);
        std::vector<TypeParam>       whole(in.size());
        std::vector<TypeParam>       pieces(in.size());
        typename g_t::state          a{};
        typename g_t::state          b{};
        catenae::stage_traits<g_t>::reset(g, a);
        catenae::stage_traits<g_t>::reset(g, b);
        g.set_design(g.design().with_level(static_cast<TypeParam>(0.5)));
        static_cast<void>(g.run(a, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(whole)));
        std::size_t at = 0;
        for (const std::size_t n : catenae_test::chunks(100, 9, 3)) {
            static_cast<void>(g.run(b, ws, catenae::span<const TypeParam>(in.data() + 2 * at, 2 * n),
                                    catenae::span<TypeParam>(pieces.data() + 2 * at, 2 * n)));
            at += n;
        }
        EXPECT_EQ(std::memcmp(whole.data(), pieces.data(), whole.size() * sizeof(TypeParam)), 0);
    }

    // A level that is not finite, a NaN or an infinity, leaves no output finite from the change
    // on, nor through a ramp to it, until a finite level is set or the gain is reset.
    // @relation(CAT-GAIN-007, scope=function)
    TYPED_TEST(gain_formats, ALevelThatIsNotFiniteLastsUntilAFiniteOneOrAReset) {
        using g_t    = catenae::gain<TypeParam, 1>;
        using limits = std::numeric_limits<TypeParam>;
        typename g_t::workspace      ws{};
        const std::vector<TypeParam> in = ones<TypeParam>(16);
        std::vector<TypeParam>       out(16);
        const auto                   run = [&](const g_t& g, typename g_t::state& st) {
            static_cast<void>(g.run(st, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(out)));
        };
        const auto none_finite = [&] {
            return std::none_of(out.begin(), out.end(), [](TypeParam v) { return std::isfinite(v); });
        };
        const std::array<TypeParam, 2> bad = {limits::quiet_NaN(), limits::infinity()};
        for (const TypeParam level : bad) {
            // Set at once, and over a ramp of 8 frames from a finite level: every frame of the
            // ramp, and every frame after it, is not finite.
            for (const std::uint32_t ramp : {0u, 8u}) {
                g_t                 g{TypeParam{1}, ramp};
                typename g_t::state st{};
                g.reset(st);
                g.set_design(g.design().with_level(level));
                run(g, st);
                EXPECT_TRUE(none_finite()) << level << " over " << ramp;
                run(g, st);
                EXPECT_TRUE(none_finite()) << level << " over " << ramp;
            }
            // A reset ends it at the configured level, finite again.
            g_t                 g{TypeParam{1}, 8};
            typename g_t::state st{};
            g.reset(st);
            g.set_design(g.design().with_level(level));
            run(g, st);
            EXPECT_TRUE(none_finite()) << level;
            g.set_design(g.design().with_level(static_cast<TypeParam>(0.5)));
            g.reset(st);
            run(g, st);
            for (const TypeParam v : out) {
                EXPECT_EQ(v, static_cast<TypeParam>(0.5)) << level;
            }
        }
    }

    // A finite level set while the level applied is not finite is applied from the next frame,
    // whatever the ramp's length: after a NaN, after an infinity, and part way through a ramp to
    // either, where the level applied is no longer finite.
    // @relation(CAT-GAIN-009, scope=function)
    TYPED_TEST(gain_formats, AFiniteLevelAfterOneThatIsNotFiniteIsAppliedAtOnce) {
        using g_t    = catenae::gain<TypeParam, 1>;
        using limits = std::numeric_limits<TypeParam>;
        typename g_t::workspace      ws{};
        const std::vector<TypeParam> in = ones<TypeParam>(4);
        std::vector<TypeParam>       out(4);
        const auto                   run = [&](const g_t& g, typename g_t::state& st) {
            static_cast<void>(g.run(st, ws, catenae::span<const TypeParam>(in), catenae::span<TypeParam>(out)));
        };
        const std::array<TypeParam, 2> bad = {limits::quiet_NaN(), limits::infinity()};
        for (const TypeParam level : bad) {
            // A ramp of 8 frames, interrupted after 4 (part way) or reached (after 3 runs).
            for (const int runs : {1, 3}) {
                g_t                 g{TypeParam{1}, 8};
                typename g_t::state st{};
                g.reset(st);
                g.set_design(g.design().with_level(level));
                for (int r = 0; r < runs; ++r) {
                    run(g, st);
                }
                g.set_design(g.design().with_level(static_cast<TypeParam>(0.25)));
                run(g, st);
                for (const TypeParam v : out) {
                    EXPECT_EQ(v, static_cast<TypeParam>(0.25)) << level << " after " << runs;
                }
                // Then it holds, and a ramp from it is a ramp again.
                run(g, st);
                for (const TypeParam v : out) {
                    EXPECT_EQ(v, static_cast<TypeParam>(0.25)) << level << " after " << runs;
                }
                g.set_design(g.design().with_level(static_cast<TypeParam>(0.5)));
                run(g, st);
                EXPECT_EQ(out[0], static_cast<TypeParam>(0.25 + 0.25 / 8)) << level << " after " << runs;
            }
        }
    }

    // @relation(CAT-GAIN-004, scope=function)
    TEST(gain, ItsBuffersAreCheckedAtTheAuditLevel) {
        using g_t = catenae::gain<float, 2>;
        constexpr g_t           g{0.5f, 0};
        typename g_t::state     st;
        typename g_t::workspace ws{};
        catenae::stage_traits<g_t>::reset(g, st);
        std::array<float, 64> buffer{};
        // One buffer as both, and two apart, run at every level.
        EXPECT_EQ(g.run(st, ws, catenae::span<const float>(buffer.data(), 32), catenae::span<float>(buffer.data(), 32)),
                  16u);
        EXPECT_EQ(
            g.run(st, ws, catenae::span<const float>(buffer.data(), 32), catenae::span<float>(buffer.data() + 32, 32)),
            16u);
        if constexpr (catenae::detail::k_audit_level) {
            // An output with less room than the input, and two views of one buffer that overlap
            // without being one: the loops would write past the one and break restrict on the other.
            CATENAE_EXPECT_CHECK(catenae::check::index_out_of_range,
                                 static_cast<void>(g.run(st, ws, catenae::span<const float>(buffer.data(), 32),
                                                         catenae::span<float>(buffer.data() + 32, 16))));
            CATENAE_EXPECT_CHECK(catenae::check::buffers_overlap,
                                 static_cast<void>(g.run(st, ws, catenae::span<const float>(buffer.data(), 32),
                                                         catenae::span<float>(buffer.data() + 2, 32))));
        }
    }

} // namespace
