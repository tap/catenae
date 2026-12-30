/// @file band_meter_fingerprints.h
/// @brief The band meter's pins (tests/test_band_meter.cpp, ThePinsHold).
//
// Copyright 2026 Timothy Place
//
// catenae's own (docs/contracts/conventions.md, "Pins"): recorded from the battery's own output
// when the analyzer was written (GCC 13, x86-64, contraction off), and a row moves only in a change
// that means to move the numbers. The battery prints every row as it runs (its
// "[ pin band meter ]" lines), in this form. Each is one run of the test's shape of that name, 1,024
// frames from reset and a result every 32, its coefficient 2^-7 and from frame 520 2^-8: FNV-1a-64 of
// every value of every result, one sample word a step. The bank's words are written by arithmetic
// alone, so no maths library is in a pin, and no value of a run is subnormal, so the bits do not ask
// whether the thread flushes them.

#ifndef CATENAE_TESTS_SUPPORT_BAND_METER_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_BAND_METER_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {

    namespace band_meter_fingerprints {

        /// One shape's pins.
        struct row {
            const char*   name; ///< the shape: its bands, its sections, its channels and what a level is of
            std::uint64_t f32;  ///< FNV-1a-64 of its float results
            std::uint64_t f64;  ///< of its double results
        };

        inline constexpr row rows[] = {
            {"1_bands_1_sections_1_ch_each", 0x1acea3991799696cull, 0x06e4ab4c430cab07ull},
            {"10_bands_1_sections_2_ch_each", 0x9bff0c56d16e41b3ull, 0x84034f6f32cb602eull},
            {"10_bands_1_sections_2_ch_summed", 0xbe44823e92fec228ull, 0x93f132f9f10ab580ull},
            {"31_bands_3_sections_1_ch_each", 0xcfca5bba0da3ce03ull, 0x10039332d25af689ull},
        };

    } // namespace band_meter_fingerprints

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_BAND_METER_FINGERPRINTS_H
