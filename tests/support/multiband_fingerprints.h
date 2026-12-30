/// @file multiband_fingerprints.h
/// @brief The multiband's pins (tests/test_multiband.cpp, ThePinsHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// when the multiband was written (GCC 13, x86-64, contraction off), and a row moves only in a change
// that means to move the numbers. The battery prints every row as it runs (its
// "[ pin multiband ]" lines), in this form. Each is one run of three stereo bands of order 4, a gain
// in the lowest, a gain and a shaper x / (1 + |x|) in the middle one and a delay of 5 frames in the
// highest, 1,024 frames from reset with new designs after 300, the crossover's, which the moving form
// ramps to over 400, and the lowest band's: FNV-1a-64 of the output, one sample word a step. The
// crossover's designs are tables of literal `g`, so no maths library is in a pin.

#ifndef CATENAE_TESTS_SUPPORT_MULTIBAND_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_MULTIBAND_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace multiband_fingerprints {

        /// One form's pins.
        struct row {
            const char*   name;  ///< the crossover's form
            std::uint64_t f32;   ///< FNV-1a-64 of the float output
            std::uint64_t f64;   ///< of the double output
            std::uint64_t q4_27; ///< of the Q4.27 output
        };

        inline constexpr row rows[] = {
            {"steps", 0xa37c2ac9f2f802ceull, 0x7809fc4113805f06ull, 0xd9be7cb585f0bb21ull},
            {"ramps", 0x6b4506f846f78023ull, 0x41d7b995d5ec19d7ull, 0x5b0761d345edcf4full},
        };

    } // namespace multiband_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_MULTIBAND_FINGERPRINTS_H
