/// @file fft_engines.h
/// @brief Which of the build's FFT formats run the own engines, and a constant plan's transforms
/// through the scratch this build's engine takes, for the batteries' references.
// Copyright 2026 Timothy Place and the catenae contributors
//
// tests/test_fft.cpp and tests/test_fft_fixed.cpp pin the own engines' bits, tables and lengths
// (CAT-FFT-001 to -010); on a build whose option gives a format to CMSIS-DSP or vDSP (D28, PLAN.md
// section 7.2) they run only the formats left to the own engines, and tests/test_fft_backend.cpp
// holds the others to the same contract against the own double engine. Preprocessor values, since
// a typed suite's list of formats is written before any constant can choose it.
//
// The stages' batteries compute what a stage should write with the plan the stage uses; forward
// and inverse here give that plan the scratch fft_scratch_size<S>(N) names, none where it is zero,
// so a reference is the stage's arithmetic on every engine.
#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_FFT_ENGINES_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_FFT_ENGINES_H

#include <array>
#include <cstddef>

#include "catenae/config.h"
#include "catenae/fft.h"

#define CATENAE_TEST_OWN_FFT_F32 (CATENAE_FFT_F32 == CATENAE_FFT_OWN)
#define CATENAE_TEST_OWN_FFT_F64 (CATENAE_FFT_F64 == CATENAE_FFT_OWN)
#define CATENAE_TEST_OWN_FFT_Q15 (CATENAE_FFT_Q15 == CATENAE_FFT_OWN)
#define CATENAE_TEST_OWN_FFT_Q31 (CATENAE_FFT_Q31 == CATENAE_FFT_OWN)

namespace catenae_test {

    /// The constant plan of length N's forward of `frame`, an array of N/2 + 1 bins, through
    /// scratch of its own where this build's engine takes it.
    template <typename S, std::size_t N, typename Frame>
    void fft_forward(Frame& frame) noexcept {
        constexpr auto        plan = catenae::fft_plan<S>::template of<N>();
        constexpr std::size_t size = catenae::fft_scratch_size<S>(N);
        if constexpr (size > 0u) {
            std::array<typename catenae::fft_plan<S>::scratch_type, size> scratch{};
            plan.forward(frame, scratch);
        }
        else {
            plan.forward(frame);
        }
    }

    /// The constant plan of length N's inverse of `frame`, as fft_forward. @return its exponent.
    template <typename S, std::size_t N, typename Frame>
    int fft_inverse(Frame& frame) noexcept {
        constexpr auto        plan = catenae::fft_plan<S>::template of<N>();
        constexpr std::size_t size = catenae::fft_scratch_size<S>(N);
        if constexpr (size > 0u) {
            std::array<typename catenae::fft_plan<S>::scratch_type, size> scratch{};
            return plan.inverse(frame, scratch);
        }
        else {
            return plan.inverse(frame);
        }
    }

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_FFT_ENGINES_H
