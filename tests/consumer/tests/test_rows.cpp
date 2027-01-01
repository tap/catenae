/// @file test_rows.cpp
/// @brief A filter of catenae's made from the outside library's own formula.
//
// Copyright 2026 Timothy Place
//
// What a library built on catenae does for a shape the cookbook does not have: it works out its own
// sections, and catenae's design of them states the latency, the tails and the residue a chain asks for.

#include <array>
#include <cstddef>

#include <gtest/gtest.h>

#include "catenae/biquad.h"
#include "catenae/biquad_rows.h"
#include "catenae/chain.h"
#include "catenae/response.h"
#include "catenae/svf.h"
#include "catenae/svf_rows.h"
#include "outside/trim.h"

OUTSIDE_BEGIN_NAMESPACE


/// A one-pole low-pass of the library's own: the pole at `pole`, its gain at DC 1.
constexpr catenae::biquad_rows<1> smoother_rows(double pole) noexcept {
    return catenae::biquad_rows<1>{}.with_rows({{{1.0 - pole, 0.0, 0.0, -pole, 0.0}}});
}


/// A band-pass of the library's own in the state-variable form, its peak 1 whatever its damping.
constexpr catenae::svf_rows<float, 1> resonator_rows(float g, float k) noexcept {
    return catenae::svf_rows<float, 1>{}
        .with_rows({{{g, k, 0.0f, k, 0.0f}}})
        .with_band(catenae::latency_band::passband);
}


OUTSIDE_END_NAMESPACE


namespace {

    // @relation(CAT-OUTSIDE-006, CAT-BIQUAD-ROWS-009, scope=function)
    TEST(outside_rows, ASmootherOfItsOwnRunsInAChain) {
        const auto smoother = catenae::biquad<float, 1, 1>::from_rows(outside::smoother_rows(0.9));
        ASSERT_TRUE(smoother.has_value());
        EXPECT_NEAR(smoother->latency().nominal, 9.0f, 1e-3f); // p / (1 - p) frames at DC
        const auto                          strip = *smoother | outside::trim<1>(32);
        typename decltype(strip)::state     state{};
        typename decltype(strip)::workspace workspace{};
        strip.reset(state);
        std::array<float, 64> in{};
        std::array<float, 64> out{};
        in.fill(1.0f);
        strip.process(state, workspace, in, out);
        EXPECT_NEAR(out.back(), 0.5f, 1e-3f);
        EXPECT_GE(strip.tail_frames(), smoother->tail_frames());
        EXPECT_FALSE((catenae::biquad<float, 1, 1>::from_rows(outside::smoother_rows(1.0)).has_value()));
    }

    // @relation(CAT-OUTSIDE-006, CAT-SVF-ROWS-009, scope=function)
    TEST(outside_rows, AResonatorOfItsOwnIsReadBack) {
        const auto resonator = catenae::svf<float, 1, 1>::from_rows(outside::resonator_rows(0.1f, 0.2f));
        ASSERT_TRUE(resonator.has_value());
        const catenae::complex<float> low = catenae::response_at(resonator->design(), 0.0f);
        EXPECT_LT(low.re * low.re + low.im * low.im, 1e-12f);
        EXPECT_GT(resonator->tail_frames(), 100U);
    }

} // namespace
