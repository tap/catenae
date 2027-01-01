/// @file test_response_fir.cpp
/// @brief An FIR's design and an FFT FIR's read at a frequency (include/catenae/response.h and
/// include/catenae/fft_fir_response.h), against their taps' own sums in long double.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/fft_fir.h"
#include "catenae/fft_fir_response.h"
#include "catenae/fir.h"
#include "catenae/response.h"
#include "catenae_test/fft_engines.h"
#include "response_support.h"

namespace {

    using catenae::complex;
    using catenae::fir_design;
    using catenae::fir_phase;
    using catenae::group_delay_at;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::response_at;
    using response_support::against_wide;
    using response_support::bits_of;
    using response_support::numbers;
    using response_support::wide;
    using response_support::wide_complex;

    template <typename T>
    class response_fir_formats : public ::testing::Test {};
    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(response_fir_formats, formats, );

    template <typename T>
    class response_fir_readings : public ::testing::Test {};
    using readings = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(response_fir_readings, readings, );

    /// The taps' sum and the delay of it at f: each turn's angle from a whole number of cycles, so
    /// that a late tap's keeps its digits.
    struct tap_sums {
        wide_complex h;
        wide         delay;
        wide         sizes; // the taps' magnitudes, added
    };

    template <typename S, typename C>
    tap_sums sums_of(const C* taps, std::size_t count, wide f) {
        const wide   unit   = 1 / static_cast<wide>(catenae::sample_traits<catenae::storage_t<S>>::coeff_scale);
        wide_complex h      = 0;
        wide_complex ramped = 0;
        wide         sizes  = 0;
        for (std::size_t k = 0; k < count; ++k) {
            const wide         turns = f * static_cast<wide>(k);
            const wide         angle = -2 * response_support::k_pi * (turns - std::round(turns));
            const wide         tap   = static_cast<wide>(taps[k]) * unit;
            const wide_complex term(tap * std::cos(angle), tap * std::sin(angle));
            h += term;
            ramped += term * static_cast<wide>(k);
            sizes += std::fabs(tap);
        }
        return {h, std::norm(h) > 0 ? (ramped / h).real() : wide{0}, sizes};
    }

    /// A design of `taps`, which it may view.
    template <typename S, std::size_t Taps>
    fir_design<S, Taps, fir_phase::any>
    design_of(const std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps>& taps) {
        using design = fir_design<S, Taps, fir_phase::any>;
        if constexpr (design::holds_by_value) {
            return design::from_table(taps, {0.0f, 0.0f});
        }
        else {
            return design::from_table(catenae::table_view<typename design::coefficient_type, Taps>(taps), {0.0f, 0.0f});
        }
    }

    /// Taps that do not mirror: a decaying low-pass and a little noise, about 0.9 at DC.
    template <typename S, std::size_t Taps>
    std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> taps_of(std::uint64_t seed) {
        std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> out{};
        numbers                                                                          draw(seed);
        for (std::size_t k = 0; k < Taps; ++k) {
            const auto   n     = static_cast<double>(k + 1);
            const double decay = std::exp(-6.0 * n / static_cast<double>(Taps));
            out[k]             = catenae::sample_traits<catenae::storage_t<S>>::make_coeff(
                (0.6 * std::sin(0.3 * n) / n + 2e-4 * (draw.next() - 0.5)) * decay);
        }
        return out;
    }

    /// The errors of readings against the taps' sums.
    struct errors {
        wide response = 0; // over the taps' magnitudes added
        wide delay    = 0; // over the larger of a frame and itself, where the response is -40 dB of them
    };

    template <typename S, typename R, std::size_t Taps>
    errors read_all(std::uint64_t seed, int points) {
        static std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> taps;
        taps              = taps_of<S, Taps>(seed);
        const auto design = design_of<S, Taps>(taps);
        errors     worst;
        for (int i = 0; i <= points; ++i) {
            const auto f = static_cast<R>(0.5 * (i == 0 ? 0.0 : std::pow(1e-4, 1.0 - static_cast<double>(i) / points)));
            const tap_sums   want = sums_of<S>(taps.data(), Taps, static_cast<wide>(f));
            const complex<R> got  = response_at(design, f);
            const wide off = std::abs(wide_complex(static_cast<wide>(got.re), static_cast<wide>(got.im)) - want.h);
            worst.response = std::fmax(worst.response, off / want.sizes);
            if (std::abs(want.h) > 0.01L * want.sizes) {
                worst.delay =
                    std::fmax(worst.delay, std::fabs(static_cast<wide>(group_delay_at(design, f)) - want.delay)
                                               / std::fmax(wide{1}, std::fabs(want.delay)));
            }
        }
        return worst;
    }

    // An FIR's design reads as the sum over its taps, in every format, and its delay, where the taps
    // do not mirror, as what the taps' sums give.
    // @relation(CAT-RESPONSE-013, CAT-RESPONSE-019, scope=function)
    TYPED_TEST(response_fir_formats, AnFirReadsAsTheSumOfItsTaps) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const int points = 20;
#else
        const int points = 200;
#endif
        const errors exact  = read_all<sample, double, 63>(3, points);
        const errors brief  = read_all<sample, float, 63>(3, points);
        const errors extent = read_all<sample, float, 1023>(5, points);
        std::printf("63 taps in double within %.3Lg, their delay %.3Lg; in float %.3Lg and %.3Lg; 1,023 in float %.3Lg "
                    "and %.3Lg\n",
                    exact.response, exact.delay, brief.response, brief.delay, extent.response, extent.delay);
        EXPECT_LT(exact.response, against_wide(1e-14L, 4e-14L));
        EXPECT_LT(exact.delay, against_wide(1e-12L, 4e-12L));
        EXPECT_LT(brief.response, 3e-6L);
        EXPECT_LT(brief.delay, 1e-4L);
        EXPECT_LT(extent.response, 3e-6L);
        EXPECT_LT(extent.delay, 1e-3L);
    }

    // Taps that mirror each other have their centre's delay at every frequency, on their zeros and
    // off them, whatever the design says of its phase: a mean of 64 reads 31.5 at each of its zeros, and
    // so do a symmetric and an antisymmetric FIR. The taps' own sums say the same where they can.
    // @relation(CAT-RESPONSE-014, scope=function)
    TYPED_TEST(response_fir_readings, MirroredTapsReadTheirCentre) {
        using real = TypeParam;
        std::array<real, 64> mean{};
        mean.fill(static_cast<real>(0.015625));
        const auto averaged = design_of<real, 64>(mean);
        for (int i = 0; i <= 64; ++i) {
            const real f = static_cast<real>(i) / static_cast<real>(128);
            EXPECT_EQ(group_delay_at(averaged, f), static_cast<real>(31.5)) << i;
            if (i % 2 == 0 && i > 0) {
                const complex<real> h = response_at(averaged, f);
                EXPECT_LT(std::hypot(h.re, h.im), static_cast<real>(1e-5)) << i;
            }
        }
        const std::array<real, 5> even   = {1, static_cast<real>(-0.3), static_cast<real>(0.1), static_cast<real>(-0.3),
                                            1};
        const std::array<real, 4> odd    = {1, static_cast<real>(0.25), static_cast<real>(-0.25), -1};
        const auto                linear = fir_design<real, 5, fir_phase::linear>::from_table(even);
        const auto                any    = design_of<real, 4>(odd);
        for (const real f : {real{0}, static_cast<real>(0.07), static_cast<real>(0.23), static_cast<real>(0.5)}) {
            EXPECT_EQ(group_delay_at(linear, f), real{2});
            EXPECT_EQ(group_delay_at(any, f), static_cast<real>(1.5));
            EXPECT_NEAR(static_cast<double>(sums_of<real>(even.data(), 5, static_cast<wide>(f)).delay), 2.0, 1e-12);
        }
        EXPECT_EQ(bits_of(static_cast<float>(group_delay_at(linear, real{0}))), bits_of(linear.latency().nominal));
    }

    /// An FIR with zeros on the circle, and its delay there: what its other zeros have and half a
    /// frame for each of its own.
    template <typename R>
    struct zeroed {
        std::array<R, 5> taps;
        R                at;
    };

    // On a zero of the circle an FIR whose taps do not mirror reads the limit of its delay: with one
    // zero there, or two; beside one within single precision of a step, what the taps' sums give a
    // little further off.
    // @relation(CAT-RESPONSE-014, CAT-RESPONSE-020, scope=function)
    TYPED_TEST(response_fir_readings, OnAZeroAnFirReadsItsLimit) {
        using real   = TypeParam;
        const auto c = [](double x) { return static_cast<real>(x); };
        // (1, 1/2, 1/4) after 1 + z^-2, 1 + z^-1 + z^-2, (1 + z^-1)^2 and (1 - z^-1)^2, every tap exact.
        const std::array<zeroed<real>, 4> all   = {{{{c(1), c(0.5), c(1.25), c(0.5), c(0.25)}, c(0.25)},
                                                    {{c(1), c(1.5), c(1.75), c(0.75), c(0.25)}, c(1.0 / 3.0)},
                                                    {{c(1), c(2.5), c(2.25), c(1), c(0.25)}, c(0.5)},
                                                    {{c(1), c(-1.5), c(0.25), c(0), c(0.25)}, c(0)}}};
        wide                              worst = 0;
        for (const zeroed<real>& one : all) {
            const auto design = design_of<real, 5>(one.taps);
            // The rest's delay: what (1, 1/2, 1/4) has there, and a frame for the two zeros.
            const std::array<real, 3> rest  = {c(1), c(0.5), c(0.25)};
            const wide                limit = sums_of<real>(rest.data(), 3, static_cast<wide>(one.at)).delay + 1;
            EXPECT_NEAR(static_cast<double>(group_delay_at(design, one.at)), static_cast<double>(limit), 1e-5)
                << one.at;
            // Beside it, in units of epsilon over the square of the distance in cycles.
            for (int i = 0; i < 400; ++i) {
                const double away = std::pow(10.0, -2.0 + (std::is_same<real, float>::value ? -3.5 : -9.0) * i / 400.0);
                const real   f    = one.at < c(0.5) ? one.at + c(away) : one.at - c(away);
                const wide   want = sums_of<real>(rest.data(), 3, static_cast<wide>(f)).delay + 1;
                const wide   off  = std::fabs(static_cast<wide>(group_delay_at(design, f)) - want);
                const wide   dist = std::fabs(static_cast<wide>(f) - static_cast<wide>(one.at));
                if (dist > 0) {
                    worst =
                        std::fmax(worst, off * dist * dist / static_cast<wide>(std::numeric_limits<real>::epsilon()));
                }
            }
        }
        std::printf("beside a zero on the circle, %s: the delay within %.3Lg of epsilon over the distance squared\n",
                    std::is_same<real, float>::value ? "float" : "double", worst);
        EXPECT_LT(worst, 0.5L);
        // A zero well beside the circle has its own delay, as large as it is.
        const std::array<real, 5> beside = {c(1), c(0.5), c(1.251), c(0.5005), c(0.25025)};
        EXPECT_NEAR(static_cast<double>(group_delay_at(design_of<real, 5>(beside), c(0.25))), 2001.8, 0.2);
    }

    /// An FFT FIR's design of `taps`, and what it is made in.
    template <typename S, std::size_t Taps, std::size_t Hop>
    struct spectrum {
        using design = catenae::fft_fir_design<S, Taps, Hop, fir_phase::any>;
        typename design::table_type                         table;
        std::array<complex<double>, design::workspace_size> workspace;
    };

    /// The worst reading of an FFT FIR at bins, beside them and between them, of either sign, against
    /// its taps' sum: over the taps' magnitudes added.
    template <typename S, typename R, std::size_t Taps, std::size_t Hop>
    wide read_spectrum(int points) {
        static spectrum<S, Taps, Hop>                                                           made;
        static std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> taps;
        taps = taps_of<S, Taps>(11);
        const auto design =
            spectrum<S, Taps, Hop>::design::from_taps(design_of<S, Taps>(taps), made.table, made.workspace);
        EXPECT_TRUE(design.has_value());
        wide worst = 0;
        for (int i = 0; i <= points && design.has_value(); ++i) {
            double at = 0.5 * i / points;
            if (i % 4 == 0) {
                at = std::round(at * 2.0 * static_cast<double>(Hop)) / (2.0 * static_cast<double>(Hop));
            }
            const auto       f    = static_cast<R>(i % 4 == 1 ? at - 1e-6 : (i % 4 == 2 ? -at : at));
            const tap_sums   want = sums_of<S>(taps.data(), Taps, static_cast<wide>(f));
            const complex<R> got  = response_at(*design, f);
            worst =
                std::fmax(worst, std::abs(wide_complex(static_cast<wide>(got.re), static_cast<wide>(got.im)) - want.h)
                                     / want.sizes);
        }
        return worst;
    }

    // An FFT FIR's design reads as the taps it was made of at every frequency, at its bins and
    // between them: to the rounding of its bins, in the type it is read in.
    // @relation(CAT-RESPONSE-015, scope=function)
    TEST(response_fft_fir, ASpectrumReadsAsItsTapsAtAnyFrequency) {
#if defined(CATENAE_TEST_EMULATED)
        const int points = 12;
#else
        const int points = 120;
#endif
        const wide brief  = read_spectrum<float, float, 65, 64>(points);
        const wide exact  = read_spectrum<double, double, 65, 64>(points);
        const wide words  = read_spectrum<q31, float, 65, 64>(points);
        const wide wider  = read_spectrum<q4_27, double, 65, 64>(points);
        const wide extent = read_spectrum<float, float, 513, 512>(points);
        std::printf("an FFT FIR's reading over its taps' sum: float %.3Lg, double %.3Lg, q31 in float %.3Lg, Q4.27 in "
                    "double %.3Lg; 513 taps in float %.3Lg\n",
                    brief, exact, words, wider, extent);
        EXPECT_LT(brief, 1e-6L);
        EXPECT_LT(exact, against_wide(2e-15L, 1e-14L));
        EXPECT_LT(words, 1e-6L);
        EXPECT_LT(wider, 1e-8L);
        EXPECT_LT(extent, 1e-6L);
    }

    // At a bin the reading is that bin's word, no other entering; a frequency is folded and one that is
    // not finite is not read, as every design's.
    // @relation(CAT-RESPONSE-015, CAT-RESPONSE-004, CAT-RESPONSE-005, scope=function)
    TEST(response_fft_fir, AtABinItReadsTheBin) {
        constexpr std::size_t hop = 16;
        using design              = catenae::fft_fir_design<float, 17, hop, fir_phase::any>;
        std::array<complex<float>, hop + 1> bins{};
        for (std::size_t k = 0; k <= hop; ++k) {
            const auto n = static_cast<float>(k);
            bins[k]      = {0.01f * n - 0.05f, k == 0 || k == hop ? 0.0f : 0.02f * n};
        }
        const auto read = design::from_table(catenae::table_view<complex<float>, hop + 1>(bins), {8.0f, 8.0f});
        for (std::size_t k = 0; k <= hop; ++k) {
            const float          f = static_cast<float>(k) / 32.0f;
            const complex<float> h = response_at(read, f);
            EXPECT_NEAR(h.re, bins[k].re * 16.0f, 2e-6f) << k; // the bins are the spectrum times 2 / 32
            EXPECT_NEAR(h.im, bins[k].im * 16.0f, 2e-6f) << k;
            EXPECT_EQ(response_at(read, f + 1.0f).re, h.re);
            EXPECT_EQ(response_at(read, -f).im, -h.im);
        }
        EXPECT_TRUE(std::isnan(response_at(read, std::numeric_limits<float>::infinity()).re));
        EXPECT_TRUE(std::isnan(response_at(read, std::numeric_limits<double>::quiet_NaN()).im));
    }

} // namespace
