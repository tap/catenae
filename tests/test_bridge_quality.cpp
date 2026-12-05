/// @file test_bridge_quality.cpp
/// @brief bridge's quality on its own output: a passband tone's SNR in every format, a stopband
/// tone's products against the profile's stopband, two channels' tones, and Q31 against float.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's bridge/tests/test_converter.cpp and test_converter_fixed_point.cpp
// at 4496888 (NOTICE.md), as tests of catenae's stage measured with the battery's instruments
// (catenae_test/analysis.h). A threshold is SampleRateTap's where it had one for the format, the
// direction and the profile, about 4 dB under what it measured; each test prints what it measured
// here.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "bridge_vectors.h"
#include "catenae/bridge.h"
#include "catenae/profile.h"
#include "catenae_test/analysis.h"
#include "test_bridge_drive.h"

namespace {

    namespace an = catenae_test::analysis;
    namespace bd = catenae_test::bridge_drive;

#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t tone_frames   = std::size_t{1} << 13; // under an emulator a fit's sines are the budget
    constexpr int         probe_step_hz = 1000;
#else
    constexpr std::size_t tone_frames   = std::size_t{1} << 16; // SampleRateTap's
    constexpr int         probe_step_hz = 100;
#endif

    template <typename T>
    class bridge_quality_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(bridge_quality_formats, formats, );

    template <typename S>
    const char* format_name() {
        // One return: MSVC calls a return after an `if constexpr` that returned unreachable.
        return std::is_same<S, float>::value ? "float"
                                             : (std::is_same<S, double>::value
                                                    ? "double"
                                                    : (std::is_same<S, catenae::q15>::value
                                                           ? "Q15"
                                                           : (std::is_same<S, catenae::q31>::value ? "Q31" : "Q4.27")));
    }

    template <typename Profile>
    const char* profile_name() {
        return std::is_same<Profile, catenae::super_economy>::value
                   ? "super_economy"
                   : (std::is_same<Profile, catenae::economy>::value
                          ? "economy"
                          : (std::is_same<Profile, catenae::balanced>::value ? "balanced" : "transparent"));
    }

    /// One channel of an interleaved stream past the stage's fill, as the instruments take it.
    template <typename Stage>
    std::vector<typename Stage::input_port::value_type>
    steady(const std::vector<typename Stage::input_port::value_type>& y, std::size_t channel) {
        constexpr std::size_t                               ch = Stage::input_port::channels;
        std::vector<typename Stage::input_port::value_type> tail;
        for (std::size_t n = bd::fill<Stage>; n < y.size() / ch; ++n) {
            tail.push_back(y[n * ch + channel]);
        }
        return tail;
    }

    /// A tone of `hz` at half of 1.0 through the mono stage of S at `Ratio` and `Profile`, fitted
    /// past the fill at the frequency it has at the output rate, tracked.
    template <typename S, typename Ratio, typename Profile>
    an::sine_fit fit_of_a_tone(double hz) {
        using stage    = catenae::bridge<S, 1, Ratio, Profile>;
        const auto x   = bd::tone<S>(0.5, hz / bd::input_rate<Ratio>, tone_frames);
        const auto y   = steady<stage>(bd::converted<stage>(x), 0);
        const auto fit = an::fit_sine_tracked(y, hz / bd::output_rate<Ratio>, bd::exponent<S>);
        std::printf("[ measured ] bridge %3u/%3u %-11s %-6s %5.0f Hz at 0.5: amplitude %.7f, SNR %.1f dB\n",
                    static_cast<unsigned>(Ratio::up), static_cast<unsigned>(Ratio::down), profile_name<Profile>(),
                    format_name<S>(), hz, fit.amplitude, an::snr_db(fit));
        return fit;
    }

    /// SampleRateTap's threshold for S, in dB: `q15` in Q15, whose floor is the format's, `other`
    /// in every other format, whose floor is the filter's.
    template <typename S>
    constexpr double threshold(double other, double q15) noexcept {
        return std::is_same<S, catenae::q15>::value ? q15 : other;
    }

    // 997 Hz at half scale going down, 48 to 44.1 kHz. What the fit leaves is not aliasing (a 997 Hz
    // tone's decimation aliases are ultrasonic by arithmetic) but imaging: the images at k 48000 +/-
    // 997 Hz survive at the stopband's depth and fold into the band (47003 Hz to 2903 Hz). At economy
    // that floor is 91.3 dB in float, double, Q31 and Q4.27 (SampleRateTap's float: 91.3, its
    // threshold 85), and transparent's is 137.9 dB in float, whose sums are float's (D36), and 147 dB
    // in double, Q31 and Q4.27 (threshold 115). Q15's floor is the format: 76.5 dB at economy
    // (threshold 72) and, on purpose, less at transparent, 72.8 dB (threshold 68), since the Q1.14
    // coefficients' noise grows with the 184 taps while a 120 dB filter buys nothing 16 bits can hold.
    // SampleRateTap's PassbandSineEconomyHitsTheImagingFloor, PassbandSineIsTransparentTransparent,
    // Q15SineQualityEconomyDown, Q15SineQualityTransparentDown and Q31SineQualityTransparentDown; the
    // thresholds in double, Q4.27 and Q31 at economy are float's, which SampleRateTap did not measure.
    // @relation(CAT-BRIDGE-009, scope=function)
    TYPED_TEST(bridge_quality_formats, APassbandToneGoingDownKeepsItsProfilesSnr) {
        const an::sine_fit at_economy = fit_of_a_tone<TypeParam, bd::down, catenae::economy>(997.0);
        EXPECT_NEAR(at_economy.amplitude, 0.5, 1e-4);
        EXPECT_GT(an::snr_db(at_economy), threshold<TypeParam>(85.0, 72.0));
        const an::sine_fit at_transparent = fit_of_a_tone<TypeParam, bd::down, catenae::transparent>(997.0);
        EXPECT_GT(an::snr_db(at_transparent), threshold<TypeParam>(115.0, 68.0));
    }

    // The same going up, 44.1 to 48 kHz: 86.2 dB at economy (SampleRateTap's Q31SineQualityEconomyUp,
    // threshold 80) and 140.3 dB in float, 153 dB in double, Q31 and Q4.27 at transparent; in Q15
    // 78.2 and 76.0 dB. SampleRateTap measured Q31 at economy alone going up: the other formats are
    // held to its threshold there, transparent to the threshold it has going down, and Q15 to its
    // thresholds going down, its floor being the format's in either direction.
    // @relation(CAT-BRIDGE-009, scope=function)
    TYPED_TEST(bridge_quality_formats, APassbandToneGoingUpKeepsItsProfilesSnr) {
        const an::sine_fit at_economy = fit_of_a_tone<TypeParam, bd::up, catenae::economy>(997.0);
        EXPECT_GT(an::snr_db(at_economy), threshold<TypeParam>(80.0, 72.0));
        const an::sine_fit at_transparent = fit_of_a_tone<TypeParam, bd::up, catenae::transparent>(997.0);
        EXPECT_GT(an::snr_db(at_transparent), threshold<TypeParam>(115.0, 68.0));
    }

    /// The level in dBFS of what a stream holds at `hz` of the rate 44.1 kHz, by a fit there.
    template <typename V>
    double probe_dbfs(const std::vector<V>& y, double hz) {
        return 20.0 * std::log10(an::fit_sine(y, hz / 44100.0).amplitude + 1e-12);
    }

    /// `frames` frames of a 23 kHz tone at half scale going down at `Profile`: the worst product
    /// in the audio band, probed every `probe_step_hz` from 100 Hz to 19.9 kHz, held to the
    /// profile's stopband with its 1 dB to spare below the tone.
    template <typename S, typename Profile>
    std::vector<S> products_of_a_stopband_tone(std::size_t frames) {
        using stage        = catenae::bridge<S, 1, bd::down, Profile>;
        const auto   y     = steady<stage>(bd::converted<stage>(bd::tone<S>(0.5, 23000.0 / 48000.0, frames)), 0);
        const double spec  = -6.0 - (static_cast<double>(stage::design::attenuation_db) + 1.0);
        double       worst = -1e9;
        int          at_hz = 0;
        for (int hz = 100; hz < 20000; hz += probe_step_hz) {
            const double level = probe_dbfs(y, static_cast<double>(hz));
            EXPECT_LT(level, spec) << profile_name<Profile>() << " in " << format_name<S>() << " at " << hz << " Hz";
            if (level > worst) {
                worst = level;
                at_hz = hz;
            }
        }
        std::printf("[ measured ] bridge 147/160 %-13s %-6s 23 kHz at 0.5: 21.1 kHz alias %.1f dBFS, 19.1 kHz image "
                    "%.1f dBFS, worst in band %.1f dBFS at %d Hz (bound %.0f)\n",
                    profile_name<Profile>(), format_name<S>(), probe_dbfs(y, 21100.0), probe_dbfs(y, 19100.0), worst,
                    at_hz, spec);
        return y;
    }

    // A 23 kHz tone at 48 kHz is in the stopband going down, and leaves two kinds of product. Its
    // decimation alias folds to 44100 - 23000 = 21.1 kHz, above the audio band by arithmetic and at
    // the stopband's depth. Its image at 48000 - 23000 = 25 kHz survives at that depth too and folds
    // into the band, to 44100 - 25000 = 19.1 kHz: a product in the band is bounded by the stopband,
    // not absent, which is a 70 dB profile's honest limit. SampleRateTap's
    // StopbandToneProductsAreBoundedByTheSpec at economy in float: the alias with its 3 dB of grace,
    // the band A + 1 dB below the tone, and the worst product in the band the image, below -80 dBFS
    // (-96.0 here, as SampleRateTap measured). The band's bound is the profile's, so it is asked
    // here of double and of the other profiles too, over a quarter of the frames: at balanced the
    // image is -85.1 dBFS, at transparent -140.9 against -127.
    // @relation(CAT-BRIDGE-009, scope=function)
    TEST(bridge_quality, AStopbandTonesProductsAreBoundedByTheSpec) {
        const std::vector<float> y = products_of_a_stopband_tone<float, catenae::economy>(tone_frames);
        EXPECT_LT(probe_dbfs(y, 21100.0), -6.0 - 71.0 + 3.0);
        EXPECT_LT(probe_dbfs(y, 19100.0), -80.0);
        products_of_a_stopband_tone<float, catenae::transparent>(tone_frames / 4);
#if !defined(CATENAE_TEST_EMULATED) // under an emulator, the default profile and the deepest alone
        const std::vector<double> d = products_of_a_stopband_tone<double, catenae::economy>(tone_frames / 4);
        EXPECT_LT(probe_dbfs(d, 21100.0), -6.0 - 71.0 + 3.0);
        EXPECT_LT(probe_dbfs(d, 19100.0), -80.0);
        products_of_a_stopband_tone<float, catenae::super_economy>(tone_frames / 4);
        products_of_a_stopband_tone<float, catenae::balanced>(tone_frames / 4);
        products_of_a_stopband_tone<double, catenae::transparent>(tone_frames / 4);
#endif
    }

    // Two tones, one a channel, through one stereo stage at transparent, whose floor puts the
    // filter's own products far below what is asked: each channel carries its own tone at its
    // amplitude, and the first is bit for bit a mono stage's on the same frames. A fit at the other
    // channel's frequency could not show that there is no crosstalk: the rectangular window's
    // leakage of the channel's own tone floors such a probe near -87 dB. SampleRateTap's
    // TwoChannelsAreIndependent.
    // @relation(CAT-BRIDGE-001, CAT-BRIDGE-009, scope=function)
    TEST(bridge_quality, EachChannelCarriesItsOwnTone) {
        using stereo                 = catenae::bridge_to_44k1<float, 2, catenae::transparent>;
        using mono                   = catenae::bridge_to_44k1<float, 1, catenae::transparent>;
        constexpr std::size_t frames = tone_frames / 2;
        const auto            left   = bd::tone<float>(0.5, 997.0 / 48000.0, frames);
        const auto            right  = bd::tone<float>(0.5, 6000.0 / 48000.0, frames);
        std::vector<float>    x(2 * frames);
        for (std::size_t i = 0; i < frames; ++i) {
            x[2 * i]     = left[i];
            x[2 * i + 1] = right[i];
        }
        const std::vector<float> y  = bd::converted<stereo>(x);
        const an::sine_fit       f0 = an::fit_sine_tracked(steady<stereo>(y, 0), 997.0 / 44100.0);
        const an::sine_fit       f1 = an::fit_sine_tracked(steady<stereo>(y, 1), 6000.0 / 44100.0);
        EXPECT_NEAR(f0.amplitude, 0.5, 1e-3);
        EXPECT_NEAR(f1.amplitude, 0.5, 1e-3);
        const std::vector<float> y0 = bd::converted<mono>(left);
        ASSERT_EQ(y.size(), 2 * y0.size());
        std::size_t differing = 0;
        for (std::size_t i = 0; i < y0.size(); ++i) {
            differing += std::memcmp(&y[2 * i], &y0[i], sizeof(float)) != 0 ? 1u : 0u;
        }
        EXPECT_EQ(differing, 0u);
        std::printf("[ measured ] bridge 147/160 transparent stereo: 997 Hz at %.7f, 6 kHz at %.7f, SNR %.1f and %.1f "
                    "dB\n",
                    f0.amplitude, f1.amplitude, an::snr_db(f0), an::snr_db(f1));
    }

    /// The worst difference, in units of 1.0, between the stage in the fixed format S and the one
    /// in the floating format F over the scipy leg's noise, each from rest in one call.
    template <typename S, typename F, typename Ratio, typename Profile>
    double worst_from(const char* reference) {
        constexpr std::size_t              frames = sizeof catenae_test::bridge_vectors::input / sizeof(float);
        const float*                       input  = catenae_test::bridge_vectors::input;
        std::vector<F>                     xf(frames);
        std::vector<catenae::storage_t<S>> xq(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            xf[i] = static_cast<F>(input[i]);
            xq[i] = bd::word<S>(static_cast<double>(input[i]));
        }
        const auto yf = bd::converted<catenae::bridge<F, 1, Ratio, Profile>>(xf);
        const auto yq = bd::converted<catenae::bridge<S, 1, Ratio, Profile>>(xq);
        EXPECT_EQ(yf.size(), yq.size());
        double worst = 0.0;
        for (std::size_t n = 0; n < yq.size(); ++n) {
            worst = std::max(worst, std::fabs(static_cast<double>(yq[n]) / bd::unity<S> - static_cast<double>(yf[n])));
        }
        std::printf("[ measured ] bridge %3u/%3u %-11s %-5s against %-6s: worst |diff| %.3e (%.1f dB)\n",
                    static_cast<unsigned>(Ratio::up), static_cast<unsigned>(Ratio::down), profile_name<Profile>(),
                    format_name<S>(), reference, worst, 20.0 * std::log10(worst + 1e-18));
        return worst;
    }

    // Q31 follows the floating formats frame for frame on the noise the scipy leg uses (1000 frames
    // at 0.9 of full scale): within 1e-6 of float, SampleRateTap's Q31MatchesFloatDownEconomy and
    // Q31MatchesFloatUpTransparent, here in each direction at both profiles and in Q4.27 as well,
    // which holds the same values four bits lower. The difference from float is float's own
    // rounding, its sums being float's (D36): 1.5e-7 at most. From double it is the fixed format's,
    // 3.1e-9 in Q31 and 7.9e-9 in Q4.27, held to the same 1e-6.
    // @relation(CAT-BRIDGE-001, CAT-BRIDGE-010, scope=function)
    TEST(bridge_quality, Q31FollowsFloat) {
        EXPECT_LT((worst_from<catenae::q31, float, bd::down, catenae::economy>("float")), 1e-6);
        EXPECT_LT((worst_from<catenae::q31, float, bd::up, catenae::transparent>("float")), 1e-6);
        EXPECT_LT((worst_from<catenae::q31, float, bd::up, catenae::economy>("float")), 1e-6);
        EXPECT_LT((worst_from<catenae::q31, float, bd::down, catenae::transparent>("float")), 1e-6);
        EXPECT_LT((worst_from<catenae::q4_27, float, bd::down, catenae::economy>("float")), 1e-6);
        EXPECT_LT((worst_from<catenae::q4_27, float, bd::up, catenae::transparent>("float")), 1e-6);
        EXPECT_LT((worst_from<catenae::q31, double, bd::down, catenae::economy>("double")), 1e-6);
        EXPECT_LT((worst_from<catenae::q31, double, bd::up, catenae::transparent>("double")), 1e-6);
        EXPECT_LT((worst_from<catenae::q4_27, double, bd::down, catenae::economy>("double")), 1e-6);
    }

} // namespace
