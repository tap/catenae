/// @file test_bridge_design.cpp
/// @brief bridge's designs against their profiles' numbers: each prototype's passband and
/// stopband by a transform in double, and every branch's sum.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's bridge/tests/test_design.cpp at 4496888 (NOTICE.md), its eight
// MeetsSpec cases, as tests of the rows catenae's stage holds: the prototype is put together
// again from `coefficient()`, so what is measured is what the stage dots.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/bridge.h"
#include "catenae/profile.h"
#include "catenae_test/analysis.h"
#include "test_bridge_drive.h"

namespace {

    namespace bd = catenae_test::bridge_drive;

#if !defined(CATENAE_TEST_EMULATED)

    namespace an = catenae_test::analysis;

    /// The prototype a stage's rows are the branches of, L T taps at L times its input rate: tap
    /// t L + p is phase p's tap T - 1 - t, a row being held oldest frame first.
    template <typename Stage>
    std::vector<double> prototype() {
        constexpr std::size_t l = Stage::rate_ratio.up;
        constexpr std::size_t t = Stage::row_length();
        std::vector<double>   h(l * t);
        for (std::size_t p = 0; p < l; ++p) {
            for (std::size_t k = 0; k < t; ++k) {
                h[(t - 1 - k) * l + p] = static_cast<double>(Stage::coefficient(p, k));
            }
        }
        return h;
    }

    /// The gain in dB at `cycles` a tap over the gain L at DC, by the direct sum: a sine and a
    /// cosine a tap.
    double response_db(const std::vector<double>& h, std::size_t phases, double cycles) {
        double re = 0.0;
        double im = 0.0;
        for (std::size_t m = 0; m < h.size(); ++m) {
            const double angle = 2.0 * an::pi * cycles * static_cast<double>(m);
            re += h[m] * std::cos(angle);
            im -= h[m] * std::sin(angle);
        }
        return 20.0 * std::log10(std::hypot(re, im) / static_cast<double>(phases));
    }

    /// The same for a scan: the sine and the cosine are taken every 64 taps and turned by the
    /// tap's angle between, 64 rounding errors from the direct sum at most. A scan finds where
    /// the worst is; what a test holds to a bound is response_db() there.
    double scanned_db(const std::vector<double>& h, std::size_t phases, double cycles) {
        constexpr std::size_t stride = 64;
        const double          w      = 2.0 * an::pi * cycles;
        const double          cw     = std::cos(w);
        const double          sw     = std::sin(w);
        double                re     = 0.0;
        double                im     = 0.0;
        for (std::size_t from = 0; from < h.size(); from += stride) {
            double c = std::cos(w * static_cast<double>(from));
            double s = std::sin(w * static_cast<double>(from));
            for (std::size_t m = from; m < std::min(from + stride, h.size()); ++m) {
                re += h[m] * c;
                im -= h[m] * s;
                const double turned = c * cw - s * sw;
                s                   = s * cw + c * sw;
                c                   = turned;
            }
        }
        return 20.0 * std::log10(std::hypot(re, im) / static_cast<double>(phases));
    }

    /// What a scan looks for and where.
    struct scan {
        double from_hz;    ///< the first frequency
        double to_hz;      ///< the last, included when a step lands on it
        double step_hz;    ///< the step
        bool   from_unity; ///< the gain furthest from 0 dB, where false is the largest gain
    };

    /// The frequency a scan of the prototype `h`, at `prototype_rate`, is worst at.
    double worst_hz(const std::vector<double>& h, std::size_t phases, double prototype_rate, const scan& over) {
        double worst = -1e9;
        double at    = over.from_hz;
        for (std::size_t i = 0; over.from_hz + static_cast<double>(i) * over.step_hz <= over.to_hz; ++i) {
            const double hz   = over.from_hz + static_cast<double>(i) * over.step_hz;
            const double db   = scanned_db(h, phases, hz / prototype_rate);
            const double seen = over.from_unity ? std::fabs(db) : db;
            if (seen > worst) {
                worst = seen;
                at    = hz;
            }
        }
        return at;
    }

    /// The passband and the stopband of `Profile`'s design at `Ratio` against its numbers.
    template <typename Ratio, typename Profile>
    void passband_and_stopband_meet(const char* name) {
        using stage                      = catenae::bridge<double, 1, Ratio, Profile>;
        using design                     = typename stage::design;
        constexpr std::size_t     l      = Ratio::up;
        const double              rate   = static_cast<double>(l) * bd::input_rate<Ratio>;
        const std::vector<double> h      = prototype<stage>();
        const double              edge   = static_cast<double>(design::passband_hz);
        const double              spec   = -(static_cast<double>(design::attenuation_db) + 1.0);
        const double              stop   = bd::output_rate<Ratio> / 2.0;
        const double              in_hz  = worst_hz(h, l, rate, {0.0, edge, 250.0, true});
        const double              out_hz = worst_hz(h, l, rate, {stop, 4.0 * bd::input_rate<Ratio>, 100.0, false});
        const double              ripple = response_db(h, l, in_hz / rate);
        const double              depth  = response_db(h, l, out_hz / rate);
        EXPECT_NEAR(ripple, scanned_db(h, l, in_hz / rate), 1e-9) << name << ": the scan is the direct sum";
        EXPECT_NEAR(depth, scanned_db(h, l, out_hz / rate), 1e-6) << name << ": the scan is the direct sum";
        EXPECT_NEAR(ripple, 0.0, 0.01) << name << ": the passband at " << in_hz << " Hz";
        EXPECT_LT(depth, spec) << name << ": the stopband at " << out_hz << " Hz";
        std::printf("[ measured ] bridge %-21s L %3u, T %3u: passband to %5.0f Hz within %.5f dB (at %5.0f Hz), "
                    "stopband from %5.0f Hz %.2f dB (at %6.0f Hz, bound %.0f)\n",
                    name, static_cast<unsigned>(l), static_cast<unsigned>(stage::row_length()), edge, std::fabs(ripple),
                    in_hz, stop, depth, out_hz, spec);
    }

#endif

    /// The largest distance of a branch's sum from 1: each branch is its own filter at DC.
    template <typename Stage>
    double worst_branch_sum() {
        double worst = 0.0;
        for (std::size_t p = 0; p < Stage::rate_ratio.up; ++p) {
            double sum = 0.0;
            for (std::size_t k = 0; k < Stage::row_length(); ++k) {
                sum += static_cast<double>(Stage::coefficient(p, k));
            }
            worst = std::max(worst, std::fabs(sum - 1.0));
        }
        return worst;
    }

    /// The design of `Profile` at `Ratio`, in double, against the profile's numbers.
    template <typename Ratio, typename Profile>
    void meets_its_profile(const char* name) {
        // Every branch sums to 1 in double: no spur at a multiple of the output rate over L from
        // energy at DC, and what the fixed formats' row sums then keep exactly.
        EXPECT_LT((worst_branch_sum<catenae::bridge<double, 1, Ratio, Profile>>()), 1e-12) << name;
#if !defined(CATENAE_TEST_EMULATED)
        // Under an emulator a scan is a hundred million multiplies in software double, and the rows
        // are constants of the type, the same bits on every target: the hosted legs measure them.
        passband_and_stopband_meet<Ratio, Profile>(name);
#endif
    }

    // Each design going up, 44.1 to 48 kHz, meets its profile: flat within 0.01 dB from DC to the
    // passband edge every 250 Hz (a Kaiser design's passband ripple follows its stopband's depth:
    // a 70 dB profile's is about 0.003 dB), and A + 1 dB down from the output's Nyquist frequency,
    // 24 kHz, to four times the input rate every 100 Hz, past the first images. SampleRateTap's
    // UpSuperEconomyMeetsSpec, UpEconomyMeetsSpec, UpBalancedMeetsSpec and UpTransparentMeetsSpec.
    // @relation(CAT-BRIDGE-008, scope=function)
    TEST(bridge_design, EveryDesignGoingUpMeetsItsProfile) {
        meets_its_profile<bd::up, catenae::super_economy>("up at super_economy");
        meets_its_profile<bd::up, catenae::economy>("up at economy");
        meets_its_profile<bd::up, catenae::balanced>("up at balanced");
        meets_its_profile<bd::up, catenae::transparent>("up at transparent");
    }

    // The same going down, 48 to 44.1 kHz, where the stopband starts at 22.05 kHz and the designs
    // are half as long again and more for it. SampleRateTap's DownSuperEconomyMeetsSpec,
    // DownEconomyMeetsSpec, DownBalancedMeetsSpec and DownTransparentMeetsSpec.
    // @relation(CAT-BRIDGE-008, scope=function)
    TEST(bridge_design, EveryDesignGoingDownMeetsItsProfile) {
        meets_its_profile<bd::down, catenae::super_economy>("down at super_economy");
        meets_its_profile<bd::down, catenae::economy>("down at economy");
        meets_its_profile<bd::down, catenae::balanced>("down at balanced");
        meets_its_profile<bd::down, catenae::transparent>("down at transparent");
    }

} // namespace
