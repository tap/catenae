/// @file fft_fingerprints.h
/// @brief The FFT's output pins (tests/test_fft.cpp and test_fft_fixed.cpp, CAT-FFT-003).
// Copyright 2026 Timothy Place and the catenae contributors
//
// For each format and every power of two N = 4 to 2^20, FNV-1a-64 over the bits of every value
// of a forward transform of a fixed input (N/2 + 1 bins), then of the inverse of that spectrum
// (N/2 entries). One row for every compiler and target CI runs, at contraction off: the tables
// are integer arithmetic and the statements IEEE operations in a fixed order. A pin that moves
// is a numeric change to the engine; a host that needs a second row is a finding.
#ifndef CATENAE_TESTS_SUPPORT_FFT_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_FFT_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {
    namespace fft_fingerprints {

        /// The xorshift32 seed of the fixed input.
        constexpr std::uint32_t seed = 0x2545f491u;

        /// N = 4, 8, ..., 2^20.
        constexpr std::uint64_t float_pins[19] = {
            0x7a3aacb200d106ecu, 0xdd053a43fdd3fc1cu, 0xcf840ce7bcf87edcu, 0x6a18c265753013a0u, 0xce9bc07c0555f845u,
            0x2c3e85a29d692dd7u, 0x5352c78a04f91726u, 0x4b07b4b375a79234u, 0x8c94f9fafc00a1a7u, 0xc31a06a6c29e50b3u,
            0x494c6f227c4f60feu, 0x1ed054767542f7e2u, 0xe982bc53be5c0999u, 0xaa97c47394cf1388u, 0xc6f6e6ea5beb325cu,
            0xa32432cb5eba41a2u, 0x93abd08b2819a24cu, 0x3673a60db345585fu, 0xe368e5cafd38b6d6u,
        };
        constexpr std::uint64_t double_pins[19] = {
            0x7ed46a85c0f6ef8du, 0x490ce8f6636bddb1u, 0x59267cf05ae40b44u, 0x01b0f7f4f7812600u, 0x471d72af652e3bfbu,
            0xba357470eab6966eu, 0x3939b63b797b7db7u, 0x4b10d3828c50f5d8u, 0x6b3dd80d9112e172u, 0xea54f9afc6b4d75du,
            0x7b933f1a08b6e0f5u, 0xa95666be149447c4u, 0x1abd54469c1d6986u, 0xdcc372481515669bu, 0xb63d86d9526d60c4u,
            0x41a3820844ca8af1u, 0xe908bb6dfc75738du, 0x9fbb1761ab990df9u, 0xa0498cee03fcc8a6u,
        };

        /// q15: the forward's bins; q31: the forward's bins, then its inverse's exponent and
        /// entries. N = 4, 8, ..., 2^20 (src/fft_fixed.h: integer arithmetic only).
        constexpr std::uint64_t q15_pins[19] = {
            0xaa0e3efaea0c710eu, 0xc4483e9f1adfba64u, 0xc7e414283af2f5a8u, 0x8e1cdfc586dd76deu, 0x0900226b4e825084u,
            0xb8a795eae7b5c4acu, 0xf5b74ff4693d20b0u, 0xe1b716fa61aa5252u, 0x27d9da33e5d9fffdu, 0xa2a01ffdec790266u,
            0x8b0d544247e4df3eu, 0xc0097120283d0a5cu, 0x0fac27721cb585a6u, 0x4227aca8201d5639u, 0x905caca9e817383du,
            0xe4cef69eeccff7abu, 0xd26f1069be226814u, 0x2b77fbbf63093a5eu, 0xc579707bc717407bu,
        };
        constexpr std::uint64_t q31_pins[19] = {
            0x85f631c6951f865fu, 0x33f418b2ea259cd8u, 0x10ce35f4d874c6acu, 0xb663bed81fc1dde4u, 0x421392718f76883cu,
            0x783079d4571218f8u, 0x369f379bccb8d1e5u, 0xf1c477212d354c51u, 0x0eb7b83128384ebfu, 0x3cfc6388fd6eccc3u,
            0xd546a214179915b1u, 0xcf003cb0fadf902du, 0xa03f004fb224e2b7u, 0x8f5c4096ee8ff838u, 0x40b2e5c078bb9874u,
            0x2f879dced16917f2u, 0x404ffef6b49dbf4au, 0x0c05689a2f2b555du, 0xeeb068d668400bb3u,
        };

    } // namespace fft_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_FFT_FINGERPRINTS_H
