/// @file test_offset.cpp
/// @brief `offset` (include/catenae/offset.h): the sum in each format, its saturation, its
/// design, and the stage's contract.
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/offset.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::offset;
    using catenae::offset_design;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::q7_24;

    constexpr std::int32_t k_max32 = std::numeric_limits<std::int32_t>::max();
    constexpr std::int32_t k_min32 = std::numeric_limits<std::int32_t>::min();

    /// `in` through a fresh `offset` of `value`, in one call.
    template <typename S, std::size_t Ch>
    std::vector<catenae::storage_t<S>> through(const offset<S, Ch>&                      stage,
                                               const std::vector<catenae::storage_t<S>>& in) {
        typename offset<S, Ch>::state      st{};
        typename offset<S, Ch>::workspace  ws{};
        std::vector<catenae::storage_t<S>> out(in.size());
        static_cast<void>(stage.run(st, ws, catenae::span<const catenae::storage_t<S>>(in),
                                    catenae::span<catenae::storage_t<S>>(out)));
        return out;
    }


    // @relation(CAT-OFFSET-001, scope=function)
    TEST(offset, AddsItsValueInEveryFormat) {
        EXPECT_EQ(through(offset<float, 2>{0.25f}, {0.5f, -1.0f, 0.0f, 3.0f}),
                  (std::vector<float>{0.75f, -0.75f, 0.25f, 3.25f}));
        EXPECT_EQ(through(offset<double, 1>{-1.5}, {1.0, 0.25}), (std::vector<double>{-0.5, -1.25}));
        // The type's own sum: rounded once.
        EXPECT_EQ(through(offset<float, 1>{1.0f}, {0x1.0p-30f}), (std::vector<float>{1.0f + 0x1.0p-30f}));
        EXPECT_EQ(through(offset<q15, 1>{std::int16_t{1000}}, {std::int16_t{-3000}, std::int16_t{20000}}),
                  (std::vector<std::int16_t>{-2000, 21000}));
        EXPECT_EQ(through(offset<q31, 1>{-7}, {7, 0, k_max32}), (std::vector<std::int32_t>{0, -7, k_max32 - 7}));
        EXPECT_EQ(through(offset<q4_27, 1>{1 << 27}, {1 << 27, -(3 << 27)}),
                  (std::vector<std::int32_t>{1 << 28, -(1 << 28)}));
        // Octaves: a centre of -5 octaves under a swing of +-1.5.
        EXPECT_EQ(through(offset<q7_24, 1>{-(5 << 24)}, {3 << 23, -(3 << 23), 0}),
                  (std::vector<std::int32_t>{-(7 << 23), -(13 << 23), -(5 << 24)}));
        // In place: one buffer in and out.
        const offset<q31, 2>      stage{100};
        offset<q31, 2>::state     st{};
        offset<q31, 2>::workspace ws{};
        std::vector<std::int32_t> buffer = {1, 2, 3, 4};
        static_assert(catenae::stage_traits<offset<q31, 2>>::is_in_place, "in place");
        EXPECT_EQ(stage.run(st, ws, catenae::span<const std::int32_t>(buffer), catenae::span<std::int32_t>(buffer)),
                  2u);
        EXPECT_EQ(buffer, (std::vector<std::int32_t>{101, 102, 103, 104}));
    }


    // @relation(CAT-OFFSET-002, scope=function)
    TEST(offset, IsConfiguredByItsDesign) {
        constexpr offset_design<q7_24> d{-(3 << 24)};
        constexpr offset<q7_24, 1>     from_design{d};
        static_assert(from_design.design().value == -(3 << 24), "made from a design");
        static_assert(d.with_value(5).value == 5, "a setter by name");
        static_assert(std::is_aggregate<offset_design<float>>::value, "an aggregate");
        static_assert(std::is_same<offset<float, 2>::design_type, offset_design<float>>::value, "its design");
        offset<float, 1>            stage{0.5f};
        offset<float, 1>::state     st{};
        offset<float, 1>::workspace ws{};
        const std::vector<float>    in = {1.0f, 1.0f};
        std::vector<float>          out(2);
        static_cast<void>(
            stage.run(st, ws, catenae::span<const float>(in.data(), 1), catenae::span<float>(out.data(), 1)));
        stage.set_design(stage.design().with_value(-0.5f));
        EXPECT_EQ(stage.design().value, -0.5f);
        static_cast<void>(
            stage.run(st, ws, catenae::span<const float>(in.data() + 1, 1), catenae::span<float>(out.data() + 1, 1)));
        EXPECT_EQ(out, (std::vector<float>{1.5f, 0.5f})) << "a design set between calls is added from the next frame";
    }


    // @relation(CAT-OFFSET-003, scope=function)
    TEST(offset, IsAStageOfNoMemory) {
        constexpr offset<float, 2> in_float{0.125f};
        constexpr offset<q15, 2>   in_q15{std::int16_t{-1234}};
        constexpr offset<q7_24, 1> in_q7_24{-(9 << 24)};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(in_float));
        EXPECT_TRUE(catenae_test::counts_are_exact(in_float));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(in_float, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_float));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_q15));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(in_q7_24));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(in_q7_24));
        static_assert(catenae::stage_traits<offset<double, 3>>::rests_at_zero, "no state");
        static_assert(offset<double, 3>::tail_frames() == 0, "no tail");
        // Other formats do not compile: tests/compile_fail/offset_format.cpp.
    }


    // @relation(CAT-OFFSET-004, scope=function)
    TEST(offset, StepsAtOnceAndSaturates) {
        // A new value steps by the difference at the next frame, with no ramp.
        offset<q31, 1>                  stage{0};
        offset<q31, 1>::state           st{};
        offset<q31, 1>::workspace       ws{};
        const std::vector<std::int32_t> in(4, 1000);
        std::vector<std::int32_t>       out(4);
        static_cast<void>(stage.run(st, ws, catenae::span<const std::int32_t>(in.data(), 2),
                                    catenae::span<std::int32_t>(out.data(), 2)));
        stage.set_design({500});
        static_cast<void>(stage.run(st, ws, catenae::span<const std::int32_t>(in.data() + 2, 2),
                                    catenae::span<std::int32_t>(out.data() + 2, 2)));
        EXPECT_EQ(out, (std::vector<std::int32_t>{1000, 1000, 1500, 1500}));
        // A sum past the limits holds at them, and never wraps.
        EXPECT_EQ(through(offset<q31, 1>{k_max32}, {k_max32, 1, -1, k_min32}),
                  (std::vector<std::int32_t>{k_max32, k_max32, k_max32 - 1, -1}));
        EXPECT_EQ(through(offset<q31, 1>{k_min32}, {k_min32, -1, 1}),
                  (std::vector<std::int32_t>{k_min32, k_min32, k_min32 + 1}));
        EXPECT_EQ(through(offset<q15, 1>{std::int16_t{30000}}, {std::int16_t{30000}, std::int16_t{-30000}}),
                  (std::vector<std::int16_t>{32767, 0}));
        EXPECT_EQ(through(offset<q7_24, 1>{-(100 << 24)}, {-(100 << 24)}), (std::vector<std::int32_t>{k_min32}))
            << "-200 octaves is past Q7.24's -128";
    }

} // namespace
