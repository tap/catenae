/// @file filter_bank_fingerprints.h
/// @brief The filter bank's pins (tests/test_filter_bank.cpp, ThePinsHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// when the stage was written (GCC 13, x86-64, contraction off), and a row moves only in a change
// that means to move the numbers. The battery prints every row as it runs (its
// "[ pin filter bank ]" lines), in this form. Each is one run of the test's shape of that name, 1,024
// frames from reset with a new design after 300, which the moving form ramps to over 400: FNV-1a-64
// of every band of every channel it wrote, one sample word a step. The designs are tables of
// words written by arithmetic alone, so no maths library is in a pin, and no value of a run is
// subnormal, so the bits do not ask whether the thread flushes them.

#ifndef CATENAE_TESTS_SUPPORT_FILTER_BANK_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_FILTER_BANK_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace filter_bank_fingerprints {

        /// One shape's pins.
        struct row {
            const char*   name;      ///< the shape: its bands, its sections and its channels
            std::uint64_t steps_f32; ///< FNV-1a-64 of the static form's float output
            std::uint64_t steps_f64; ///< of its double output
            std::uint64_t ramps_f32; ///< of the moving form's float output
            std::uint64_t ramps_f64; ///< of its double output
        };

        inline constexpr row rows[] = {
            {"1_bands_1_sections_1_ch", 0x0fd21dcb5e85988bull, 0x2f17a3094b90c212ull, 0x3984da6e27605418ull,
             0x367419a53eb57ad9ull},
            {"10_bands_1_sections_2_ch", 0x906523db39651f33ull, 0x8fc390220067471bull, 0xcc82c4d5e28e617dull,
             0x417643334b41f3f3ull},
            {"2_bands_4_sections_1_ch", 0xe817375c875ad067ull, 0x3068e22362e6ee7bull, 0xe7869922edcf9b78ull,
             0xc78ad200bb93de63ull},
            {"31_bands_3_sections_1_ch", 0x2fcab8c6040ce81dull, 0x5c58a51a754fb3baull, 0x28f440b9be9a8444ull,
             0xc356f0e0144ac8deull},
            {"24_bands_2_sections_1_ch", 0xeb76f865219640ceull, 0x61a9d1c6cc76ca0aull, 0xe1cb88f86b748744ull,
             0x5056667bdeed5534ull},
        };

    } // namespace filter_bank_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_FILTER_BANK_FINGERPRINTS_H
