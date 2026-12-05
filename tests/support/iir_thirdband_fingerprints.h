/// @file iir_thirdband_fingerprints.h
/// @brief The recursive stage by 3, its pins (tests/test_iir_thirdband_reference.cpp).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// when the stage was written (GCC 13, glibc 2.39, x86-64, contraction off; the flushed column
// with the build's flush-to-zero on, the gradual one with -DCATENAE_FLUSH_TO_ZERO=off), and a row
// moves only in a change that means to move the numbers. The battery prints every row as it runs
// (its "[ pin ]" lines), in this form. Each row is the nonlinear stage at a profile relaxed to a
// design divisor, run from rest over the battery's reference input in one call and then over its
// tail of zeros in another: FNV-1a-64 of what both wrote in double, one sample word per step, and
// its latency and tail as the stage states them.

#ifndef CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {

    namespace iir_thirdband_fingerprints {

        /// One stage's pins.
        struct row {
            std::uint32_t up;          ///< L
            std::uint32_t down;        ///< M
            std::size_t   profile;     ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   divisor;     ///< the design divisor
            std::size_t   processed;   ///< the frames the run wrote
            std::size_t   frames;      ///< with the tail's, in double
            std::size_t   window_f32;  ///< tail_frames() in float
            std::size_t   window_f64;  ///< in double
            double        nominal;     ///< latency().nominal, in output frames
            double        deviation;   ///< latency().deviation
            std::uint64_t f64;         ///< FNV-1a-64 of its double output, the tail's included
            std::uint64_t f64_gradual; ///< the same with flush-to-zero off, IEEE's gradual underflow
        };

        /// Each profile, each divisor, up then down.
        constexpr row rows[32] = {
            {3, 1, 0, 1, 720, 29622, 1202, 9634, 0x1.f86412p+1, 0x1.33e2f6p+1, 0x2698ffa8d80f6c29u,
             0x3850af0e3340a71fu},
            {1, 3, 0, 1, 80, 9715, 3609, 28905, 0x1.5042b6p+0, 0x1.9a83f4p-1, 0x844ca5691894dbf3u, 0x2c58f3e21f7b8130u},
            {3, 1, 0, 2, 720, 14049, 556, 4443, 0x1.913798p+1, 0x1.37fa36p-2, 0x387a17736d38e3b3u, 0xaf55ca361ccb06d3u},
            {1, 3, 0, 2, 80, 4524, 1671, 13332, 0x1.0b7a66p+0, 0x1.9ff848p-4, 0x9006f22c42771586u, 0x01ffed9463a15196u},
            {3, 1, 0, 4, 720, 11760, 460, 3680, 0x1.48a0e8p+1, 0x1.c622fap-5, 0x6eec064fdba84128u, 0x960d524445fcf585u},
            {1, 3, 0, 4, 80, 3761, 1383, 11043, 0x1.b62bep-1, 0x1.2ec1fcp-6, 0x4b68a02479434521u, 0xc90182ed40fe425cu},
            {3, 1, 0, 8, 720, 6891, 258, 2057, 0x1.ff4444p+0, 0x1.788654p-7, 0xe38f9e2410c81c97u, 0x6693b69ecc4525b6u},
            {1, 3, 0, 8, 80, 2138, 777, 6174, 0x1.54d82ep-1, 0x1.f6086ep-9, 0x46be2dafb673a8d0u, 0xfe428b60b4a0848fu},
            {3, 1, 1, 1, 720, 46782, 1913, 15354, 0x1.116486p+2, 0x1.0426e6p+2, 0x233ac481a45cb4efu,
             0x709930c100db62cdu},
            {1, 3, 1, 1, 80, 15435, 5742, 46065, 0x1.6c860ap+0, 0x1.5ade88p+0, 0x690a7fabcff46f1fu,
             0xdc9e1166e6ccf138u},
            {3, 1, 1, 2, 720, 14337, 567, 4539, 0x1.8e88dp+1, 0x1.9589f6p-2, 0xa3647d45f7a4fc84u, 0xe5b30bd3cf19281du},
            {1, 3, 1, 2, 80, 4620, 1704, 13620, 0x1.09b08ap+0, 0x1.0e5bf8p-3, 0xe944481c5547dc6fu, 0xa7f07ecde239fcd2u},
            {3, 1, 1, 4, 720, 11814, 462, 3698, 0x1.48277cp+1, 0x1.2129fp-4, 0x04aa51e54d7d0d8au, 0x2a25aef51171cbf1u},
            {1, 3, 1, 4, 80, 3779, 1389, 11097, 0x1.b589fap-1, 0x1.818d4p-6, 0x7b739f8223b45eebu, 0xb725cd94a966242eu},
            {3, 1, 1, 8, 720, 6897, 258, 2059, 0x1.ff1236p+0, 0x1.dd49cp-7, 0xc47ed2865d0b7da3u, 0xc4403455b863a841u},
            {1, 3, 1, 8, 80, 2140, 777, 6180, 0x1.54b6cep-1, 0x1.3e312ap-8, 0xfada593fb03d5b63u, 0xb73d6f06bcd398d6u},
            {3, 1, 2, 1, 720, 54684, 2240, 17988, 0x1.290cfep+2, 0x1.7865d2p+2, 0x84e48825071845c2u,
             0x92a4dbfdf93a6111u},
            {1, 3, 2, 1, 80, 18069, 6723, 53967, 0x1.8c1152p+0, 0x1.f5dd16p+0, 0xcef44ceeeead0a9fu,
             0xbffa205e49c2813du},
            {3, 1, 2, 2, 720, 14502, 574, 4594, 0x1.8cfe64p+1, 0x1.caaba6p-2, 0x74094d6f4704ff8au, 0x3ba46cd07eb5a17eu},
            {1, 3, 2, 2, 80, 4675, 1725, 13785, 0x1.08a998p+0, 0x1.31c7c4p-3, 0x136b72577fbba594u, 0xfef7f53356e66493u},
            {3, 1, 2, 4, 720, 13425, 530, 4235, 0x1.976902p+1, 0x1.9d94f8p-4, 0x9bdbe45adf412f4au, 0xc02aceddfb07b215u},
            {1, 3, 2, 4, 80, 4316, 1593, 12708, 0x1.0f9b58p+0, 0x1.13b8a6p-5, 0x1613a8a7c4c794dfu, 0xe3f690cdef532737u},
            {3, 1, 2, 8, 720, 6900, 258, 2060, 0x1.fef6fp+0, 0x1.0a1fccp-6, 0x4e54a92d9f88c7c3u, 0x8ad68dc125d95e85u},
            {1, 3, 2, 8, 80, 2141, 777, 6183, 0x1.54a4ap-1, 0x1.62d51p-8, 0xe981f6722478fa56u, 0xe385d4d8932a88deu},
            {3, 1, 3, 1, 720, 129942, 5360, 43074, 0x1.d83418p+2, 0x1.91232ap+3, 0xe9068fa20a9426e4u,
             0x3b6ce52f9421ca49u},
            {1, 3, 3, 1, 80, 43155, 16083, 129225, 0x1.3acd64p+1, 0x1.0b6cc6p+2, 0x34bbceb1088494d9u,
             0x701466736bd1a746u},
            {3, 1, 3, 2, 720, 32532, 1324, 10604, 0x1.5dd464p+2, 0x1.bf8e78p-1, 0x0aa30da1803b2a17u,
             0x4ec201fdaa3866f1u},
            {1, 3, 3, 2, 80, 10685, 3975, 31815, 0x1.d27086p+0, 0x1.2a5efap-2, 0x35aa66396691ce73u,
             0xc2fa07dd15308617u},
            {3, 1, 3, 4, 720, 21096, 849, 6792, 0x1.196024p+2, 0x1.39e4f6p-3, 0xbe24e61dd4bec73au, 0x83e33935c07f1723u},
            {1, 3, 3, 4, 80, 6873, 2550, 20379, 0x1.772adcp+0, 0x1.a2869cp-5, 0x5f8bc1f9bd1734ddu, 0xea5a7c2e468736f5u},
            {3, 1, 3, 8, 720, 13200, 520, 4160, 0x1.99bad8p+1, 0x1.bfcd5p-6, 0xaabc72a0ac195830u, 0x89234662eb0a6368u},
            {1, 3, 3, 8, 80, 4241, 1563, 12483, 0x1.11273ap+0, 0x1.2a88ep-7, 0x96eca22a7d5c139du, 0x133cd56904c810f3u},
        };

    } // namespace iir_thirdband_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_IIR_THIRDBAND_FINGERPRINTS_H
