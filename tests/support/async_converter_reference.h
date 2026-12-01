/// @file async_converter_reference.h
/// @brief SampleRateTap's asynchronous converter at 4496888 in the scenario of
/// tests/test_async_quality.h: written by tools/reference/srt_async_quality.cpp, never edited by
/// hand.
// Copyright 2026 Timothy Place and the catenae contributors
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
