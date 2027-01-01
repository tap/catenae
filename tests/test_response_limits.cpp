/// @file test_response_limits.cpp
/// @brief What a reading of a design leaves out (include/catenae/response.h): the curve the spec
/// asks for, and what the stage's rounding does.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdio>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/response.h"
#include "response_support.h"

namespace {

    using catenae::biquad;
    using catenae::biquad_design;
    using catenae::biquad_response;
    using catenae::biquad_spec;
    using catenae::complex;
    using catenae::q31;
    using catenae::response_at;
    using response_support::decibels;
    using response_support::measured_at;
    using response_support::wide;

    template <typename R>
    double level_of(const complex<R>& h) {
        return decibels(static_cast<wide>(std::hypot(static_cast<double>(h.re), static_cast<double>(h.im))));
    }

    // At an ordinary corner a design's reading is what its stage's output shows, in float, double and
    // q31: a peaking filter of +6 dB at 0.05 of the rate.
    // @relation(CAT-RESPONSE-001, scope=function)
    TEST(response_limits, AtAnOrdinaryCornerTheReadingIsTheStages) {
        const biquad_spec spec = {biquad_response::peaking, 0.05, 2.0, 6.0};
        const auto        f32  = biquad<float, 1, 1>::from_spec(spec);
        const auto        f64  = biquad<double, 1, 1>::from_spec(spec);
        const auto        word = biquad<q31, 1, 1>::from_spec(spec);
        ASSERT_TRUE(f32.has_value() && f64.has_value() && word.has_value());
        for (const double f : {0.01, 0.05, 0.13}) {
            EXPECT_NEAR(level_of(response_at(f32->design(), f)),
                        decibels(std::abs(measured_at<float>(*f32, f, 1.0, 4096).h)), 1e-4);
            EXPECT_NEAR(level_of(response_at(f64->design(), f)),
                        decibels(std::abs(measured_at<double>(*f64, f, 1.0, 4096).h)), 1e-9);
            EXPECT_NEAR(level_of(response_at(word->design(), f)),
                        decibels(std::abs(measured_at<q31>(*word, f, 0.25, 4096).h)), 1e-4);
            EXPECT_NEAR(catenae::group_delay_at(f64->design(), f),
                        static_cast<double>(measured_at<double>(*f64, f, 1.0, 4096).delay), 1e-6);
        }
    }

#if !defined(CATENAE_TEST_EMULATED)
    // A limit, and the host's alone: the impulses are 2^20 frames long. A float peaking filter of
    // +12 dB and Q 10 at 20 Hz of 192 kHz reads 4.22 dB at its centre, where the spec asks for 12 and
    // the stage gives what its signal's level has it round to. In double the three agree.
    // @relation(CAT-RESPONSE-021, scope=function)
    TEST(response_limits, AReadingIsNeitherTheSpecsCurveNorTheStagesOutput) {
        constexpr double      f      = 20.0 / 192000.0;
        constexpr std::size_t frames = std::size_t{1} << 20U;
        const biquad_spec     spec   = {biquad_response::peaking, f, 10.0, 12.0};
        const auto            brief  = biquad<float, 1, 1>::from_spec(spec);
        const auto            exact  = biquad<double, 1, 1>::from_spec(spec);
        ASSERT_TRUE(brief.has_value() && exact.has_value());
        const double read  = level_of(response_at(brief->design(), f));
        const double loud  = decibels(std::abs(measured_at<float>(*brief, f, 1.0, frames).h));
        const double quiet = decibels(std::abs(measured_at<float>(*brief, f, 1e-3, frames).h));
        const double whole = level_of(response_at(exact->design(), f));
        const double run   = decibels(std::abs(measured_at<double>(*exact, f, 1.0, frames).h));
        std::printf(
            "a float peaking filter of +12 dB at 20 Hz of 192 kHz: read %.2f dB, its stage %.2f from an impulse "
            "of 1 and %.2f from one of 0.001; in double read %.3f, its stage %.3f\n",
            read, loud, quiet, whole, run);
        EXPECT_NEAR(read, 4.22, 0.01);
        EXPECT_GT(loud - read, 4.0);
        EXPECT_GT(loud - quiet, 3.0);
        EXPECT_NEAR(whole, 12.0, 1e-3);
        EXPECT_NEAR(run, whole, 1e-2);
    }
#endif

} // namespace
