/// @file test_convert_shift.cpp
/// @brief The integer helpers' contract (catenae/narrow.h and catenae/detail/shift.h).
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <limits>

#include <gtest/gtest.h>

#include "catenae/detail/shift.h"
#include "catenae/narrow.h"
#include "catenae_test/check_trap.h"

namespace {

    using catenae::narrow;
    using catenae::detail::shift_left;
    using catenae::detail::shift_right;

    /// floor(v / 2^bits) by division, which C++ defines as truncation toward zero.
    std::int64_t floor_divided(std::int64_t v, int bits) {
        const std::int64_t d = std::int64_t{1} << bits;
        std::int64_t       q = v / d;
        if (v % d != 0 && v < 0) {
            --q;
        }
        return q;
    }

    // @relation(CAT-CONVERT-001, scope=function)
    TEST(convert, NarrowKeepsEveryValueTheTargetHolds) {
        for (std::int32_t v = -32768; v <= 32767; ++v) {
            ASSERT_EQ(narrow<std::int16_t>(v), static_cast<std::int16_t>(v));
        }
        EXPECT_EQ(narrow<std::uint32_t>(std::int64_t{4294967295}), 4294967295u);
        EXPECT_EQ(narrow<std::int32_t>(std::uint64_t{2147483647}), 2147483647);
        EXPECT_EQ(narrow<std::size_t>(std::uint32_t{7}), std::size_t{7});
        static_assert(narrow<std::int16_t>(-32768) == -32768, "narrow is a constant expression");
        static_assert(narrow<std::uint8_t>(255u) == 255u, "at either end of the target's range");
        if constexpr (catenae::detail::k_audit_level) {
            CATENAE_EXPECT_CHECK(catenae::check::invariant, static_cast<void>(narrow<std::int16_t>(32768)));
            CATENAE_EXPECT_CHECK(catenae::check::invariant, static_cast<void>(narrow<std::uint32_t>(-1)));
            CATENAE_EXPECT_CHECK(catenae::check::invariant,
                                 static_cast<void>(narrow<std::int32_t>(std::uint32_t{2147483648u})));
            CATENAE_EXPECT_CHECK(catenae::check::invariant,
                                 static_cast<void>(narrow<std::uint8_t>(std::int64_t{-256})));
        }
        else {
            CATENAE_EXPECT_NO_CHECK(static_cast<void>(narrow<std::int16_t>(32768)));
        }
    }

    // @relation(CAT-NARROW-001, scope=function)
    TEST(convert, RoundSatAndClampSatStopAtTheTargetsLimits) {
        using catenae::clamp_sat;
        using catenae::round_sat;
        constexpr auto lo16 = std::numeric_limits<std::int16_t>::min();
        constexpr auto hi16 = std::numeric_limits<std::int16_t>::max();
        constexpr auto lo32 = std::numeric_limits<std::int32_t>::min();
        constexpr auto hi32 = std::numeric_limits<std::int32_t>::max();
        static_assert(round_sat<std::int16_t>(0.5) == 1 && round_sat<std::int16_t>(-0.5) == -1, "half away from zero");
        static_assert(round_sat<std::int16_t>(2.4) == 2 && round_sat<std::int16_t>(-2.6) == -3, "to the nearest");
        static_assert(round_sat<std::int16_t>(1e9) == hi16 && round_sat<std::int16_t>(-1e9) == lo16, "saturated");
        static_assert(round_sat<std::int32_t>(1e12) == hi32 && round_sat<std::int32_t>(-1e12) == lo32, "at 32 bits");
        static_assert(round_sat<std::int32_t>(0.25 * 2147483648.0) == 536870912, "a quarter in Q1.31");
        static_assert(clamp_sat<std::int16_t>(123) == 123 && clamp_sat<std::int16_t>(-123) == -123, "a value it holds");
        static_assert(clamp_sat<std::int16_t>(40000) == hi16 && clamp_sat<std::int16_t>(-40000) == lo16, "saturated");
        static_assert(clamp_sat<std::int32_t>(std::int64_t{1} << 40) == hi32
                          && clamp_sat<std::int32_t>(-(std::int64_t{1} << 40)) == lo32,
                      "at 32 bits");
        // At run time as in a constant expression, and with no check at either level.
        volatile double x = 32767.5;
        CATENAE_EXPECT_NO_CHECK(EXPECT_EQ(round_sat<std::int16_t>(x), hi16));
        volatile std::int64_t a = -32769;
        CATENAE_EXPECT_NO_CHECK(EXPECT_EQ(clamp_sat<std::int16_t>(a), lo16));
    }

    // @relation(CAT-SHIFT-001, scope=function)
    TEST(shift, RightIsFloorDivisionForEveryValue) {
        for (std::int32_t v = -32768; v <= 32767; ++v) {
            for (int bits = 0; bits <= 14; ++bits) {
                ASSERT_EQ(shift_right(static_cast<std::int16_t>(v), bits), floor_divided(v, bits))
                    << v << " >> " << bits;
            }
        }
        for (const std::int64_t v :
             {std::numeric_limits<std::int64_t>::min(), std::int64_t{-(std::int64_t{1} << 40) - 1}, std::int64_t{-3},
              std::int64_t{-1}, std::int64_t{0}, std::int64_t{5}, std::numeric_limits<std::int64_t>::max()}) {
            for (int bits = 0; bits <= 62; ++bits) {
                ASSERT_EQ(shift_right(v, bits), floor_divided(v, bits)) << v << " >> " << bits;
            }
        }
        EXPECT_EQ(shift_right(std::numeric_limits<std::int32_t>::min(), 30), -2);
        static_assert(shift_right(-1, 1) == -1 && shift_right(-3, 1) == -2 && shift_right(3, 1) == 1,
                      "shift_right floors, at compile time too");
    }

    // @relation(CAT-SHIFT-001, scope=function)
    TEST(shift, LeftIsMultiplicationByAPowerOfTwo) {
        for (std::int32_t v = -256; v <= 255; ++v) {
            for (int bits = 0; bits <= 7; ++bits) {
                ASSERT_EQ(shift_left(static_cast<std::int16_t>(v), bits), v * (1 << bits)) << v << " << " << bits;
            }
        }
        EXPECT_EQ(shift_left(std::int64_t{-1}, 62), std::numeric_limits<std::int64_t>::min() / 2);
        EXPECT_EQ(shift_left(std::int32_t{-3}, 29), -1610612736);
        static_assert(shift_left(-1, 4) == -16 && shift_left(std::int64_t{1}, 40) == 1099511627776,
                      "shift_left is a constant expression, for a negative value too");
    }

} // namespace
