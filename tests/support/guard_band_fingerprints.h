/// @file guard_band_fingerprints.h
/// @brief The guard band filter at its six named settings, its pins
/// (tests/test_guard_band_reference.cpp).
//
// Copyright 2026 Timothy Place
//
// First recorded from SampleRateTap at 4496888 with DspTap at 4b30a02, by a generator built out of
// tree (GCC 13, glibc 2.39, x86-64, contraction off, flush-to-zero on), and from those commits
// again, identical, on 2026-12-03. catenae's own since (docs/contracts/conventions.md, "Pins"):
// a row moves only in a change that means to move the numbers. Each row is the guard
// band filter in one form at one of the six named settings (super_economy behind the nonlinear
// half-band, then behind the others; economy; balanced; transparent behind the nonlinear
// half-band, then behind the others), run from rest over the reference input's 240 frames in one
// call of process(), then flushed: FNV-1a-64 of what both wrote in double, Q15 and Q31, and its
// latency and tail as recorded.

#ifndef CATENAE_TESTS_SUPPORT_GUARD_BAND_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_GUARD_BAND_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace guard_band_fingerprints {

        /// One setting's pins.
        struct row {
            int           form;        ///< 0 the Chebyshev II, 1 the FIR
            std::size_t   setting;     ///< 0 to 5, as the file comment orders them
            std::size_t   window_f32;  ///< window_frames() in float
            std::size_t   window_f64;  ///< in double
            std::size_t   window_q15;  ///< in Q15
            std::size_t   window_q31;  ///< in Q31
            double        nominal;     ///< the Chebyshev's nominal latency; 0 for the FIR, whose is exact
            double        deviation;   ///< its deviation; 0 for the FIR
            std::uint64_t f64;         ///< FNV-1a-64 of its double output, the flush's included
            std::uint64_t f64_gradual; ///< the same with flush-to-zero off, IEEE's gradual underflow
            std::uint64_t q15;         ///< of its Q15 output
            std::uint64_t q31;         ///< of its Q31 output
        };

        /// The Chebyshev II at the six settings, then the FIR.
        constexpr row rows[12] = {
            {0, 0, 1032, 8286, 420, 828, 0x1.f4fb2d07559ap-2, 0x1.d7fb0c8371154p+0, 0xc0e3a475fb949f8eu,
             0xa597151113e684cdu, 0x312c795d4ce6d442u, 0xf705494109d6bdf9u},
            {0, 1, 1368, 10991, 594, 1172, 0x1.7dfc42c4a22f5p-1, 0x1.af8f10d992cdfp+1, 0x543ffc339d542280u,
             0x7d6f6dd70c8e954eu, 0x5081ee18855af3a1u, 0x6eb2c1d2291284a9u},
            {0, 2, 1789, 14375, 790, 1564, 0x1.120d1b1013954p-1, 0x1.207f67c063cfcp+2, 0x22d0ffe064447b36u,
             0xd90f3d4fb9e4c42cu, 0xfe0f02b56bd80372u, 0xb41078a8fd1cbde6u},
            {0, 3, 2132, 17141, 946, 1878, 0x1.c12d9c907ce3dp-2, 0x1.5ad242c74c103p+2, 0x2d20c3bc021deb50u,
             0xe706b414d0af7c02u, 0xa80f35783f8df0c3u, 0xd2c2a1aaf0e93d6du},
            {0, 4, 2402, 19315, 1072, 2130, 0x1.86a0479f7abb5p-2, 0x1.b05e5d910054bp+2, 0x8d44541a1147faf2u,
             0x07d88fc819a0f328u, 0x1d44afeb2de0e230u, 0x5dd24a3e5e01c8a7u},
            {0, 5, 3564, 28660, 1750, 3480, 0x1.462716dfa5f7ep-1, 0x1.c2445298ff21cp+3, 0x612f16cc5e0734abu,
             0xe0a0c4daf20a9f65u, 0x3a6844d1875afe8fu, 0x23a617cc7c83fd69u},
            {1, 0, 29, 29, 31, 29, 0x0p+0, 0x0p+0, 0x14e0b84e6bdf6861u, 0x14e0b84e6bdf6861u, 0x22afa74dd33d4d96u,
             0x60fa8a8d0d017467u},
            {1, 1, 37, 37, 39, 37, 0x0p+0, 0x0p+0, 0x48634aa95e81afc8u, 0x48634aa95e81afc8u, 0xd3490e595efa8d18u,
             0x2f427aece4d66456u},
            {1, 2, 49, 49, 49, 49, 0x0p+0, 0x0p+0, 0x91a62fb3c2c9fdd9u, 0x91a62fb3c2c9fdd9u, 0xa86a2ac66b10e6c2u,
             0x88871994d3efe0c9u},
            {1, 3, 57, 57, 59, 57, 0x0p+0, 0x0p+0, 0x49b943c5a6550042u, 0x49b943c5a6550042u, 0x90fa5fb686376ba4u,
             0x4aabb5fbdb628c03u},
            {1, 4, 71, 71, 71, 71, 0x0p+0, 0x0p+0, 0xe07ad672a667fc95u, 0xe07ad672a667fc95u, 0x1c4145457837ba33u,
             0x811627cad343de05u},
            {1, 5, 101, 101, 101, 101, 0x0p+0, 0x0p+0, 0x79a2fb620c4b5544u, 0x79a2fb620c4b5544u, 0x7825af8371212c4au,
             0xaeec861e5e135915u},
        };

    } // namespace guard_band_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_GUARD_BAND_FINGERPRINTS_H
