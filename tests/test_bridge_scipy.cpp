/// @file test_bridge_scipy.cpp
/// @brief bridge against scipy (CAT-BRIDGE-006): the reference independent of both libraries,
/// tests/support/bridge_vectors.h.
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "bridge_vectors.h"
#include "catenae/bridge.h"
#include "catenae/profile.h"
#include "test_rational_reference.h"

namespace {

    namespace vectors = catenae_test::bridge_vectors;

    /// bridge of `S` at `Ratio` and `Profile`, mono, from rest over the vectors' input in one call,
    /// held to scipy's output within `bound` of its peak.
    template <typename S, typename Ratio, typename Profile, std::size_t N>
    void check(const float (&want)[N], double bound) {
        using stage                  = catenae::bridge<S, 1, Ratio, Profile>;
        constexpr std::size_t frames = sizeof vectors::input / sizeof vectors::input[0];
        const std::vector<S>  in(vectors::input, vectors::input + frames);
        const stage           s{};
        const auto            st = std::make_unique<typename stage::state>();
        catenae::no_workspace ws{};
        s.reset(*st);
        std::vector<S> out(stage::outputs_from_rest(frames));
        ASSERT_EQ(out.size(), N) << Ratio::up << "/" << Ratio::down;
        ASSERT_EQ(
            s.run(*st, ws, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size())), N);
        const double e = catenae_test::rational_reference::error_of_peak(out, want, N);
        EXPECT_LE(e, bound) << Ratio::up << "/" << Ratio::down << (sizeof(S) == 4u ? " in float" : " in double");
        std::printf("[ floor ] %" PRIu32 "/%" PRIu32 " in %s: within %.3g of the peak from scipy\n", Ratio::up,
                    Ratio::down, sizeof(S) == 4u ? "float" : "double", e);
    }

    /// Both directions at the four profiles, each within its bound: up, then down, by profile.
    template <typename S>
    void check_all(const double (&b)[8]) {
        using up   = catenae::ratio_t<160, 147>;
        using down = catenae::ratio_t<147, 160>;
        check<S, up, catenae::super_economy>(vectors::up_super_economy, b[0]);
        check<S, up, catenae::economy>(vectors::up_economy, b[1]);
        check<S, up, catenae::balanced>(vectors::up_balanced, b[2]);
        check<S, up, catenae::transparent>(vectors::up_transparent, b[3]);
        check<S, down, catenae::super_economy>(vectors::down_super_economy, b[4]);
        check<S, down, catenae::economy>(vectors::down_economy, b[5]);
        check<S, down, catenae::balanced>(vectors::down_balanced, b[6]);
        check<S, down, catenae::transparent>(vectors::down_transparent, b[7]);
    }

    // The floors against scipy's float32 output, a fraction of its peak, measured on x86-64 (GCC 13, the battery's
    // contraction off) and pinned at twice.
    // @relation(CAT-BRIDGE-006, scope=function)
    TEST(bridge_scipy, BothDirectionsAreScipysInDouble) {
        check_all<double>({7.5e-08, 8.8e-08, 8.5e-08, 8.5e-08, 9.9e-08, 9e-08, 8.6e-08, 9.6e-08});
    }

    // @relation(CAT-BRIDGE-006, scope=function)
    TEST(bridge_scipy, BothDirectionsAreScipysInFloat) {
        check_all<float>({2.6e-07, 3.9e-07, 3.5e-07, 3.5e-07, 2.6e-07, 2.8e-07, 2.6e-07, 3.9e-07});
    }

} // namespace
