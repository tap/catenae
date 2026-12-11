/// @file test_window.cpp
/// @brief The STFT's windows (include/catenae/window.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "analyzer_support.h"
#include "catenae/check.h"
#include "catenae/window.h"
#include "catenae_test/check_trap.h"

#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif

namespace {

    /// The longest constants checked: 8192, the longest there is, or a bare-metal leg's 4096
    /// (CATENAE_TEST_MAX_FFT_N): every shape at 8192 in both formats is 245,820 bytes of flash, which
    /// the M55's image does not have room for beside the rest of the battery.
    constexpr std::size_t k_longest = CATENAE_TEST_MAX_FFT_N < 8192 ? CATENAE_TEST_MAX_FFT_N : 8192;

    /// from_spec()'s length past the constants checked.
    constexpr std::size_t k_made = 2 * k_longest;

    /// The longest q15 and q31 constants checked: 8192 hosted and on Hexagon, and 512 on the
    /// bare-metal legs, the M55's code region having no room for every fixed-point shape at 4096
    /// (61,470 bytes) beside the rest of the battery; from_spec() is checked against the formula there.
    constexpr std::size_t k_fixed_longest = CATENAE_TEST_MAX_FFT_N < 8192 ? 512 : 8192;

    template <typename T>
    class window : public ::testing::Test {};

    using floating = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(window, floating, );

    constexpr double k_pi = 3.141592653589793238462643383279502884;

    /// Each named window's formula, at t = 2 pi n / N, in double from libm's cosines.
    double formula(catenae::window_shape shape, std::size_t n, std::size_t size) {
        const double t = 2.0 * k_pi * double(n) / double(size);
        switch (shape) {
        case catenae::window_shape::hann:
            return 0.5 - 0.5 * std::cos(t);
        case catenae::window_shape::sqrt_hann:
            return std::sin(0.5 * t);
        case catenae::window_shape::hamming:
            return 0.54 - 0.46 * std::cos(t);
        case catenae::window_shape::blackman:
            return 0.42 - 0.5 * std::cos(t) + 0.08 * std::cos(2.0 * t);
        case catenae::window_shape::blackman_harris:
            return 0.35875 - 0.48829 * std::cos(t) + 0.14128 * std::cos(2.0 * t) - 0.01168 * std::cos(3.0 * t);
        }
        return 0.0;
    }

    constexpr catenae::window_shape k_shapes[] = {catenae::window_shape::hann, catenae::window_shape::sqrt_hann,
                                                  catenae::window_shape::hamming, catenae::window_shape::blackman,
                                                  catenae::window_shape::blackman_harris};

    /// A window's every value against its formula: within S's rounding, plus libm's cosines'
    /// cancellation (1e-15 absolute in double).
    template <typename T, std::size_t N>
    void expect_formula(const catenae::window_design<T, N>& w, catenae::window_shape shape) {
        const double tolerance = std::is_same<T, float>::value ? 6e-8 : 2e-15;
        for (std::size_t n = 0; n < N; ++n) {
            const double want = formula(shape, n, N);
            ASSERT_NEAR(static_cast<double>(w[n]), want, tolerance * (1.0 + std::fabs(want)))
                << "shape " << int(shape) << ", n " << n << " of " << N;
        }
        EXPECT_GE(w[0], T{0});
        for (std::size_t n = 1; n <= N / 2; ++n) {
            ASSERT_GT(w[n], T{0}) << "n " << n;
        }
    }

    /// The constant of one shape, as a design.
    template <typename T, std::size_t N>
    catenae::window_design<T, N> named(catenae::window_shape shape) {
        using d = catenae::window_design<T, N>;
        switch (shape) {
        case catenae::window_shape::hann:
            return d(catenae::window::hann);
        case catenae::window_shape::sqrt_hann:
            return d(catenae::window::sqrt_hann);
        case catenae::window_shape::hamming:
            return d(catenae::window::hamming);
        case catenae::window_shape::blackman:
            return d(catenae::window::blackman);
        case catenae::window_shape::blackman_harris:
            return d(catenae::window::blackman_harris);
        }
        return d(catenae::window::hann);
    }

    template <typename T, std::size_t N>
    void expect_tables() {
        for (const catenae::window_shape shape : k_shapes) {
            const auto constant = named<T, N>(shape);
            expect_formula(constant, shape);
            // from_spec() writes the constant's bits.
            std::array<T, N / 2 + 1> made{};
            const auto m = catenae::window_design<T, N>::from_spec(shape, catenae::span<T, N / 2 + 1>(made));
            for (std::size_t n = 0; n <= N / 2; ++n) {
                ASSERT_TRUE(analyzer_test::same_bits(made[n], constant.half()[n]))
                    << "shape " << int(shape) << ", n " << n << " of " << N;
            }
            EXPECT_EQ(m.half().data(), made.data());
        }
    }

    // @relation(CAT-WINDOW-001, CAT-WINDOW-003, scope=function)
    TYPED_TEST(window, NamedWindowsAreTheirFormulas) {
        using sample = TypeParam;
        expect_tables<sample, 16>();
        expect_tables<sample, 512>();
        expect_tables<sample, k_longest>();
        // Hann's quarter and half points exactly; sqrt-Hann squared is Hann.
        const catenae::window_design<sample, 512> h(catenae::window::hann);
        EXPECT_EQ(h[0], sample(0));
        EXPECT_EQ(h[128], sample(0.5));
        EXPECT_EQ(h[256], sample(1));
        EXPECT_EQ(h[384], sample(0.5));
        const catenae::window_design<sample, 512> r(catenae::window::sqrt_hann);
        const double                              square = std::is_same<sample, float>::value ? 2e-7 : 1e-15;
        for (std::size_t n = 0; n < 512; ++n) {
            EXPECT_NEAR(double(r[n]) * double(r[n]), double(h[n]), square);
        }
        // Past the constants checked, from_spec() is the formula too (at 16384 hosted, past them all).
        std::vector<sample> big(k_made / 2 + 1);
        const auto          b = catenae::window_design<sample, k_made>::from_spec(
            catenae::window_shape::blackman_harris, catenae::span<sample, k_made / 2 + 1>(big.data(), big.size()));
        expect_formula(b, catenae::window_shape::blackman_harris);
    }

    /// I0 by its series, written out here.
    double i0(double x) {
        double term = 1.0;
        double sum  = 1.0;
        for (int k = 1; k < 500; ++k) {
            term *= (x / (2.0 * k)) * (x / (2.0 * k));
            sum += term;
        }
        return sum;
    }

    // @relation(CAT-WINDOW-001, CAT-WINDOW-002, scope=function)
    TYPED_TEST(window, KaiserIsItsFormulaAndMakeRejects) {
        using sample = TypeParam;
        using d      = catenae::window_design<sample, 512>;
        std::array<sample, 257> table{};
        for (const double beta : {0.0, 2.5, 8.6, 50.0}) {
            const auto k = d::from_spec(catenae::window::kaiser{beta}, catenae::span<sample, 257>(table));
            ASSERT_TRUE(k.has_value()) << beta;
            for (std::size_t n = 0; n < 512; ++n) {
                const double t    = 2.0 * double(n) / 512.0 - 1.0;
                const double want = i0(beta * std::sqrt(1.0 - t * t)) / i0(beta);
                ASSERT_NEAR(double((*k)[n]), want, (std::is_same<sample, float>::value ? 6e-8 : 4e-15) * (1.0 + want))
                    << beta << ", " << n;
            }
        }
        for (const double beta :
             {-1.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
            EXPECT_EQ(d::from_spec(catenae::window::kaiser{beta}, catenae::span<sample, 257>(table)).error(),
                      catenae::status::invalid_argument)
                << beta;
        }
        EXPECT_EQ(d::from_spec(catenae::window::kaiser{50.5}, catenae::span<sample, 257>(table)).error(),
                  catenae::status::out_of_range);
    }

    // @relation(CAT-WINDOW-002, scope=function)
    TYPED_TEST(window, FromTableChecksItsValues) {
        using sample = TypeParam;
        using d      = catenae::window_design<sample, 16>;
        std::array<sample, 9> half{};
        for (std::size_t n = 0; n < 9; ++n) {
            half[n] = sample(n) / sample(8);
        }
        const d ok = d::from_table(half); // w[0] = 0 is allowed
        EXPECT_EQ(ok[15], half[1]);
        half[3] = sample(0);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(half)));
        half[3] = std::numeric_limits<sample>::quiet_NaN();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(half)));
        half[3] = sample(0.375);
        half[0] = sample(-1);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(half)));
    }

    // ---- the fixed-point windows ----

    /// What a fixed-point window holds for a double value at n: the value rounded half away from
    /// zero, 1.0 at the largest, and a value past w[0] below one LSB at one LSB (the card).
    template <typename I>
    I fixed_of(double v, std::size_t n) {
        const double scale = sizeof(I) == 2u ? 32768.0 : 2147483648.0;
        const double r     = std::round(v * scale); // half away from zero
        const double top   = static_cast<double>(std::numeric_limits<I>::max());
        const I      q     = r >= top ? std::numeric_limits<I>::max() : static_cast<I>(r);
        return n > 0u && q < I{1} ? I{1} : q;
    }

    /// Every named constant of length N in S, against the double constant rounded by the card's
    /// rule, and from_spec()'s bits against the constant's; returns how many values were held.
    template <typename S, std::size_t N>
    std::size_t expect_fixed_tables() {
        using raw        = catenae::storage_t<S>;
        std::size_t held = 0;
        for (const catenae::window_shape shape : k_shapes) {
            const auto constant = named<S, N>(shape);
            const auto golden   = named<double, N>(shape);
            for (std::size_t n = 0; n <= N / 2; ++n) {
                const raw want = fixed_of<raw>(golden.half()[n], n);
                EXPECT_EQ(constant.half()[n], want) << "shape " << int(shape) << ", n " << n << " of " << N;
                held +=
                    n > 0u && want == raw{1} && golden.half()[n] * (sizeof(raw) == 2u ? 32768.0 : 2147483648.0) < 0.5;
            }
            EXPECT_EQ(constant.half()[N / 2], std::numeric_limits<raw>::max()) << "1.0 held at the largest";
            std::array<raw, N / 2 + 1> made{};
            static_cast<void>(catenae::window_design<S, N>::from_spec(shape, catenae::span<raw, N / 2 + 1>(made)));
            EXPECT_EQ(std::memcmp(made.data(), constant.half().data(), sizeof made), 0) << int(shape) << " of " << N;
        }
        return held;
    }

    // In q15 and q31 each named window is its double
    // value rounded half away from zero, 1.0 at the largest value, a value past w[0] below one
    // LSB held at one; from_spec() writes the constants' bits.
    // @relation(CAT-WINDOW-001, CAT-WINDOW-003, scope=function)
    TEST(window_fixed, NamedWindowsAreTheirRoundedValues) {
        EXPECT_EQ((expect_fixed_tables<catenae::q15, 16>()), 0u);
        EXPECT_EQ((expect_fixed_tables<catenae::q31, 16>()), 0u);
        expect_fixed_tables<catenae::q15, 512>();
        expect_fixed_tables<catenae::q31, 512>();
        const std::size_t held15  = expect_fixed_tables<catenae::q15, k_fixed_longest>();
        const std::size_t held31  = expect_fixed_tables<catenae::q31, k_fixed_longest>();
        const std::size_t longest = k_fixed_longest;
        std::printf("[ window ] values held at one LSB at %u: q15 %u, q31 %u\n", static_cast<unsigned>(longest),
                    static_cast<unsigned>(held15), static_cast<unsigned>(held31));
        EXPECT_EQ(held31, 0u);
        // Q15's Hann at 8192 is below half an LSB at w[1] to w[10] (at 512, none), and holds them at
        // one; made at 8192 on every leg, from the constant where there is one.
        std::vector<std::int16_t> made15(4097);
        std::vector<double>       made64(4097);
        const auto                h = catenae::window_design<catenae::q15, 8192>::from_spec(
            catenae::window_shape::hann, catenae::span<std::int16_t, 4097>(made15.data(), made15.size()));
        const auto g = catenae::window_design<double, 8192>::from_spec(
            catenae::window_shape::hann, catenae::span<double, 4097>(made64.data(), made64.size()));
        const std::size_t first = 11u;
        for (std::size_t n = 1; n < first; ++n) {
            EXPECT_LT(g[n] * 32768.0, 0.5) << n;
            EXPECT_EQ(h[n], 1) << n;
        }
        EXPECT_GE(g[first] * 32768.0, 0.5); // rounded to one, not held
        // Hann's quarter point is 0.5 exactly, its half point full scale.
        const catenae::window_design<catenae::q31, 512> h31(catenae::window::hann);
        EXPECT_EQ(h31[0], 0);
        EXPECT_EQ(h31[128], 1073741824);
        EXPECT_EQ(h31[256], 2147483647);
        EXPECT_EQ(h31[384], 1073741824);
    }

    // Kaiser's window in q15 and q31 is its double rounded
    // by the same rule, a large beta's tails held at one LSB; from_spec() rejects the same betas.
    // @relation(CAT-WINDOW-001, CAT-WINDOW-002, scope=function)
    TEST(window_fixed, KaiserIsItsRoundedValueAndMakeRejects) {
        std::array<double, 257>       golden{};
        std::array<std::int16_t, 257> t15{};
        std::array<std::int32_t, 257> t31{};
        for (const double beta : {0.0, 2.5, 8.6, 50.0}) {
            const auto d = catenae::window_design<double, 512>::from_spec(catenae::window::kaiser{beta},
                                                                          catenae::span<double, 257>(golden));
            const auto a = catenae::window_design<catenae::q15, 512>::from_spec(catenae::window::kaiser{beta},
                                                                                catenae::span<std::int16_t, 257>(t15));
            const auto b = catenae::window_design<catenae::q31, 512>::from_spec(catenae::window::kaiser{beta},
                                                                                catenae::span<std::int32_t, 257>(t31));
            ASSERT_TRUE(d.has_value() && a.has_value() && b.has_value()) << beta;
            for (std::size_t n = 0; n <= 256; ++n) {
                ASSERT_EQ(t15[n], fixed_of<std::int16_t>(golden[n], n)) << beta << ", " << n;
                ASSERT_EQ(t31[n], fixed_of<std::int32_t>(golden[n], n)) << beta << ", " << n;
            }
        }
        EXPECT_EQ(t15[1], 1); // beta 50: w[1] is about 4e-20
        EXPECT_EQ(t31[1], 1);
        using d31           = catenae::window_design<catenae::q31, 512>;
        using d15           = catenae::window_design<catenae::q15, 512>;
        const auto negative = d31::from_spec(catenae::window::kaiser{-1.0}, catenae::span<std::int32_t, 257>(t31));
        const auto above    = d15::from_spec(catenae::window::kaiser{50.5}, catenae::span<std::int16_t, 257>(t15));
        EXPECT_EQ(negative.error(), catenae::status::invalid_argument);
        EXPECT_EQ(above.error(), catenae::status::out_of_range);
    }

    // In q31 from_table takes w[0] at 0 and refuses a zero past it or a
    // negative value.
    // @relation(CAT-WINDOW-002, scope=function)
    TEST(window_fixed, FromTableChecksItsValues) {
        using d = catenae::window_design<catenae::q31, 16>;
        std::array<std::int32_t, 9> half{};
        for (std::size_t n = 0; n < 9; ++n) {
            half[n] = static_cast<std::int32_t>(n) * 268435455;
        }
        const d ok = d::from_table(half);
        EXPECT_EQ(ok[15], half[1]);
        half[3] = 0;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(half)));
        half[3] = 805306365;
        half[0] = -1;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(half)));
    }

} // namespace
