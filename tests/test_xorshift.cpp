/// @file test_xorshift.cpp
/// @brief xorshift's contract (include/catenae/xorshift.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>

#include <gtest/gtest.h>

#include "catenae/xorshift.h"
#include "catenae_test/bit_matrix.h"

namespace {

    /// Marsaglia's words from a start, taken in a constant expression.
    constexpr std::array<std::uint32_t, 3> first_words(std::uint32_t x) noexcept {
        std::array<std::uint32_t, 3> words{};
        for (std::uint32_t& w : words) {
            w = catenae::xorshift32_next(x);
        }
        return words;
    }


    /// The word whose step is `next`: each of the step's three maps undone, last first, the map
    /// y = x ^ (x << s) by x = y ^ (y << s) ^ (y << 2s) ..., and likewise to the right.
    constexpr std::uint32_t previous(std::uint32_t next) noexcept {
        std::uint32_t x = next;
        for (std::uint32_t y = x << 5; y != 0u; y <<= 5) {
            x ^= y;
        }
        std::uint32_t z = x;
        for (std::uint32_t y = x >> 17; y != 0u; y >>= 17) {
            z ^= y;
        }
        std::uint32_t w = z;
        for (std::uint32_t y = z << 13; y != 0u; y <<= 13) {
            w ^= y;
        }
        return w;
    }


    // The step is Marsaglia's, the same words at run time and in a constant expression, and of full
    // period: linear in the word's bits, its map raised to 2^32 - 1 is the identity and raised to
    // 2^32 - 1 over each of its prime factors is not, so from any word but 0 it reaches every
    // non-zero word, and 0 maps to 0 alone.
    // @relation(CAT-XORSHIFT-001, scope=function)
    TEST(xorshift, TheStepIsMarsaglias) {
        static_assert(first_words(1u)[0] == 270369u && first_words(1u)[1] == 67634689u
                          && first_words(1u)[2] == 2647435461u,
                      "from 1");
        static_assert(first_words(2463534242u)[0] == 723471715u, "from Marsaglia's seed");
        std::uint32_t x = 1u;
        EXPECT_EQ(catenae::xorshift32_next(x), 270369u);
        EXPECT_EQ(x, 270369u);
        EXPECT_EQ(catenae::xorshift32_next(x), 67634689u);
        EXPECT_EQ(catenae::xorshift32_next(x), 2647435461u);
        const catenae_test::bit_matrix step =
            catenae_test::bit_matrix_of([](std::uint32_t word) { return catenae::xorshift32_next(word); });
        EXPECT_TRUE(step.power(catenae_test::k_full_period).is_identity());
        for (const std::uint64_t p : catenae_test::k_full_period_factors) {
            EXPECT_FALSE(step.power(catenae_test::k_full_period / p).is_identity()) << p;
        }
        std::uint32_t zero = 0u;
        EXPECT_EQ(catenae::xorshift32_next(zero), 0u);
    }


    // A channel's start is the seed advanced by the spread for each channel, and never 0: where the
    // sum is 0, the spread.
    // @relation(CAT-XORSHIFT-002, scope=function)
    TEST(xorshift, AChannelStartsTheSpreadOnAndNeverAtZero) {
        static_assert(catenae::xorshift_spread == 0x9E3779B9u, "2^32 over the golden ratio");
        static_assert(catenae::xorshift32_start(5u, 0) == 5u, "channel 0 is the seed");
        static_assert(catenae::xorshift32_start(5u, 2) == 5u + 2u * 0x9E3779B9u, "the spread on");
        static_assert(catenae::xorshift32_start(0u, 0) == catenae::xorshift_spread, "not 0");
        // The seed whose channel 1 would start at 0.
        constexpr std::uint32_t seed = 0u - catenae::xorshift_spread;
        static_assert(seed == 1640531527u, "the seed one spread short of 2^32");
        static_assert(catenae::xorshift32_start(seed, 1) == catenae::xorshift_spread, "not 0");
        for (const std::uint32_t s : std::array<std::uint32_t, 4>{0u, 1u, seed, 0xFFFFFFFFu}) {
            for (std::size_t c = 0; c < 64; ++c) {
                EXPECT_NE(catenae::xorshift32_start(s, c), 0u) << s << " channel " << c;
            }
        }
    }


    // A centred draw is one step's top 24 bits doubled and centred: odd, within 2^24 - 1 of 0, its
    // extremes reached, and exact in float times the unit, inside (-1, 1).
    // @relation(CAT-XORSHIFT-003, scope=function)
    TEST(xorshift, ACentredDrawIsTheTopBitsOddAndCentred) {
        // 2^-24 exactly: neither below it nor above it (a test of == the warning set refuses).
        static_assert(!(catenae::xorshift_unit < 1.0 / 16777216.0) && !(catenae::xorshift_unit > 1.0 / 16777216.0),
                      "2^-24");
        // The words whose next word has its top 24 bits all zero and all ones give the extremes.
        std::uint32_t low  = previous(1u);
        std::uint32_t high = previous(0xFFFFFFFFu);
        static_assert(previous(270369u) == 1u, "the inverse of the step");
        EXPECT_EQ(catenae::xorshift32_centred(low), -16777215);
        EXPECT_EQ(catenae::xorshift32_centred(high), 16777215);
        std::uint32_t x = 1u;
        std::uint32_t y = 1u;
        for (int i = 0; i < 100000; ++i) {
            const std::int32_t  d    = catenae::xorshift32_centred(x);
            const std::uint32_t next = catenae::xorshift32_next(y);
            ASSERT_EQ(x, y);
            ASSERT_EQ(d, 2 * static_cast<std::int32_t>(next >> 8) - 16777215) << i;
            ASSERT_NE(d % 2, 0) << i;
            ASSERT_LE(d, 16777215) << i;
            ASSERT_GE(d, -16777215) << i;
            const float f = static_cast<float>(d) * static_cast<float>(catenae::xorshift_unit);
            ASSERT_EQ(static_cast<double>(f), static_cast<double>(d) / 16777216.0) << i;
            ASSERT_LT(f, 1.0f) << i;
            ASSERT_GT(f, -1.0f) << i;
        }
    }

} // namespace
