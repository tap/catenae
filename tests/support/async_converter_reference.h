/// @file async_converter_reference.h
/// @brief The asynchronous converter's reference in the scenario of tests/test_async_quality.h:
/// each profile's SNR and final estimate, a floor the battery holds the junction to
/// (CAT-ASYNC-006).
//
// Copyright 2026 Timothy Place
//
// Recorded from SampleRateTap's converter at 4496888 with DspTap at 4b30a02 in that scenario, by a
// program built out of tree (GCC 13, glibc 2.39, x86-64), and from those commits again, identical,
// on 2026-12-03. catenae's own since (docs/contracts/conventions.md, "Pins").

#ifndef CATENAE_TESTS_SUPPORT_ASYNC_CONVERTER_REFERENCE_H
#define CATENAE_TESTS_SUPPORT_ASYNC_CONVERTER_REFERENCE_H

namespace catenae_test {

    namespace async_reference {

        /// One profile's converter: its SNR in dB and its estimate at the end, in ppm.
        struct converter_row {
            double float_snr_db;
            double q15_snr_db;
            double q31_snr_db;
            double float_ppm;
        };

        /// fast, balanced, program, transparent.
        inline constexpr converter_row k_converters[4] = {
            {111.06, 78.23, 111.06, 200.003}, // fast
            {135.34, 76.08, 135.57, 200.003}, // balanced
            {132.43, 77.77, 132.58, 200.003}, // program
            {135.64, 76.29, 135.89, 200.003}, // transparent
        };

    } // namespace async_reference

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_ASYNC_CONVERTER_REFERENCE_H
