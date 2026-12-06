/// @file test_iir_thirdband_flush_to_zero.cpp
/// @brief The recursive third-band and flush-to-zero (include/catenae/iir_thirdband.h): at the
/// audit level a floating run checks the thread's setting is the build's, and what the tail leaves
/// is the card's residue, nothing under flush-to-zero and at most 16 of the format's smallest
/// subnormals without it, measured at every design in both directions after the largest drive that
/// holds it; past that drive, more.
//
// Copyright 2026 Timothy Place
//
// The first test is the half-band's (tests/test_iir_flush_to_zero.cpp), written for the stage by 3.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>

#include <gtest/gtest.h>

#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;

    template <typename T>
    class iir_thirdband_residue : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(iir_thirdband_residue, formats, );

    // ---- The precondition ----------------------------------------------------------------------

    /// Eight frames of silence through a stage from rest.
    template <typename Stage>
    void run_once() {
        using v = typename Stage::input_port::value_type;
        const Stage               stage{};
        typename Stage::state     st{};
        typename Stage::workspace ws{};
        const std::array<v, 8>    in{};
        std::array<v, 24>         out{};
        catenae::stage_traits<Stage>::reset(stage, st);
        static_cast<void>(stage.run(st, ws, catenae::span<const v>(in), catenae::span<v>(out)));
    }

    /// Under the build's setting a run passes; under the other one it fails `check::flush_to_zero`
    /// at the audit level, and nothing is read at boundary.
    template <typename Stage>
    void checks_the_setting() {
        using v = typename Stage::input_port::value_type;
        CATENAE_EXPECT_NO_CHECK(run_once<Stage>()); // the battery's setting is the build's
        if constexpr (catenae::detail::k_subnormal_control<float>) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            // A bit governs v's arithmetic only where k_subnormal_control<v> says so: not a fixed
            // format's, nor double's on a single-precision FPU.
            if constexpr (catenae::detail::k_audit_level && catenae::detail::k_subnormal_control<v>) {
                CATENAE_EXPECT_CHECK(catenae::check::flush_to_zero, run_once<Stage>());
            }
            else {
                CATENAE_EXPECT_NO_CHECK(run_once<Stage>());
            }
        }
        EXPECT_TRUE(catenae::detail::flush_to_zero_as_stated<float>());
    }

    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TEST(iir_thirdband_flush_to_zero, AtAuditAFloatingThirdBandChecksTheSetting) {
        checks_the_setting<catenae::iir_down3<float, 1>>();
        checks_the_setting<catenae::iir_up3<double, 1>>();
        checks_the_setting<catenae::iir_down3<double, 1, catenae::transparent, 1>>();
        checks_the_setting<catenae::iir_up3<float, 1, catenae::economy, 2>>();
        checks_the_setting<catenae::iir_down3<float, 1, catenae::economy, 1, catenae::iir_phase::near_linear>>();
        checks_the_setting<catenae::iir_up3<double, 1, catenae::transparent, 1, catenae::iir_phase::near_linear>>();
        // No bit governs a fixed format's arithmetic: its run reads no setting.
        checks_the_setting<catenae::iir_down3<catenae::q15, 1>>();
        checks_the_setting<catenae::iir_up3<catenae::q31, 1>>();
    }

    // ---- The residue ---------------------------------------------------------------------------

    /// What a design's sections can hold for ever on a silent input where nothing flushes to
    /// zero, in units of the smallest subnormal. A first-order section's output is then -a y1
    /// rounded to a whole number of them, so |y| = k stays while a k rounds to k: k <= 1 / (2 (1 -
    /// a)). Fed its neighbour's cycle a section holds its own about it, so a path's sections add,
    /// and a joint holds at most its path's sum. The coefficients are S's.
    template <typename S, typename Design>
    double cycle_bound() {
        double      worst = 0.0;
        std::size_t at    = 0;
        for (const std::size_t sections : Design::split) {
            double sum = 0.0;
            for (std::size_t i = 0; i < sections; ++i) {
                const auto a = static_cast<double>(static_cast<S>(Design::coefficients[at + i]));
                sum += std::floor(0.5 / (1.0 - a));
            }
            at += sections;
            worst = std::max(worst, sum);
        }
        return worst;
    }

    /// What the tails of one design leave, with what its sections can hold.
    struct design_residue {
        double joints = 0.0; ///< the largest joint of either direction
        double up     = 0.0; ///< the interpolator's largest output
        double down   = 0.0; ///< the decimator's
        double held   = 0.0; ///< the sections' cycles at most
    };

    /// One design in both directions under the thread's setting as it stands, after the largest drive
    /// that holds the card's residue: nothing where it flushes S's subnormals to zero; else no more
    /// than the sections' cycles, which are within the card's 16.
    template <typename S, typename Profile, std::uint32_t Divisor>
    design_residue residue_is_the_cards() {
        using up_stage        = catenae::iir_up3<S, 1, Profile, Divisor>;
        using down_stage      = catenae::iir_down3<S, 1, Profile, Divisor>;
        const m::residue up   = m::after_the_tail<up_stage>(m::largest_held_drive<S>());
        const m::residue down = m::after_the_tail<down_stage>(m::largest_held_drive<S>());
        const double     held = cycle_bound<S, typename up_stage::design>();
        const double     left = std::max({up.joints, up.output, down.joints, down.output});
        if (catenae::detail::subnormals_flushed<S>()) {
            EXPECT_EQ(left, 0.0) << m::profile_name<Profile> << " d" << Divisor;
        }
        else {
            EXPECT_LE(left, held) << m::profile_name<Profile> << " d" << Divisor;
            EXPECT_LE(left, 16.0) << m::profile_name<Profile> << " d" << Divisor;
        }
        EXPECT_LE(held, 16.0) << m::profile_name<Profile> << " d" << Divisor;
        return {std::max(up.joints, down.joints), up.output, down.output, held};
    }

    template <typename S, typename Profile>
    void profile_residue_is_the_cards() {
        const design_residue d1 = residue_is_the_cards<S, Profile, 1>();
        const design_residue d2 = residue_is_the_cards<S, Profile, 2>();
        const design_residue d4 = residue_is_the_cards<S, Profile, 4>();
        const design_residue d8 = residue_is_the_cards<S, Profile, 8>();
        std::printf("[ measured ] %s %s, flush-to-zero %s, at divisors 1, 2, 4 and 8: after the tail a joint holds "
                    "%.0f, %.0f, %.0f and %.0f of the smallest subnormal, an interpolator's output %.0f, %.0f, %.0f "
                    "and %.0f and a decimator's %.0f, %.0f, %.0f and %.0f; the sections' cycles hold %.0f, %.0f, "
                    "%.0f and %.0f at most\n",
                    sizeof(S) == sizeof(float) ? "float" : "double", m::profile_name<Profile>,
                    catenae::detail::subnormals_flushed<S>() ? "on" : "off", d1.joints, d2.joints, d4.joints, d8.joints,
                    d1.up, d2.up, d4.up, d8.up, d1.down, d2.down, d4.down, d8.down, d1.held, d2.held, d4.held, d8.held);
    }

    template <typename S>
    void every_residue_is_the_cards() {
        profile_residue_is_the_cards<S, catenae::super_economy>();
        profile_residue_is_the_cards<S, catenae::economy>();
        profile_residue_is_the_cards<S, catenae::balanced>();
        profile_residue_is_the_cards<S, catenae::transparent>();
    }

    /// One near-linear design in both directions under the thread's setting as it stands, after the
    /// largest drive that holds the card's residue. Where it flushes S's subnormals to zero, nothing; but at
    /// transparent and divisor 1 a zero-input cycle within 8 of S's smallest normals, each 2^(digits - 1) subnormals.
    /// Else within the card's 16 subnormals. Returns the largest left, in subnormals.
    template <typename S, typename Profile, std::uint32_t Divisor>
    double near_linear_residue_is_the_cards() {
        using up_stage         = catenae::iir_up3<S, 1, Profile, Divisor, catenae::iir_phase::near_linear>;
        using down_stage       = catenae::iir_down3<S, 1, Profile, Divisor, catenae::iir_phase::near_linear>;
        const m::residue up    = m::after_the_tail<up_stage>(m::largest_held_drive<S>());
        const m::residue down  = m::after_the_tail<down_stage>(m::largest_held_drive<S>());
        const double     left  = std::max({up.joints, up.output, down.joints, down.output});
        const bool       cycle = Profile::attenuation_db == 120 && Divisor == 1;
        if (catenae::detail::subnormals_flushed<S>()) {
            EXPECT_LE(left, cycle ? 8.0 * std::ldexp(1.0, std::numeric_limits<S>::digits - 1) : 0.0)
                << m::profile_name<Profile> << " d" << Divisor;
        }
        else {
            EXPECT_LE(left, 16.0) << m::profile_name<Profile> << " d" << Divisor;
        }
        return left;
    }

    template <typename S, typename Profile>
    void near_linear_profile_residue_is_the_cards() {
        const double d1     = near_linear_residue_is_the_cards<S, Profile, 1>();
        const double d2     = near_linear_residue_is_the_cards<S, Profile, 2>();
        const double d4     = near_linear_residue_is_the_cards<S, Profile, 4>();
        const double d8     = near_linear_residue_is_the_cards<S, Profile, 8>();
        const double normal = std::ldexp(1.0, std::numeric_limits<S>::digits - 1);
        std::printf("[ measured ] near-linear %s %s, flush-to-zero %s, at divisors 1, 2, 4 and 8: after the tail a "
                    "joint or an output holds %.0f, %.0f, %.0f and %.0f of the smallest subnormal (at divisor 1, "
                    "%.2f of the smallest normal)\n",
                    sizeof(S) == sizeof(float) ? "float" : "double", m::profile_name<Profile>,
                    catenae::detail::subnormals_flushed<S>() ? "on" : "off", d1, d2, d4, d8, d1 / normal);
    }

    template <typename S>
    void every_near_linear_residue_is_the_cards() {
        near_linear_profile_residue_is_the_cards<S, catenae::super_economy>();
        near_linear_profile_residue_is_the_cards<S, catenae::economy>();
        near_linear_profile_residue_is_the_cards<S, catenae::balanced>();
        near_linear_profile_residue_is_the_cards<S, catenae::transparent>();
    }

    // The card's residue, in the format's own units, where test_iir_thirdband.cpp holds the state
    // to the float `flush_residue()` states: under the build's setting, and where a bit governs the
    // format and the level does not audit it, under the other one too, so each tree measures both.
    // The drive is the largest that holds it, 10^30 full scales in float and 10^290 in double.
    // @relation(CAT-IIR-THIRDBAND-002, CAT-IIR-THIRDBAND-011, scope=function)
    TYPED_TEST(iir_thirdband_residue, AfterANearLinearTailNoneOrItsCycleOrSixteenSubnormals) {
        using near   = catenae::iir_up3<TypeParam, 1, catenae::transparent, 2, catenae::iir_phase::near_linear>;
        using cycles = catenae::iir_up3<TypeParam, 1, catenae::transparent, 1, catenae::iir_phase::near_linear>;
        constexpr bool   flushed   = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<TypeParam>;
        constexpr double subnormal = static_cast<double>(std::numeric_limits<TypeParam>::denorm_min());
        constexpr double normal    = static_cast<double>(std::numeric_limits<TypeParam>::min());
        constexpr float  stated    = catenae::detail::iir_residue(flushed ? 0.0 : 16.0, subnormal);
        constexpr float  cycle     = flushed ? catenae::detail::iir_residue(8.0, normal) : stated;
        static_assert(near::flush_residue() <= stated && near::flush_residue() >= stated,
                      "the stage states the card's residue: none, or 16 of S's smallest subnormals as a float");
        static_assert(cycles::flush_residue() <= cycle && cycles::flush_residue() >= cycle,
                      "and at transparent and divisor 1, under flush-to-zero, 8 of S's smallest normals");
        every_near_linear_residue_is_the_cards<TypeParam>();
        if constexpr (catenae::detail::k_subnormal_control<TypeParam> && !catenae::detail::k_audit_level) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            every_near_linear_residue_is_the_cards<TypeParam>();
        }
    }

    // @relation(CAT-IIR-THIRDBAND-002, CAT-IIR-THIRDBAND-011, scope=function)
    TYPED_TEST(iir_thirdband_residue, AfterItsTailNoneOrSixteenSubnormalsAtMost) {
        using stage                = catenae::iir_up3<TypeParam, 1, catenae::transparent>;
        constexpr bool   flushed   = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<TypeParam>;
        constexpr double subnormal = static_cast<double>(std::numeric_limits<TypeParam>::denorm_min());
        constexpr float  stated    = catenae::detail::iir_residue(flushed ? 0.0 : 16.0, subnormal);
        static_assert(stage::flush_residue() <= stated && stage::flush_residue() >= stated,
                      "the stage states the card's residue: none, or 16 of S's smallest subnormals as a float");
        every_residue_is_the_cards<TypeParam>();
        if constexpr (catenae::detail::k_subnormal_control<TypeParam> && !catenae::detail::k_audit_level) {
            const catenae_test::flush_to_zero_scope other(CATENAE_FLUSH_TO_ZERO == 0);
            every_residue_is_the_cards<TypeParam>();
        }
    }

    /// What a drive past the largest that holds the card's residue leaves after the tail, in units of
    /// S's smallest subnormal: the most of either direction at super_economy and divisor 8, the
    /// design that leaves the most.
    template <typename S>
    double left_past_the_largest_held_drive() {
        using up           = catenae::iir_up3<S, 1, catenae::super_economy, 8>;
        using down         = catenae::iir_down3<S, 1, catenae::super_economy, 8>;
        const m::residue u = m::after_the_tail<up>(m::drive_past_the_limit<S>());
        const m::residue d = m::after_the_tail<down>(m::drive_past_the_limit<S>());
        return std::max({u.joints, u.output, d.joints, d.output});
    }

    /// Where the thread keeps S's subnormals, what a drive past the limit leaves is more than 16.
    template <typename S>
    void past_the_limit_where_nothing_flushes() {
        const char* name = sizeof(S) == sizeof(float) ? "float" : "double";
        if (catenae::detail::subnormals_flushed<S>()) {
            std::printf("[ not measured ] %s: the thread flushes subnormals to zero, and the level audits it\n", name);
            return;
        }
        const double left = left_past_the_largest_held_drive<S>();
        std::printf("[ measured ] %s, nothing flushing to zero: after a drive of %g full scales the tail at "
                    "super_economy and divisor 8 leaves %.0f of the smallest subnormal\n",
                    name, static_cast<double>(m::drive_past_the_limit<S>()), left);
        EXPECT_GT(left, 16.0);
    }

    // The tests above drive at the largest level that holds the card's residue. Past it, near the
    // format's largest value, a tail can leave more where nothing flushes to zero: measured under
    // the other setting where a bit governs the format and the level does not audit it, and where
    // no bit does and the target keeps subnormals.
    // @relation(CAT-IIR-THIRDBAND-011, scope=function)
    TYPED_TEST(iir_thirdband_residue, PastTheLargestHeldDriveATailCanLeaveMore) {
        if constexpr (catenae::detail::k_subnormal_control<TypeParam> && !catenae::detail::k_audit_level) {
            const catenae_test::flush_to_zero_scope off(false);
            past_the_limit_where_nothing_flushes<TypeParam>();
        }
        else {
            past_the_limit_where_nothing_flushes<TypeParam>();
        }
    }

} // namespace
