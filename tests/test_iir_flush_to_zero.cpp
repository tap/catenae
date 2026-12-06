/// @file test_iir_flush_to_zero.cpp
/// @brief The flush-to-zero precondition of the floating recursions
/// (include/catenae/iir_halfband.h, guard_band.h): at the audit level a floating half-band's run
/// and a floating Chebyshev II's check the thread's setting is the build's; the fixed formats and
/// the linear form, which hold no floating recursion, check nothing.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_iir_stage.cpp
// (IirStageDebug.ThePreconditionFiresWithoutFlushToZero) and test_guard_band.cpp
// (GuardBandDebug.ThePreconditionFiresWithoutFlushToZeroInTheChebyshevOnly) at 4496888, death
// tests there, in the idiom of catenae's biquad.AtAuditRunChecksTheFlushToZeroSetting.

#include <array>
#include <cstddef>

#include <gtest/gtest.h>

#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"

namespace {

    using catenae::guard_phase;
    using catenae::half_band_kind;
    using catenae::iir_phase;

    /// Eight frames of silence through a stage from rest.
    template <typename Stage>
    void run_once() {
        using v = typename Stage::input_port::value_type;
        const Stage               stage{};
        typename Stage::state     st{};
        typename Stage::workspace ws{};
        const std::array<v, 8>    in{};
        std::array<v, 16>         out{};
        catenae::stage_traits<Stage>::reset(stage, st);
        static_cast<void>(stage.run(st, ws, catenae::span<const v>(in), catenae::span<v>(out)));
    }

    /// Under the build's setting a run passes; under the other one a stage that holds a floating
    /// recursion fails `check::flush_to_zero` at the audit level, and nothing is read at boundary.
    template <typename Stage>
    void checks_the_setting(bool recursion) {
        using v = typename Stage::input_port::value_type;
        CATENAE_EXPECT_NO_CHECK(run_once<Stage>()); // the battery's setting is the build's
        if constexpr (catenae::detail::k_subnormal_control<float>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            // A bit governs v's arithmetic only where k_subnormal_control<v> says so: not a fixed
            // format's, nor double's on a single-precision FPU.
            if (catenae::detail::k_audit_level && recursion && catenae::detail::k_subnormal_control<v>) {
                CATENAE_EXPECT_CHECK(catenae::check::flush_to_zero, run_once<Stage>());
            }
            else {
                CATENAE_EXPECT_NO_CHECK(run_once<Stage>());
            }
        }
        EXPECT_TRUE(catenae::detail::flush_to_zero_as_stated<float>());
    }

    // SampleRateTap's IirStageDebug.ThePreconditionFiresWithoutFlushToZero.
    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TEST(iir_flush_to_zero, AtAuditAFloatingHalfBandChecksTheSetting) {
        checks_the_setting<catenae::iir_down2<float, 1>>(true);
        checks_the_setting<catenae::iir_up2<double, 1>>(true);
        checks_the_setting<catenae::iir_down2<double, 1, catenae::transparent, 1, iir_phase::near_linear>>(true);
        checks_the_setting<catenae::iir_up2<float, 1, catenae::economy, 2, iir_phase::near_linear>>(true);
        checks_the_setting<catenae::iir_down2<catenae::q15, 1>>(false);
        checks_the_setting<catenae::iir_up2<catenae::q31, 1>>(false);
    }

    // SampleRateTap's GuardBandDebug.ThePreconditionFiresWithoutFlushToZeroInTheChebyshevOnly.
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(iir_flush_to_zero, AtAuditAFloatingChebyshevChecksTheSettingAndTheLinearFormDoesNot) {
        using k = half_band_kind;
        checks_the_setting<catenae::guard_band<float, 1, k::fir, catenae::economy, guard_phase::nonlinear>>(true);
        checks_the_setting<
            catenae::guard_band<double, 1, k::nonlinear, catenae::super_economy, guard_phase::nonlinear>>(true);
        checks_the_setting<catenae::guard_band<float, 1, k::fir, catenae::economy, guard_phase::linear>>(false);
        checks_the_setting<catenae::guard_band<double, 1, k::fir, catenae::transparent, guard_phase::linear>>(false);
        checks_the_setting<catenae::guard_band<catenae::q15, 1, k::fir, catenae::economy, guard_phase::nonlinear>>(
            false);
    }

} // namespace
