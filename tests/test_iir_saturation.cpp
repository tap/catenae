/// @file test_iir_saturation.cpp
/// @brief The recursive half-bands driven to full scale in each fixed format
/// (include/catenae/iir_halfband.h): full-scale DC, the joints' headroom under square waves and
/// clipped sines, the output's saturation, and the frames to an exactly zero state afterwards.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_iir_stage.cpp at 4496888 (its fixed-point
// section), as tests of catenae's stages through the chain's entry: the bounds are SampleRateTap's,
// the numbers printed are catenae's own.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::iir_phase;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_drive_frames = 400; // under an emulator: shorter drives,
    constexpr std::size_t k_drive_stride = 5;   // and the first, sixth and eleventh of them
    constexpr std::size_t k_dc_frames    = 1000;
#else
    constexpr std::size_t k_drive_frames = 1200;
    constexpr std::size_t k_drive_stride = 1;
    constexpr std::size_t k_dc_frames    = 4000;
#endif

    template <typename S>
    class iir_saturation : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(iir_saturation, fixed_formats, );

    template <typename S>
    constexpr const char* k_format =
        std::is_same<S, catenae::q15>::value ? "Q15" : (std::is_same<S, catenae::q31>::value ? "Q31" : "Q4.27");

    /// One of the four shapes of a half-band, in S and in double beside it.
    template <typename S, std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    struct shape {
        using ratio  = catenae::ratio_t<Up, Up == 2 ? 1 : 2>;
        using stage  = catenae::iir_halfband<S, 1, ratio, Profile, Divisor, Phase>;
        using oracle = catenae::iir_halfband<double, 1, ratio, Profile, Divisor, Phase>;
    };

    /// fn(shape) for both directions of both variants.
    template <typename S, typename Profile, std::uint32_t Divisor, typename Fn>
    void for_each_shape(Fn&& fn) {
        fn(shape<S, 1, Profile, Divisor, iir_phase::nonlinear>{});
        fn(shape<S, 2, Profile, Divisor, iir_phase::nonlinear>{});
        fn(shape<S, 1, Profile, Divisor, iir_phase::near_linear>{});
        fn(shape<S, 2, Profile, Divisor, iir_phase::near_linear>{});
    }

    /// The headroom drives: SampleRateTap's square waves and clipped sines.
    template <typename V>
    std::vector<std::vector<V>> drives() {
        const std::vector<std::vector<V>> all = m::full_scale_drives<V>(k_drive_frames, {0.011, 0.13, 0.23, 0.37});
        std::vector<std::vector<V>>       kept;
        for (std::size_t i = 0; i < all.size(); i += k_drive_stride) {
            kept.push_back(all[i]);
        }
        return kept;
    }

    template <typename Array>
    bool all_zero(const Array& a) {
        return std::all_of(a.begin(), a.end(), [](auto v) { return v == 0; });
    }

    // ---- Full-scale DC -------------------------------------------------------------------------

    /// Full-scale DC of either sign, and a small level, through every stage of a profile: the
    /// allpass sections pass DC at gain 1 and the truncations leave at most 1 LSB.
    template <typename S, typename Profile>
    void dc_settles_at_its_level() {
        using v = catenae::storage_t<S>;
        for_each_shape<S, Profile, 1>([](auto sh) {
            using chain_t = catenae::chain<typename decltype(sh)::stage>;
            for (const v level : {std::numeric_limits<v>::max(), std::numeric_limits<v>::min(), v{12345}}) {
                m::instance<chain_t> c;
                const std::vector<v> y = c.run(std::vector<v>(k_dc_frames, level));
                for (std::size_t i = y.size() / 2; i < y.size(); ++i) {
                    ASSERT_LE(std::llabs(static_cast<long long>(y[i]) - static_cast<long long>(level)), 1)
                        << "level " << static_cast<long long>(level) << " at " << i;
                }
            }
        });
    }

    // SampleRateTap's iir_fixed_test.UnityGainAtDc.
    // @relation(CAT-IIR-HALFBAND-008, scope=function)
    TYPED_TEST(iir_saturation, FullScaleDcSettlesWithinOneLsb) {
        dc_settles_at_its_level<TypeParam, catenae::super_economy>();
        dc_settles_at_its_level<TypeParam, catenae::economy>();
        dc_settles_at_its_level<TypeParam, catenae::balanced>();
        dc_settles_at_its_level<TypeParam, catenae::transparent>();
    }

    // ---- The headroom --------------------------------------------------------------------------

    struct headroom {
        double      largest = 0.0; ///< the largest joint, in full scales
        std::size_t clipped = 0;   ///< outputs the double stage puts past full scale
    };

    /// Every joint stays inside its two guard bits (below 4 full scales) and every output within
    /// 2 LSB (Q15) or 1e-8 (Q31) of the double stage clamped to the format, so nothing wrapped; past
    /// full scale the output is the rail, its sign the reference's.
    template <typename S, typename Profile>
    void drive_never_wraps(headroom& seen) {
        using v = catenae::storage_t<S>;
        for_each_shape<S, Profile, 1>([&seen](auto sh) {
            using chain_t  = catenae::chain<typename decltype(sh)::stage>;
            using oracle_t = catenae::chain<typename decltype(sh)::oracle>;
            for (const std::vector<v>& x : drives<v>()) {
                m::instance<chain_t>  c;
                m::instance<oracle_t> ref;
                std::vector<double>   xd(x.size());
                for (std::size_t i = 0; i < x.size(); ++i) {
                    xd[i] = m::to_unit(x[i]);
                }
                std::vector<v> y(c.outputs_for(x.size()));
                double         peak = 0.0;
                std::size_t    made = 0;
                for (std::size_t i = 0; i < x.size(); i += 8) {
                    made += c.process(x.data() + i, std::min<std::size_t>(8, x.size() - i), y.data() + made);
                    peak = std::max(peak, m::peak_of(chain_t::template stage_state<0>(c.state()).joints));
                }
                ASSERT_EQ(made, y.size());
                const std::vector<double> yd = ref.run(xd);
                ASSERT_EQ(yd.size(), y.size());
                seen.largest = std::max(seen.largest, peak / m::joint_unit<v>);
                ASSERT_LT(peak / m::joint_unit<v>, 4.0) << "two guard bits";
                const double lsb   = 1.0 / m::full_scale<v>;
                const double bound = sizeof(v) == 2 ? 2.0 * lsb : 1e-8;
                for (std::size_t i = 0; i < y.size(); ++i) {
                    const double clamped = std::min(1.0 - lsb, std::max(-1.0, yd[i]));
                    ASSERT_LE(std::fabs(m::to_unit(y[i]) - clamped), bound) << "output " << i;
                    if (std::fabs(yd[i]) > 1.0) {
                        ASSERT_EQ(y[i], m::rail<v>(yd[i])) << "saturated, never wrapped, at " << i;
                        ++seen.clipped;
                    }
                }
            }
        });
    }

    // SampleRateTap's iir_fixed_test.FullScaleDriveNeverWrapsInside.
    // @relation(CAT-IIR-HALFBAND-008, scope=function)
    TYPED_TEST(iir_saturation, FullScaleDriveNeverWrapsInside) {
        headroom seen;
        drive_never_wraps<TypeParam, catenae::super_economy>(seen);
        drive_never_wraps<TypeParam, catenae::economy>(seen);
        drive_never_wraps<TypeParam, catenae::balanced>(seen);
        drive_never_wraps<TypeParam, catenae::transparent>(seen);
        const unsigned clipped = m::printable(seen.clipped);
        std::printf("[ measured ] %s: the largest joint under full-scale drive is %.3f of full scale (limit 4); %u "
                    "outputs past full scale, every one at the rail\n",
                    k_format<TypeParam>, seen.largest, clipped);
        EXPECT_GT(seen.clipped, 0u) << "the drives reach the output's saturation";
    }

    // ---- Silence afterwards --------------------------------------------------------------------

    /// After a full-scale drive, zeros leave every joint exactly zero within the stage's tail (no
    /// zero-input limit cycle: floor truncation in the first-order sections, magnitude truncation
    /// in the second-order ones), and after the whole tail the latch and the ring as well.
    template <typename S, typename Profile, std::uint32_t Divisor>
    void zero_within_the_tail(std::size_t& margin) {
        using v = catenae::storage_t<S>;
        for_each_shape<S, Profile, Divisor>([&margin](auto sh) {
            using stage   = typename decltype(sh)::stage;
            using chain_t = catenae::chain<stage>;
            for (const std::vector<v>& x : drives<v>()) {
                m::instance<chain_t> c;
                static_cast<void>(c.run(x));
                const auto&       st     = chain_t::template stage_state<0>(c.state());
                const std::size_t tail   = stage::tail_frames();
                std::size_t       frames = 0;
                const v           zero{};
                v                 sink[2] = {};
                while (!all_zero(st.joints) && frames <= tail) {
                    static_cast<void>(c.process(&zero, 1, sink));
                    ++frames;
                }
                ASSERT_LE(frames, tail) << "divisor " << Divisor;
                margin = std::min(margin, tail - frames);
                c.skip_zeros(tail - frames);
                ASSERT_TRUE(all_zero(st.joints) && all_zero(st.latch) && all_zero(st.ring)) << "divisor " << Divisor;
            }
        });
    }

    template <typename S, typename Profile>
    void profile_is_zero_within_its_tails(std::size_t& margin) {
        zero_within_the_tail<S, Profile, 1>(margin);
        zero_within_the_tail<S, Profile, 2>(margin);
        zero_within_the_tail<S, Profile, 4>(margin);
        zero_within_the_tail<S, Profile, 8>(margin);
    }

    // SampleRateTap's iir_fixed_test.FixedPointSilenceIsExactlyZeroAfterTheWindow.
    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TYPED_TEST(iir_saturation, AfterFullScaleDriveTheStateIsZeroWithinTheTail) {
        std::size_t margin = std::numeric_limits<std::size_t>::max();
        profile_is_zero_within_its_tails<TypeParam, catenae::super_economy>(margin);
        profile_is_zero_within_its_tails<TypeParam, catenae::economy>(margin);
        profile_is_zero_within_its_tails<TypeParam, catenae::balanced>(margin);
        profile_is_zero_within_its_tails<TypeParam, catenae::transparent>(margin);
        const unsigned slack = m::printable(margin);
        std::printf("[ measured ] %s: every joint reaches exactly zero inside its tail (least slack %u frames)\n",
                    k_format<TypeParam>, slack);
    }

} // namespace
