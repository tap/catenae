/// @file test_sanitize.cpp
/// @brief sanitize's contract (include/catenae/sanitize.h).
//
// Copyright 2026 Timothy Place

#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/sanitize.h"
#include "catenae_test/harness.h"

namespace {

    template <typename T, typename B>
    T of_bits(B bits) {
        T value;
        std::memcpy(&value, &bits, sizeof value);
        return value;
    }

    template <typename B, typename T>
    B bits_of(T value) {
        B bits;
        std::memcpy(&bits, &value, sizeof bits);
        return bits;
    }

    /// Whether sanitize gives +0 (`zero`) or the value itself, bit for bit, for one bit pattern.
    template <typename T, typename B>
    ::testing::AssertionResult gives(B bits, bool zero) {
        const T x    = of_bits<T>(bits);
        const T out  = catenae::sanitize<T, 1>::value(x);
        const B got  = bits_of<B>(out);
        const B owed = zero ? B{0} : bits;
        if (got != owed) {
            return ::testing::AssertionFailure() << std::hex << "bits " << bits << " gave " << got;
        }
        return ::testing::AssertionSuccess();
    }

    // In float, every exponent with a spread of mantissas and both signs; the special classes at every
    // mantissa bit.
    // @relation(CAT-SANITIZE-001, scope=function)
    TEST(sanitize, FloatKeepsNormalsAndZerosAndZeroesTheRest) {
        for (std::uint32_t sign : {0u, 0x80000000u}) {
            for (std::uint32_t exponent = 0; exponent <= 0xFFu; ++exponent) {
                for (const std::uint32_t mantissa : {0u, 1u, 0x2AAAAAu, 0x400000u, 0x7FFFFFu}) {
                    const std::uint32_t bits    = sign | (exponent << 23) | mantissa;
                    const bool          special = exponent == 0xFFu;              // NaN, infinity
                    const bool          tiny    = exponent == 0 && mantissa != 0; // subnormal
                    ASSERT_TRUE((gives<float, std::uint32_t>(bits, special || tiny)));
                }
            }
            for (unsigned bit = 0; bit < 23; ++bit) {
                ASSERT_TRUE((gives<float, std::uint32_t>(sign | 0x7F800000u | (1u << bit), true))); // a NaN
                ASSERT_TRUE((gives<float, std::uint32_t>(sign | (1u << bit), true)));               // a subnormal
            }
        }
        EXPECT_EQ((catenae::sanitize<float, 1>::value(std::numeric_limits<float>::quiet_NaN())), 0.0f);
        EXPECT_EQ((catenae::sanitize<float, 1>::value(std::numeric_limits<float>::signaling_NaN())), 0.0f);
        EXPECT_EQ((catenae::sanitize<float, 1>::value(-std::numeric_limits<float>::infinity())), 0.0f);
        EXPECT_EQ((catenae::sanitize<float, 1>::value(std::numeric_limits<float>::denorm_min())), 0.0f);
        EXPECT_EQ((catenae::sanitize<float, 1>::value(std::numeric_limits<float>::min())),
                  std::numeric_limits<float>::min());
        EXPECT_EQ((catenae::sanitize<float, 1>::value(-std::numeric_limits<float>::max())),
                  -std::numeric_limits<float>::max());
    }

    // In double.
    // @relation(CAT-SANITIZE-001, scope=function)
    TEST(sanitize, DoubleKeepsNormalsAndZerosAndZeroesTheRest) {
        for (std::uint64_t sign : {std::uint64_t{0}, std::uint64_t{1} << 63}) {
            for (std::uint64_t exponent = 0; exponent <= 0x7FFu; ++exponent) {
                for (const std::uint64_t mantissa : {std::uint64_t{0}, std::uint64_t{1}, std::uint64_t{0x8000000000000},
                                                     std::uint64_t{0xFFFFFFFFFFFFF}}) {
                    const std::uint64_t bits    = sign | (exponent << 52) | mantissa;
                    const bool          special = exponent == 0x7FFu;
                    const bool          tiny    = exponent == 0 && mantissa != 0;
                    ASSERT_TRUE((gives<double, std::uint64_t>(bits, special || tiny)));
                }
            }
        }
        EXPECT_EQ((catenae::sanitize<double, 1>::value(std::numeric_limits<double>::denorm_min())), 0.0);
        EXPECT_EQ((catenae::sanitize<double, 1>::value(std::numeric_limits<double>::infinity())), 0.0);
    }

    /// A value's class as ieee_fields tells it, from its bits alone.
    template <typename T>
    struct by_bits {
        using fields = catenae::ieee_fields<T>;

        explicit by_bits(T x) noexcept
        : b(bits_of<typename fields::bits>(x)) {}

        bool not_finite() const noexcept {
            return (b & fields::exponent) == fields::exponent;
        }

        bool not_a_number() const noexcept {
            return (b & fields::magnitude) > fields::exponent;
        }

        bool subnormal() const noexcept {
            return (b & fields::exponent) == 0 && (b & fields::magnitude) != 0;
        }

        typename fields::bits b;
    };

    /// Every class of T, each told by its bits.
    template <typename T>
    void classes_are_told_by_bits() {
        using fields          = catenae::ieee_fields<T>;
        using limits          = std::numeric_limits<T>;
        using bits_t          = typename fields::bits;
        const bits_t sign     = static_cast<bits_t>(fields::magnitude + 1u);
        const bits_t mantissa = static_cast<bits_t>(fields::magnitude ^ fields::exponent);
        for (const bool negative : {false, true}) {
            const bits_t s = negative ? sign : bits_t{0};
            // NaN: quiet, signalling, the smallest payload and the largest.
            for (const bits_t payload : {bits_of<bits_t>(limits::quiet_NaN()), bits_of<bits_t>(limits::signaling_NaN()),
                                         static_cast<bits_t>(fields::exponent | 1u), fields::magnitude}) {
                const by_bits<T> nan(of_bits<T>(static_cast<bits_t>(s | (payload & fields::magnitude))));
                EXPECT_TRUE(nan.not_finite() && nan.not_a_number() && !nan.subnormal());
            }
            const by_bits<T> infinity(of_bits<T>(static_cast<bits_t>(s | fields::exponent)));
            EXPECT_TRUE(infinity.not_finite() && !infinity.not_a_number() && !infinity.subnormal());
            // Subnormal: the smallest and the largest.
            for (const bits_t m : {bits_t{1}, mantissa}) {
                const by_bits<T> tiny(of_bits<T>(static_cast<bits_t>(s | m)));
                EXPECT_TRUE(!tiny.not_finite() && !tiny.not_a_number() && tiny.subnormal());
            }
            // Finite and normal, and zero.
            for (const T x : {limits::min(), T{1}, limits::max(), T{0}}) {
                const by_bits<T> finite(of_bits<T>(static_cast<bits_t>(s | bits_of<bits_t>(x))));
                EXPECT_TRUE(!finite.not_finite() && !finite.not_a_number() && !finite.subnormal());
            }
        }
        EXPECT_EQ(bits_of<bits_t>(limits::infinity()), fields::exponent);
        EXPECT_EQ(bits_of<bits_t>(limits::denorm_min()), bits_t{1});
    }

    // The fields sanitize reads are public: an author's stage tells a value's class by them.
    // @relation(CAT-IEEE-FIELDS-001, scope=function)
    TEST(ieee_fields, AValuesClassIsToldByItsBits) {
        static_assert(std::is_same<catenae::ieee_fields<float>::bits, std::uint32_t>::value, "a float's bits");
        static_assert(std::is_same<catenae::ieee_fields<double>::bits, std::uint64_t>::value, "a double's bits");
        classes_are_told_by_bits<float>();
        classes_are_told_by_bits<double>();
    }

    // Twice is once; in place and apart alike; the generic tests.
    // @relation(CAT-SANITIZE-002, scope=function)
    TEST(sanitize, TwiceIsOnceAndItPassesTheGenericTests) {
        using s_t = catenae::sanitize<float, 2>;
        std::vector<float> in;
        for (std::uint32_t bits = 0; bits < 0xFFFFFFFFu - 0x01000193u; bits += 0x01000193u) {
            in.push_back(of_bits<float>(bits)); // every class, both signs
        }
        if (in.size() % 2 != 0) {
            in.pop_back();
        }
        const s_t          s{};
        s_t::state         st{};
        s_t::workspace     ws{};
        std::vector<float> once(in.size());
        std::vector<float> twice(in.size());
        static_cast<void>(s.run(st, ws, catenae::span<const float>(in), catenae::span<float>(once)));
        static_cast<void>(s.run(st, ws, catenae::span<const float>(once), catenae::span<float>(twice)));
        EXPECT_EQ(std::memcmp(once.data(), twice.data(), once.size() * sizeof(float)), 0);
        std::vector<float> same = in;
        static_cast<void>(s.run(st, ws, catenae::span<const float>(same), catenae::span<float>(same)));
        EXPECT_EQ(std::memcmp(once.data(), same.data(), once.size() * sizeof(float)), 0);
        EXPECT_TRUE(catenae_test::counts_are_exact(s));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(s, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(s));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(catenae::sanitize<double, 3>{}));
    }

} // namespace
