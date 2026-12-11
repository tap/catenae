/// @file window_reference.h
/// @brief What the window batteries compare against: each named window's formula from libm's cosines,
/// Kaiser's from its own argument in long double, and a fingerprint of a window's bits.
//
// Copyright 2026 Timothy Place
//
// For tests/test_window_lengths.cpp and the STFT's battery at the same lengths; its named
// formulas are tests/test_window.cpp's. Nothing here reads the library's trigonometry or its
// rounded arguments: the formulas are Harris's and Kaiser's as the window card states them.

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_WINDOW_REFERENCE_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_WINDOW_REFERENCE_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include "catenae/window.h"

namespace catenae_test {

    /// The five named shapes, in their enumeration's order.
    constexpr catenae::window_shape window_shapes[] = {catenae::window_shape::hann, catenae::window_shape::sqrt_hann,
                                                       catenae::window_shape::hamming, catenae::window_shape::blackman,
                                                       catenae::window_shape::blackman_harris};

    /// Each named window's formula at t = 2 pi n / N, in double from libm's cosines.
    inline double window_formula(catenae::window_shape shape, std::size_t n, std::size_t size) {
        constexpr double pi = 3.141592653589793238462643383279502884;
        const double     t  = 2.0 * pi * double(n) / double(size);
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

    /// I0 by its series in long double, to the term below a quarter of the sum's last bit.
    inline long double long_i0(long double x) {
        long double term = 1.0L;
        long double sum  = 1.0L;
        for (int k = 1; k < 1000; ++k) {
            const long double half = x / (2.0L * static_cast<long double>(k));
            term *= half * half;
            sum += term;
            if (term < sum * std::numeric_limits<long double>::epsilon() * 0.25L) {
                break;
            }
        }
        return sum;
    }

    /// Kaiser's w[n] of length `size` in long double, its argument 1 - (2n / N - 1)^2 written
    /// as t = (2n - N) / N in long double: where long double is wider than double, neither
    /// rounded as the library's argument is.
    inline double kaiser_formula(double beta, std::size_t n, std::size_t size) {
        const long double t =
            (2.0L * static_cast<long double>(n) - static_cast<long double>(size)) / static_cast<long double>(size);
        const long double arg = 1.0L - t * t;
        const long double x   = static_cast<long double>(beta) * std::sqrt(arg > 0.0L ? arg : 0.0L);
        return static_cast<double>(long_i0(x) / long_i0(static_cast<long double>(beta)));
    }

    /// FNV-1a-64 over the bits of each value, folded into h.
    template <typename T>
    std::uint64_t window_fold(std::uint64_t h, const std::vector<T>& v) {
        for (const T& x : v) {
            unsigned char bytes[sizeof(T)];
            std::memcpy(bytes, &x, sizeof(T));
            for (const unsigned char b : bytes) {
                h ^= b;
                h *= 0x100000001b3u;
            }
        }
        return h;
    }

    /// The fingerprint of every window `from_spec()` writes at length N in S: the five named windows in
    /// their order, then Kaiser's at beta 0, 2.5, 8.6 and 50.
    template <typename S, std::size_t N>
    std::uint64_t window_fingerprint() {
        using design               = catenae::window_design<S, N>;
        using value                = typename design::value_type;
        constexpr std::size_t half = N / 2 + 1;
        std::uint64_t         h    = 0xcbf29ce484222325u;
        std::vector<value>    table(half);
        for (const catenae::window_shape shape : window_shapes) {
            static_cast<void>(design::from_spec(shape, catenae::span<value, half>(table.data(), table.size())));
            h = window_fold(h, table);
        }
        for (const double beta : {0.0, 2.5, 8.6, 50.0}) {
            static_cast<void>(design::from_spec(catenae::window::kaiser{beta},
                                                catenae::span<value, half>(table.data(), table.size())));
            h = window_fold(h, table);
        }
        return h;
    }

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_WINDOW_REFERENCE_H
