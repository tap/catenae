/// @file test_iir_scipy.cpp
/// @brief The recursive half-bands and the guard band filter against scipy (CAT-IIR-HALFBAND-006,
/// CAT-GUARD-BAND-005): the reference independent of both libraries, tests/support/iir_vectors.h.
// Copyright 2026 Timothy Place and the catenae contributors
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "iir_vectors.h"
#include "test_rational_reference.h"

namespace {

    namespace vectors = catenae_test::iir_vectors;
    using catenae::guard_phase;
    using catenae::half_band_kind;
    using catenae::iir_phase;

    /// A stage of one channel from rest over `count` frames of an input in Q15, as S.
    template <typename Stage, typename S, std::size_t N>
    std::vector<catenae::storage_t<S>> run(const std::int16_t (&k)[N], std::size_t count) {
        using v = catenae::storage_t<S>;
        std::vector<v> in(count);
        for (std::size_t i = 0; i < count; ++i) {
            if constexpr (std::is_floating_point<v>::value) {
                in[i] = static_cast<v>(static_cast<double>(k[i]) / 32768.0);
            }
            else {
                in[i] = static_cast<v>(k[i]);
            }
        }
        const Stage           s{};
        const auto            st = std::make_unique<typename Stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(s, *st);
        std::vector<v>    out(Stage::outputs_for(*st, count));
        const std::size_t made =
            s.run(*st, ws, catenae::span<const v>(in.data(), in.size()), catenae::span<v>(out.data(), out.size()));
        EXPECT_EQ(made, out.size());
        return out;
    }

    /// The largest |got - want| over the peak |want|, got in units of full scale.
    template <typename V>
    double error_of_peak(const std::vector<V>& got, const double* want, std::size_t n, double unity) {
        std::vector<double> g(got.size());
        for (std::size_t i = 0; i < got.size(); ++i) {
            g[i] = static_cast<double>(got[i]) / unity;
        }
        return catenae_test::rational_reference::error_of_peak(g, want, n);
    }

    const vectors::halfband_case* find(iir_phase phase, bool down, std::size_t profile, std::uint32_t divisor) {
        for (const vectors::halfband_case& c : vectors::halfbands) {
            if (c.phase == (phase == iir_phase::near_linear ? 1 : 0) && c.down == (down ? 1 : 0) && c.profile == profile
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

    /// One half-band, float and double, held to scipy's direct form; its latency to scipy's group
    /// delay.
    template <iir_phase Phase, typename Profile, std::uint32_t Divisor, bool Down>
    void check(std::size_t profile, double f32_bound, double f64_bound, worst& w) {
        const vectors::halfband_case* c = find(Phase, Down, profile, Divisor);
        ASSERT_NE(c, nullptr);
        using ratio                      = catenae::ratio_t<Down ? 1 : 2, Down ? 2 : 1>;
        using d_stage                    = catenae::basic_iir_halfband<double, 1, ratio, Profile, Divisor, Phase>;
        using f_stage                    = catenae::basic_iir_halfband<float, 1, ratio, Profile, Divisor, Phase>;
        const std::size_t         frames = Down ? sizeof vectors::input / sizeof vectors::input[0] : c->frames / 2;
        const std::vector<double> d      = run<d_stage, double>(vectors::input, frames);
        const std::vector<float>  f      = run<f_stage, float>(vectors::input, frames);
        ASSERT_EQ(d.size(), c->frames);
        const double ed   = error_of_peak(d, c->expected, c->frames, 1.0);
        const double ef   = error_of_peak(f, c->expected, c->frames, 1.0);
        const char*  what = Phase == iir_phase::near_linear ? "near-linear" : "nonlinear";
        EXPECT_LE(ed, f64_bound) << what << (Down ? " down" : " up") << " d" << Divisor << " in double";
        EXPECT_LE(ef, f32_bound) << what << (Down ? " down" : " up") << " d" << Divisor << " in float";
        w.f64 = ed > w.f64 ? ed : w.f64;
        w.f32 = ef > w.f32 ? ef : w.f32;
        // The nonlinear nominal is the delay at DC, its deviation the stray from it; the near-linear
        // nominal is the delay path, its deviation the stray from that.
        const catenae::stage_latency l       = d_stage{}.latency();
        const auto                   nominal = static_cast<double>(l.nominal);
        const double                 within  = static_cast<double>(l.deviation) + 1e-5;
        if constexpr (Phase == iir_phase::nonlinear) {
            EXPECT_NEAR(nominal, c->gd_dc, 1e-5) << what << (Down ? " down" : " up") << " d" << Divisor;
            EXPECT_GE(within, std::fabs(c->gd_edge - c->gd_dc)) << what << (Down ? " down" : " up") << " d" << Divisor;
        }
        else {
            EXPECT_GE(within, std::fabs(c->gd_dc - nominal)) << what << (Down ? " down" : " up") << " d" << Divisor;
            EXPECT_GE(within, std::fabs(c->gd_edge - nominal)) << what << (Down ? " down" : " up") << " d" << Divisor;
        }
    }

    template <iir_phase Phase, typename Profile>
    void check_profile(std::size_t profile, double f32_bound, double f64_bound) {
        worst w;
        check<Phase, Profile, 1, true>(profile, f32_bound, f64_bound, w);
        check<Phase, Profile, 1, false>(profile, f32_bound, f64_bound, w);
        check<Phase, Profile, 2, true>(profile, f32_bound, f64_bound, w);
        check<Phase, Profile, 2, false>(profile, f32_bound, f64_bound, w);
        check<Phase, Profile, 4, true>(profile, f32_bound, f64_bound, w);
        check<Phase, Profile, 4, false>(profile, f32_bound, f64_bound, w);
        check<Phase, Profile, 8, true>(profile, f32_bound, f64_bound, w);
        check<Phase, Profile, 8, false>(profile, f32_bound, f64_bound, w);
        std::printf("[ floor ] %s at profile %u: within %.3g in float and %.3g in double of the peak from scipy\n",
                    Phase == iir_phase::near_linear ? "near-linear" : "nonlinear", static_cast<unsigned>(profile),
                    w.f32, w.f64);
    }

    // Each bound is twice its measured floor, as a fraction of the peak, per profile and format
    // (the [ floor ] lines print them; double's is the direct form's own rounding against the
    // sections', largest at transparent's order 17).

    // Verifies CAT-IIR-HALFBAND-006.
    TEST(iir_scipy, NonlinearHalfBandsAreScipys) {
        check_profile<iir_phase::nonlinear, catenae::super_economy>(0, 1.61e-7, 3.2e-15);
        check_profile<iir_phase::nonlinear, catenae::economy>(1, 2e-7, 2.92e-15);
        check_profile<iir_phase::nonlinear, catenae::balanced>(2, 2.84e-7, 3.64e-15);
        check_profile<iir_phase::nonlinear, catenae::transparent>(3, 3.56e-7, 1.6e-13);
    }

    // Verifies CAT-IIR-HALFBAND-006.
    TEST(iir_scipy, NearLinearHalfBandsAreScipys) {
        check_profile<iir_phase::near_linear, catenae::super_economy>(0, 1.49e-7, 7.5e-16);
        check_profile<iir_phase::near_linear, catenae::economy>(1, 2.4e-7, 7.52e-16);
        check_profile<iir_phase::near_linear, catenae::balanced>(2, 3.18e-7, 7.54e-16);
        check_profile<iir_phase::near_linear, catenae::transparent>(3, 5.26e-7, 1.26e-15);
    }

    // ---- The guard band filter ---------------------------------------------------------------

    const vectors::guard_case* find_guard(int form, std::size_t setting) {
        for (const vectors::guard_case& c : vectors::guards) {
            if (c.form == form && c.setting == setting) {
                return &c;
            }
        }
        return nullptr;
    }

    constexpr std::size_t guard_frames = sizeof vectors::guard_input / sizeof vectors::guard_input[0];

    /// One setting, both forms in float and double, and the FIR in Q15 against its own row where
    /// DspTap has one; the Chebyshev II's latency against scipy's group delay.
    template <half_band_kind Kind, typename Profile>
    void check_guard(std::size_t setting, const double (&bounds)[5], double (&w)[5]) {
        double e[5] = {};
        {
            const vectors::guard_case* c = find_guard(0, setting);
            ASSERT_NE(c, nullptr);
            using d_stage = catenae::basic_guard_band<double, 1, Kind, Profile>;
            e[0] =
                error_of_peak(run<d_stage, double>(vectors::guard_input, guard_frames), c->expected, guard_frames, 1.0);
            e[1] = error_of_peak(
                run<catenae::basic_guard_band<float, 1, Kind, Profile>, float>(vectors::guard_input, guard_frames),
                c->expected, guard_frames, 1.0);
            const catenae::stage_latency l = d_stage{}.latency();
            EXPECT_NEAR(static_cast<double>(l.nominal), c->gd_dc, 1e-5) << "setting " << setting;
            EXPECT_GE(static_cast<double>(l.deviation) + 1e-5, std::fabs(c->gd_edge - c->gd_dc))
                << "setting " << setting;
        }
        {
            const vectors::guard_case* c = find_guard(1, setting);
            ASSERT_NE(c, nullptr);
            e[2] = error_of_peak(run<catenae::basic_guard_band<double, 1, Kind, Profile, guard_phase::linear>, double>(
                                     vectors::guard_input, guard_frames),
                                 c->expected, guard_frames, 1.0);
            e[3] = error_of_peak(run<catenae::basic_guard_band<float, 1, Kind, Profile, guard_phase::linear>, float>(
                                     vectors::guard_input, guard_frames),
                                 c->expected, guard_frames, 1.0);
        }
        if (const vectors::guard_case* c = find_guard(2, setting)) {
            // Q15 saturates at full scale, where scipy's output does not stop: the reference
            // clamped to the format, as SampleRateTap compares a fixed format.
            std::vector<double> clamped(c->expected, c->expected + guard_frames);
            for (double& v : clamped) {
                v = v < -1.0 ? -1.0 : (v > 32767.0 / 32768.0 ? 32767.0 / 32768.0 : v);
            }
            e[4] = error_of_peak(
                run<catenae::basic_guard_band<catenae::q15, 1, Kind, Profile, guard_phase::linear>, catenae::q15>(
                    vectors::guard_input, guard_frames),
                clamped.data(), guard_frames, 32768.0);
        }
        const char* what[5] = {"the Chebyshev II in double", "the Chebyshev II in float", "the FIR in double",
                               "the FIR in float", "the FIR's Q15 row in Q15"};
        for (std::size_t i = 0; i < 5; ++i) {
            EXPECT_LE(e[i], bounds[i]) << what[i] << " at setting " << setting;
            w[i] = e[i] > w[i] ? e[i] : w[i];
        }
    }

    // Verifies CAT-GUARD-BAND-005.
    TEST(iir_scipy, GuardBandFilterIsScipys) {
        const double bounds[5] = {1.14e-14, 1.7e-6, 1.07e-15, 4.12e-7, 4.2e-4};
        double       w[5]      = {};
        check_guard<half_band_kind::nonlinear, catenae::super_economy>(0, bounds, w);
        check_guard<half_band_kind::fir, catenae::super_economy>(1, bounds, w);
        check_guard<half_band_kind::fir, catenae::economy>(2, bounds, w);
        check_guard<half_band_kind::fir, catenae::balanced>(3, bounds, w);
        check_guard<half_band_kind::nonlinear, catenae::transparent>(4, bounds, w);
        check_guard<half_band_kind::fir, catenae::transparent>(5, bounds, w);
        std::printf("[ floor ] the guard band filter from scipy: the Chebyshev II %.3g in double and %.3g in float, "
                    "the FIR %.3g and %.3g, its Q15 rows %.3g\n",
                    w[0], w[1], w[2], w[3], w[4]);
    }

} // namespace
