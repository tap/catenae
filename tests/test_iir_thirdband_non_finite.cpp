/// @file test_iir_thirdband_non_finite.cpp
/// @brief The recursive third-band fed a NaN or an infinity (include/catenae/iir_thirdband.h):
/// content is not a precondition (PLAN.md 3.3), a recursion never clears one on its own, and reset
/// does.
//
// Copyright 2026 Timothy Place
//
// The half-band's tests (tests/test_iir_non_finite.cpp), written for three paths.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/iir_cascade.h"
#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;

    template <typename S>
    class iir_thirdband_non_finite : public ::testing::Test {};

    using floating_formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(iir_thirdband_non_finite, floating_formats, );

    using catenae::iir_phase;

    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase = iir_phase::nonlinear>
    using up = catenae::chain<catenae::iir_up3<S, 1, Profile, Divisor, Phase>>;

    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase = iir_phase::nonlinear>
    using down = catenae::chain<catenae::iir_down3<S, 1, Profile, Divisor, Phase>>;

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

    /// Both directions of a design whose three paths each hold a section. An interpolator feeds
    /// every frame to the three; a decimator's frame enters one path alone, x[3k] path 0, x[3k - 1]
    /// path 1 and x[3k - 2] path 2, so it takes a frame of each: 3, 5 and 4.
    template <typename S, typename Profile, std::uint32_t Divisor>
    void every_shape_is_poisoned() {
        using design = typename catenae::iir_up3<S, 1, Profile, Divisor>::design;
        static_assert(design::split[0] > 0 && design::split[1] > 0 && design::split[2] > 0,
                      "every path of this design is a recursion");
        each_non_finite_value_poisons<up<S, Profile, Divisor>>(3);
        each_non_finite_value_poisons<down<S, Profile, Divisor>>(3);
        each_non_finite_value_poisons<down<S, Profile, Divisor>>(5);
        each_non_finite_value_poisons<down<S, Profile, Divisor>>(4);
    }

    // @relation(CAT-IIR-THIRDBAND-007, scope=function)
    TYPED_TEST(iir_thirdband_non_finite, NonFiniteInputPoisonsTheStateUntilReset) {
        every_shape_is_poisoned<TypeParam, catenae::super_economy, 1>();
        every_shape_is_poisoned<TypeParam, catenae::economy, 1>();
        every_shape_is_poisoned<TypeParam, catenae::balanced, 2>();
        every_shape_is_poisoned<TypeParam, catenae::transparent, 1>();
        every_shape_is_poisoned<TypeParam, catenae::transparent, 8>();
    }

    // In a chain the first stage's poison reaches the output and stays.
    // @relation(CAT-IIR-THIRDBAND-007, scope=function)
    TYPED_TEST(iir_thirdband_non_finite, AChainIsPoisonedUntilReset) {
        using s = TypeParam;
        each_non_finite_value_poisons<catenae::chain<catenae::iir_down3<s, 1>, catenae::iir_up3<s, 1>>>(3);
        each_non_finite_value_poisons<catenae::chain<catenae::iir_up3<s, 1, catenae::transparent>,
                                                     catenae::iir_down3<s, 1, catenae::transparent>>>(3);
        // And in the cascades: the stage by 3 first going down, the near-linear half-band's allpass
        // path first going up.
        each_non_finite_value_poisons<catenae::iir_down_by<s, 1, 6>>(3);
        each_non_finite_value_poisons<catenae::iir_up_by<s, 1, 12, catenae::transparent, iir_phase::near_linear>>(3);
    }

    /// The honest limit of a design whose path 2 holds no section, the 70 dB profiles' at divisor
    /// 8: there path 2 is the decimator's latch alone, which the frame x[3k - 2] enters by itself,
    /// so a non-finite one leaves with output k and the stage is clean again without a reset. The
    /// frames of the other two paths enter a recursion; and so does every frame of the
    /// interpolator, whose path 2 still writes its input alone, every third output frame.
    template <typename S, typename Profile>
    void a_frame_of_the_bare_path_leaves_with_its_output() {
        using design = typename catenae::iir_down3<S, 1, Profile, 8>::design;
        using v      = S;
        static_assert(design::split[0] > 0 && design::split[1] > 0 && design::split[2] == 0,
                      "path 2 of this design holds no section");
        m::instance<down<S, Profile, 8>> c;
        std::vector<v>                   x(64, v{});
        x[4]                            = std::numeric_limits<v>::quiet_NaN();
        const std::vector<v> y          = c.run(x);
        std::size_t          not_finite = 0;
        for (std::size_t i = 0; i < y.size(); ++i) {
            if (!std::isfinite(y[i])) {
                ++not_finite;
                EXPECT_EQ(i, 2u) << "output k reads x[3k - 2]";
            }
        }
        EXPECT_EQ(not_finite, 1u);
        for (const v e : c.run_zeros(64)) {
            ASSERT_EQ(e, v{});
        }
        each_non_finite_value_poisons<down<S, Profile, 8>>(3);
        each_non_finite_value_poisons<down<S, Profile, 8>>(5);
        m::instance<up<S, Profile, 8>> u;
        static_cast<void>(u.run(x));
        const std::vector<v> after = u.run_zeros(64);
        for (std::size_t n = 0; n < 64; ++n) {
            ASSERT_FALSE(std::isfinite(after[3 * n])) << "path 0 at " << n;
            ASSERT_FALSE(std::isfinite(after[3 * n + 1])) << "path 1 at " << n;
            ASSERT_EQ(after[3 * n + 2], v{}) << "path 2 writes its input, at " << n;
        }
    }

    // @relation(CAT-IIR-THIRDBAND-007, scope=function)
    TYPED_TEST(iir_thirdband_non_finite, ADecimatorsPathWithNoSectionClearsItself) {
        a_frame_of_the_bare_path_leaves_with_its_output<TypeParam, catenae::super_economy>();
        a_frame_of_the_bare_path_leaves_with_its_output<TypeParam, catenae::economy>();
        a_frame_of_the_bare_path_leaves_with_its_output<TypeParam, catenae::balanced>();
    }

    /// A near-linear stage's paths 1 and 2 are recursions at every design: an interpolator feeds
    /// every frame to both, and a decimator's frames x[3k - 1] and x[3k - 2] enter one each, 5 and
    /// 4.
    template <typename S, typename Profile, std::uint32_t Divisor>
    void every_near_linear_recursion_is_poisoned() {
        using design = typename catenae::iir_up3<S, 1, Profile, Divisor, iir_phase::near_linear>::design;
        static_assert(design::order[0] > 0 && design::order[1] > 0, "paths 1 and 2 of this design are recursions");
        each_non_finite_value_poisons<up<S, Profile, Divisor, iir_phase::near_linear>>(3);
        each_non_finite_value_poisons<down<S, Profile, Divisor, iir_phase::near_linear>>(5);
        each_non_finite_value_poisons<down<S, Profile, Divisor, iir_phase::near_linear>>(4);
    }

    // @relation(CAT-IIR-THIRDBAND-007, scope=function)
    TYPED_TEST(iir_thirdband_non_finite, NonFiniteInputPoisonsANearLinearRecursionUntilReset) {
        every_near_linear_recursion_is_poisoned<TypeParam, catenae::super_economy, 1>();
        every_near_linear_recursion_is_poisoned<TypeParam, catenae::economy, 1>();
        every_near_linear_recursion_is_poisoned<TypeParam, catenae::balanced, 2>();
        every_near_linear_recursion_is_poisoned<TypeParam, catenae::transparent, 1>();
        every_near_linear_recursion_is_poisoned<TypeParam, catenae::economy, 8>();
    }

    /// The honest limit of the near-linear stage, at every design: path 0 is a delay of K frames
    /// and no recursion. A decimator's frame x[3k] enters it alone, so a non-finite one leaves
    /// with output k + K and the stage is clean again without a reset; an interpolator writes it K
    /// frames later on path 0, whose outputs are clean after that, while paths 1 and 2 stay
    /// poisoned.
    template <typename S, typename Profile, std::uint32_t Divisor>
    void a_frame_of_the_delay_path_leaves_after_its_delay() {
        using design = typename catenae::iir_up3<S, 1, Profile, Divisor, iir_phase::near_linear>::design;
        using v      = S;
        constexpr std::size_t                                          delay = design::delay;
        m::instance<down<S, Profile, Divisor, iir_phase::near_linear>> c;
        std::vector<v>                                                 x(192, v{});
        x[6]                            = std::numeric_limits<v>::quiet_NaN();
        const std::vector<v> y          = c.run(x);
        std::size_t          not_finite = 0;
        for (std::size_t i = 0; i < y.size(); ++i) {
            if (!std::isfinite(y[i])) {
                ++not_finite;
                EXPECT_EQ(i, 2 + delay) << "output k reads x[3 (k - K)] on path 0";
            }
        }
        EXPECT_EQ(not_finite, 1u);
        for (const v e : c.run_zeros(64)) {
            ASSERT_EQ(e, v{});
        }
        m::instance<up<S, Profile, Divisor, iir_phase::near_linear>> u;
        std::vector<v>                                               in(64, v{});
        in[3] = std::numeric_limits<v>::quiet_NaN();
        static_cast<void>(u.run(in));
        const std::vector<v> after = u.run_zeros(64);
        for (std::size_t n = 0; n < 64; ++n) {
            ASSERT_EQ(after[3 * n], v{}) << "path 0 wrote the frame " << delay << " frames after it, at " << n;
            ASSERT_FALSE(std::isfinite(after[3 * n + 1])) << "path 1 at " << n;
            ASSERT_FALSE(std::isfinite(after[3 * n + 2])) << "path 2 at " << n;
        }
    }

    // @relation(CAT-IIR-THIRDBAND-007, scope=function)
    TYPED_TEST(iir_thirdband_non_finite, ANearLinearDelayPathClearsItself) {
        a_frame_of_the_delay_path_leaves_after_its_delay<TypeParam, catenae::super_economy, 1>();
        a_frame_of_the_delay_path_leaves_after_its_delay<TypeParam, catenae::economy, 1>();
        a_frame_of_the_delay_path_leaves_after_its_delay<TypeParam, catenae::balanced, 8>();
        a_frame_of_the_delay_path_leaves_after_its_delay<TypeParam, catenae::transparent, 1>();
    }

} // namespace
