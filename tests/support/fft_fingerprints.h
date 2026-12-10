/// @file fft_fingerprints.h
/// @brief The FFT's output pins (tests/test_fft.cpp, test_fft_fixed.cpp and test_fft_lengths.cpp,
/// CAT-FFT-003).
//
// Copyright 2026 Timothy Place
//
// For each format and every power of two N = 4 to 2^20, and in float and double every length of
// the set 2^k times 3, 5 or 15 from 24 to 983,040, FNV-1a-64 over the bits of every value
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

        /// A length of the set and its pins in float and double.
        struct mixed_pin {
            std::uint32_t n;
            std::uint64_t float_pin;
            std::uint64_t double_pin;
        };

        /// The 45 lengths 2^k times 3, 5 or 15, multiples of 8, from 24 to 983,040, ascending.
        constexpr mixed_pin mixed_pins[45] = {
            {24u, 0xfc81072ce807ed2bu, 0x873a10eee6bc444eu},     {40u, 0x8f7bbef5ded405b6u, 0x4f1b9f18f19e75a6u},
            {48u, 0x0d55a1da6b3c48abu, 0xa04ae5b9b6438667u},     {80u, 0x8bb8f1a74398ea6fu, 0xd97a493aa1e531c4u},
            {96u, 0x1210ffae74bb5bc8u, 0xb7bcb149709a9f9au},     {120u, 0x42b4d1794274fc15u, 0xf7a00535c11aa5dcu},
            {160u, 0xa962f3a8cdc304fbu, 0xfe33dfcb6e5ae3a3u},    {192u, 0x247d8b49e741bde3u, 0xd666a370e8ea03c1u},
            {240u, 0x9f5051fb37c747b2u, 0x6146298a2b1d3ec4u},    {320u, 0x3062d9f809747166u, 0xaf13f85c6d4aabbbu},
            {384u, 0x6d5e86b2b6a601c0u, 0x590f693f9dbb6c8du},    {480u, 0x63701eb296204368u, 0xce82f0f3319afd63u},
            {640u, 0x8360a727075b7509u, 0x22d1ac847752194cu},    {768u, 0xcf06b57e80bd93b6u, 0xbfd0da905e02cd85u},
            {960u, 0xc710e93a40e48333u, 0x7c48b217660d1db5u},    {1280u, 0x95352af2fc437f98u, 0x08936eb847d0dc78u},
            {1536u, 0xeda3f48e56364e80u, 0x728c8e6458825a93u},   {1920u, 0x223daf1afa790223u, 0x396092eabff9dc0bu},
            {2560u, 0xa11303cd0317e9efu, 0xeb3e117f4154976cu},   {3072u, 0x926f97686574fc00u, 0xda6fb9533fb44f63u},
            {3840u, 0x61fcabf7739f9b30u, 0x001c4e0aa70c81a0u},   {5120u, 0x9134fccb06510e31u, 0x7a7c596c277d3726u},
            {6144u, 0x8ecdf7c237db6925u, 0x51281e7f79367be4u},   {7680u, 0xa1badcf24dfe3981u, 0x368536fa9aa9d9c4u},
            {10240u, 0x83080d5d906c3e38u, 0xc58fefcea68ac51cu},  {12288u, 0x3236248df91570f0u, 0x378567ddc6e8eca1u},
            {15360u, 0x326350594fc46ca6u, 0x2d94aac9d64d1d88u},  {20480u, 0x2a8720837974ff5eu, 0x1a3abc3ce511dffau},
            {24576u, 0xb08f1f23ddf38cd1u, 0xdd71b9d2aaf9fc20u},  {30720u, 0x2dd7d9fb687fe518u, 0x4624e79ea72fb23bu},
            {40960u, 0x49938650346abd99u, 0x76d6285ed942b14fu},  {49152u, 0x90e3aab07a8ad51cu, 0x9d85685ddc272063u},
            {61440u, 0x3aa6f4afafa9eee3u, 0xf70a5bba5f1e4e5au},  {81920u, 0x91b0cd1ec4fadf77u, 0x6cb847d4b5688b19u},
            {98304u, 0xcd22e07299f6c0d4u, 0xf6e0d3310a02b7d6u},  {122880u, 0x316f27f8def65ff2u, 0xd9f9c50bb0a538d0u},
            {163840u, 0x6a78d034347b7243u, 0x621a8f58bf824885u}, {196608u, 0xbd4f20a3b4d58dd2u, 0x93fa8816cc3474b1u},
            {245760u, 0x0f223c37dcc6daacu, 0x64fad5a5b51565f4u}, {327680u, 0xdb5ac2f72ab4944fu, 0xb3b3a82f0c16b167u},
            {393216u, 0xf63565209f11322eu, 0x9100604bbcec8f16u}, {491520u, 0xac38c3a6abc4cb16u, 0x90381c3d4b50e22eu},
            {655360u, 0xba87c250b5b20fb2u, 0x25218076e78d7db6u}, {786432u, 0x25c15480fddfdeb2u, 0x8e636cfce2444eacu},
            {983040u, 0x9e3b8d45cbe011e1u, 0x13f86ae7f928ea6du},
        };

    } // namespace fft_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_FFT_FINGERPRINTS_H
