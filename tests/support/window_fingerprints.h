/// @file window_fingerprints.h
/// @brief The windows' pins (tests/test_window_lengths.cpp, CAT-WINDOW-001).
//
// Copyright 2026 Timothy Place
//
// For each length a window takes, FNV-1a-64 over the bits of every value `from_spec()` writes (w[0] to
// w[N/2]): the five named windows in their order, then Kaiser's at beta 0, 2.5, 8.6 and 50. The
// powers of two from 16 to 65536 in float, double, q15 and q31; the set's lengths 2^k times 3, 5
// or 15 from 24 to 15360 in float and double, 0 in the columns of a format that does not take one.
// Recorded from the battery's own output ("[ window pin ]"); the powers of two's are the bits the
// windows had before the set's lengths came, which a program over the library before and after
// printed the same. A pin that moves is a numeric change to the windows.

#ifndef CATENAE_TESTS_SUPPORT_WINDOW_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_WINDOW_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace window_fingerprints {

        /// A length and its pins in each format.
        struct row {
            std::uint32_t n;
            std::uint64_t f32;
            std::uint64_t f64;
            std::uint64_t q15;
            std::uint64_t q31;
        };

        /// The 40 lengths, ascending.
        constexpr row rows[40] = {
            {16u, 0x7a6b068040d925a8u, 0xfdc1e8d05d1ebef7u, 0xb39a52698cb73676u, 0xf4d2d5e5cf61b21au},
            {24u, 0xcdc6ae4299948190u, 0x54492d0a92f9e7d0u, 0x0000000000000000u, 0x0000000000000000u},
            {32u, 0x135cf7fe609655c8u, 0x42bb026fd0ba3539u, 0xea70e457d9567a4du, 0x5a714e2e5e70b2feu},
            {40u, 0x9f9001cfe9ec37c3u, 0x14a7c5c1af31342du, 0x0000000000000000u, 0x0000000000000000u},
            {48u, 0x5038706b0c848b15u, 0x35599ba3b174450au, 0x0000000000000000u, 0x0000000000000000u},
            {64u, 0xdccf5b8127641f42u, 0x6d399c985f2169afu, 0x8258123a40e8ad68u, 0x03a0e717db63a905u},
            {80u, 0xc4c80fa095ceb80bu, 0xb562e284012e8a33u, 0x0000000000000000u, 0x0000000000000000u},
            {96u, 0x8041b0e4487b5c97u, 0xd662aa518325714bu, 0x0000000000000000u, 0x0000000000000000u},
            {120u, 0x823412c7d339008au, 0x948c8e412ad87218u, 0x0000000000000000u, 0x0000000000000000u},
            {128u, 0x11dece55a7c8f4bdu, 0xad03308ec1385c5eu, 0x95ead86f6988d78au, 0xf37ea185d4da2ddcu},
            {160u, 0xf076d6be52f4808bu, 0xb2afd9a06da431c8u, 0x0000000000000000u, 0x0000000000000000u},
            {192u, 0xb1a828e4a22fba71u, 0x15ce6d2d825675fdu, 0x0000000000000000u, 0x0000000000000000u},
            {240u, 0x13675388c016c168u, 0x09b4248ae8a6fcb2u, 0x0000000000000000u, 0x0000000000000000u},
            {256u, 0xdebb1477c7569ad6u, 0xb8324f02ed516b2fu, 0x7b83cecd5f417fb9u, 0x7acdf19c029ebe0bu},
            {320u, 0x7dbf56aea70be951u, 0x91b131f398cececfu, 0x0000000000000000u, 0x0000000000000000u},
            {384u, 0xf4a8aeb75dc6d850u, 0x447be6eeb1f9c857u, 0x0000000000000000u, 0x0000000000000000u},
            {480u, 0x21f0799230ff7c19u, 0xcc20e03072426fa7u, 0x0000000000000000u, 0x0000000000000000u},
            {512u, 0x215d6e1de4b89f37u, 0x08fc062c0a746eacu, 0x8b4e90b1ca9dd701u, 0x2e9dc1a4070de09eu},
            {640u, 0x3577ea2a3a56e43du, 0xb3d9b2e156eff698u, 0x0000000000000000u, 0x0000000000000000u},
            {768u, 0x11d7e9f7cfba0aa3u, 0xd40ae2d37bb2f077u, 0x0000000000000000u, 0x0000000000000000u},
            {960u, 0xd1dc2444f01171f5u, 0x724f02fd5e37245eu, 0x0000000000000000u, 0x0000000000000000u},
            {1024u, 0x6e1ebcfa6e7972cdu, 0x6fa2c230704f7a12u, 0xe30f0e2043313bf4u, 0xff202f55fbc6b072u},
            {1280u, 0x8284f111aa7853e1u, 0x23946a579bbc2af3u, 0x0000000000000000u, 0x0000000000000000u},
            {1536u, 0x67a3dfc792fe2956u, 0xdf4bb6bd341df97du, 0x0000000000000000u, 0x0000000000000000u},
            {1920u, 0x2aa4e1c61c2f87c2u, 0xdc9b5de07e07036au, 0x0000000000000000u, 0x0000000000000000u},
            {2048u, 0x78cfae5169128f07u, 0xed041101a7441402u, 0xf119fb583e3f275au, 0x2a4fda01f71d8664u},
            {2560u, 0xc81890b0a177e7bfu, 0x5eeef232c69ece3au, 0x0000000000000000u, 0x0000000000000000u},
            {3072u, 0xb5c4d29278dd6098u, 0xaa5dc725fb6f7a10u, 0x0000000000000000u, 0x0000000000000000u},
            {3840u, 0x0ec987e56f6384e9u, 0x3b668f59b3a74f8cu, 0x0000000000000000u, 0x0000000000000000u},
            {4096u, 0xbba6c77c0f03b06bu, 0xc7582948c04e560fu, 0xc7ce93b2fe6ea777u, 0x783a4d942d6fb315u},
            {5120u, 0x339ea6e027d690c5u, 0xc8af2b4a60bfe2b8u, 0x0000000000000000u, 0x0000000000000000u},
            {6144u, 0x5807be672655d94bu, 0x1178ccfe5a7b3c97u, 0x0000000000000000u, 0x0000000000000000u},
            {7680u, 0x80c3d4831c8a6debu, 0xdfc5b358abca5f5du, 0x0000000000000000u, 0x0000000000000000u},
            {8192u, 0x9b21d168842e3cbeu, 0xa3916c3a058ead31u, 0xc4458e1565c2ece1u, 0xf28d7e44d2d9ba2au},
            {10240u, 0x3fcc37edf31a750du, 0x3ab7983e9b49b0aau, 0x0000000000000000u, 0x0000000000000000u},
            {12288u, 0x122a6f469d98afbau, 0x50bc027a1523b8f1u, 0x0000000000000000u, 0x0000000000000000u},
            {15360u, 0xa47e2c00889bed0du, 0x0557763a58614c11u, 0x0000000000000000u, 0x0000000000000000u},
            {16384u, 0x4d115156f10afd72u, 0xce51cddba508138fu, 0xe44d8624514596c0u, 0x556184d6f3e81ff1u},
            {32768u, 0xd5701cdda1c3acc7u, 0x04438d2df919644eu, 0x21a5fbd100d64044u, 0x97a160b1de03b320u},
            {65536u, 0x2da79297e348c6b6u, 0xff1f4707f5f73e11u, 0x1da048aff058d96cu, 0xf929ff2dfa874bccu},
        };

    } // namespace window_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_WINDOW_FINGERPRINTS_H
