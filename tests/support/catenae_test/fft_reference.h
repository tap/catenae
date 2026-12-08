/// @file fft_reference.h
/// @brief The floating FFT batteries' input, references and fingerprint (tests/test_fft.cpp and
/// tests/test_fft_lengths.cpp).
//
// Copyright 2026 Timothy Place
//
// The fixed input is 24-bit integers from xorshift32 scaled by 2^-23, exact in float and double,
// so both formats transform the same values. The reference is a DFT in double whose products are
// exact and whose sums are compensated, with twiddles from the exact angle: within an ulp or two
// of the true transform. The fingerprint is FNV-1a-64 over the bits of a forward's N/2 + 1 bins
// and then of its inverse's N/2 entries.

#ifndef CATENAE_TESTS_SUPPORT_CATENAE_TEST_FFT_REFERENCE_H
#define CATENAE_TESTS_SUPPORT_CATENAE_TEST_FFT_REFERENCE_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include "catenae/fft.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

namespace catenae_test {

    /// The fixed input: 24-bit integers from xorshift32 scaled by 2^-23, exact in both formats.
    template <typename T>
    std::vector<T> fft_noise(std::size_t n, std::uint32_t seed) {
        std::vector<T> x(n);
        std::uint32_t  s = seed;
        for (T& v : x) {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            const auto word = static_cast<std::int32_t>(s);
            v               = static_cast<T>(word / 256) * static_cast<T>(0x1p-23);
        }
        return x;
    }

    /// The samples as the forward reads them: N/2 + 1 entries, {x[2n], x[2n + 1]} in the first N/2.
    template <typename T>
    std::vector<catenae::complex<T>> fft_frame_of(const std::vector<T>& x) {
        std::vector<catenae::complex<T>> a(x.size() / 2u + 1u);
        for (std::size_t i = 0; i < x.size() / 2u; ++i) {
            a[i] = {x[2u * i], x[2u * i + 1u]};
        }
        return a;
    }

    /// Bin k of the DFT of real x, in double, each product exact (fma) and the sums compensated
    /// (Neumaier), with the exp(-i) twiddle of the exact angle 2 pi (k n mod N) / N: within an
    /// ulp or two.
    inline catenae::complex<double> reference_bin(const std::vector<double>& x, std::size_t k) {
        const std::size_t n       = x.size();
        const double      two_pi  = 6.283185307179586476925286766559;
        double            sum[2]  = {0.0, 0.0};
        double            comp[2] = {0.0, 0.0};
        for (std::size_t j = 0; j < n; ++j) {
            const double angle = two_pi * static_cast<double>((k * j) % n) / static_cast<double>(n);
            const double w[2]  = {std::cos(angle), -std::sin(angle)};
            for (std::size_t part = 0; part < 2u; ++part) {
                const double p  = x[j] * w[part];
                const double pe = std::fma(x[j], w[part], -p); // the product's rounding error
                for (const double term : {p, pe}) {
                    const double t = sum[part] + term;
                    comp[part] +=
                        std::fabs(sum[part]) >= std::fabs(term) ? (sum[part] - t) + term : (term - t) + sum[part];
                    sum[part] = t;
                }
            }
        }
        return {sum[0] + comp[0], sum[1] + comp[1]};
    }

    /// The N/2 + 1 bins of the DFT of real x, each as reference_bin computes it.
    inline std::vector<catenae::complex<double>> reference_dft(const std::vector<double>& x) {
        std::vector<catenae::complex<double>> out(x.size() / 2u + 1u);
        for (std::size_t k = 0; k < out.size(); ++k) {
            out[k] = reference_bin(x, k);
        }
        return out;
    }

    /// The relative 2-norm distance of a from b over their first `count` entries.
    template <typename A, typename B>
    double relative_error(const std::vector<catenae::complex<A>>& a, const std::vector<catenae::complex<B>>& b,
                          std::size_t count) {
        double num = 0.0;
        double den = 0.0;
        for (std::size_t i = 0; i < count; ++i) {
            const double dr = static_cast<double>(a[i].re) - static_cast<double>(b[i].re);
            const double di = static_cast<double>(a[i].im) - static_cast<double>(b[i].im);
            num += dr * dr + di * di;
            den += static_cast<double>(b[i].re) * static_cast<double>(b[i].re)
                   + static_cast<double>(b[i].im) * static_cast<double>(b[i].im);
        }
        return std::sqrt(num / den);
    }

    /// FNV-1a-64 over each value's bits, one 32- or 64-bit word per step.
    template <typename T>
    std::uint64_t fnv_fold(std::uint64_t h, const std::vector<catenae::complex<T>>& v, std::size_t count) {
        using bits = std::conditional_t<sizeof(T) == 4u, std::uint32_t, std::uint64_t>;
        for (std::size_t i = 0; i < count; ++i) {
            for (const T s : {v[i].re, v[i].im}) {
                bits b = 0;
                std::memcpy(&b, &s, sizeof b);
                h ^= b;
                h *= 0x100000001b3u;
            }
        }
        return h;
    }

    /// The fingerprint of a plan of length n: its forward's N/2 + 1 bins of the fixed input,
    /// then its inverse's N/2 entries.
    template <typename T>
    std::uint64_t fft_fingerprint(const catenae::fft_plan<T>& plan, std::uint32_t seed) {
        const std::size_t n = plan.size();
        auto              a = fft_frame_of(fft_noise<T>(n, seed));
        plan.forward(catenae::span<catenae::complex<T>>(a.data(), a.size()));
        const std::uint64_t h = fnv_fold(0xcbf29ce484222325u, a, a.size());
        static_cast<void>(plan.inverse(catenae::span<catenae::complex<T>>(a.data(), a.size())));
        return fnv_fold(h, a, n / 2u);
    }

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CATENAE_TEST_FFT_REFERENCE_H
