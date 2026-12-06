/// @file test_iir_flush_to_zero.cpp
/// @brief The flush-to-zero precondition of the floating recursions
/// (include/catenae/iir_halfband.h, guard_band.h): at the audit level a floating half-band's run
/// and a floating Chebyshev II's check the thread's setting is the build's; the fixed formats and
/// the linear form, which hold no floating recursion, check nothing. Where nothing flushes to zero
/// a half-band's tails leave 16 of the format's smallest subnormals at most after a drive up to the
/// largest that holds it, and more past it.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_iir_stage.cpp
// (IirStageDebug.ThePreconditionFiresWithoutFlushToZero) and test_guard_band.cpp
// (GuardBandDebug.ThePreconditionFiresWithoutFlushToZeroInTheChebyshevOnly) at 4496888, death
// tests there, in the idiom of catenae's biquad.AtAuditRunChecksTheFlushToZeroSetting.

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>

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
#include "test_iir_measure.h"

namespace {

    using catenae::guard_phase;
    using catenae::half_band_kind;
    using catenae::iir_phase;

    namespace m = catenae_test::iir_measure;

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

    // ---- The residue past full scale ----------------------------------------------------------

    /// What a design's tails leave in both directions after a step of `level`, in units of S's
    /// smallest subnormal: the largest joint or output.
    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    double design_left(S level) {
        const m::residue up   = m::after_the_tail<catenae::iir_up2<S, 1, Profile, Divisor, Phase>>(level);
        const m::residue down = m::after_the_tail<catenae::iir_down2<S, 1, Profile, Divisor, Phase>>(level);
        return std::max({up.joints, up.output, down.joints, down.output});
    }

    template <typename S, typename Profile, iir_phase Phase>
    double profile_left(S level) {
        return std::max({design_left<S, Profile, 1, Phase>(level), design_left<S, Profile, 2, Phase>(level),
                         design_left<S, Profile, 4, Phase>(level), design_left<S, Profile, 8, Phase>(level)});
    }

    template <typename S, iir_phase Phase>
    double every_profile_left(S level) {
        return std::max(
            {profile_left<S, catenae::super_economy, Phase>(level), profile_left<S, catenae::economy, Phase>(level),
             profile_left<S, catenae::balanced, Phase>(level), profile_left<S, catenae::transparent, Phase>(level)});
    }

    /// Where the thread keeps S's subnormals: after the largest drive that holds the card's residue
    /// every design's tails leave 16 of S's smallest subnormals at most, and after a drive past it
    /// the design at super_economy and divisor 8, which leaves the most, leaves more.
    template <typename S>
    void the_residue_holds_to_the_largest_held_drive() {
        const char* name = sizeof(S) == sizeof(float) ? "float" : "double";
        if (catenae::detail::subnormals_flushed<S>()) {
            std::printf("[ not measured ] %s: the thread flushes subnormals to zero, and the level audits it\n", name);
            return;
        }
        const S      held      = m::largest_held_drive<S>();
        const S      past      = m::drive_past_the_limit<S>();
        const double nonlinear = every_profile_left<S, iir_phase::nonlinear>(held);
        const double near      = every_profile_left<S, iir_phase::near_linear>(held);
        const double beyond    = design_left<S, catenae::super_economy, 8, iir_phase::nonlinear>(past);
        std::printf("[ measured ] %s, nothing flushing to zero: after a drive of %g full scales the tails leave %.0f "
                    "(nonlinear) and %.0f (near-linear) of the smallest subnormal at most, and after one of %g the "
                    "tail at super_economy and divisor 8 leaves %.0f\n",
                    name, static_cast<double>(held), nonlinear, near, static_cast<double>(past), beyond);
        EXPECT_LE(nonlinear, 16.0);
        EXPECT_LE(near, 16.0);
        EXPECT_GT(beyond, 16.0);
    }

    // Measured where nothing flushes to zero: under the other setting where a bit governs the
    // format and the level does not audit it, and where no bit does and the target keeps
    // subnormals.
    // @relation(CAT-IIR-HALFBAND-002, CAT-IIR-HALFBAND-010, scope=function)
    TEST(iir_flush_to_zero, WithoutFlushToZeroAHalfBandsResidueHoldsToItsLargestDrive) {
        if constexpr (catenae::detail::k_subnormal_control<float> && !catenae::detail::k_audit_level) {
            const catenae_test::flush_to_zero_scope off(false);
            the_residue_holds_to_the_largest_held_drive<float>();
            the_residue_holds_to_the_largest_held_drive<double>();
        }
        else {
            the_residue_holds_to_the_largest_held_drive<float>();
            the_residue_holds_to_the_largest_held_drive<double>();
        }
    }

} // namespace
