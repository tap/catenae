/// @file ieee_fields.h
/// @brief `ieee_fields`: where a float's or a double's exponent and magnitude lie in its bits.
///
/// A stage that must tell a value that is not a number, or not finite, asks its bits and not the
/// floating-point unit: a compiler told that no value is a NaN removes a comparison that asks, and
/// a thread that flushes subnormals to zero answers one for a subnormal as it would for zero.
/// `ieee_fields<S>`, for `float` and `double`, names the unsigned type that holds S's bits and two
/// masks within it, the exponent field and everything but the sign. With `b` the bits of `x`, read
/// by `std::memcpy`: `x` is not finite where `(b & exponent) == exponent`, is not a number where
/// `(b & magnitude) > exponent`, and is a subnormal where `(b & exponent) == 0` and
/// `(b & magnitude) != 0`. The build refuses a host whose `float` and `double` are not IEEE 754
/// binary32 and binary64.
///
/// | Contract    |                                                                                      |
/// |-------------|--------------------------------------------------------------------------------------|
/// | For         | a test of a value's class by its bits, under any compiler flags and any thread's mode |
/// | `bits`      | the unsigned integer of S's size: `std::uint32_t` for `float`, `std::uint64_t`       |
/// | `exponent`  | the exponent field's mask: all ones in a value that is not finite                    |
/// | `magnitude` | every bit but the sign: above `exponent` in a value that is not a number             |
/// | Formats     | `float` and `double`, IEEE 754 binary32 and binary64, or the build is refused        |
///
/// Its requirement, @reqref{CAT-IEEE-FIELDS-001}, is in `requirements/ieee_fields.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_IEEE_FIELDS_H
#define CATENAE_IEEE_FIELDS_H

#include <cstdint>
#include <limits>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// The bits of an IEEE 754 binary32 or binary64 value, and its exponent field and magnitude
/// within them.
template <typename S>
struct ieee_fields;


/// float, IEEE 754 binary32: its bits, its exponent field and its magnitude.
template <>
struct ieee_fields<float> {
    using bits                      = std::uint32_t; ///< what holds a float's bits
    static constexpr bits exponent  = 0x7F800000u;   ///< the exponent field
    static constexpr bits magnitude = 0x7FFFFFFFu;   ///< every bit but the sign
};


/// double, IEEE 754 binary64: its bits, its exponent field and its magnitude.
template <>
struct ieee_fields<double> {
    using bits                      = std::uint64_t;       ///< what holds a double's bits
    static constexpr bits exponent  = 0x7FF0000000000000u; ///< the exponent field
    static constexpr bits magnitude = 0x7FFFFFFFFFFFFFFFu; ///< every bit but the sign
};


static_assert(sizeof(float) == 4 && sizeof(double) == 8 && std::numeric_limits<float>::is_iec559
                  && std::numeric_limits<double>::is_iec559,
              "catenae: float and double are IEEE 754 binary32 and binary64");


CATENAE_END_NAMESPACE

#endif // CATENAE_IEEE_FIELDS_H
