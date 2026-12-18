/// @file xorshift.h
/// @brief xorshift32, the generators' source of uniform words: one step, a start per channel,
/// and a draw of 24 bits centred on zero.
///
/// Marsaglia's xorshift with the triple 13, 17, 5 ("Xorshift RNGs", J. Stat. Softw. 8(14), 2003):
/// from any word but 0 it passes through every non-zero 32-bit word once in 2^32 - 1 steps, and
/// never reaches 0, which it could not leave. `xorshift32_start` gives each channel of a seed a
/// starting word `xorshift_spread` apart, never 0; `xorshift32_next` is one step; and
/// `xorshift32_centred` is a step's top 24 bits as an odd integer, the values symmetric about zero
/// and each exact in `float`, uniform inside (-1, 1) times `xorshift_unit`. It is the source of
/// `noise` and `pink_noise`, whose cards state what it is not: no cryptographic source, and short
/// of some statistical batteries.
///
/// | Contract             |                                                                                 |
/// |----------------------|---------------------------------------------------------------------------------|
/// | For                  | a stage or a generator that draws noise, inside the library or outside it       |
/// | `xorshift32_next`    | `x ^= x << 13; x ^= x >> 17; x ^= x << 5`, returning `x`; never 0 from non-zero |
/// | `xorshift32_start`   | `seed + xorshift_spread * channel` modulo 2^32, or `xorshift_spread` where 0    |
/// | `xorshift32_centred` | `2 * (next >> 8) - (2^24 - 1)`: odd, within plus or minus 2^24 - 1              |
/// | `xorshift_unit`      | 2^-24, the weight of one unit of a centred draw                                 |
/// | Arithmetic           | integers alone, the same bits on every target and in a constant expression      |
///
/// Its requirements, @reqref{CAT-XORSHIFT-001} to @reqref{CAT-XORSHIFT-003}, are in
/// `requirements/xorshift.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_XORSHIFT_H
#define CATENAE_XORSHIFT_H

#include <cstddef>
#include <cstdint>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


/// The spacing of the channels' starting words: 2^32 over the golden ratio.
inline constexpr std::uint32_t xorshift_spread = 0x9E3779B9u;


/// Channel `channel`'s starting word for `seed`: never 0, which xorshift cannot leave.
constexpr std::uint32_t xorshift32_start(std::uint32_t seed, std::size_t channel) noexcept {
    const std::uint32_t start = seed + xorshift_spread * static_cast<std::uint32_t>(channel);
    return start == 0 ? xorshift_spread : start;
}


/// The generator's next word.
constexpr std::uint32_t xorshift32_next(std::uint32_t& x) noexcept {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}


/// The next draw as an odd integer from -(2^24 - 1) to 2^24 - 1: the generator's top 24 bits,
/// doubled and centred, so the values are symmetric about 0 and each is exact in `float`. Times
/// `xorshift_unit` it is uniform inside (-1, 1).
constexpr std::int32_t xorshift32_centred(std::uint32_t& x) noexcept {
    const auto top = static_cast<std::int32_t>(xorshift32_next(x) >> 8);
    return 2 * top - 16777215;
}


/// 2^-24: the weight of one unit of `xorshift32_centred`.
inline constexpr double xorshift_unit = 1.0 / 16777216.0;


CATENAE_END_NAMESPACE

#endif // CATENAE_XORSHIFT_H
