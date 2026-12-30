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
            const char*   name;        ///< the shape: its order, its bands and its channels
            std::uint64_t steps_f32;   ///< FNV-1a-64 of the static form's float output
            std::uint64_t steps_f64;   ///< of its double output
            std::uint64_t ramps_f32;   ///< of the moving form's float output
            std::uint64_t ramps_f64;   ///< of its double output
            std::uint64_t steps_q4_27; ///< of the static form's Q4.27 output
            std::uint64_t ramps_q4_27; ///< of the moving form's Q4.27 output
        };

        inline constexpr row rows[] = {
            {"lr4_2_bands_1_ch", 0x12c742b3bf970488ull, 0xdd0e83ce06f6991full, 0xb3c138e0b5fa216cull,
             0x346dfe456a120ce6ull, 0x3e11194b297d7195ull, 0x42f5f0b625fb0b3full},
            {"lr4_3_bands_2_ch", 0x45041ae50c58752eull, 0x4ee95c9bc9ccb839ull, 0x3068688d582c8f34ull,
             0x68bda81726fd6c2cull, 0x14da24706e71a9ffull, 0xbc4af69306df6838ull},
            {"lr4_5_bands_1_ch", 0x9586b343ce437aacull, 0xe500f7146bc9c3ecull, 0xad8398ad885e7fdcull,
             0x02aebe7a11dbd49dull, 0x0b6c6a108d08c995ull, 0x0da2cc9b8a20fc5full},
            {"lr4_8_bands_1_ch", 0x0eb39239f3374df3ull, 0xd59f18e328a51116ull, 0x2c79aa49e8435113ull,
             0x32d6c10fd0c204b0ull, 0x41cbfa74c4c0cf8bull, 0x72c77b6cff3930eaull},
            {"lr4_16_bands_1_ch", 0x65d903eb0137ef74ull, 0x978c493e1332a1cbull, 0xf55b81c9d5f75970ull,
             0x86878b12924f0198ull, 0xdfe461cbedd4c01full, 0xd6bcfaad84e242afull},
            {"lr8_2_bands_1_ch", 0xc3b263d30ee7fd02ull, 0x14ca654cf2e00762ull, 0x5723792a64b147b2ull,
             0xb69ea9feb0d18cfdull, 0x2041a60c65167d37ull, 0x97312e7b38bb122eull},
            {"lr8_3_bands_2_ch", 0xea304ce77eaaa50aull, 0x8c6bfe99887431b4ull, 0x4d375a6b0501ae80ull,
             0x157da64dec0c6d07ull, 0x9a86268891bc027cull, 0x8e76c96d1254c042ull},
            {"lr8_5_bands_1_ch", 0xf90043296a67aa96ull, 0x3b161a3f1982bafaull, 0x19330c98f8108afaull,
             0x6122d86419545cccull, 0xc5bf56950cd6c9e7ull, 0xb89da892b9d34d4aull},
            {"lr8_12_bands_1_ch", 0xc1919fb2e119806full, 0x0dfb28a189260bb2ull, 0x3111d54e1c76caf0ull,
             0xbbbfa897d8db1d45ull, 0x368ac267c444e2feull, 0x0b4d86d00b058b0bull},
        };

    } // namespace crossover_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CROSSOVER_FINGERPRINTS_H
