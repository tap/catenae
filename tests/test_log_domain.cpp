/// @file test_log_domain.cpp
/// @brief The integer log domain (log_domain.h): log2 and exp2 against double over their
/// ranges, the points where they are exact, and a Q4.27 gain applied to a sample.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <random>

#include <gtest/gtest.h>

#include "catenae/log_domain.h"
#include "catenae_test/check_trap.h"

namespace {

    /// Under an emulator the sweeps stride: a point of either costs a libm call in double.
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::uint32_t k_small_stride = 13;
    constexpr std::uint32_t k_log_stride   = 104729; ///< a prime, so the low bits vary
    constexpr std::int64_t  k_exp_stride   = 40961;
    constexpr int           k_draws        = 20000;
#else
    constexpr std::uint32_t k_small_stride = 1;
    constexpr std::uint32_t k_log_stride   = 997;
    constexpr std::int64_t  k_exp_stride   = 37;
    constexpr int           k_draws        = 2000000;
#endif

    constexpr double k_q7_24 = 16777216.0;  ///< 2^24
    constexpr double k_q4_27 = 134217728.0; ///< 2^27

    /// |log2_q7_24(v) - log2(v)| in LSBs of Q7.24.
    double log2_error(std::uint32_t v) {
        return std::fabs(static_cast<double>(catenae::log2_q7_24(v)) - std::log2(static_cast<double>(v)) * k_q7_24);
    }

    // @relation(CAT-LOG-DOMAIN-001, CAT-LOG-DOMAIN-006, scope=function)
    TEST(log_domain, Log2IsWithinAnLsbOfQ7_24Everywhere) {
        // Measured: 1.001 LSB (5.97e-8 bits, 3.6e-7 dB) at worst, every v below 2^16 and the top
        // octave every 997th value, with two million draws; the bound is that, rounded up.
        double worst = 0.0;
        for (std::uint32_t v = 1; v < 65536u; v += k_small_stride) {
            worst = std::fmax(worst, log2_error(v));
        }
        for (std::uint64_t v = 0x80000000u; v <= 0xFFFFFFFFu; v += k_log_stride) {
            worst = std::fmax(worst, log2_error(static_cast<std::uint32_t>(v)));
        }
        std::mt19937 draw(1);
        for (int i = 0; i < k_draws; ++i) {
            worst = std::fmax(worst, log2_error(static_cast<std::uint32_t>(draw()) | 1u));
        }
        EXPECT_LE(worst, 1.01);
    }

    // @relation(CAT-LOG-DOMAIN-001, scope=function)
    TEST(log_domain, APowerOfTwosLog2IsExact) {
        for (int k = 0; k < 32; ++k) {
            EXPECT_EQ(catenae::log2_q7_24(std::uint32_t{1} << static_cast<unsigned>(k)), k * catenae::one_q7_24) << k;
        }
    }

    // @relation(CAT-LOG-DOMAIN-002, CAT-LOG-DOMAIN-007, scope=function)
    TEST(log_domain, Exp2IsWithinHalfAnLsbAndItsPolynomial) {
        // Measured: |g - 2^e| at most 1/2 LSB of Q4.27 (its rounding) plus 6.68e-9 of 2^e (the
        // polynomial), from -28 bits to 4 bits, every 37th step.
        double worst = 0.0;
        for (std::int64_t e = -28LL * catenae::one_q7_24; e < 4LL * catenae::one_q7_24; e += k_exp_stride) {
            const double got  = catenae::exp2_q4_27(static_cast<std::int32_t>(e));
            const double want = std::exp2(static_cast<double>(e) / k_q7_24) * k_q4_27;
            worst             = std::fmax(worst, (std::fabs(got - want) - 0.5) / want);
        }
        EXPECT_LE(worst, 7e-9);
    }

    // @relation(CAT-LOG-DOMAIN-002, scope=function)
    TEST(log_domain, Exp2IsExactAtUnityAndZeroBelowItsFloor) {
        EXPECT_EQ(catenae::exp2_q4_27(0), catenae::one_q4_27);
        EXPECT_EQ(catenae::exp2_q4_27(-catenae::one_q7_24), catenae::one_q4_27 / 2);
        EXPECT_EQ(catenae::exp2_q4_27(3 * catenae::one_q7_24), 8 * catenae::one_q4_27);
        EXPECT_EQ(catenae::exp2_q4_27(-28 * catenae::one_q7_24), 1); // 2^-28 is half an LSB, rounded up
        EXPECT_EQ(catenae::exp2_q4_27(-28 * catenae::one_q7_24 - 1), 0);
        EXPECT_EQ(catenae::exp2_q4_27(-128 * catenae::one_q7_24), 0);
        // The largest it is asked for, just below 4 bits, is just below 16: inside an int32.
        EXPECT_LT(catenae::exp2_q4_27(4 * catenae::one_q7_24 - 1), std::numeric_limits<std::int32_t>::max());
        EXPECT_GT(catenae::exp2_q4_27(4 * catenae::one_q7_24 - 1), 16 * (catenae::one_q4_27 - 1) - 2048);
    }

    // @relation(CAT-LOG-DOMAIN-008, scope=function)
    TEST(log_domain, AZeroReadsAsOneAndAnExponentOfFourBitsIsAnAuditCheck) {
        static_assert(catenae::leading_zeros(0u) == 31 && catenae::leading_zeros(1u) == 31, "0 as 1");
        static_assert(catenae::log2_q7_24(0u) == 0 && catenae::log2_q7_24(1u) == 0, "0 as 1");
        EXPECT_EQ(catenae::leading_zeros(0u), 31);
        EXPECT_EQ(catenae::log2_q7_24(0u), 0);
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(catenae::exp2_q4_27(4 * catenae::one_q7_24 - 1)));
        if constexpr (CATENAE_CHECKS == CATENAE_CHECKS_AUDIT) {
            CATENAE_EXPECT_CHECK(catenae::check::invariant,
                                 static_cast<void>(catenae::exp2_q4_27(4 * catenae::one_q7_24)));
        }
    }

    // @relation(CAT-LOG-DOMAIN-003, scope=function)
    TEST(log_domain, AGainIsOneRoundingAndSaturates) {
        const std::array<std::int32_t, 7> wide = {0,
                                                  1,
                                                  -1,
                                                  12345,
                                                  -12345,
                                                  std::numeric_limits<std::int32_t>::max(),
                                                  std::numeric_limits<std::int32_t>::min()};
        for (const std::int32_t x : wide) {
            EXPECT_EQ(catenae::apply_q4_27(x, catenae::one_q4_27), x);
        }
        for (const std::int16_t x : {std::int16_t{0}, std::int16_t{-1}, std::int16_t{32767}, std::int16_t{-32768}}) {
            EXPECT_EQ(catenae::apply_q4_27(x, catenae::one_q4_27), x);
        }
        // One half rounds half up: 3 / 2 to 2, -3 / 2 to -1.
        EXPECT_EQ(catenae::apply_q4_27(std::int32_t{3}, catenae::one_q4_27 / 2), 2);
        EXPECT_EQ(catenae::apply_q4_27(std::int32_t{-3}, catenae::one_q4_27 / 2), -1);
        // Twice full scale saturates, either way, in either type.
        EXPECT_EQ(catenae::apply_q4_27(std::numeric_limits<std::int32_t>::max(), 2 * catenae::one_q4_27),
                  std::numeric_limits<std::int32_t>::max());
        EXPECT_EQ(catenae::apply_q4_27(std::numeric_limits<std::int32_t>::min(), 2 * catenae::one_q4_27),
                  std::numeric_limits<std::int32_t>::min());
        EXPECT_EQ(catenae::apply_q4_27(std::int16_t{20000}, 2 * catenae::one_q4_27), std::int16_t{32767});
        EXPECT_EQ(catenae::apply_q4_27(std::int16_t{-20000}, -2 * catenae::one_q4_27), std::int16_t{32767});
        EXPECT_EQ(catenae::apply_q4_27(std::int16_t{20000}, -2 * catenae::one_q4_27), std::int16_t{-32768});
    }

    // @relation(CAT-LOG-DOMAIN-001, scope=function)
    TEST(log_domain, LeadingZerosOfEveryBit) {
        for (unsigned k = 0; k < 32; ++k) {
            EXPECT_EQ(catenae::leading_zeros(std::uint32_t{1} << k), 31 - static_cast<int>(k));
            EXPECT_EQ(catenae::leading_zeros((std::uint32_t{1} << k) | 1u), 31 - static_cast<int>(k));
        }
        static_assert(catenae::leading_zeros(1u) == 31 && catenae::leading_zeros(0xFFFFFFFFu) == 0, "constexpr");
        static_assert(catenae::log2_q7_24(1u) == 0 && catenae::exp2_q4_27(0) == catenae::one_q4_27,
                      "both are constexpr");
    }

    // The domain's public constants: one bit of level, and a gain of 1.
    // @relation(CAT-LOG-DOMAIN-005, scope=function)
    TEST(log_domain, TheTwoOnesAreABitOfLevelAndAGainOfOne) {
        static_assert(catenae::one_q7_24 == 16777216 && catenae::one_q4_27 == 134217728, "2^24 and 2^27");
        EXPECT_EQ(catenae::log2_q7_24(2u), catenae::one_q7_24);
        EXPECT_EQ(catenae::exp2_q4_27(0), catenae::one_q4_27);
        EXPECT_EQ(catenae::exp2_q4_27(catenae::one_q7_24), 2 * catenae::one_q4_27);
        EXPECT_EQ(catenae::apply_q4_27(std::int32_t{12345}, catenae::one_q4_27), 12345);
        EXPECT_EQ(catenae::leading_zeros(1u), 31);
        EXPECT_EQ(catenae::leading_zeros(0x80000000u), 0);
        EXPECT_EQ(catenae::leading_zeros(0xFFFFFFFFu), 0);
    }

} // namespace
