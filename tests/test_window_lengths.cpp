/// @file test_window_lengths.cpp
/// @brief The STFT's windows at the FFT's lengths 2^k times 3, 5 or 15 (include/catenae/window.h).
//
// Copyright 2026 Timothy Place
//
// In float and double a window takes, beside the powers of two, the FFT's lengths 2^k times 3, 5
// or 15 to 16384, its named constants to 8192. This battery holds them to the formulas the powers
// of two are held to, Kaiser's to a reference that does not read its rounded argument, and pins the
// bits of every window at every length, the powers of two's too, which did not move. In the image
// catenae_tests_fft_lengths (tests/CMakeLists.txt): hosted, every length; under Hexagon's emulator
// the same; on the bare-metal legs the set to 960, whose constants their flash holds, and the powers
// of two to 4096.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/window.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/window_reference.h"
#include "window_fingerprints.h"

#ifndef CATENAE_TEST_MAX_FFT_N
#define CATENAE_TEST_MAX_FFT_N 1048576
#endif

namespace {

    using catenae_test::window_formula;
    using catenae_test::window_shapes;

    constexpr std::size_t max_n = CATENAE_TEST_MAX_FFT_N;

    /// A bare-metal leg: the set's windows end at 960 there.
    constexpr bool bare_metal = max_n < 8192u;

    /// The longest window of the set this leg reads.
    constexpr std::size_t set_top = bare_metal ? 960u : 15360u;

    /// The powers of two a window takes, 16 to 65536.
    constexpr std::size_t power_lengths[13] = {16u,   32u,   64u,   128u,   256u,   512u,  1024u,
                                               2048u, 4096u, 8192u, 16384u, 32768u, 65536u};

    /// The set's lengths a window takes, 24 to 15360: those to 8192 have constants.
    constexpr std::size_t set_lengths[27] = {24u,   40u,   48u,   80u,   96u,   120u,  160u,   192u,   240u,
                                             320u,  384u,  480u,  640u,  768u,  960u,  1280u,  1536u,  1920u,
                                             2560u, 3072u, 3840u, 5120u, 6144u, 7680u, 10240u, 12288u, 15360u};

    /// Whether this leg reads windows of length n.
    constexpr bool reads(std::size_t n) noexcept {
        return catenae::detail::fft_power_of_two(n) ? n <= max_n : n <= set_top;
    }

    /// f(std::integral_constant<std::size_t, N>{}) for each length N of the list this leg reads:
    /// an image links only the constants it names.
    template <std::size_t N, typename F>
    void at_length(F& f) {
        if constexpr (reads(N)) {
            f(std::integral_constant<std::size_t, N>{});
        }
        else {
            static_cast<void>(f);
        }
    }

    template <typename F, std::size_t... I>
    void each_power(F& f, std::index_sequence<I...>) {
        static_cast<void>(f); // GCC: set but not used, with an empty pack
        (at_length<power_lengths[I]>(f), ...);
    }

    /// f at each power of two this leg reads.
    template <typename F>
    void each_power(F&& f) {
        each_power(f, std::make_index_sequence<13>{});
    }

    template <typename F, std::size_t... I>
    void each_set(F& f, std::index_sequence<I...>) {
        static_cast<void>(f); // GCC: set but not used, with an empty pack
        (at_length<set_lengths[I]>(f), ...);
    }

    /// f at each length of the set this leg reads.
    template <typename F>
    void each_set(F&& f) {
        each_set(f, std::make_index_sequence<27>{});
    }

    /// A named window's constant of length N in T, as a design.
    template <typename T, std::size_t N>
    catenae::window_design<T, N> constant_of(catenae::window_shape shape) {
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

    template <typename T>
    class window_set_formats : public ::testing::Test {};

    using floating = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(window_set_formats, floating, );

    // In float and double a window takes the set to 16384 and has constants to 8192; in q15 and
    // q31 the powers of two alone; the predicates ask the format, not the engine.
    // @relation(CAT-WINDOW-003, CAT-WINDOW-004, scope=function)
    TEST(window_set, TheFormatsTakeTheirLengths) {
        using catenae::q15;
        using catenae::q31;
        using catenae::window_accepts;
        using catenae::window_accepts_constant;
        static_assert(window_accepts<float>(960) && window_accepts<double>(15360) && window_accepts<float>(24)
                          && window_accepts<q31>(65536) && window_accepts<q15>(16),
                      "taken");
        static_assert(!window_accepts<float>(968) && !window_accepts<float>(20480) && !window_accepts<double>(131072)
                          && !window_accepts<float>(8) && !window_accepts<q15>(960) && !window_accepts<q31>(960),
                      "not taken");
        static_assert(window_accepts_constant<float>(7680) && window_accepts_constant<double>(24)
                          && window_accepts_constant<float>(8192) && window_accepts_constant<q15>(8192),
                      "constants");
        static_assert(!window_accepts_constant<float>(15360) && !window_accepts_constant<float>(16384)
                          && !window_accepts_constant<float>(968) && !window_accepts_constant<q15>(960),
                      "no constant");
        static_assert(catenae::window_has_table(1024) && !catenae::window_has_table(960), "the powers of two's");
        static_assert(catenae::window_design<float, 960>::half_size == 481, "a window at 960 is 481 values");
        // By brute force over every length to 2^18: 13 powers of two in every format and the set's
        // 27 to 15360 in float and double; constants at 10 powers of two and the set's 24 to 7680.
        std::size_t f32          = 0;
        std::size_t q            = 0;
        std::size_t f32_constant = 0;
        std::size_t q_constant   = 0;
        for (std::size_t n = 0; n <= 262144u; ++n) {
            f32 += window_accepts<float>(n) ? 1u : 0u;
            q += window_accepts<q31>(n) ? 1u : 0u;
            f32_constant += window_accepts_constant<double>(n) ? 1u : 0u;
            q_constant += window_accepts_constant<q15>(n) ? 1u : 0u;
            ASSERT_EQ(window_accepts<double>(n), window_accepts<float>(n)) << n;
            ASSERT_EQ(window_accepts<q15>(n), window_accepts<q31>(n)) << n;
        }
        EXPECT_EQ(f32, 40u);
        EXPECT_EQ(q, 13u);
        EXPECT_EQ(f32_constant, 34u);
        EXPECT_EQ(q_constant, 10u);
    }

    /// Every named window of length N in T against its formula, within T's rounding; its
    /// constant's bits make()'s where it has one; Hann's quarter and half points exact.
    template <typename T, std::size_t N>
    void expect_named_at() {
        const double   tolerance = std::is_same<T, float>::value ? 6e-8 : 2e-15;
        std::vector<T> made(N / 2 + 1);
        for (const catenae::window_shape shape : window_shapes) {
            const auto w =
                catenae::window_design<T, N>::make(shape, catenae::span<T, N / 2 + 1>(made.data(), made.size()));
            for (std::size_t n = 0; n < N; ++n) {
                const double want = window_formula(shape, n, N);
                ASSERT_NEAR(static_cast<double>(w[n]), want, tolerance * (1.0 + std::fabs(want)))
                    << "shape " << int(shape) << ", n " << n << " of " << N;
            }
            for (std::size_t n = 1; n <= N / 2; ++n) {
                ASSERT_GT(w[n], T{0}) << "shape " << int(shape) << ", n " << n << " of " << N;
            }
            if constexpr (catenae::window_accepts_constant<T>(N)) {
                const auto constant = constant_of<T, N>(shape);
                ASSERT_EQ(std::memcmp(constant.half().data(), made.data(), made.size() * sizeof(T)), 0)
                    << "shape " << int(shape) << " of " << N;
            }
        }
        const auto h = catenae::window_design<T, N>::make(catenae::window_shape::hann,
                                                          catenae::span<T, N / 2 + 1>(made.data(), made.size()));
        EXPECT_EQ(h[0], T{0});
        EXPECT_EQ(h[N / 4], T{0.5});
        EXPECT_EQ(h[N / 2], T{1});
        EXPECT_EQ(h[3 * N / 4], T{0.5});
    }

    // At each length of the set the leg reads, every named window is its formula within T's
    // rounding, as at the powers of two, and its constant is make()'s bits.
    // @relation(CAT-WINDOW-001, CAT-WINDOW-003, scope=function)
    TYPED_TEST(window_set_formats, NamedWindowsAreTheirFormulas) {
        using sample        = TypeParam;
        std::size_t checked = 0;
        each_set([&](auto length) {
            expect_named_at<sample, decltype(length)::value>();
            ++checked;
        });
        EXPECT_GE(checked, 15u) << "every leg reads the set to 960";
    }

    /// The largest error of Kaiser's window of length N in T against its formula, relative to
    /// 1 + the value, over four betas, with make()'s statuses.
    template <typename T, std::size_t N>
    double kaiser_error() {
        std::vector<T> table(N / 2 + 1);
        double         worst = 0.0;
        for (const double beta : {0.0, 2.5, 8.6, 50.0}) {
            const auto k = catenae::window_design<T, N>::make(catenae::window::kaiser{beta},
                                                              catenae::span<T, N / 2 + 1>(table.data(), table.size()));
            EXPECT_TRUE(k.has_value()) << beta;
            if (!k.has_value()) {
                return 1.0;
            }
            for (std::size_t n = 0; n < N; ++n) {
                const double want = catenae_test::kaiser_formula(beta, n, N);
                worst             = std::fmax(worst, std::fabs(double((*k)[n]) - want) / (1.0 + want));
            }
        }
        return worst;
    }

    // Kaiser's argument is 4 n (N - n) / N^2 from integers: at a length of the set it is rounded
    // once, and the window holds the bound it holds at a power of two against a formula whose
    // argument is its own, in long double. Double's bound is I0's series: against x87's long
    // double, 4.01e-15 at the powers of two and 4.23e-15 at the set; against a reference in double
    // alone, as where long double is double, 0 and 4.03e-15 (GCC 13, x86-64, this battery's
    // "[ floor ]" line and the same reference in double).
    // @relation(CAT-WINDOW-001, scope=function)
    TYPED_TEST(window_set_formats, KaiserIsItsFormulaFromItsOwnArgument) {
        using sample           = TypeParam;
        const double tolerance = std::is_same<sample, float>::value ? 6e-8 : 5e-15;
        double       set       = 0.0;
        double       power     = 0.0;
        each_set([&](auto length) { set = std::fmax(set, kaiser_error<sample, decltype(length)::value>()); });
        each_power([&](auto length) { power = std::fmax(power, kaiser_error<sample, decltype(length)::value>()); });
        std::printf("[ floor ] %s Kaiser's window against its formula: powers of two %.3g, the set %.3g\n",
                    std::is_same<sample, float>::value ? "float" : "double", power, set);
        EXPECT_LE(set, tolerance);
        EXPECT_LE(power, tolerance);
    }

    /// A format's pin of length N, 0 where the format takes no window of that length.
    template <typename S, std::size_t N>
    std::uint64_t pin_of() {
        if constexpr (catenae::window_accepts<S>(N)) {
            return catenae_test::window_fingerprint<S, N>();
        }
        else {
            return 0u;
        }
    }

    /// The pinned row of length n, or a row of zeros.
    catenae_test::window_fingerprints::row pinned(std::size_t n) {
        for (const auto& r : catenae_test::window_fingerprints::rows) {
            if (r.n == n) {
                return r;
            }
        }
        return {0u, 0u, 0u, 0u, 0u};
    }

    template <std::size_t N>
    void expect_pins_at() {
        const catenae_test::window_fingerprints::row got{static_cast<std::uint32_t>(N), pin_of<float, N>(),
                                                         pin_of<double, N>(), pin_of<catenae::q15, N>(),
                                                         pin_of<catenae::q31, N>()};
        std::printf("[ window pin ] {%uu, 0x%016llxu, 0x%016llxu, 0x%016llxu, 0x%016llxu},\n",
                    static_cast<unsigned>(got.n), static_cast<unsigned long long>(got.f32),
                    static_cast<unsigned long long>(got.f64), static_cast<unsigned long long>(got.q15),
                    static_cast<unsigned long long>(got.q31));
        const auto want = pinned(N);
        EXPECT_EQ(want.n, got.n) << "no pin at " << N;
        EXPECT_EQ(want.f32, got.f32) << "float at " << N;
        EXPECT_EQ(want.f64, got.f64) << "double at " << N;
        EXPECT_EQ(want.q15, got.q15) << "q15 at " << N;
        EXPECT_EQ(want.q31, got.q31) << "q31 at " << N;
    }

    // Every window's bits at every length the leg reads are their pins: the powers of two's in
    // the four formats, which did not move when the set came, and the set's in float and double.
    // @relation(CAT-WINDOW-001, scope=function)
    TEST(window_set, WindowBitsAreThePins) {
        std::size_t checked = 0;
        each_power([&](auto length) {
            expect_pins_at<decltype(length)::value>();
            ++checked;
        });
        each_set([&](auto length) {
            expect_pins_at<decltype(length)::value>();
            ++checked;
        });
        EXPECT_GE(checked, 24u) << "every leg pins the powers of two to 4096 and the set to 960";
    }

} // namespace
