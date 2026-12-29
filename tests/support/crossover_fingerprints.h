/// @file crossover_fingerprints.h
/// @brief The crossover's pins (tests/test_crossover.cpp, ThePinsHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// when the stage was written (GCC 13, x86-64, contraction off), and a row moves only in a change
// that means to move the numbers. The battery prints every row as it runs (its
// "[ pin crossover ]" lines), in this form. Each is one run of the test's shape of that name, 1,024
// frames from reset with a new design after 300, which the moving form ramps to over 400: FNV-1a-64
// of every band of every channel it wrote, one sample word a step. The designs are tables of
// literal `g`, so no maths library is in a pin, and no value of a run is subnormal, so the bits do
// not ask whether the thread flushes them.

#ifndef CATENAE_TESTS_SUPPORT_CROSSOVER_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_CROSSOVER_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace crossover_fingerprints {

        /// One shape's pins.
        struct row {
            const char*   name;      ///< the shape: its order, its bands and its channels
            std::uint64_t steps_f32; ///< FNV-1a-64 of the static form's float output
            std::uint64_t steps_f64; ///< of its double output
            std::uint64_t ramps_f32; ///< of the moving form's float output
            std::uint64_t ramps_f64; ///< of its double output
        };

        inline constexpr row rows[] = {
            {"lr4_2_bands_1_ch", 0x12c742b3bf970488ull, 0xdd0e83ce06f6991full, 0xb3c138e0b5fa216cull,
             0x346dfe456a120ce6ull},
            {"lr4_3_bands_2_ch", 0x45041ae50c58752eull, 0x4ee95c9bc9ccb839ull, 0x3068688d582c8f34ull,
             0x68bda81726fd6c2cull},
            {"lr4_5_bands_1_ch", 0x9586b343ce437aacull, 0xe500f7146bc9c3ecull, 0xad8398ad885e7fdcull,
             0x02aebe7a11dbd49dull},
            {"lr4_8_bands_1_ch", 0x0eb39239f3374df3ull, 0xd59f18e328a51116ull, 0x2c79aa49e8435113ull,
             0x32d6c10fd0c204b0ull},
            {"lr4_16_bands_1_ch", 0x65d903eb0137ef74ull, 0x978c493e1332a1cbull, 0xf55b81c9d5f75970ull,
             0x86878b12924f0198ull},
            {"lr8_2_bands_1_ch", 0xc3b263d30ee7fd02ull, 0x14ca654cf2e00762ull, 0x5723792a64b147b2ull,
             0xb69ea9feb0d18cfdull},
            {"lr8_3_bands_2_ch", 0xea304ce77eaaa50aull, 0x8c6bfe99887431b4ull, 0x4d375a6b0501ae80ull,
             0x157da64dec0c6d07ull},
            {"lr8_5_bands_1_ch", 0xf90043296a67aa96ull, 0x3b161a3f1982bafaull, 0x19330c98f8108afaull,
             0x6122d86419545cccull},
            {"lr8_12_bands_1_ch", 0xc1919fb2e119806full, 0x0dfb28a189260bb2ull, 0x3111d54e1c76caf0ull,
             0xbbbfa897d8db1d45ull},
        };

    } // namespace crossover_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CROSSOVER_FINGERPRINTS_H
