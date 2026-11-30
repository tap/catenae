/// @file test_rational_scipy.cpp
/// @brief rational's single stages against scipy (CAT-RESAMPLE-006): the reference independent
/// of both libraries, tests/support/rational_vectors.h.
// Copyright 2026 Timothy Place and the catenae contributors
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "rational_vectors.h"
#include "test_rational_reference.h"

namespace {

    namespace vectors = catenae_test::rational_vectors;

    /// The stage of `S` at `L`/`M` and `Profile`, mono, design divisor 1, from rest over the
    /// vectors' input in one call, held to scipy's output within `bound` of its peak.
    template <typename S, std::uint32_t L, std::uint32_t M, typename Profile, std::size_t N>
    void check(const float (&want)[N], double bound) {
        using stage                  = catenae::basic_rational<S, 1, catenae::ratio_t<L, M>, Profile>;
        constexpr std::size_t frames = sizeof vectors::input / sizeof vectors::input[0];
        const std::vector<S>  in(vectors::input, vectors::input + frames);
        const stage           s{};
        const auto            st = std::make_unique<typename stage::state>();
        catenae::no_workspace ws{};
        s.reset(*st);
        std::vector<S> out(stage::outputs_from_rest(frames));
        ASSERT_EQ(out.size(), N) << L << "/" << M;
        ASSERT_EQ(
            s.run(*st, ws, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size())), N);
        const double e = catenae_test::rational_reference::error_of_peak(out, want, N);
        EXPECT_LE(e, bound) << L << "/" << M << (sizeof(S) == 4u ? " in float" : " in double");
        std::printf("[ floor ] %" PRIu32 "/%" PRIu32 " in %s: within %.3g of the peak from scipy\n", L, M,
                    sizeof(S) == 4u ? "float" : "double", e);
    }

    /// The sixteen at economy and the pair by 2 at transparent, each within its bound.
    template <typename S>
    void check_all(const double (&b)[18]) {
        using catenae::economy;
        using catenae::transparent;
        check<S, 2, 1, economy>(vectors::up2, b[0]);
        check<S, 1, 2, economy>(vectors::down2, b[1]);
        check<S, 3, 1, economy>(vectors::up3, b[2]);
        check<S, 1, 3, economy>(vectors::down3, b[3]);
        check<S, 4, 1, economy>(vectors::up4, b[4]);
        check<S, 1, 4, economy>(vectors::down4, b[5]);
        check<S, 6, 1, economy>(vectors::up6, b[6]);
        check<S, 1, 6, economy>(vectors::down6, b[7]);
        check<S, 8, 1, economy>(vectors::up8, b[8]);
        check<S, 1, 8, economy>(vectors::down8, b[9]);
        check<S, 3, 2, economy>(vectors::ratio3over2, b[10]);
        check<S, 2, 3, economy>(vectors::ratio2over3, b[11]);
        check<S, 4, 3, economy>(vectors::ratio4over3, b[12]);
        check<S, 3, 4, economy>(vectors::ratio3over4, b[13]);
        check<S, 8, 3, economy>(vectors::ratio8over3, b[14]);
        check<S, 3, 8, economy>(vectors::ratio3over8, b[15]);
        check<S, 2, 1, transparent>(vectors::up2_transparent, b[16]);
        check<S, 1, 2, transparent>(vectors::down2_transparent, b[17]);
    }

    /// A named chain at economy, mono, from rest over the first `Frames` of the vectors' input in
    /// one call, held to scipy's stages in sequence within `bound` of its peak.
    template <typename S, template <typename, std::size_t, typename> class F, std::size_t Frames, std::size_t N>
    void check_chain(const char* name, const float (&want)[N], double bound) {
        using chain = F<S, 1, catenae::economy>;
        const std::vector<S> in(vectors::input, vectors::input + Frames);
        const chain          c{};
        const auto           m = std::make_unique<catenae::memory_of<chain>>();
        c.reset(m->state);
        std::vector<S> out(c.outputs_for(m->state, Frames));
        ASSERT_EQ(out.size(), N) << name;
        ASSERT_EQ(c.process(*m, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size())),
                  N);
        const double e = catenae_test::rational_reference::error_of_peak(out, want, N);
        EXPECT_LE(e, bound) << name << (sizeof(S) == 4u ? " in float" : " in double");
        std::printf("[ floor ] %s in %s: within %.3g of the peak from scipy\n", name,
                    sizeof(S) == 4u ? "float" : "double", e);
    }

    /// SampleRateTap's eight chain legs, each within its bound.
    template <typename S>
    void check_chains(const double (&b)[8]) {
        check_chain<S, catenae::basic_up2_up2, 96>("up2_up2", vectors::chain_up2_up2, b[0]);
        check_chain<S, catenae::basic_down3_down2, 480>("down3_down2", vectors::chain_down3_down2, b[1]);
        check_chain<S, catenae::basic_ratio3over4_down2, 480>("ratio3over4_down2", vectors::chain_ratio3over4_down2,
                                                              b[2]);
        check_chain<S, catenae::basic_up2_ratio4over3, 96>("up2_ratio4over3", vectors::chain_up2_ratio4over3, b[3]);
        check_chain<S, catenae::basic_up3_up4_up4, 96>("up3_up4_up4", vectors::chain_up3_up4_up4, b[4]);
        check_chain<S, catenae::basic_down4_down4_down3, 480>("down4_down4_down3", vectors::chain_down4_down4_down3,
                                                              b[5]);
        check_chain<S, catenae::basic_down4_down2, 480>("down4_down2", vectors::chain_down4_down2, b[6]);
        check_chain<S, catenae::basic_up2_up4, 96>("up2_up4", vectors::chain_up2_up4, b[7]);
    }

    // The floors as a fraction of the block's peak, measured on x86-64 (GCC 13, the battery's
    // contraction off) and pinned at twice, in the vectors' order.
    // Verifies CAT-RESAMPLE-006.
    TEST(rational_scipy, FloatIsScipysWithinItsFloor) {
        check_all<float>({1.9e-07, 1.4e-07, 2.8e-07, 3.1e-07, 1.8e-07, 1.9e-07, 2.7e-07, 2.3e-07, 1.8e-07, 2.9e-07,
                          2.8e-07, 2.2e-07, 1.8e-07, 2.4e-07, 1.9e-07, 1.5e-07, 2.5e-07, 2.6e-07});
    }

    // Verifies CAT-RESAMPLE-006.
    TEST(rational_scipy, DoubleIsScipysWithinItsFloor) {
        check_all<double>({8.6e-08, 6.4e-08, 9.1e-08, 7.5e-08, 8.6e-08, 7.5e-08, 8.7e-08, 7.1e-08, 8.6e-08, 7.8e-08,
                           9.1e-08, 8.8e-08, 8.6e-08, 6e-08, 8.7e-08, 7.1e-08, 7.2e-08, 6.3e-08});
    }

    // Verifies CAT-RATIONAL-CHAIN-003.
    TEST(rational_scipy, FloatChainsAreScipysWithinTheirFloors) {
        check_chains<float>({2.1e-07, 1.5e-07, 2e-07, 2.2e-07, 4.2e-07, 7e-08, 1.4e-07, 2.1e-07});
    }

    // Verifies CAT-RATIONAL-CHAIN-003.
    TEST(rational_scipy, DoubleChainsAreScipysWithinTheirFloors) {
        check_chains<double>({1.1e-07, 7.1e-08, 6.9e-08, 1.1e-07, 1.1e-07, 3.4e-08, 6.7e-08, 1.1e-07});
    }

} // namespace
