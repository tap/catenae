/// @file fixed_point.h
/// @brief A codec's path in q31 from end to end, with its sections wrapping and saturating, and
/// the same path in float: a 20 Hz high-pass and the dynamics strip between the codec's 24-bit
/// words (guide: Fixed point).
//
// Copyright 2026 Timothy Place
//
// The high-pass's rows and numbers were printed, the float row in hexadecimal so that every bit
// is written and the q31 row as integers, by from_spec() on the hosted Linux leg's build (GCC 13,
// glibc's tan and sin), from the spec beside them; the battery checks them against from_spec() on
// every leg (test_biquad_fixed.cpp, TheFixedPointExampleTablesAreWhatMakeGives). Nothing here runs a
// designer.

#ifndef CATENAE_EXAMPLES_FIXED_POINT_H
#define CATENAE_EXAMPLES_FIXED_POINT_H


#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/convert.h"
#include "catenae/pack.h"
#include "catenae/sample_format.h"
#include "catenae/unpack.h"
#include "catenae/wire.h"
#include "dynamics_tables.h"

namespace example {

    // ANCHOR: rumble
    /// from_spec({highpass, 20 Hz at 48 kHz, Q 0.7071}): the rumble below the programme taken out.
    inline constexpr auto rumble = catenae::biquad_design<float, 1>::from_table(
        {{{0x1.ff0d96p-1f, -0x1.ff0d96p+0f, 0x1.ff0d96p-1f, -0x1.ff0d5cp+0f, 0x1.fe1b9ep-1f}}},
        {0x1.e54816p-11f, 0x1.bc3bd8p+8f, 98109, 10099, 0x1p-118f});

    /// The same design in q31: scaled by the L-infinity rule and rounded to Q2.30, its zero at
    /// DC kept exact (the numerator sums to 0, so b2 is an LSB from b0), no gain shift; its
    /// exact tail to one LSB of a Q2.60 joint, 26,764 frames. In q15 from_spec() refuses
    /// it: 20 Hz is 4.2e-4 of the rate, below q15's lowest, 1e-3.
    inline constexpr auto rumble_q31 = catenae::biquad_design<catenae::q31, 1>::from_table(
        {{{1071755951, -2143511901, 1071755950, -2143508228, 1069773750}}},
        {0x1.e54816p-11f, 0x1.bc3bd8p+8f, 26764, 10116, 0.0f});
    // ANCHOR_END: rumble

    namespace wire = catenae::wire;

    // ANCHOR: path_q31
    /// A codec's stereo, 24 bits at the top of 32-bit words, in and out; between them the
    /// rumble filter and the dynamics strip, every stage in q31.
    inline constexpr auto codec_path_q31 = catenae::unpack<wire::s24le_in32_msb, 2>{}
                                           | catenae::biquad<catenae::q31, 2, 1>{rumble_q31} | dynamics_strip_q31
                                           | catenae::pack<wire::s24le_in32_msb, 2>{};
    using codec_path_q31_t = decltype(codec_path_q31);
    // ANCHOR_END: path_q31

    // ANCHOR: path_q31_saturating
    /// The same path with the high-pass's joints clamped at their word where the default wraps
    /// them. No joint of this path leaves its word, so its output is the same bits.
    inline constexpr auto codec_path_q31_saturating =
        catenae::unpack<wire::s24le_in32_msb, 2>{}
        | catenae::biquad<catenae::q31, 2, 1, catenae::biquad_overflow::saturates>{rumble_q31} | dynamics_strip_q31
        | catenae::pack<wire::s24le_in32_msb, 2>{};
    using codec_path_q31_saturating_t = decltype(codec_path_q31_saturating);
    // ANCHOR_END: path_q31_saturating

    // ANCHOR: path_float
    /// The same path in float: the words converted in and out, the same designs as float tables.
    inline constexpr auto codec_path =
        catenae::unpack<wire::s24le_in32_msb, 2>{} | catenae::convert<catenae::q31, float, 2>{}
        | catenae::biquad<float, 2, 1>{rumble} | dynamics_strip | catenae::convert<float, catenae::q31, 2>{}
        | catenae::pack<wire::s24le_in32_msb, 2>{};
    using codec_path_t = decltype(codec_path);
    // ANCHOR_END: path_float

} // namespace example

#endif // CATENAE_EXAMPLES_FIXED_POINT_H
