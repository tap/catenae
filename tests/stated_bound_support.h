/// @file stated_bound_support.h
/// @brief What a table's check makes of a bound it is given, a latency's deviation or a residue, under either
/// flush-to-zero setting of the thread: the values and the driver the designs' batteries share
/// (include/catenae/detail/stated_bound.h).
//
// Copyright 2026 Timothy Place
//
// A test gives the driver one function, which makes its design from a valid table that states the bound and
// returns the bound the design states. Each bound is loaded from its bits through a volatile when the test runs,
// so that no compiler makes the table's comparison itself, and what the design states is read back as bits, so
// that the test's own comparison is of integers: a thread that flushes subnormals to zero reads a subnormal float
// as zero.

#ifndef CATENAE_TESTS_STATED_BOUND_SUPPORT_H
#define CATENAE_TESTS_STATED_BOUND_SUPPORT_H

#include <cstdint>
#include <cstring>

#include <gtest/gtest.h>

#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"

namespace stated_bound_support {

    /// The float of these bits, made with no arithmetic and from a value the compiler cannot have read.
    inline float of_bits(std::uint32_t bits) noexcept {
        volatile std::uint32_t held = bits;
        const std::uint32_t    read = held;
        float                  x    = 0.0f;
        std::memcpy(&x, &read, sizeof x);
        return x;
    }

    /// A float's bits, read back through a volatile, so that what compares them compares integers.
    inline std::uint32_t bits_of(float x) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &x, sizeof bits);
        volatile std::uint32_t held = bits;
        return held;
    }

    inline constexpr std::uint32_t k_zero       = 0x00000000U;
    inline constexpr std::uint32_t k_below      = 0x80000000U; ///< the sign: alone, -0
    inline constexpr std::uint32_t k_least      = 0x00000001U; ///< float's smallest positive value, a subnormal
    inline constexpr std::uint32_t k_subnormal  = 0x007FFFFFU; ///< the largest subnormal
    inline constexpr std::uint32_t k_normal     = 0x00800000U; ///< the smallest normal value
    inline constexpr std::uint32_t k_half       = 0x3F000000U; ///< 0.5
    inline constexpr std::uint32_t k_most       = 0x7F7FFFFFU; ///< the largest finite value
    inline constexpr std::uint32_t k_infinite   = 0x7F800000U;
    inline constexpr std::uint32_t k_not_number = 0x7FC00000U;

    /// A design made from a valid table that states this bound: the bound the design states.
    using table = float (*)(float bound);

    /// How a design states a bound its table's check accepted.
    enum class states {
        zero_as_zero, ///< a deviation: as given where the check reads it above 0, and otherwise 0
        as_given,     ///< a residue, which a comparison cannot tell from zero where it is subnormal
    };

    /// What a table made of a bound: whether it was refused, and the bits its design states.
    struct outcome {
        bool          refused;
        std::uint32_t stated;
    };

    /// The table given a bound by its bits.
    inline outcome made_of(table make, std::uint32_t bound) {
        outcome made      = {true, 0U};
        auto    statement = [&]() { made = {false, bits_of(make(of_bits(bound)))}; };
        if (catenae_test::fails_a_check(&catenae_test::invoke<decltype(statement)>, &statement)) {
            EXPECT_EQ(static_cast<int>(catenae_test::trap().code), static_cast<int>(catenae::check::table_rejected));
        }
        return made;
    }

    /// What is no bound is refused and what is one is stated, with the thread's flush-to-zero bits set and clear:
    /// a NaN, an infinity and a bound below 0 that is not subnormal are none under either, a bound above 0 that is
    /// not subnormal is stated as given, and 0 of either sign as the table states a zero.
    inline void expect_checked_alike(table make, states how) {
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            for (const std::uint32_t bound : {k_normal, k_half, k_most}) {
                const outcome made = made_of(make, bound);
                EXPECT_FALSE(made.refused) << flushed << " " << bound;
                EXPECT_EQ(made.stated, bound) << flushed;
            }
            EXPECT_FALSE(made_of(make, k_zero).refused) << flushed;
            EXPECT_EQ(made_of(make, k_zero).stated, k_zero) << flushed;
            EXPECT_FALSE(made_of(make, k_below).refused) << flushed << " -0";
            EXPECT_EQ(made_of(make, k_below).stated, how == states::zero_as_zero ? k_zero : k_below) << flushed;
            for (const std::uint32_t bound : {k_infinite, k_below | k_infinite, k_not_number, k_below | k_not_number,
                                              k_below | k_normal, k_below | k_half, k_below | k_most}) {
                EXPECT_TRUE(made_of(make, bound).refused) << flushed << " " << bound;
            }
        }
    }

    /// A subnormal bound is what the thread that makes the design reads. Where it flushes subnormals to zero that
    /// is zero, of either sign: the table is accepted, and a deviation is stated as 0 and a residue as given.
    /// Where it does not, one below 0 is refused and one above 0 is stated as given.
    inline void expect_a_subnormal_is_what_the_thread_reads(table make, states how) {
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            // Where a control bit governs float both settings are run; elsewhere neither flushes.
            const bool reads_zero = catenae::detail::subnormals_flushed<float>();
            EXPECT_EQ(reads_zero, flushed && catenae::detail::k_subnormal_control<float>);
            const bool zeroed = reads_zero && how == states::zero_as_zero;
            for (const std::uint32_t subnormal : {k_least, k_subnormal}) {
                const outcome above = made_of(make, subnormal);
                EXPECT_FALSE(above.refused) << flushed << " " << subnormal;
                EXPECT_EQ(above.stated, zeroed ? k_zero : subnormal) << flushed;
                const outcome below = made_of(make, k_below | subnormal);
                EXPECT_EQ(below.refused, !reads_zero) << flushed << " " << subnormal;
                if (!below.refused) {
                    EXPECT_EQ(below.stated, zeroed ? k_zero : k_below | subnormal) << flushed;
                }
            }
        }
    }

} // namespace stated_bound_support

#endif // CATENAE_TESTS_STATED_BOUND_SUPPORT_H
