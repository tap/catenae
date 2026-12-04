/// @file test_rational_saturation.cpp
/// @brief rational's stages driven to full scale in every fixed format: noise and a sine
/// saturate and never wrap (CAT-RESAMPLE-007), and full-scale DC is exact from every phase
/// (CAT-RESAMPLE-002).
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_fixed_point.cpp at 4496888 (NOTICE.md):
// FixedPoint.FullScaleNoiseSaturatesNeverWraps and FixedPoint.FullScaleDcIsExactFromEveryPhase.
// The fingerprints' input is half of full scale, so no clip path runs there; here every window
// sum can pass full scale. Each output is held to the double stage's on the same input words,
// clamped to the format's range: a wrap would land about 2 away, in full-scale units. Q4.27 runs
// Q31's arithmetic on the same words, so its range is the word's and its bound Q31's; the
// fingerprints pin that below full scale only, and this pins it at the rails.
//
// The sine is not in SampleRateTap's rational battery (its bridge's and async's have one): a
// full-scale sine in the passband comes out a ripple above full scale at some phases, which is
// where a sum that wraps shows first.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/resample.h"
#include "test_rational_quality.h"

namespace {

    namespace q = catenae_test::rational_quality;

    template <typename T>
    class rational_saturation : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(rational_saturation, fixed_formats, );

    /// Under an emulator the double model runs in software: a quarter of the stream, which still
    /// clips at most outputs.
    constexpr std::size_t drive_frames = q::emulated ? 512 : 2048;

    /// Random +-full-scale noise: the densest drive, every window sum able to pass 1 by the
    /// filter's overshoot (SampleRateTap's stream: xorshift32 from 0x9E3779B9, its low bit).
    std::vector<double> full_scale_noise() {
        std::vector<double> x(drive_frames);
        std::uint32_t       s = 0x9E3779B9u;
        for (double& v : x) {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            v = (s & 1u) != 0u ? 1.0 : -1.0;
        }
        return x;
    }

    /// A full-scale sine at `cycles` cycles a frame, started at 1 radian so that it visits many
    /// phases near both rails.
    std::vector<double> full_scale_sine(double cycles) {
        std::vector<double> x(drive_frames);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = std::sin(2.0 * q::pi * cycles * static_cast<double>(i) + 1.0);
        }
        return x;
    }

    /// What one drive measured over one stage.
    struct drive_result {
        double      worst;   ///< the largest |format - clamp(double)|, in full-scale units
        std::size_t clipped; ///< the outputs the double model put outside the format's range
    };

    /// The stage in `S` against the double stage on exactly the samples `S` holds, clamped.
    template <typename S, typename Ratio, typename Profile>
    drive_result against_clamped_double(const std::vector<double>& x) {
        using v = catenae::storage_t<S>;
        std::vector<double> held(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            held[i] = static_cast<double>(q::to_sample<v>(x[i])) / q::full_scale<v>();
        }
        const std::vector<double> d   = q::run_units<catenae::rational<double, 1, Ratio, Profile>>(held);
        const std::vector<double> f   = q::run_units<catenae::rational<S, 1, Ratio, Profile>>(held);
        const double              low = static_cast<double>(std::numeric_limits<v>::min()) / q::full_scale<v>();
        drive_result              got{0.0, 0};
        EXPECT_EQ(d.size(), f.size());
        for (std::size_t i = 0; i < std::min(d.size(), f.size()); ++i) {
            got.worst = std::max(got.worst, std::fabs(f[i] - std::clamp(d[i], low, 1.0)));
            got.clipped += d[i] > 1.0 || d[i] < low ? 1u : 0u;
        }
        return got;
    }

    /// Every stage at a profile under one drive: the worst over the sixteen, each within `bound`.
    template <typename S, typename Profile, typename Drive>
    drive_result every_stage(double bound, const char* what, Drive&& drive) {
        drive_result all{0.0, 0};
        q::for_each_ratio([&]([[maybe_unused]] auto r) {
            using ratio            = typename decltype(r)::type;
            const drive_result got = against_clamped_double<S, ratio, Profile>(drive(ratio::value));
            EXPECT_LT(got.worst, bound) << ratio::up << "/" << ratio::down << " at "
                                        << q::profile_names[q::profile_index<Profile>()] << ", " << what;
            all.worst = std::max(all.worst, got.worst);
            all.clipped += got.clipped;
        });
        return all;
    }

    /// The bound: Q15's is its Q1.14 coefficients' rounding summed at full scale, Q31's and
    /// Q4.27's the 32-bit words'. SampleRateTap's, which measured 4.96e-4 and 1.5e-8.
    template <typename S>
    constexpr double saturation_bound() noexcept {
        return std::is_same<S, catenae::q15>::value ? 2e-3 : 1e-7;
    }

    // @relation(CAT-RESAMPLE-007, scope=function)
    TYPED_TEST(rational_saturation, FullScaleNoiseSaturatesNeverWraps) {
        const std::vector<double> x     = full_scale_noise();
        const auto                drive = [&](catenae::ratio) -> const std::vector<double>& { return x; };
        const drive_result        eco =
            every_stage<TypeParam, catenae::economy>(saturation_bound<TypeParam>(), "noise", drive);
        const drive_result tra =
            every_stage<TypeParam, catenae::transparent>(saturation_bound<TypeParam>(), "noise", drive);
        EXPECT_GT(eco.clipped, 0u) << "the drive never left the format's range: nothing was clipped";
        EXPECT_GT(tra.clipped, 0u) << "the drive never left the format's range: nothing was clipped";
        std::printf("[ measured ] full-scale noise, %u-bit words: worst |format - clamp(double)| %.2e over %u clipped "
                    "outputs (a wrap is about 2)\n",
                    q::printable(8 * sizeof(catenae::storage_t<TypeParam>)), std::max(eco.worst, tra.worst),
                    q::printable(eco.clipped + tra.clipped));
    }

    // @relation(CAT-RESAMPLE-007, scope=function)
    TYPED_TEST(rational_saturation, FullScaleSineSaturatesNeverWraps) {
        // A third of the passband's width below the stage's lower rate's Nyquist, in cycles a frame
        // of its input: inside every profile's passband, and no simple fraction of the rate.
        const auto drive = [](catenae::ratio r) {
            const double lower = r.up < r.down ? static_cast<double>(r.up) / static_cast<double>(r.down) : 1.0;
            return full_scale_sine(0.3141 * lower);
        };
        const drive_result eco =
            every_stage<TypeParam, catenae::economy>(saturation_bound<TypeParam>(), "a sine", drive);
        const drive_result tra =
            every_stage<TypeParam, catenae::transparent>(saturation_bound<TypeParam>(), "a sine", drive);
        EXPECT_GT(eco.clipped, 0u) << "the drive never left the format's range: nothing was clipped";
        EXPECT_GT(tra.clipped, 0u) << "the drive never left the format's range: nothing was clipped";
        std::printf("[ measured ] full-scale sine, %u-bit words: worst |format - clamp(double)| %.2e, %u outputs past "
                    "the rails in double\n",
                    q::printable(8 * sizeof(catenae::storage_t<TypeParam>)), std::max(eco.worst, tra.worst),
                    q::printable(eco.clipped + tra.clipped));
    }

    /// Full-scale DC at `level` comes out at exactly `level` at every output once the window has
    /// filled: the rows sum to their gain exactly and the one rounding lands on the input.
    template <typename S, typename Ratio, typename Profile>
    void full_scale_dc_is_exact(catenae::storage_t<S> level) {
        using stage                = catenae::rational<S, 1, Ratio, Profile>;
        using v                    = catenae::storage_t<S>;
        constexpr std::size_t l    = Ratio::up;
        constexpr std::size_t m    = Ratio::down;
        const std::size_t     fill = stage{}.tail_frames() + m;
        const std::vector<v>  x(fill + 2 * l * m + 4, level);
        const std::vector<v>  y    = q::run_words<stage>(x);
        const std::size_t     skip = fill * l / m + 1;
        ASSERT_GT(y.size(), skip + l) << l << "/" << m << ": every phase is read";
        for (std::size_t n = skip; n < y.size(); ++n) {
            ASSERT_EQ(y[n], level) << l << "/" << m << " at " << q::profile_names[q::profile_index<Profile>()]
                                   << ", output " << n;
        }
    }

    // @relation(CAT-RESAMPLE-002, scope=function)
    TYPED_TEST(rational_saturation, FullScaleDcIsExactFromEveryPhase) {
        using v = catenae::storage_t<TypeParam>;
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            q::for_each_ratio([]([[maybe_unused]] auto r) {
                using ratio = typename decltype(r)::type;
                full_scale_dc_is_exact<TypeParam, ratio, profile>(std::numeric_limits<v>::max());
                full_scale_dc_is_exact<TypeParam, ratio, profile>(std::numeric_limits<v>::min());
            });
        });
    }

} // namespace
