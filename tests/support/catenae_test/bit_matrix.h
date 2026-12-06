/// @file bit_matrix.h
/// @brief A linear map of 32-bit words over GF(2): what a generator's step does to its word, read
/// from what it does to each bit, and raised to a power by squaring.
//
// Copyright 2026 Timothy Place
//
// A step built of shifts and exclusive ors, as xorshift's is, is linear in the bits of its word,
// so 32 images, one for each bit, say what it does to every word. Raised to 2^32 - 1, the map of
// a step of full period is the identity, and raised to 2^32 - 1 over any of its prime factors
// (3, 5, 17, 257 and 65537) it is not.

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_BIT_MATRIX_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_BIT_MATRIX_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace catenae_test {

    /// A linear map of 32-bit words over GF(2), as the image of each bit: the image of a word is
    /// the exclusive or of the images of its bits that are set.
    struct bit_matrix {
        std::array<std::uint32_t, 32> column; ///< bit k's image

        /// The image of `word`.
        constexpr std::uint32_t apply(std::uint32_t word) const noexcept {
            std::uint32_t image = 0;
            for (std::size_t bit = 0; bit < 32; ++bit) {
                if (((word >> bit) & 1u) != 0) {
                    image ^= column[bit];
                }
            }
            return image;
        }

        /// This map, then `next`.
        constexpr bit_matrix then(const bit_matrix& next) const noexcept {
            bit_matrix out{};
            for (std::size_t bit = 0; bit < 32; ++bit) {
                out.column[bit] = next.apply(column[bit]);
            }
            return out;
        }

        /// This map `n` times over: the identity for 0.
        constexpr bit_matrix power(std::uint64_t n) const noexcept {
            bit_matrix out    = identity();
            bit_matrix square = *this;
            for (; n != 0; n >>= 1) {
                if ((n & 1u) != 0) {
                    out = out.then(square);
                }
                square = square.then(square);
            }
            return out;
        }

        /// Whether every word is its own image.
        constexpr bool is_identity() const noexcept {
            for (std::size_t bit = 0; bit < 32; ++bit) {
                if (column[bit] != (std::uint32_t{1} << bit)) {
                    return false;
                }
            }
            return true;
        }

        /// The map that leaves every word where it is.
        static constexpr bit_matrix identity() noexcept {
            bit_matrix out{};
            for (std::size_t bit = 0; bit < 32; ++bit) {
                out.column[bit] = std::uint32_t{1} << bit;
            }
            return out;
        }
    };

    /// The map `step` makes of a word, read from its image of each bit; `step` takes a word and
    /// returns its image. It is the step's own only where the step is linear in the bits.
    template <typename Step>
    bit_matrix bit_matrix_of(Step step) {
        bit_matrix out{};
        for (std::size_t bit = 0; bit < 32; ++bit) {
            out.column[bit] = step(std::uint32_t{1} << bit);
        }
        return out;
    }

    /// 2^32 - 1, the period of a 32-bit step that passes through every word but 0.
    inline constexpr std::uint64_t k_full_period = 0xFFFFFFFFu;

    /// The prime factors of 2^32 - 1.
    inline constexpr std::array<std::uint64_t, 5> k_full_period_factors = {3u, 5u, 17u, 257u, 65537u};

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_BIT_MATRIX_H
