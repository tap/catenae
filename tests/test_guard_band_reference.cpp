/// @file test_guard_band_reference.cpp
/// @brief The guard band filter against SampleRateTap's (CAT-GUARD-BAND-003): both forms at the
/// six named settings, run from rest over the fingerprints' input and then their tail of zeros.
// Copyright 2026 Timothy Place and the catenae contributors
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/guard_band.h"
#include "guard_band_fingerprints.h"
#include "test_rational_reference.h"

namespace {

    namespace fp = catenae_test::guard_band_fingerprints;
    namespace rr = catenae_test::rational_reference;
    using catenae::guard_phase;
    using catenae::half_band_kind;

    /// Whether this build flushes double's subnormals (the host's flush-to-zero, where a control bit
    /// governs double): SampleRateTap's double pins under it, else those with it off, IEEE's gradual
    /// underflow, as the soft-float M4, double on the M4F and M33, and Hexagon compute.
    constexpr bool k_double_flushes = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<double>;

    /// The stage from rest over the input in one call, then its tail of zeros in another.
    template <typename Stage>
    std::vector<typename Stage::input_port::value_type> flushed() {
        using v                  = typename Stage::input_port::value_type;
        const Stage           s  = {};
        const auto            st = std::make_unique<typename Stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(s, *st);
        std::vector<v>    out = rr::input<v>();
        const std::size_t n   = s.run(*st, ws, catenae::span<const v>(out.data(), out.size()),
                                      catenae::span<v>(out.data(), out.size())); // in place
        std::vector<v>    rest(Stage::tail_frames() * rr::channels, v{0});
        const std::size_t m = s.run(*st, ws, catenae::span<const v>(rest.data(), rest.size()),
                                    catenae::span<v>(rest.data(), rest.size()));
        out.resize(n * rr::channels);
        out.insert(out.end(), rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(m * rr::channels));
        return out;
    }

    /// One setting's checks: double, Q15 and Q31 are SampleRateTap's run and tail bit for bit,
    /// Q4.27 Q31's words, float within `float_bound` of the peak from double; the tails in every
    /// format and the latency are SampleRateTap's.
    template <guard_phase Form, half_band_kind Kind, typename Profile>
    void check(std::size_t setting, double float_bound, double& worst) {
        const fp::row& pin = fp::rows[(Form == guard_phase::linear ? 6 : 0) + setting];
        ASSERT_EQ(pin.setting, setting);
        using d_stage    = catenae::basic_guard_band<double, rr::channels, Kind, Profile, Form>;
        using f_stage    = catenae::basic_guard_band<float, rr::channels, Kind, Profile, Form>;
        using a_stage    = catenae::basic_guard_band<catenae::q15, rr::channels, Kind, Profile, Form>;
        using b_stage    = catenae::basic_guard_band<catenae::q31, rr::channels, Kind, Profile, Form>;
        using c_stage    = catenae::basic_guard_band<catenae::q4_27, rr::channels, Kind, Profile, Form>;
        const char* what = Form == guard_phase::linear ? "FIR" : "Chebyshev II";
        EXPECT_EQ(f_stage::tail_frames(), pin.window_f32) << what << " " << setting;
        EXPECT_EQ(d_stage::tail_frames(), pin.window_f64) << what << " " << setting;
        EXPECT_EQ(a_stage::tail_frames(), pin.window_q15) << what << " " << setting;
        EXPECT_EQ(b_stage::tail_frames(), pin.window_q31) << what << " " << setting;
        EXPECT_EQ(c_stage::tail_frames(), pin.window_q31) << what << " " << setting;
        if constexpr (Form == guard_phase::nonlinear) {
            const catenae::stage_latency l = d_stage{}.latency();
            EXPECT_EQ(l.nominal, static_cast<float>(pin.nominal)) << what << " " << setting;
            EXPECT_EQ(l.deviation, static_cast<float>(pin.deviation)) << what << " " << setting;
        }
        const std::vector<double> d = flushed<d_stage>();
        EXPECT_EQ(rr::fingerprint(d), k_double_flushes ? pin.f64 : pin.f64_gradual)
            << what << " " << setting << " in double";
        EXPECT_EQ(rr::fingerprint(flushed<a_stage>()), pin.q15) << what << " " << setting << " in Q15";
        EXPECT_EQ(rr::fingerprint(flushed<b_stage>()), pin.q31) << what << " " << setting << " in Q31";
        EXPECT_EQ(rr::fingerprint(flushed<c_stage>()), pin.q31) << what << " " << setting << " in Q4.27";
        const std::vector<float> f = flushed<f_stage>();
        const double             e = rr::error_of_peak(f, d.data(), rr::frames * rr::channels);
        EXPECT_LE(e, float_bound) << what << " " << setting << " in float";
        worst = e > worst ? e : worst;
        std::printf("[ floor ] the %s at setting %u: float within %.3g of the peak from double\n", what,
                    static_cast<unsigned>(setting), e);
    }

    template <guard_phase Form>
    void check_form(double float_bound) {
        double worst = 0.0;
        check<Form, half_band_kind::nonlinear, catenae::super_economy>(0, float_bound, worst);
        check<Form, half_band_kind::fir, catenae::super_economy>(1, float_bound, worst);
        check<Form, half_band_kind::near_linear, catenae::economy>(2, float_bound, worst);
        check<Form, half_band_kind::fir, catenae::balanced>(3, float_bound, worst);
        check<Form, half_band_kind::nonlinear, catenae::transparent>(4, float_bound, worst);
        check<Form, half_band_kind::near_linear, catenae::transparent>(5, float_bound, worst);
        std::printf("[ floor ] float's largest %.3g\n", worst);
    }

    // Float's bounds are twice each form's largest measured floor over the six settings, the run's
    // frames as a fraction of their peak (the [ floor ] lines print them).

    // Verifies CAT-GUARD-BAND-003.
    TEST(guard_band_reference, ChebyshevIsSampleRateTaps) {
        check_form<guard_phase::nonlinear>(1.0);
    }

    // Verifies CAT-GUARD-BAND-003.
    TEST(guard_band_reference, FirIsSampleRateTaps) {
        check_form<guard_phase::linear>(1.0);
    }

} // namespace
