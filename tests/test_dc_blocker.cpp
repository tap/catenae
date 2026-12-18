/// @file test_dc_blocker.cpp
/// @brief The DC blocker's contract and limits (include/catenae/dc_blocker.h;
/// docs/design/feedback_delay.md section 5.1).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/dc_blocker.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::dc_blocker;

    template <typename S>
    class dc_blocker_typed : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(dc_blocker_typed, formats, );

    constexpr long double k_r = 0.999L;

    /// The response at f cycles a sample, (1 + R)/2 (1 - z^-1) / (1 - R z^-1).
    std::complex<long double> response(long double f) {
        const std::complex<long double> z1 = std::polar(1.0L, -2.0L * 3.14159265358979323846264L * f);
        return ((1.0L + k_r) / 2.0L) * (1.0L - z1) / (1.0L - (k_r * z1));
    }

    // Each frame of each channel is (1 + R)/2 (x - x1) + R y1, R = 0.999, its state at rest at
    // zero; in place and over separate buffers alike.
    //
    // @relation(CAT-DC-BLOCKER-001, scope=function)
    TYPED_TEST(dc_blocker_typed, EachFrameIsItsRecursion) {
        using sample = TypeParam;
        using stage  = dc_blocker<sample, 3>;
        static_assert(catenae::stage_traits<stage>::opted_in && stage::rests_at_zero, "a stage at rest at zero");
        const stage           b{};
        typename stage::state st{};
        catenae::no_workspace ws{};
        std::vector<sample>   in(3 * 500), out(in.size());
        std::uint32_t         seed = 3u;
        for (sample& v : in) {
            seed = (seed * 1664525u) + 1013904223u;
            v    = static_cast<sample>((static_cast<double>(seed >> 8) / 8388608.0) - 1.0);
        }
        EXPECT_EQ(b.run(st, ws, catenae::span<const sample>(in), catenae::span<sample>(out)), 500u);
        const sample norm = (sample{1} + sample(0.999)) * sample(0.5);
        for (std::size_t c = 0; c < 3; ++c) {
            sample x1 = sample{0}, y1 = sample{0};
            for (std::size_t n = 0; n < 500; ++n) {
                const sample x = in[(n * 3) + c];
                const sample y = (norm * (x - x1)) + (sample(0.999) * y1);
                EXPECT_EQ(static_cast<double>(out[(n * 3) + c]), static_cast<double>(y)) << c << " " << n;
                x1 = x;
                y1 = y;
            }
        }
        typename stage::state again{};
        std::vector<sample>   inplace = in;
        static_cast<void>(b.run(again, ws, catenae::span<const sample>(inplace), catenae::span<sample>(inplace)));
        EXPECT_TRUE(catenae_test::bit_equal(inplace, out));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b, 1000));
        EXPECT_TRUE(catenae_test::counts_are_exact(b, 2000));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(b, false, 64));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b, 1500));
    }

    // Its response is 0 at DC and 1 at Nyquist; its corner, where it is within 3 dB of Nyquist's
    // gain, 1.5923e-4 cycles a sample; its latency nominal the group delay at Nyquist and its
    // deviation R/(1 - R^2), the group delay at the corner less the nominal.
    //
    // @relation(CAT-DC-BLOCKER-002, scope=function)
    TEST(dc_blocker, ItsResponseAndLatencyAreItsClosedForms) {
        EXPECT_EQ(std::abs(response(0.0L)), 0.0L);
        EXPECT_NEAR(static_cast<double>(std::abs(response(0.5L))), 1.0, 1e-15);
        // cos w = 2R/(1 + R^2) at the corner.
        // So sin(w/2) = (1 - R)/sqrt(2 (1 + R^2)), and |H| = (1 + R) sin(w/2) / sqrt((1 - R)^2 +
        // 4 R sin^2(w/2)): forms without the cancellation an acos near 1 or a difference of z^-1
        // from 1 would have, so they hold where long double is no wider than double.
        const long double half   = (1.0L - k_r) / std::sqrt(2.0L * (1.0L + (k_r * k_r)));
        const long double corner = 2.0L * std::asin(half) / (2.0L * 3.14159265358979323846264L);
        EXPECT_NEAR(static_cast<double>(corner), 1.5923e-4, 5e-9);
        const long double magnitude =
            (1.0L + k_r) * half / std::sqrt(((1.0L - k_r) * (1.0L - k_r)) + (4.0L * k_r * half * half));
        EXPECT_NEAR(static_cast<double>(magnitude), std::sqrt(0.5), 1e-12);
        EXPECT_NEAR(static_cast<double>(std::abs(response(corner))), std::sqrt(0.5), 1e-9);
        const auto lat = dc_blocker<float, 1>::latency();
        EXPECT_NEAR(static_cast<double>(lat.nominal), static_cast<double>((1.0L - k_r) / (2.0L * (1.0L + k_r))), 1e-10);
        EXPECT_NEAR(static_cast<double>(lat.deviation), static_cast<double>(k_r / (1.0L - (k_r * k_r))), 1e-4);
        // The group delay, -d(phase)/dw, at Nyquist and at the corner.
        const auto group = [](long double f) {
            const long double h = 1e-9L;
            const long double a = std::arg(response(f + h)), b = std::arg(response(f - h));
            return -(a - b) / (2.0L * h * 2.0L * 3.14159265358979323846264L);
        };
        EXPECT_NEAR(static_cast<double>(group(0.5L - 1e-6L)), static_cast<double>(lat.nominal), 1e-6);
        // The deviation is the group delay at the corner less the nominal, (1 + R^2)/(2(1 - R^2))
        // less (1 - R)/(2(1 + R)), which is R/(1 - R^2).
        EXPECT_NEAR(static_cast<double>(group(corner)) - static_cast<double>(lat.nominal),
                    static_cast<double>(lat.deviation), 1e-3);
    }

    // Its tail is the frames R^n takes to fall to 1e-6, its residue 1e-6: a step of full scale,
    // then silence, leaves the output within the residue after the tail.
    //
    // @relation(CAT-DC-BLOCKER-003, scope=function)
    TYPED_TEST(dc_blocker_typed, ItsTailIsWhereRToTheNFallsToTheResidue) {
        using sample = TypeParam;
        EXPECT_EQ((dc_blocker<sample, 1>::tail_frames()),
                  static_cast<std::size_t>(std::ceil(std::log(1e-6) / std::log(0.999))));
        EXPECT_EQ((dc_blocker<sample, 1>::practical_tail_frames()), 13809u);
        EXPECT_EQ(static_cast<double>(dc_blocker<sample, 1>::flush_residue()), static_cast<double>(1.0e-6f));
        const dc_blocker<sample, 1>           b{};
        typename dc_blocker<sample, 1>::state st{};
        catenae::no_workspace                 ws{};
        sample                                x = sample{1};
        static_cast<void>(b.run(st, ws, catenae::span<const sample>(&x, 1), catenae::span<sample>(&x, 1)));
        double most = 0.0;
        for (std::size_t n = 1; n < 13809 + 2000; ++n) {
            sample y = sample{0};
            static_cast<void>(b.run(st, ws, catenae::span<const sample>(&y, 1), catenae::span<sample>(&y, 1)));
            if (n >= 13809) {
                most = std::max(most, std::fabs(static_cast<double>(y)));
            }
        }
        EXPECT_LE(most, 1e-6);
    }

    // A limit: its corner moves with the rate, and what a repeat loses at 20 and 40 Hz is the
    // card's at 48 and 192 kHz.
    //
    // @relation(CAT-DC-BLOCKER-004, scope=function)
    TEST(dc_blocker_limits, ItsCornerMovesWithTheRate) {
        const auto db = [](double hz, double rate) {
            return static_cast<double>(20.0L * std::log10(std::abs(response(static_cast<long double>(hz / rate)))));
        };
        EXPECT_NEAR(db(20.0, 48000.0), -0.592, 0.0005);
        EXPECT_NEAR(db(40.0, 48000.0), -0.156, 0.0005);
        EXPECT_NEAR(db(20.0, 192000.0), -5.233, 0.0005);
        EXPECT_NEAR(db(40.0, 192000.0), -1.998, 0.0005);
        const long double corner = std::acos(2.0L * k_r / (1.0L + (k_r * k_r))) / (2.0L * 3.14159265358979323846264L);
        EXPECT_NEAR(static_cast<double>(corner * 48000.0L), 7.643, 0.0005);
        EXPECT_NEAR(static_cast<double>(corner * 192000.0L), 30.573, 0.0005);
        // The stage's own output at 20 Hz at 48 kHz, its power over a second against the input's.
        const dc_blocker<double, 1>           b{};
        typename dc_blocker<double, 1>::state st{};
        catenae::no_workspace                 ws{};
        std::vector<double>                   tone(96000);
        for (std::size_t n = 0; n < tone.size(); ++n) {
            tone[n] = std::sin(2.0 * 3.14159265358979323846 * 20.0 * static_cast<double>(n) / 48000.0);
        }
        std::vector<double> out(tone.size());
        static_cast<void>(b.run(st, ws, catenae::span<const double>(tone), catenae::span<double>(out)));
        double p_in = 0.0, p_out = 0.0;
        for (std::size_t n = 48000; n < 96000; ++n) {
            p_in += tone[n] * tone[n];
            p_out += out[n] * out[n];
        }
        EXPECT_NEAR(10.0 * std::log10(p_out / p_in), -0.592, 0.002);
    }

    // A limit: without flush-to-zero its state settles on a subnormal after its input stops, and
    // stays there; with it, at zero.
    //
    // @relation(CAT-DC-BLOCKER-005, scope=function)
    TEST(dc_blocker_limits, WithoutFlushToZeroItsStateSettlesOnASubnormal) {
        if constexpr (catenae::detail::k_subnormal_control<float>) {
            for (const bool on : {false, true}) {
                if (catenae::detail::k_audit_level && on != (CATENAE_FLUSH_TO_ZERO != 0)) {
                    continue; // at audit the stage checks the build's setting
                }
                const catenae_test::flush_to_zero_scope scope(on);
                const dc_blocker<float, 1>              b{};
                typename dc_blocker<float, 1>::state    st{};
                catenae::no_workspace                   ws{};
                std::vector<float>                      x(1024, 0.0f);
                x[0] = 1.0f;
                static_cast<void>(b.run(st, ws, catenae::span<const float>(x), catenae::span<float>(x)));
                float before = 0.0f;
                for (int k = 0; k < 200; ++k) {
                    std::fill(x.begin(), x.end(), 0.0f);
                    before = st.y1[0];
                    static_cast<void>(b.run(st, ws, catenae::span<const float>(x), catenae::span<float>(x)));
                }
                if (on) {
                    EXPECT_EQ(std::fpclassify(st.y1[0]), FP_ZERO);
                }
                else {
                    EXPECT_EQ(std::fpclassify(st.y1[0]), FP_SUBNORMAL);
                    EXPECT_EQ(std::memcmp(&before, &st.y1[0], sizeof before), 0) << "it stays";
                }
            }
        }
    }

} // namespace
