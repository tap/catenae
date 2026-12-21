/// @file wide_product.h
/// @brief The integer designers' 64-bit helpers: the high word of a product, whether its low word
/// is zero, and the highest set bit.
//
// Copyright 2026 Timothy Place
//
// A private header of the compiled core, shared by the glide's designer (`glide_design.cpp`) and the
// feedback delay's count of repeats (`feedback_delay_design.cpp`), each of which works in integers
// alone in fixed point. The high word is the schoolbook product of four 32 by 32 bit products
// (D. E. Knuth, The Art of Computer Programming vol. 2, 3rd ed., sec. 4.3.1), so no target needs a
// 128-bit type.

#ifndef CATENAE_SRC_WIDE_PRODUCT_H
#define CATENAE_SRC_WIDE_PRODUCT_H

#include <cstdint>

#include "catenae/namespace.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace wide {

        /// The high 64 bits of a 64 by 64 bit product, from four 32 by 32 bit products.
        inline std::uint64_t high_word(std::uint64_t a, std::uint64_t b) noexcept {
            const std::uint64_t a0  = a & 0xFFFFFFFFu;
            const std::uint64_t a1  = a >> 32u;
            const std::uint64_t b0  = b & 0xFFFFFFFFu;
            const std::uint64_t b1  = b >> 32u;
            const std::uint64_t p0  = a0 * b0;
            const std::uint64_t p1  = a0 * b1;
            const std::uint64_t p2  = a1 * b0;
            const std::uint64_t mid = (p0 >> 32u) + (p1 & 0xFFFFFFFFu) + (p2 & 0xFFFFFFFFu);
            return (a1 * b1) + (p1 >> 32u) + (p2 >> 32u) + (mid >> 32u);
        }


        /// Whether the low 64 bits of a 64 by 64 bit product are not zero.
        inline bool low_word_nonzero(std::uint64_t a, std::uint64_t b) noexcept {
            return a * b != 0u;
        }


        /// The bits below the highest set bit of a nonzero `v`: 63 less its leading zeros.
        inline int top_bit(std::uint64_t v) noexcept {
            int n = 0;
            while ((v >> 1u) != 0u) {
                v >>= 1u;
                ++n;
            }
            return n;
        }

    } // namespace wide

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_SRC_WIDE_PRODUCT_H
