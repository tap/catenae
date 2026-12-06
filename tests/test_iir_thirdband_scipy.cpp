/// @file test_iir_thirdband_scipy.cpp
/// @brief The recursive third-bands against scipy (CAT-IIR-THIRDBAND-005): the reference
/// independent of the library's own arithmetic, tests/support/iir_thirdband_vectors.h.
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/iir_thirdband.h"
#include "iir_thirdband_vectors.h"
#include "test_rational_reference.h"

namespace {

    namespace vectors = catenae_test::iir_thirdband_vectors;
    using catenae::iir_phase;
    using catenae_test::rational_reference::error_of_peak;

    /// A stage of one channel from rest over `count` frames of an input in Q15, as S: k / 32768.
    template <typename Stage, typename S, std::size_t N>
    std::vector<S> run(const std::int16_t (&k)[N], std::size_t count) {
        std::vector<S> in(count);
        for (std::size_t i = 0; i < count; ++i) {
            in[i] = static_cast<S>(static_cast<double>(k[i]) / 32768.0);
        }
        const Stage           s{};
        const auto            st = std::make_unique<typename Stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(s, *st);
        std::vector<S>    out(Stage::outputs_for(*st, count));
        const std::size_t made =
            s.run(*st, ws, catenae::span<const S>(in.data(), in.size()), catenae::span<S>(out.data(), out.size()));
        EXPECT_EQ(made, out.size());
        return out;
    }

    const vectors::thirdband_case* find(iir_phase phase, bool down, std::size_t profile, std::uint32_t divisor) {
        for (const vectors::thirdband_case& c : vectors::thirdbands) {
            if (c.phase == (phase == iir_phase::nonlinear ? 0 : 1) && c.down == (down ? 1 : 0) && c.profile == profile
                && c.divisor == divisor) {
                return &c;
            }
        }
        return nullptr;
    }

    struct worst {
        double f32 = 0.0;
        double f64 = 0.0;
    };

    /// One third-band, float and double, held to scipy's direct form; its latency to scipy's group
    /// delay.
    template <typename Profile, std::uint32_t Divisor, bool Down, iir_phase Phase>
    void check(std::size_t profile, double f32_bound, double f64_bound, worst& w) {
        const vectors::thirdband_case* c = find(Phase, Down, profile, Divisor);
        ASSERT_NE(c, nullptr);
        using ratio                      = catenae::ratio_t<Down ? 1 : 3, Down ? 3 : 1>;
        using d_stage                    = catenae::iir_thirdband<double, 1, ratio, Profile, Divisor, Phase>;
        using f_stage                    = catenae::iir_thirdband<float, 1, ratio, Profile, Divisor, Phase>;
        const std::size_t         frames = Down ? sizeof vectors::input / sizeof vectors::input[0] : c->frames / 3;
        const std::vector<double> d      = run<d_stage, double>(vectors::input, frames);
        const std::vector<float>  f      = run<f_stage, float>(vectors::input, frames);
        ASSERT_EQ(d.size(), c->frames);
        ASSERT_EQ(f.size(), c->frames);
        const double ed = error_of_peak(d, c->expected, c->frames);
        const double ef = error_of_peak(f, c->expected, c->frames);
        EXPECT_LE(ed, f64_bound) << (Down ? "down" : "up") << " d" << Divisor << " in double";
        EXPECT_LE(ef, f32_bound) << (Down ? "down" : "up") << " d" << Divisor << " in float";
        w.f64 = ed > w.f64 ? ed : w.f64;
        w.f32 = ef > w.f32 ? ef : w.f32;
        // Nonlinear: the nominal is the delay at DC, its deviation the stray from it, which the
        // passband's edge reaches. Near-linear: the nominal is path 0's delay, and the delay at DC
        // and at the edge are within the deviation of it.
        const catenae::stage_latency l       = d_stage{}.latency();
        const auto                   nominal = static_cast<double>(l.nominal);
        const double                 within  = static_cast<double>(l.deviation) + 1e-5;
        if constexpr (Phase == iir_phase::nonlinear) {
            EXPECT_NEAR(nominal, c->gd_dc, 1e-5) << (Down ? "down" : "up") << " d" << Divisor;
            EXPECT_GE(within, std::fabs(c->gd_edge - c->gd_dc)) << (Down ? "down" : "up") << " d" << Divisor;
        }
        else {
            EXPECT_GE(within, std::fabs(c->gd_dc - nominal)) << (Down ? "down" : "up") << " d" << Divisor;
            EXPECT_GE(within, std::fabs(c->gd_edge - nominal)) << (Down ? "down" : "up") << " d" << Divisor;
        }
    }

    template <typename Profile, iir_phase Phase>
    void check_profile(std::size_t profile, double f32_bound, double f64_bound) {
        worst w;
        check<Profile, 1, true, Phase>(profile, f32_bound, f64_bound, w);
        check<Profile, 1, false, Phase>(profile, f32_bound, f64_bound, w);
        check<Profile, 2, true, Phase>(profile, f32_bound, f64_bound, w);
        check<Profile, 2, false, Phase>(profile, f32_bound, f64_bound, w);
        check<Profile, 4, true, Phase>(profile, f32_bound, f64_bound, w);
        check<Profile, 4, false, Phase>(profile, f32_bound, f64_bound, w);
        check<Profile, 8, true, Phase>(profile, f32_bound, f64_bound, w);
        check<Profile, 8, false, Phase>(profile, f32_bound, f64_bound, w);
        std::printf("[ floor ] %s by 3 at profile %u: within %.3g in float and %.3g in double of the peak from "
                    "scipy\n",
                    Phase == iir_phase::nonlinear ? "nonlinear" : "near-linear", static_cast<unsigned>(profile), w.f32,
                    w.f64);
    }

    // Each bound is twice its measured floor, as a fraction of the peak, per profile and format
    // (the [ floor ] lines print them; double's is the direct form's own rounding against the
    // sections', largest at transparent's divisor 1, whose 14 coefficients make a(z) of order 42).

    // @relation(CAT-IIR-THIRDBAND-005, scope=function)
    TEST(iir_thirdband_scipy, NonlinearThirdBandsAreScipys) {
        check_profile<catenae::super_economy, iir_phase::nonlinear>(0, 2.74e-7, 1.44e-14);
        check_profile<catenae::economy, iir_phase::nonlinear>(1, 2.84e-7, 4.36e-14);
        check_profile<catenae::balanced, iir_phase::nonlinear>(2, 4.08e-7, 2.36e-13);
        check_profile<catenae::transparent, iir_phase::nonlinear>(3, 4.4e-7, 2.44e-10);
    }

    // The same rule. A near-linear design's poles lie well inside the circle, so its direct form
    // rounds as its sections do and double's floor is a few of double's own steps.

    // @relation(CAT-IIR-THIRDBAND-005, scope=function)
    TEST(iir_thirdband_scipy, NearLinearThirdBandsAreScipys) {
        check_profile<catenae::super_economy, iir_phase::near_linear>(0, 1.95e-7, 9.78e-16);
        check_profile<catenae::economy, iir_phase::near_linear>(1, 2.04e-7, 1.07e-15);
        check_profile<catenae::balanced, iir_phase::near_linear>(2, 2.28e-7, 1.49e-15);
        check_profile<catenae::transparent, iir_phase::near_linear>(3, 7.12e-7, 2.38e-15);
    }

} // namespace
