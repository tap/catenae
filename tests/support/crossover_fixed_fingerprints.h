/// @file crossover_fixed_fingerprints.h
/// @brief The crossover's pins in Q4.27 at orders 12 and 16 (tests/test_crossover_fixed_orders.cpp,
/// ItsPinsHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output when
// the orders were written (GCC 13, x86-64), and a row moves only in a change that means to move the
// numbers. The battery prints every row as it runs (its "[ pin crossover fixed ]" lines), in this form.
// Each is one run of the test's shape of that name, 1,024 frames from reset with a new design after 300,
// which the moving form ramps to over 400: FNV-1a-64 of every band of every channel it wrote, one sample a
// step. The designs are tables of literal words, so the runs are integers alone, from the noise on.

#ifndef CATENAE_TESTS_SUPPORT_CROSSOVER_FIXED_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_CROSSOVER_FIXED_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace crossover_fixed_fingerprints {

        /// One shape's pins.
        struct row {
            const char*   name;  ///< the shape: its order, its bands and its channels
            std::uint64_t steps; ///< FNV-1a-64 of the static form's output
            std::uint64_t ramps; ///< of the moving form's
        };

        inline constexpr row rows[] = {
            {"lr12_2_bands_1_ch", 0xe5e75f5bd0373c01ull, 0xb96c751a75c9ed99ull},
            {"lr16_2_bands_1_ch", 0x9bdf323a207dbf09ull, 0x3baf50f313c9a995ull},
            {"lr12_4_bands_2_ch", 0x7dcbcb3f5789e3b6ull, 0xc6261e7f61173fb5ull},
            {"lr12_7_bands_1_ch", 0xe420b90f18339aceull, 0x1e94447a775bdfd4ull},
            {"lr16_3_bands_2_ch", 0xbb6dadf422a4a098ull, 0x801e55d0b9cabc2full},
            {"lr16_4_bands_1_ch", 0xf23d2c3c7a6ca33bull, 0x6835bbae5068480dull},
            {"lr16_14_bands_1_ch", 0x8a5023d44a88fb2bull, 0x5a7979ff757d32baull},
        };

    } // namespace crossover_fixed_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CROSSOVER_FIXED_FINGERPRINTS_H
