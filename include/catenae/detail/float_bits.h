/// @file float_bits.h
/// @brief A float's and a double's bits, read in a constant expression and at run time by one
/// path: its sign, whether it is zero, finite or subnormal, and whether two are one value, told as
/// integers and not by the floating-point unit.
//
// Copyright 2026 Timothy Place
//
// A thread that flushes subnormals to zero reads a subnormal operand as zero, so a floating-point
// comparison made there does not tell a subnormal from zero, of either sign. What a table's check
// asks of a value that can be subnormal it therefore asks of the value's bits.
//
// C++17 gives a constant expression no way to read them: `std::bit_cast` is C++20's, and a
// `memcpy` is not a constant expression. Every compiler catenae is built with has the builtin the
// standard library's `std::bit_cast` is written over, `__builtin_bit_cast`, at every language
// standard, and `float_bits()` is that builtin (DEV-022). It is the one place the library names it.
//
// `float_bits()` is kept out of line under every compiler but GCC (DEV-002). A compiler that knows
// an integer is a float's bits may compare the floats in its place, which is right by IEEE and wrong
// on such a thread: Clang 22 compiles `(bits & 0x7fffffff) == 0` of an inlined bit cast to a
// floating-point compare with zero. What it cannot see through, it compares as integers. GCC
// compares the integers where it inlines the cast, and is left to inline it: a table made at run
// time from numbers that are constants then costs what it did, where the calls would be code in its
// image. The battery asks each answer with the thread's bits set and clear, each value loaded from
// its bits through a volatile, so a compiler that came to compare the floats would fail it. A table
// is checked once, outside the audio path; in a constant the check costs nothing at all.

#ifndef CATENAE_DETAIL_FLOAT_BITS_H
#define CATENAE_DETAIL_FLOAT_BITS_H

#include <cstdint>
#include <limits>

#include "catenae/compiler.h"
#include "catenae/namespace.h"

/// Out of line under every compiler but GCC, which compares a bit cast's integers where it inlines it.
#if defined(__GNUC__) && !defined(__clang__)
#define CATENAE_FLOAT_BITS_OUT_OF_LINE
#else
#define CATENAE_FLOAT_BITS_OUT_OF_LINE CATENAE_NOINLINE
#endif

CATENAE_BEGIN_NAMESPACE


namespace detail {

    static_assert(std::numeric_limits<float>::is_iec559 && sizeof(float) == sizeof(std::uint32_t),
                  "catenae: float is IEEE 754's binary32");
    static_assert(std::numeric_limits<double>::is_iec559 && sizeof(double) == sizeof(std::uint64_t),
                  "catenae: double is IEEE 754's binary64");

    /// A float's bits. DEV-022: the compiler's bit cast, a constant expression at C++17.
    CATENAE_FLOAT_BITS_OUT_OF_LINE constexpr std::uint32_t float_bits(float x) noexcept {
        return __builtin_bit_cast(std::uint32_t, x);
    }

    /// A double's bits. DEV-022: the compiler's bit cast, a constant expression at C++17.
    CATENAE_FLOAT_BITS_OUT_OF_LINE constexpr std::uint64_t float_bits(double x) noexcept {
        return __builtin_bit_cast(std::uint64_t, x);
    }

    /// Where a format's sign and exponent are in its bits.
    template <typename F>
    struct float_layout;

    template <>
    struct float_layout<float> {
        using bits_type = std::uint32_t;

        static constexpr bits_type k_sign     = 0x80000000u;
        static constexpr bits_type k_exponent = 0x7f800000u;
    };

    template <>
    struct float_layout<double> {
        using bits_type = std::uint64_t;

        static constexpr bits_type k_sign     = 0x8000000000000000u;
        static constexpr bits_type k_exponent = 0x7ff0000000000000u;
    };

    /// Whether x's sign bit is set: true of -0 and of a NaN whose sign is.
    template <typename F>
    constexpr bool float_sign(F x) noexcept {
        return (detail::float_bits(x) & float_layout<F>::k_sign) != 0u;
    }

    /// Whether x is zero, of either sign: false of a subnormal wherever it is asked.
    template <typename F>
    constexpr bool float_is_zero(F x) noexcept {
        return (detail::float_bits(x) & ~float_layout<F>::k_sign) == 0u;
    }

    /// Whether x is finite: false of an infinity and of a NaN.
    template <typename F>
    constexpr bool float_is_finite(F x) noexcept {
        return (detail::float_bits(x) & float_layout<F>::k_exponent) != float_layout<F>::k_exponent;
    }

    /// Whether x is subnormal: not zero, and below the format's smallest normal magnitude.
    template <typename F>
    constexpr bool float_is_subnormal(F x) noexcept {
        const typename float_layout<F>::bits_type magnitude = detail::float_bits(x) & ~float_layout<F>::k_sign;
        return magnitude != 0u && (magnitude & float_layout<F>::k_exponent) == 0u;
    }

    /// Whether x is finite and not below 0: true of 0 of either sign and of a subnormal above 0,
    /// false of any value below 0, a subnormal among them, of an infinity and of a NaN.
    template <typename F>
    constexpr bool float_is_finite_not_below_zero(F x) noexcept {
        const typename float_layout<F>::bits_type bits = detail::float_bits(x);
        return bits < float_layout<F>::k_exponent || bits == float_layout<F>::k_sign;
    }

    /// Whether a and b are one value, -0 and +0 alike: the same bits, or both zero. Two subnormals
    /// are one value only where their bits are; a NaN is one value with itself alone, so what must
    /// be finite is asked that besides.
    template <typename F>
    constexpr bool float_same(F a, F b) noexcept {
        const typename float_layout<F>::bits_type x = detail::float_bits(a);
        const typename float_layout<F>::bits_type y = detail::float_bits(b);
        return x == y || ((x | y) & ~float_layout<F>::k_sign) == 0u;
    }

    /// Whether a is b with its sign turned, -0 and +0 alike.
    template <typename F>
    constexpr bool float_opposite(F a, F b) noexcept {
        const typename float_layout<F>::bits_type x = detail::float_bits(a);
        const typename float_layout<F>::bits_type y = detail::float_bits(b);
        return x == (y ^ float_layout<F>::k_sign) || ((x | y) & ~float_layout<F>::k_sign) == 0u;
    }

} // namespace detail


CATENAE_END_NAMESPACE

#undef CATENAE_FLOAT_BITS_OUT_OF_LINE

#endif // CATENAE_DETAIL_FLOAT_BITS_H
