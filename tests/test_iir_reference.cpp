/// @file test_iir_reference.cpp
/// @brief The recursive half-bands against SampleRateTap's (CAT-IIR-HALFBAND-004): each stage by
/// 2, both variants, at every profile and design divisor, run from rest over the fingerprints'
/// input and then its tail of zeros.
// Copyright 2026 Timothy Place and the catenae contributors
//
// SampleRateTap's flush() feeds window_frames() zeros and writes what they make ready; catenae's
// tail_frames() is that window, so a run of that many zeros writes the same frames. Both run under
// the host's flush-to-zero (the generator sets it; the battery's is the build's, on by default).
#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/iir_halfband.h"
#include "iir_fingerprints.h"
#include "test_rational_reference.h"

namespace {

    namespace fp = catenae_test::iir_fingerprints;
    namespace rr = catenae_test::rational_reference;
    using catenae::iir_phase;

    /// Whether this build flushes double's subnormals (the host's flush-to-zero, where a control bit
    /// governs double): SampleRateTap's double pins under it, else those with it off, IEEE's gradual
    /// underflow, as the soft-float M4, double on the M4F and M33, and Hexagon compute.
    constexpr bool k_double_flushes = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<double>;

    /// The pin of a stage.
    const fp::row* find(iir_phase phase, std::uint32_t up, std::size_t profile, std::size_t divisor) {
        for (const fp::row& r : fp::rows) {
            if (r.phase == (phase == iir_phase::near_linear ? 1 : 0) && r.up == up && r.profile == profile
                && r.divisor == divisor) {
                return &r;
            }
        }
        return nullptr;
    }

    /// The stage from rest over the input in one call, then its tail of zeros in another.
    template <typename Stage>
    std::vector<typename Stage::input_port::value_type> flushed() {
        using v                  = typename Stage::input_port::value_type;
        const Stage           s  = {};
        const auto            st = std::make_unique<typename Stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(s, *st);
        const std::vector<v> in = rr::input<v>();
        std::vector<v>       out(Stage::outputs_for(*st, rr::frames) * rr::channels);
        const std::size_t    n =
            s.run(*st, ws, catenae::span<const v>(in.data(), in.size()), catenae::span<v>(out.data(), out.size()));
        const std::size_t    tail = Stage::tail_frames();
        const std::vector<v> zeros(tail * rr::channels, v{0});
        std::vector<v>       rest(Stage::outputs_for(*st, tail) * rr::channels);
        const std::size_t    m = s.run(*st, ws, catenae::span<const v>(zeros.data(), zeros.size()),
                                       catenae::span<v>(rest.data(), rest.size()));
        out.resize(n * rr::channels);
        out.insert(out.end(), rest.begin(), rest.begin() + static_cast<std::ptrdiff_t>(m * rr::channels));
        return out;
    }

    /// One stage's checks: double, Q15 and Q31 are SampleRateTap's bits through the run and the
    /// tail, Q4.27 Q31's words, float within `float_bound` of the run's peak from double; the
    /// tails in every format and the latency are SampleRateTap's.
    template <iir_phase Phase, typename Profile, std::uint32_t Divisor, std::uint32_t Up>
    void check(std::size_t profile, double float_bound, double& worst) {
        using ratio        = catenae::ratio_t<Up, Up == 2 ? 1 : 2>;
        const fp::row* pin = find(Phase, Up, profile, Divisor);
        ASSERT_NE(pin, nullptr);
        using d_stage    = catenae::basic_iir_halfband<double, rr::channels, ratio, Profile, Divisor, Phase>;
        using f_stage    = catenae::basic_iir_halfband<float, rr::channels, ratio, Profile, Divisor, Phase>;
        using a_stage    = catenae::basic_iir_halfband<catenae::q15, rr::channels, ratio, Profile, Divisor, Phase>;
        using b_stage    = catenae::basic_iir_halfband<catenae::q31, rr::channels, ratio, Profile, Divisor, Phase>;
        using c_stage    = catenae::basic_iir_halfband<catenae::q4_27, rr::channels, ratio, Profile, Divisor, Phase>;
        const char* what = Phase == iir_phase::near_linear ? "near-linear" : "nonlinear";
        EXPECT_EQ(f_stage::tail_frames(), pin->window_f32) << what << " " << Up << " d" << Divisor;
        EXPECT_EQ(d_stage::tail_frames(), pin->window_f64) << what << " " << Up << " d" << Divisor;
        EXPECT_EQ(a_stage::tail_frames(), pin->window_q15) << what << " " << Up << " d" << Divisor;
        EXPECT_EQ(b_stage::tail_frames(), pin->window_q31) << what << " " << Up << " d" << Divisor;
        EXPECT_EQ(c_stage::tail_frames(), pin->window_q31) << what << " " << Up << " d" << Divisor;
        const catenae::stage_latency l = d_stage{}.latency();
        EXPECT_EQ(l.nominal, static_cast<float>(pin->nominal)) << what << " " << Up << " d" << Divisor;
        EXPECT_EQ(l.deviation, static_cast<float>(pin->deviation)) << what << " " << Up << " d" << Divisor;

        const std::vector<double> d = flushed<d_stage>();
        EXPECT_EQ(d.size(), pin->frames * rr::channels) << what << " " << Up << " d" << Divisor;
        EXPECT_EQ(rr::fingerprint(d), k_double_flushes ? pin->f64 : pin->f64_gradual)
            << what << " " << Up << " d" << Divisor << " in double";
        EXPECT_EQ(rr::fingerprint(flushed<a_stage>()), pin->q15) << what << " " << Up << " d" << Divisor << " in Q15";
        EXPECT_EQ(rr::fingerprint(flushed<b_stage>()), pin->q31) << what << " " << Up << " d" << Divisor << " in Q31";
        EXPECT_EQ(rr::fingerprint(flushed<c_stage>()), pin->q31) << what << " " << Up << " d" << Divisor << " in Q4.27";
        const std::vector<float> f = flushed<f_stage>();
        const std::size_t        n = pin->processed * rr::channels;
        ASSERT_GE(f.size(), n);
        const double e = rr::error_of_peak(f, d.data(), n);
        EXPECT_LE(e, float_bound) << what << " " << Up << " d" << Divisor << " in float";
        worst                        = e > worst ? e : worst;
        constexpr std::uint32_t down = Up == 2 ? 1 : 2;
        std::printf("[ floor ] %s up %" PRIu32 " down %" PRIu32 " at profile %u, divisor %" PRIu32
                    ": float within %.3g of the peak from double\n",
                    what, Up, down, static_cast<unsigned>(profile), Divisor, e);
    }

    /// A profile's eight stages in a variant: up and down at the divisors 1, 2, 4 and 8.
    template <iir_phase Phase, typename Profile>
    void check_profile(std::size_t profile, double float_bound) {
        double worst = 0.0;
        check<Phase, Profile, 1, 2>(profile, float_bound, worst);
        check<Phase, Profile, 1, 1>(profile, float_bound, worst);
        check<Phase, Profile, 2, 2>(profile, float_bound, worst);
        check<Phase, Profile, 2, 1>(profile, float_bound, worst);
        check<Phase, Profile, 4, 2>(profile, float_bound, worst);
        check<Phase, Profile, 4, 1>(profile, float_bound, worst);
        check<Phase, Profile, 8, 2>(profile, float_bound, worst);
        check<Phase, Profile, 8, 1>(profile, float_bound, worst);
        std::printf("[ floor ] profile %u: float's largest %.3g\n", static_cast<unsigned>(profile), worst);
    }

    // Float's bounds are twice each profile's largest measured floor over its eight stages, the
    // run's frames as a fraction of their peak (the [ floor ] lines print them).

    // Verifies CAT-IIR-HALFBAND-004.
    TEST(iir_reference, NonlinearStagesAreSampleRateTaps) {
        check_profile<iir_phase::nonlinear, catenae::super_economy>(0, 2.28e-7);
        check_profile<iir_phase::nonlinear, catenae::economy>(1, 2.34e-7);
        check_profile<iir_phase::nonlinear, catenae::balanced>(2, 3.48e-7);
        check_profile<iir_phase::nonlinear, catenae::transparent>(3, 3.7e-7);
    }

    // Verifies CAT-IIR-HALFBAND-004.
    TEST(iir_reference, NearLinearStagesAreSampleRateTaps) {
        check_profile<iir_phase::near_linear, catenae::super_economy>(0, 1.8e-7);
        check_profile<iir_phase::near_linear, catenae::economy>(1, 3.76e-7);
        check_profile<iir_phase::near_linear, catenae::balanced>(2, 3.06e-7);
        check_profile<iir_phase::near_linear, catenae::transparent>(3, 4.94e-7);
    }

} // namespace
