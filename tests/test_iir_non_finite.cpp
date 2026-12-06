/// @file test_iir_non_finite.cpp
/// @brief The recursive half-bands fed a NaN or an infinity (include/catenae/iir_halfband.h):
/// content is not a precondition (PLAN.md 3.3), a recursion never clears one on its own, and reset
/// does.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_iir_stage.cpp at 4496888
// (NonFiniteInputPoisonsTheStateUntilReset), as tests of catenae's stages through the chain's
// entry, with the infinities and the cascades beside its NaN.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/iir_cascade.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::iir_phase;

    template <typename S>
    class iir_non_finite : public ::testing::Test {};

    using floating_formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(iir_non_finite, floating_formats, );

    /// `bad` at frame `at` of 64 otherwise silent ones, then 4096 frames of zeros: the last frame
    /// out is still not finite, since no check is paid per frame; after reset the same zeros give
    /// exactly zero.
    template <typename Chain>
    void poisoned_until_reset(typename Chain::input_port::value_type bad, std::size_t at) {
        using v = typename Chain::input_port::value_type;
        m::instance<Chain> c;
        std::vector<v>     x(64, v{});
        x[at] = bad;
        static_cast<void>(c.run(x));
        const std::vector<v> poisoned = c.run_zeros(4096);
        EXPECT_FALSE(std::isfinite(poisoned.back())) << "still poisoned after 4096 frames of zeros";
        c.reset();
        const std::vector<v> clean = c.run_zeros(4096);
        EXPECT_EQ(clean.back(), v{}) << "reset clears it";
        for (const v e : clean) {
            ASSERT_EQ(e, v{});
        }
    }

    template <typename Chain>
    void each_non_finite_value_poisons(std::size_t at) {
        using v = typename Chain::input_port::value_type;
        poisoned_until_reset<Chain>(std::numeric_limits<v>::quiet_NaN(), at);
        poisoned_until_reset<Chain>(std::numeric_limits<v>::infinity(), at);
        poisoned_until_reset<Chain>(-std::numeric_limits<v>::infinity(), at);
    }

    template <typename S, typename Profile, std::uint32_t Divisor>
    void every_shape_is_poisoned() {
        constexpr auto nl = iir_phase::nonlinear;
        constexpr auto nr = iir_phase::near_linear;
        each_non_finite_value_poisons<catenae::chain<catenae::iir_down2<S, 1, Profile, Divisor, nl>>>(3);
        each_non_finite_value_poisons<catenae::chain<catenae::iir_up2<S, 1, Profile, Divisor, nl>>>(3);
        each_non_finite_value_poisons<catenae::chain<catenae::iir_down2<S, 1, Profile, Divisor, nr>>>(3);
        each_non_finite_value_poisons<catenae::chain<catenae::iir_up2<S, 1, Profile, Divisor, nr>>>(3);
        // An even frame as well: both paths of the nonlinear decimator are recursions.
        each_non_finite_value_poisons<catenae::chain<catenae::iir_down2<S, 1, Profile, Divisor, nl>>>(4);
    }

    // SampleRateTap's iir_float_test.NonFiniteInputPoisonsTheStateUntilReset.
    // @relation(CAT-IIR-HALFBAND-009, scope=function)
    TYPED_TEST(iir_non_finite, NonFiniteInputPoisonsTheStateUntilReset) {
        every_shape_is_poisoned<TypeParam, catenae::super_economy, 1>();
        every_shape_is_poisoned<TypeParam, catenae::economy, 1>();
        every_shape_is_poisoned<TypeParam, catenae::balanced, 2>();
        every_shape_is_poisoned<TypeParam, catenae::transparent, 1>();
        every_shape_is_poisoned<TypeParam, catenae::transparent, 8>();
    }

    // The cascades are chains of the same stages: the first stage's poison reaches the output and
    // stays.
    // @relation(CAT-IIR-HALFBAND-009, scope=function)
    TYPED_TEST(iir_non_finite, ACascadeIsPoisonedUntilReset) {
        using s = TypeParam;
        each_non_finite_value_poisons<catenae::iir_down_by<s, 1, 4>>(3);
        each_non_finite_value_poisons<catenae::iir_up_by<s, 1, 8>>(3);
        each_non_finite_value_poisons<catenae::iir_down_by<s, 1, 16, catenae::transparent, iir_phase::near_linear>>(3);
        each_non_finite_value_poisons<catenae::iir_up_by<s, 1, 4, catenae::balanced, iir_phase::near_linear>>(3);
    }

    /// The honest limit of the near-linear decimator: its path 0 is a delay of K frames, which an
    /// even frame enters alone, so a non-finite even frame leaves with the ring and the stage is
    /// clean again without a reset. (The interpolator feeds every frame to both paths.)
    template <typename S, typename Profile>
    void an_even_frame_leaves_with_the_ring() {
        using stage = catenae::iir_down2<S, 1, Profile, 1, iir_phase::near_linear>;
        using v     = S;
        m::instance<catenae::chain<stage>> c;
        std::vector<v>                     x(64, v{});
        x[4]                            = std::numeric_limits<v>::quiet_NaN();
        const std::vector<v> y          = c.run(x);
        const std::size_t    k          = static_cast<std::size_t>(stage::design::delay);
        std::size_t          not_finite = 0;
        for (std::size_t i = 0; i < y.size(); ++i) {
            if (!std::isfinite(y[i])) {
                ++not_finite;
                EXPECT_EQ(i, 2 + k) << "output k reads x[2 (k - K)]";
            }
        }
        EXPECT_EQ(not_finite, 1u);
        for (const v e : c.run_zeros(64)) {
            ASSERT_EQ(e, v{});
        }
    }

    // @relation(CAT-IIR-HALFBAND-009, scope=function)
    TYPED_TEST(iir_non_finite, TheNearLinearDecimatorsDelayPathClearsItself) {
        an_even_frame_leaves_with_the_ring<TypeParam, catenae::economy>();
        an_even_frame_leaves_with_the_ring<TypeParam, catenae::transparent>();
    }

} // namespace
