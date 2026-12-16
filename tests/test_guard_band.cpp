/// @file test_guard_band.cpp
/// @brief The guard band filter's contract (include/catenae/guard_band.h): both forms' arithmetic,
/// the stage contract, the order, latency and tails, and the FIR's taps in each format.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/guard_band.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::guard_phase;
    using catenae::half_band_kind;

    template <typename T>
    class guard_band_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(guard_band_formats, formats, );

    constexpr double k_pi = 3.141592653589793;

    /// x through the stage from rest in calls of `per_call` frames, in place when asked.
    template <typename Stage, typename V>
    std::vector<V> run_stage(const std::vector<V>& x, std::size_t per_call, bool in_place = false) {
        constexpr std::size_t ch = Stage::input_port::channels;
        const Stage           stage{};
        const auto            st = std::make_unique<typename Stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(stage, *st);
        std::vector<V>    y(x.size());
        std::vector<V>    io     = x;
        const std::size_t frames = x.size() / ch;
        for (std::size_t done = 0; done < frames;) {
            const std::size_t n   = std::min(per_call, frames - done);
            const V*          in  = in_place ? io.data() + done * ch : x.data() + done * ch;
            V*                out = in_place ? io.data() + done * ch : y.data() + done * ch;
            static_cast<void>(stage.run(*st, ws, catenae::span<const V>(in, n * ch), catenae::span<V>(out, n * ch)));
            done += n;
        }
        return in_place ? io : y;
    }

    template <typename S>
    std::vector<catenae::storage_t<S>> noise(std::size_t values, std::uint32_t seed) {
        catenae_test::signal               s(seed);
        std::vector<catenae::storage_t<S>> v(values);
        for (auto& x : v) {
            x = s.next<catenae::storage_t<S>>();
        }
        return v;
    }

    // ---- The arithmetic ----------------------------------------------------------------------

    /// One channel through the Chebyshev II's sections in transposed direct form II, in double.
    template <typename Design>
    std::vector<double> chebyshev(std::vector<double> x) {
        for (std::size_t i = 0; i < Design::count; ++i) {
            const double* c  = Design::sections.data() + 5 * i;
            double        z1 = 0.0;
            double        z2 = 0.0;
            for (double& v : x) {
                const double y = c[0] * v + z1;
                z1             = c[1] * v - c[3] * y + z2;
                z2             = c[2] * v - c[4] * y;
                v              = y;
            }
        }
        return x;
    }

    /// One channel through the FIR, its newest N inputs against the taps oldest first, in double.
    template <typename Design>
    std::vector<double> fir(const std::vector<double>& x) {
        constexpr std::size_t n = Design::taps.size();
        std::vector<double>   y(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            double acc = 0.0;
            for (std::size_t t = 0; t < n; ++t) {
                const std::size_t back = n - 1 - t; // the oldest tap first
                acc += i >= back ? Design::taps[t] * x[i - back] : Design::taps[t] * 0.0;
            }
            y[i] = acc;
        }
        return y;
    }

    template <half_band_kind Kind, typename Profile, guard_phase Form>
    void form_is_the_cards() {
        using stage                      = catenae::guard_band<double, 2, Kind, Profile, Form>;
        constexpr std::size_t     frames = 333;
        const std::vector<double> x      = noise<double>(frames * 2, 17);
        std::vector<double>       want(x.size());
        for (std::size_t c = 0; c < 2; ++c) {
            std::vector<double> mono(frames);
            for (std::size_t n = 0; n < frames; ++n) {
                mono[n] = x[2 * n + c];
            }
            std::vector<double> y;
            if constexpr (Form == guard_phase::linear) {
                y = fir<typename stage::design>(mono);
            }
            else {
                y = chebyshev<typename stage::design>(mono);
            }
            for (std::size_t n = 0; n < frames; ++n) {
                want[2 * n + c] = y[n];
            }
        }
        for (const std::size_t per_call : {std::size_t{1}, std::size_t{7}, std::size_t{64}, frames}) {
            for (const bool in_place : {false, true}) {
                const std::vector<double> got = run_stage<stage>(x, per_call, in_place);
                EXPECT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(double)), 0)
                    << (Form == guard_phase::linear ? "FIR" : "Chebyshev") << " order " << stage::order << ", calls of "
                    << per_call << (in_place ? ", in place" : "");
            }
        }
    }

    // @relation(CAT-GUARD-BAND-001, scope=function)
    TEST(guard_band, EachFormIsTheCards) {
        form_is_the_cards<half_band_kind::nonlinear, catenae::super_economy, guard_phase::nonlinear>();
        form_is_the_cards<half_band_kind::fir, catenae::economy, guard_phase::nonlinear>();
        form_is_the_cards<half_band_kind::near_linear, catenae::transparent, guard_phase::nonlinear>();
        form_is_the_cards<half_band_kind::nonlinear, catenae::super_economy, guard_phase::linear>();
        form_is_the_cards<half_band_kind::fir, catenae::balanced, guard_phase::linear>();
        form_is_the_cards<half_band_kind::near_linear, catenae::transparent, guard_phase::linear>();
    }

    /// Each channel of a two-channel run is a one-channel run of that channel; in place is not.
    template <typename S, half_band_kind Kind, typename Profile, guard_phase Form>
    void channels_are_alike() {
        using v                      = catenae::storage_t<S>;
        constexpr std::size_t frames = 211;
        const std::vector<v>  x      = noise<S>(frames * 2, 23);
        const std::vector<v>  both   = run_stage<catenae::guard_band<S, 2, Kind, Profile, Form>>(x, 9);
        EXPECT_EQ((run_stage<catenae::guard_band<S, 2, Kind, Profile, Form>>(x, 9, true)), both) << "in place";
        for (std::size_t c = 0; c < 2; ++c) {
            std::vector<v> mono(frames);
            for (std::size_t n = 0; n < frames; ++n) {
                mono[n] = x[2 * n + c];
            }
            const std::vector<v> one = run_stage<catenae::guard_band<S, 1, Kind, Profile, Form>>(mono, frames);
            for (std::size_t n = 0; n < frames; ++n) {
                ASSERT_EQ(std::memcmp(&both[2 * n + c], &one[n], sizeof(v)), 0) << "channel " << c << " frame " << n;
            }
        }
    }

    /// Any slack of the FIR's lines gives the same bits.
    template <typename S, half_band_kind Kind, typename Profile>
    void any_slack_is_the_same() {
        using v                      = catenae::storage_t<S>;
        using shipped                = catenae::guard_band<S, 2, Kind, Profile, guard_phase::linear>;
        constexpr std::size_t frames = 500;
        const std::vector<v>  x      = noise<S>(frames * 2, 29);
        const std::vector<v>  want   = run_stage<shipped>(x, frames);
        for (const std::size_t per_call : {std::size_t{1}, std::size_t{13}, frames}) {
            EXPECT_EQ((run_stage<catenae::guard_band<S, 2, Kind, Profile, guard_phase::linear, 0>>(x, per_call)), want)
                << "slack 0, calls of " << per_call;
            EXPECT_EQ((run_stage<catenae::guard_band<S, 2, Kind, Profile, guard_phase::linear, 1>>(x, per_call)), want)
                << "slack 1, calls of " << per_call;
            EXPECT_EQ((run_stage<catenae::guard_band<S, 2, Kind, Profile, guard_phase::linear, 300>>(x, per_call)),
                      want)
                << "slack 300, calls of " << per_call;
        }
    }

    template <typename Stage>
    void the_generic_tests_pass() {
        const Stage stage{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    // @relation(CAT-GUARD-BAND-001, scope=function)
    TYPED_TEST(guard_band_formats, ItKeepsTheStageContract) {
        the_generic_tests_pass<catenae::guard_band<TypeParam, 2, half_band_kind::nonlinear>>();
        the_generic_tests_pass<
            catenae::guard_band<TypeParam, 2, half_band_kind::fir, catenae::transparent, guard_phase::linear>>();
        channels_are_alike<TypeParam, half_band_kind::nonlinear, catenae::super_economy, guard_phase::nonlinear>();
        channels_are_alike<TypeParam, half_band_kind::fir, catenae::transparent, guard_phase::nonlinear>();
        channels_are_alike<TypeParam, half_band_kind::fir, catenae::economy, guard_phase::linear>();
        any_slack_is_the_same<TypeParam, half_band_kind::fir, catenae::super_economy>();
        using traits = catenae::stage_traits<catenae::guard_band<TypeParam, 2, half_band_kind::fir>>;
        static_assert(traits::is_frame_synchronous && traits::is_in_place && !traits::has_exact_latency,
                      "the Chebyshev II: 1:1, in place, no exact latency");
    }

    // ---- The order, latency and tails --------------------------------------------------------

    template <typename Profile, half_band_kind Kind>
    constexpr unsigned order = catenae::guard_band<float, 1, Kind, Profile>::order;

    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(guard_band, TheOrderIsTheCards) {
        using k = half_band_kind;
        static_assert(order<catenae::super_economy, k::nonlinear> == 5 && order<catenae::super_economy, k::fir> == 7
                          && order<catenae::super_economy, k::near_linear> == 7,
                      "super_economy: 5 behind the nonlinear half-band, else 7");
        static_assert(order<catenae::economy, k::nonlinear> == 7 && order<catenae::economy, k::fir> == 7
                          && order<catenae::balanced, k::nonlinear> == 7
                          && order<catenae::balanced, k::near_linear> == 7,
                      "economy and balanced: 7 behind every kind");
        static_assert(order<catenae::transparent, k::nonlinear> == 7 && order<catenae::transparent, k::fir> == 11
                          && order<catenae::transparent, k::near_linear> == 11,
                      "transparent: 7 behind the nonlinear half-band, else 11");
        using fir_economy = catenae::guard_band<double, 1, k::fir, catenae::economy, guard_phase::linear>;
        static_assert(catenae::stage_traits<fir_economy>::has_exact_latency
                          && fir_economy::exact_latency == (catenae::ratio{49, 2}),
                      "the FIR at economy: 50 taps, 49/2 frames");
        using fir_q15 = catenae::guard_band<catenae::q15, 1, k::fir, catenae::balanced, guard_phase::linear>;
        static_assert(fir_q15::exact_latency == (catenae::ratio{59, 2}) && fir_q15::tail_frames() == 59,
                      "Q15's own row at balanced: 60 taps");
        EXPECT_EQ(fir_economy{}.latency().nominal, 24.5f);
    }

    /// The Chebyshev II's impulse response's centroid is its nominal latency.
    template <half_band_kind Kind, typename Profile>
    void latency_is_the_dc_delay() {
        using stage           = catenae::guard_band<double, 1, Kind, Profile>;
        const std::size_t   n = 4 * stage::practical_tail_frames() + 64;
        std::vector<double> x(n, 0.0);
        x[0]                        = 1.0;
        const std::vector<double> h = run_stage<stage>(x, n);
        double                    s = 0.0;
        double                    m = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            s += h[i];
            m += static_cast<double>(i) * h[i];
        }
        EXPECT_NEAR(s, 1.0, 1e-9) << "unity at DC";
        EXPECT_NEAR(m / s, static_cast<double>(stage{}.latency().nominal), 1e-5) << "order " << stage::order;
    }

    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(guard_band, TheChebyshevsLatencyIsTheDelayAtDc) {
        latency_is_the_dc_delay<half_band_kind::nonlinear, catenae::super_economy>();
        latency_is_the_dc_delay<half_band_kind::fir, catenae::super_economy>();
        latency_is_the_dc_delay<half_band_kind::fir, catenae::economy>();
        latency_is_the_dc_delay<half_band_kind::fir, catenae::balanced>();
        latency_is_the_dc_delay<half_band_kind::nonlinear, catenae::transparent>();
        latency_is_the_dc_delay<half_band_kind::fir, catenae::transparent>();
    }

    /// Driven at full scale, then its tail of zeros: the next outputs are silence, but within the
    /// card's residue.
    template <typename S, half_band_kind Kind, typename Profile, guard_phase Form>
    void silent_after_the_tail() {
        using stage      = catenae::guard_band<S, 2, Kind, Profile, Form>;
        using v          = catenae::storage_t<S>;
        std::vector<v> x = noise<S>(300 * 2, 41);
        if constexpr (std::is_floating_point<v>::value) {
            for (v& e : x) {
                e = e < v{0} ? v{-1} : v{1};
            }
        }
        x.resize((300 + stage::tail_frames() + 64) * 2, v{0});
        const std::vector<v> y       = run_stage<stage>(x, x.size());
        constexpr double     residue = static_cast<double>(stage::flush_residue());
        for (std::size_t i = (300 + stage::tail_frames()) * 2; i < y.size(); ++i) {
            ASSERT_LE(std::fabs(static_cast<double>(y[i])), residue) << "order " << stage::order << " at " << i;
        }
    }

    // @relation(CAT-GUARD-BAND-002, CAT-STAGE-019, scope=function)
    TYPED_TEST(guard_band_formats, AfterItsTailTheOutputIsSilence) {
        using k                  = half_band_kind;
        using order5             = catenae::guard_band<TypeParam, 1, k::nonlinear, catenae::super_economy>;
        using value              = catenae::storage_t<TypeParam>;
        constexpr bool states    = order5::flush_residue() > 0.0f;
        constexpr bool unflushed = !catenae::format_traits<TypeParam>::is_fixed_point
                                   && !(CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<value>);
        static_assert(states == unflushed, "order 5 drains to zero but where no flush-to-zero governs a float");
        silent_after_the_tail<TypeParam, k::nonlinear, catenae::super_economy, guard_phase::nonlinear>();
        silent_after_the_tail<TypeParam, k::fir, catenae::economy, guard_phase::nonlinear>();
        silent_after_the_tail<TypeParam, k::fir, catenae::transparent, guard_phase::nonlinear>();
        silent_after_the_tail<TypeParam, k::fir, catenae::super_economy, guard_phase::linear>();
        silent_after_the_tail<TypeParam, k::near_linear, catenae::transparent, guard_phase::linear>();
    }

    /// In double, full scale decays by 120 dB within the Chebyshev II's practical tail.
    template <half_band_kind Kind, typename Profile>
    void practical_tail_reaches_120_db() {
        using stage = catenae::guard_band<double, 1, Kind, Profile>;
        std::vector<double> x(200);
        for (std::size_t n = 0; n < x.size(); ++n) {
            x[n] = (n / 5) % 2 == 0 ? 1.0 : -1.0;
        }
        x.resize(200 + stage::practical_tail_frames() + 64, 0.0);
        const std::vector<double> y = run_stage<stage>(x, x.size());
        for (std::size_t i = 200 + stage::practical_tail_frames(); i < y.size(); ++i) {
            ASSERT_LE(std::fabs(y[i]), 1e-6) << "order " << stage::order << " at " << i;
        }
    }

    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(guard_band, ThePracticalTailReaches120Db) {
        practical_tail_reaches_120_db<half_band_kind::nonlinear, catenae::super_economy>();
        practical_tail_reaches_120_db<half_band_kind::fir, catenae::super_economy>();
        practical_tail_reaches_120_db<half_band_kind::fir, catenae::economy>();
        practical_tail_reaches_120_db<half_band_kind::fir, catenae::balanced>();
        practical_tail_reaches_120_db<half_band_kind::nonlinear, catenae::transparent>();
        practical_tail_reaches_120_db<half_band_kind::fir, catenae::transparent>();
    }

    // ---- The FIR's taps ----------------------------------------------------------------------

    /// The largest |H(f)| of taps over `unity`, f from the stop edge to 1/2 on 16385 points, in dB.
    template <typename Table>
    double stopband_db(const Table& taps, double unity, double stop_edge) {
        double worst = 0.0;
        for (int g = 0; g <= 16384; ++g) {
            const double         f = stop_edge + (0.5 - stop_edge) * static_cast<double>(g) / 16384.0;
            std::complex<double> h{};
            for (std::size_t t = 0; t < taps.size(); ++t) {
                // A tap times e^(-i 2 pi f t): std::polar's magnitude must not be negative (libc++).
                const double a = -2.0 * k_pi * f * static_cast<double>(t);
                h += (static_cast<double>(taps[t]) / unity) * std::complex<double>(std::cos(a), std::sin(a));
            }
            worst = std::max(worst, std::abs(h));
        }
        return 20.0 * std::log10(worst);
    }

    /// The taps in a fixed format are symmetric and sum to twice the half's rounded sum.
    template <typename S, half_band_kind Kind, typename Profile>
    double taps_are_the_cards() {
        using stage                 = catenae::guard_band<S, 1, Kind, Profile, guard_phase::linear>;
        using traits                = catenae::sample_traits<catenae::storage_t<S>>;
        const auto&           taps  = stage::table();
        constexpr std::size_t n     = taps.size();
        double                exact = 0.0;
        std::int64_t          sum   = 0;
        for (std::size_t t = 0; t < n; ++t) {
            EXPECT_EQ(taps[t], taps[n - 1 - t]) << "tap " << t;
            sum += taps[t];
            exact += t < n / 2 ? stage::design::taps[t] * traits::coeff_scale : 0.0;
        }
        EXPECT_EQ(sum, 2 * std::llround(exact)) << "the half's sum, rounded, twice";
        return stopband_db(taps, traits::coeff_scale, stage::design::stop_edge);
    }

    // @relation(CAT-GUARD-BAND-004, CAT-GUARD-BAND-010, scope=function)
    TEST(guard_band, TheFirsTapsAreTheCards) {
        using k = half_band_kind;
        // Q15 at 70 dB runs DspTap's Q15 rows, which keep the tier from the stop edge.
        EXPECT_LE((taps_are_the_cards<catenae::q15, k::nonlinear, catenae::super_economy>()), -70.0);
        EXPECT_LE((taps_are_the_cards<catenae::q15, k::fir, catenae::super_economy>()), -70.0);
        EXPECT_LE((taps_are_the_cards<catenae::q15, k::fir, catenae::economy>()), -70.0);
        EXPECT_LE((taps_are_the_cards<catenae::q15, k::fir, catenae::balanced>()), -70.0);
        // At 120 dB the double rows' Q1.14 taps: format-limited, SampleRateTap's -70.9 and -69.2 dB.
        const double q15_tr7  = taps_are_the_cards<catenae::q15, k::nonlinear, catenae::transparent>();
        const double q15_tr11 = taps_are_the_cards<catenae::q15, k::fir, catenae::transparent>();
        EXPECT_NEAR(q15_tr7, -70.9, 0.1);
        EXPECT_NEAR(q15_tr11, -69.2, 0.1);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures on a host, to their tenth.
        EXPECT_NEAR(q15_tr7, -70.9, 0.05);
        EXPECT_NEAR(q15_tr11, -69.2, 0.05);
#endif
        std::printf("[ limit ] Q15's FIR at transparent: %.2f dB at order 7, %.2f at order 11\n", q15_tr7, q15_tr11);
        // Q31 keeps every design.
        EXPECT_LE((taps_are_the_cards<catenae::q31, k::fir, catenae::economy>()), -70.0);
        EXPECT_LE((taps_are_the_cards<catenae::q31, k::nonlinear, catenae::transparent>()), -120.0);
        EXPECT_LE((taps_are_the_cards<catenae::q31, k::fir, catenae::transparent>()), -120.0);
    }

} // namespace
