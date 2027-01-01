/// @file test_response.cpp
/// @brief A design of catenae's read at a frequency by the outside library.
//
// Copyright 2026 Timothy Place
//
// The library reads what its own strip does, a filter and a level, through the public header alone.
// A reading takes catenae's own types alone, so none of its calls could find a function of this
// library's, and these tests say nothing of CAT-OUTSIDE-006.

#include <array>
#include <cmath>
#include <limits>

#include <gtest/gtest.h>

#include "catenae/biquad_design.h"
#include "catenae/gain.h"
#include "catenae/response.h"
#include "catenae/svf_controlled_design.h"
#include "outside/trim.h"

OUTSIDE_BEGIN_NAMESPACE


/// What the library draws: a strip's gain at a frequency, and how late it is there.
struct curve_point {
    float gain;
    float delay;
};


/// A high-pass and a level, read one after the other.
template <typename Filter>
curve_point strip_at(const Filter& filter, const catenae::gain_design<float>& level, float frequency) noexcept {
    const catenae::complex<float> h =
        catenae::in_series(catenae::response_at(filter, frequency), catenae::response_at(level, frequency));
    return {std::hypot(h.re, h.im),
            catenae::group_delay_at(filter, frequency) + catenae::group_delay_at(level, frequency)};
}


OUTSIDE_END_NAMESPACE


namespace {

    // A design is read through response.h by a library whose own names are the reader's.
    // @relation(CAT-RESPONSE-011, scope=function)
    TEST(outside_response, AStripIsReadFromItsDesigns) {
        const auto cut = catenae::biquad_design<float, 1>::from_spec(
            catenae::biquad_spec{}.with_response(catenae::biquad_response::highpass).with_frequency(0.01));
        ASSERT_TRUE(cut.has_value());
        const catenae::gain_design<float> half{0.5f, 0};
        EXPECT_NEAR(outside::strip_at(*cut, half, 0.4f).gain, 0.5f, 1e-4f);
        EXPECT_NEAR(outside::strip_at(*cut, half, 0.01f).gain, 0.35355f, 1e-3f);
        EXPECT_LT(outside::strip_at(*cut, half, 0.0f).gain, 1e-6f);
        EXPECT_TRUE(std::isnan(outside::strip_at(*cut, half, std::numeric_limits<float>::infinity()).delay));
    }

    // And a controlled filter's at a control.
    // @relation(CAT-RESPONSE-012, scope=function)
    TEST(outside_response, AControlledDesignIsReadAtAControl) {
        const auto moving = catenae::svf_controlled_design<float, 1>::from_spec(
            catenae::svf_spec<float>{}.with_frequency(0.02f), catenae::svf_control_range<float>{0.01f, 0.2f});
        ASSERT_TRUE(moving.has_value());
        const catenae::complex<float> low  = catenae::response_at(*moving, catenae::at_control(0.04f), 0.1f);
        const catenae::complex<float> high = catenae::response_at(*moving, catenae::at_control(0.4f), 0.1f);
        EXPECT_LT(std::hypot(low.re, low.im), 0.1f);
        EXPECT_GT(std::hypot(high.re, high.im), 0.9f);
    }

} // namespace
