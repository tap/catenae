/// @file window.cpp
/// @brief The STFT's windows: the five named windows' constants at every length to 8192 their
/// format takes, the same arithmetic into a caller's table, and Kaiser's (include/catenae/window.h).
//
// Copyright 2026 Timothy Place
//
// The windows are Harris's ("On the use of windows for harmonic analysis with the discrete
// Fourier transform", Proc. IEEE 66(1), 1978), periodic: the cosine sums of t = 2 pi n / N, each
// written in u_j = 1 - cos(j t) so that no term cancels near n = 0, and the square-root Hann as
// sin(t / 2), an angle of the grid 2N. The cosines are the FFT's own (fft_trig.h), on the grid
// N = f 2^l, f odd, 1 at a power of two: integer arithmetic, so a table is a function of its
// shape and length alone, and this file's constant evaluation and a run-time
// from_spec() write the same bits. The constants take each first-octant angle once per length from a
// table, and from_spec() computes each where it needs it: the same values, so the same bits, at a
// sixth of the compile time a value-by-value evaluation took; and each shape and length's double
// values are evaluated once, every format's constant rounding them. Kaiser's window is Kaiser's
// (1974), its I0 the FIR designer's.
// Each table is constant-initialized, one section per shape, length and format, so an image
// keeps only the tables it names.

#include "catenae/window.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "bessel_i0.h"
#include "catenae/compiler.h"
#include "catenae/narrow.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "fft_trig.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    namespace {

        /// A window's grid, its length f 2^l with f odd: 1 at a power of two, else 3, 5 or 15.
        struct window_grid {
            int           l; ///< the power of two's exponent, 3 or more
            std::uint32_t f; ///< the odd factor

            /// The grid's length.
            constexpr std::uint64_t size() const noexcept {
                return std::uint64_t{f} << static_cast<unsigned>(l);
            }

            /// The grid of twice the length: the square-root Hann's.
            constexpr window_grid doubled() const noexcept {
                return {l + 1, f};
            }
        };

        /// The grid of a length a window takes.
        constexpr window_grid window_grid_of(std::size_t n) noexcept {
            int l = 0;
            while (((n >> static_cast<unsigned>(l)) & 1u) == 0u) {
                ++l;
            }
            return {l, narrow<std::uint32_t>(n >> static_cast<unsigned>(l))};
        }

        /// The first octant's values computed where they are asked for: from_spec()'s source, at
        /// any length.
        struct direct_octants {
            static constexpr fft_trig::octant_values at(std::uint64_t k, window_grid g) noexcept {
                return fft_trig::first_octant(k, g.l, g.f);
            }
        };

        /// The first-octant angles of the grid of length N: 2 pi k / N, k = 0 to N / 8.
        template <std::size_t N>
        constexpr std::array<fft_trig::octant_values, N / 8u + 1u> make_octants() noexcept {
            constexpr window_grid                            g = window_grid_of(N);
            std::array<fft_trig::octant_values, N / 8u + 1u> t{};
            for (std::size_t k = 0; k < t.size(); ++k) {
                t[k] = fft_trig::first_octant(k, g.l, g.f);
            }
            return t;
        }

        /// Every first-octant angle of the grid of length N, computed once.
        template <std::size_t N>
        struct octant_table {
            static constexpr std::array<fft_trig::octant_values, N / 8u + 1u> k_values = make_octants<N>();
        };

        /// The constants' source for a window of N samples: the same values, each angle
        /// computed once for every shape and format (the square-root Hann's on the grid 2N).
        template <std::size_t N>
        struct tabled_octants {
            static constexpr fft_trig::octant_values at(std::uint64_t k, window_grid g) noexcept {
                const std::size_t at = narrow<std::size_t>(k); // within the table, on a 32-bit target too
                return g.size() == N ? octant_table<N>::k_values[at] : octant_table<2 * N>::k_values[at];
            }
        };

        /// The four values at a quarter-circle angle 2 pi r / n of the grid g, 0 <= r <= n / 4:
        /// the first octant's directly, the second's by the complement.
        template <typename Octants>
        constexpr fft_trig::octant_values window_quarter(std::uint64_t r, window_grid g) noexcept {
            const std::uint64_t quarter = g.size() / 4u;
            if (r <= quarter / 2u) {
                return Octants::at(r, g);
            }
            const fft_trig::octant_values v = Octants::at(quarter - r, g);
            return {v.sin, v.cos, v.one_minus_sin, v.one_minus_cos};
        }

        /// 1 - cos(2 pi k / n) on the grid g of length n, for any k, with relative precision
        /// where it is small.
        template <typename Octants>
        constexpr double window_one_minus_cos(std::uint64_t k, window_grid g) noexcept {
            const std::uint64_t           n       = g.size();
            const std::uint64_t           quarter = n / 4u;
            const std::uint64_t           at      = k % n;
            const std::uint64_t           quad    = at / quarter;
            const fft_trig::octant_values v       = window_quarter<Octants>(at % quarter, g);
            switch (quad) {
            case 0: // 1 - cos b
                return fft_trig::to_sample<double>(v.one_minus_cos);
            case 1: // 1 + sin b
                return 1.0 + fft_trig::to_sample<double>(v.sin);
            case 2: // 1 + cos b
                return 1.0 + fft_trig::to_sample<double>(v.cos);
            default: // 1 - sin b
                return fft_trig::to_sample<double>(v.one_minus_sin);
            }
        }

        /// A named window's w[n] for 0 <= n <= size / 2, in double.
        template <typename Octants>
        constexpr double window_value(window_shape shape, std::size_t n, std::size_t size) noexcept {
            const window_grid   g = window_grid_of(size);
            const std::uint64_t k = n;
            switch (shape) {
            case window_shape::hann:
                return 0.5 * window_one_minus_cos<Octants>(k, g);
            case window_shape::sqrt_hann: // sin(pi n / N), a quarter circle of 2N
                return fft_trig::to_sample<double>(window_quarter<Octants>(k, g.doubled()).sin);
            case window_shape::hamming:
                return 0.08 + 0.46 * window_one_minus_cos<Octants>(k, g);
            case window_shape::blackman:
                return 0.5 * window_one_minus_cos<Octants>(k, g) - 0.08 * window_one_minus_cos<Octants>(2u * k, g);
            case window_shape::blackman_harris:
                return 0.00006 + 0.48829 * window_one_minus_cos<Octants>(k, g)
                       - 0.14128 * window_one_minus_cos<Octants>(2u * k, g)
                       + 0.01168 * window_one_minus_cos<Octants>(3u * k, g);
            }
            return 0.0; // no shape reaches it
        }

    } // namespace

    /// A window's double value w[n] as a T: float and double round once; q15 and q31
    /// round half away from zero to Q0.15 or Q0.31, 1.0 held at the largest value, and a
    /// value past w[0] below one LSB held at one LSB, so every value past w[0] is above 0.
    template <typename T>
    constexpr T window_sample(double v, std::size_t n) noexcept {
        if constexpr (std::is_floating_point<T>::value) {
            static_cast<void>(n);
            return static_cast<T>(v);
        }
        else {
            constexpr double scale = std::is_same<T, std::int16_t>::value ? 32768.0 : 2147483648.0;
            const T          q     = round_sat<T>(v * scale);
            return n > 0u && q < T{1} ? T{1} : q;
        }
    }

    /// One named window's values in double: w[0] to w[N/2], its angles from the tables of
    /// its length, evaluated once for every format.
    template <window_shape Shape, std::size_t N>
    constexpr std::array<double, N / 2 + 1> make_window_values() noexcept {
        std::array<double, N / 2 + 1> t{};
        for (std::size_t n = 0; n <= N / 2; ++n) {
            t[n] = window_value<tabled_octants<N>>(Shape, n, N);
        }
        return t;
    }

    template <window_shape Shape, std::size_t N>
    inline constexpr std::array<double, N / 2 + 1> k_window_values = make_window_values<Shape, N>();

    /// One named window's constant: its double values, each rounded to T once.
    template <typename T, window_shape Shape, std::size_t N>
    constexpr std::array<T, N / 2 + 1> make_window_table() noexcept {
        std::array<T, N / 2 + 1> t{};
        for (std::size_t n = 0; n <= N / 2; ++n) {
            t[n] = window_sample<T>(k_window_values<Shape, N>[n], n);
        }
        return t;
    }

    namespace {

        template <typename T>
        void fill_named(window_shape shape, std::size_t n, span<T> half) noexcept {
            for (std::size_t i = 0; i < half.size(); ++i) {
                half[i] = window_sample<T>(window_value<direct_octants>(shape, i, n), i);
            }
        }

    } // namespace

    void fill_window(window_shape shape, std::size_t n, span<float> half) noexcept {
        fill_named(shape, n, half);
    }

    void fill_window(window_shape shape, std::size_t n, span<double> half) noexcept {
        fill_named(shape, n, half);
    }

    void fill_window(window_shape shape, std::size_t n, span<std::int16_t> half) noexcept {
        fill_named(shape, n, half);
    }

    void fill_window(window_shape shape, std::size_t n, span<std::int32_t> half) noexcept {
        fill_named(shape, n, half);
    }

    namespace {

        /// Kaiser's w[i] for 0 <= i <= n / 2: its argument 1 - (2i / n - 1)^2 as 4 i (n - i) / n^2,
        /// two integers exact in double for n to 2^20, so exact at a power of two (the value
        /// 1 - t^2 had there) and rounded once at another length.
        double kaiser_value(double beta, double i0_beta, std::size_t i, std::size_t n) noexcept {
            const std::uint64_t num = 4u * std::uint64_t{i} * std::uint64_t{n - i};
            const std::uint64_t den = std::uint64_t{n} * std::uint64_t{n};
            const double        arg = static_cast<double>(num) / static_cast<double>(den);
            return bessel_i0(beta * std::sqrt(arg)) / i0_beta;
        }

    } // namespace

    namespace {

        template <typename T>
        void fill_kaiser_of(double beta, std::size_t n, span<T> half) noexcept {
            const double i0_beta = bessel_i0(beta);
            for (std::size_t i = 0; i < half.size(); ++i) {
                half[i] = window_sample<T>(kaiser_value(beta, i0_beta, i, n), i);
            }
        }

    } // namespace

    void fill_kaiser(double beta, std::size_t n, span<float> half) noexcept {
        fill_kaiser_of(beta, n, half);
    }

    void fill_kaiser(double beta, std::size_t n, span<double> half) noexcept {
        fill_kaiser_of(beta, n, half);
    }

    void fill_kaiser(double beta, std::size_t n, span<std::int16_t> half) noexcept {
        fill_kaiser_of(beta, n, half);
    }

    void fill_kaiser(double beta, std::size_t n, span<std::int32_t> half) noexcept {
        fill_kaiser_of(beta, n, half);
    }

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


template <typename S, window_shape Shape, std::size_t N>
CATENAE_CONSTINIT const std::array<storage_t<S>, N / 2 + 1> window_tables<S, Shape, N>::values =
    detail::make_window_table<storage_t<S>, Shape, N>();

// Every shape at every power of two from 16 to 8192, in float, double, q15 and q31, and at the
// set's 24 lengths from 24 to 7680 in float and double.
#define CATENAE_WINDOW_SHAPES(S, N)                                                                                    \
    template struct window_tables<S, window_shape::hann, N>;                                                           \
    template struct window_tables<S, window_shape::sqrt_hann, N>;                                                      \
    template struct window_tables<S, window_shape::hamming, N>;                                                        \
    template struct window_tables<S, window_shape::blackman, N>;                                                       \
    template struct window_tables<S, window_shape::blackman_harris, N>;
#define CATENAE_WINDOW_LENGTHS(S)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 16)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 32)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 64)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 128)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 256)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 512)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 1024)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 2048)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 4096)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 8192)
#define CATENAE_WINDOW_SET(S)                                                                                          \
    CATENAE_WINDOW_SHAPES(S, 24)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 40)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 48)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 80)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 96)                                                                                       \
    CATENAE_WINDOW_SHAPES(S, 120)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 160)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 192)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 240)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 320)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 384)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 480)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 640)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 768)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 960)                                                                                      \
    CATENAE_WINDOW_SHAPES(S, 1280)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 1536)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 1920)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 2560)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 3072)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 3840)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 5120)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 6144)                                                                                     \
    CATENAE_WINDOW_SHAPES(S, 7680)
CATENAE_WINDOW_LENGTHS(float)
CATENAE_WINDOW_LENGTHS(double)
CATENAE_WINDOW_LENGTHS(q15)
CATENAE_WINDOW_LENGTHS(q31)
CATENAE_WINDOW_SET(float)
CATENAE_WINDOW_SET(double)
#undef CATENAE_WINDOW_SET
#undef CATENAE_WINDOW_LENGTHS
#undef CATENAE_WINDOW_SHAPES

CATENAE_END_FFT_NAMESPACE


CATENAE_END_NAMESPACE
