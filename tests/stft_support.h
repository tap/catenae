/// @file stft_support.h
/// @brief What the STFT batteries share: a stage run over its input in calls of any sizes, the
/// frames an `stft` writes and the samples an `istft` writes, written out, and a pair's
/// reconstruction error over noise, each window's printed and held within a floor.
//
// Copyright 2026 Timothy Place
//
// For tests/test_stft.cpp and tests/test_stft_lengths.cpp.

#ifndef CATENAE_TESTS_STFT_SUPPORT_H
#define CATENAE_TESTS_STFT_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <type_traits>
#include <vector>

#include "analyzer_support.h"
#include "catenae/fft.h"
#include "catenae/stft.h"
#include "catenae/window.h"
#include "catenae_test/fft_engines.h"
#include "catenae_test/harness.h"

namespace stft_test {

    using catenae_test::driver;
    using catenae_test::fft_forward;
    using catenae_test::fft_inverse;
    using catenae_test::splits;

    /// What a stage writes over `in`, in calls of 1 to `largest` frames (all at once for 0),
    /// from storage filled with garbage and reset.
    template <typename Stage>
    std::vector<typename driver<Stage>::out_value> run_split(const Stage& stage,
                                                             const std::vector<typename driver<Stage>::value_type>& in,
                                                             std::size_t largest, std::uint32_t seed) {
        using driver_t           = driver<Stage>;
        auto              d      = std::make_unique<driver_t>(stage, static_cast<unsigned char>(0x5A));
        const std::size_t frames = in.size() / driver_t::in_channels;
        std::vector<typename driver_t::out_value> out;
        const std::vector<std::size_t>            sizes =
            largest == 0 ? std::vector<std::size_t>{frames} : splits(frames, largest, seed);
        std::size_t from = 0;
        for (const std::size_t n : sizes) {
            d->run(in, from, n, out);
            from += n;
        }
        return out;
    }

    /// The forward of each hop's segment, written out: frame k's segment is samples (k + 1) Hop - N
    /// to (k + 1) Hop - 1, 0 before the first, each times w.
    template <typename T, std::size_t N, std::size_t Hop, std::size_t Ch>
    std::vector<catenae::complex<T>> expected_frames(const std::vector<T>& x, const catenae::window_design<T, N>& w) {
        constexpr std::size_t                 bins   = N / 2 + 1;
        const std::size_t                     frames = x.size() / Ch;
        std::vector<catenae::complex<T>>      out;
        std::array<catenae::complex<T>, bins> f{};
        for (std::size_t end = Hop; end <= frames; end += Hop) {
            for (std::size_t c = 0; c < Ch; ++c) {
                const auto at = [&](std::size_t n) {
                    const auto i = static_cast<std::ptrdiff_t>(end) - static_cast<std::ptrdiff_t>(N)
                                   + static_cast<std::ptrdiff_t>(n);
                    return i < 0 ? T{0} : x[std::size_t(i) * Ch + c];
                };
                for (std::size_t n = 0; n < N / 2; ++n) {
                    f[n] = catenae::complex<T>{at(2 * n) * w[2 * n], at(2 * n + 1) * w[2 * n + 1]};
                }
                f[N / 2] = catenae::complex<T>{T{0}, T{0}};
                fft_forward<T, N>(f);
                out.insert(out.end(), f.begin(), f.end());
            }
        }
        return out;
    }

    /// The overlap-add of each frame's inverse times w, divided as the card says, written out.
    template <typename T, std::size_t N, std::size_t Hop, std::size_t Ch>
    std::vector<T> expected_samples(const std::vector<catenae::complex<T>>& spectra,
                                    const catenae::window_design<T, N>&     w) {
        constexpr std::size_t bins = N / 2 + 1;
        std::array<T, Hop>    scale{};
        for (std::size_t r = 0; r < Hop; ++r) {
            T squares = T{0};
            for (std::size_t n = r; n < N; n += Hop) {
                squares += w[n] * w[n];
            }
            scale[r] = (T{2} / static_cast<T>(N)) / squares;
        }
        const std::size_t                     frames = spectra.size() / (Ch * bins);
        std::vector<T>                        out(frames * Hop * Ch);
        std::vector<T>                        sum(Ch * (frames * Hop + N), T{0});
        std::array<catenae::complex<T>, bins> f{};
        for (std::size_t k = 0; k < frames; ++k) {
            for (std::size_t c = 0; c < Ch; ++c) {
                std::copy(spectra.begin() + std::ptrdiff_t((k * Ch + c) * bins),
                          spectra.begin() + std::ptrdiff_t((k * Ch + c + 1) * bins), f.begin());
                static_cast<void>(fft_inverse<T, N>(f));
                T* const a = sum.data() + c * (frames * Hop + N) + k * Hop;
                for (std::size_t n = 0; n < N / 2; ++n) {
                    a[2 * n] += f[n].re * w[2 * n];
                    a[2 * n + 1] += f[n].im * w[2 * n + 1];
                }
                for (std::size_t i = 0; i < Hop; ++i) {
                    out[(k * Hop + i) * Ch + c] = a[i] * scale[i];
                }
            }
        }
        return out;
    }

    /// The largest |y[m] - x[m - delay]| of a pair over noise, past its first frame of output.
    template <typename T, std::size_t N, std::size_t Hop>
    double reconstruction_error(const catenae::window_design<T, N>& w) {
        const auto        pair  = catenae::stft<T, N, Hop, 1>{w} | catenae::istft<T, N, Hop, 1>{w};
        const std::size_t delay = N - Hop;
        const auto        in    = analyzer_test::noise<T>(Hop * 40, 17);
        const auto        out   = run_split(pair, in, 0, 0);
        double            worst = 0.0;
        for (std::size_t m = delay; m < out.size(); ++m) {
            worst = std::fmax(worst, std::fabs(double(out[m]) - double(in[m - delay])));
        }
        for (std::size_t m = 0; m < delay; ++m) { // silence before the first sample arrives
            worst = std::fmax(worst, std::fabs(double(out[m])));
        }
        return worst;
    }

    /// One window's pair within the floor, its measure printed.
    template <typename T, std::size_t N, std::size_t Hop>
    void expect_reconstructs_by(const catenae::window_design<T, N>& w, const char* name, double floor) {
        const double      error  = reconstruction_error<T, N, Hop>(w);
        const std::size_t length = N;   // a variable: a cast of the parameter itself is useless where
        const std::size_t hop    = Hop; // size_t is unsigned int
        std::printf("[ floor ] %s %s %u/%u pair, worst %.3g\n", std::is_same<T, float>::value ? "float" : "double",
                    name, static_cast<unsigned>(length), static_cast<unsigned>(hop), error);
        EXPECT_LE(error, floor) << name << " " << N << "/" << Hop;
    }

    template <typename T, std::size_t N, std::size_t Hop>
    void expect_reconstructs(double floor) {
        using d = catenae::window_design<T, N>;
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::hann), "hann", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::sqrt_hann), "sqrt-hann", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::hamming), "hamming", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::blackman), "blackman", floor);
        expect_reconstructs_by<T, N, Hop>(d(catenae::window::blackman_harris), "blackman-harris", floor);
        std::vector<T> table(N / 2 + 1);
        const auto     k =
            d::from_spec(catenae::window::kaiser{8.6}, catenae::span<T, N / 2 + 1>(table.data(), table.size()));
        ASSERT_TRUE(k.has_value());
        expect_reconstructs_by<T, N, Hop>(*k, "kaiser", floor);
    }

} // namespace stft_test

#endif // CATENAE_TESTS_STFT_SUPPORT_H
