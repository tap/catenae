/// @file xorshift.h
/// @brief xorshift32, the generators' source of uniform words: one step, a start per channel,
/// and a draw of 24 bits centred on zero.
///
/// Marsaglia's xorshift with the triple 13, 17, 5 ("Xorshift RNGs", J. Stat. Softw. 8(14),
/// 2003): every non-zero 32-bit word once in 2^32 - 1 steps. It is the source `dither` uses;
/// its limits are on that card.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_DETAIL_XORSHIFT_H
#define CATENAE_DETAIL_XORSHIFT_H

#include <cstddef>
#include <cstdint>

#include "catenae/detail/abi.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            /// The spacing of the channels' starting words: 2^32 over the golden ratio.
            inline constexpr std::uint32_t k_xorshift_spread = 0x9E3779B9u;

            /// Channel `channel`'s starting word for `seed`: never 0, which xorshift cannot leave.
            constexpr std::uint32_t xorshift32_start(std::uint32_t seed, std::size_t channel) noexcept {
                const std::uint32_t start = seed + k_xorshift_spread * static_cast<std::uint32_t>(channel);
                return start == 0 ? k_xorshift_spread : start;
            }

            /// The generator's next word.
            constexpr std::uint32_t xorshift32_next(std::uint32_t& x) noexcept {
                x ^= x << 13;
                x ^= x >> 17;
                x ^= x << 5;
                return x;
            }

            /// The next draw as an odd integer from -(2^24 - 1) to 2^24 - 1, each equally likely:
            /// the generator's top 24 bits, doubled and centred, so the mean is exactly 0 and
            /// every value is exact in `float`. Times 2^-24 it is uniform inside (-1, 1).
            constexpr std::int32_t xorshift32_centred(std::uint32_t& x) noexcept {
                const auto top = static_cast<std::int32_t>(xorshift32_next(x) >> 8);
                return 2 * top - 16777215;
            }

            /// 2^-24: the weight of one unit of `xorshift32_centred`.
            inline constexpr double k_xorshift_unit = 1.0 / 16777216.0;

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_DETAIL_XORSHIFT_H
