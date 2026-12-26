// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): the partitioned convolution written again from
// its words, twice. `direct` is the convolution's own sum in long double. `naive` is the
// partitioned arithmetic in the stage's type with none of the stage's machinery: no ring, no state,
// no table and no call, each hop from the whole input. Neither includes anything of the stage's
// header.

#ifndef CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_MODEL4_H
#define CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_MODEL4_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "catenae/fft.h"

namespace model {

    /// Noise in [-1, 1), 24 bits, exact in float.
    struct noise {
        std::uint64_t s;

        explicit noise(std::uint64_t seed)
        : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}

        std::uint32_t bits() {
            s ^= s << 13u;
            s ^= s >> 7u;
            s ^= s << 17u;
            return static_cast<std::uint32_t>(s >> 32u);
        }

        double next() {
            return static_cast<double>(bits() >> 8u) / 8388608.0 - 1.0;
        }
    };

    template <typename T>
    using matrix = std::vector<std::vector<T>>; ///< path (i, o) at i Out + o

    /// A response of n taps of noise falling 60 dB over them, in float's own values.
    template <typename T>
    std::vector<T> decaying(std::size_t n, std::uint64_t seed, double level = 0.25) {
        noise          r(seed);
        std::vector<T> h(n);
        for (std::size_t k = 0; k < n; ++k) {
            const double fall = std::exp(-6.9078 * static_cast<double>(k) / static_cast<double>(n));
            h[k]              = static_cast<T>(static_cast<float>(r.next() * level * fall));
        }
        return h;
    }

    template <typename T>
    std::vector<T> noise_input(std::size_t frames, std::size_t channels, std::uint64_t seed) {
        noise          r(seed);
        std::vector<T> x(frames * channels);
        for (T& v : x) {
            v = static_cast<T>(r.next() * 0.5);
        }
        return x;
    }

    /// Frames `from` to `from + count - 1` of the convolution, in long double, interleaved.
    template <typename T>
    std::vector<long double> direct(const matrix<T>& h, std::size_t in, std::size_t out,
                                    const std::vector<T>& x, std::size_t from, std::size_t count) {
        std::vector<long double> y(count * out, 0.0L);
        for (std::size_t i = 0; i < in; ++i) {
            for (std::size_t o = 0; o < out; ++o) {
                const std::vector<T>& taps = h[i * out + o];
                for (std::size_t n = 0; n < count; ++n) {
                    long double       sum = 0.0L;
                    const std::size_t top = std::min(taps.size(), from + n + 1);
                    for (std::size_t k = 0; k < top; ++k) {
                        sum += static_cast<long double>(taps[k])
                               * static_cast<long double>(x[(from + n - k) * in + i]);
                    }
                    y[n * out + o] += sum;
                }
            }
        }
        return y;
    }

    /// The partitioned arithmetic: Y_o[k] = the sum over i, then over p, of H_io[p] X_i[k - 3 p], p
    /// from the last to 0 or, `newest_first`, from 0; then the last Hop samples of its inverse.
    template <typename T, std::size_t Hop>
    class naive {
      public:
        using bin = catenae::complex<T>;

        static constexpr std::size_t k_bins = 2 * Hop + 1;

        naive(std::size_t in, std::size_t out, const std::vector<T>& x)
        : m_in(in)
        , m_out(out)
        , m_hops(x.size() / in / Hop)
        , m_x(in * m_hops * k_bins) {
            for (std::size_t i = 0; i < in; ++i) {
                for (std::size_t k = 0; k < m_hops; ++k) {
                    std::vector<T> segment(4 * Hop, T{});
                    for (std::size_t n = 0; n < 4 * Hop; ++n) {
                        const std::size_t at = (k + 1) * Hop + n;
                        if (at >= 4 * Hop) {
                            segment[n] = x[(at - 4 * Hop) * in + i];
                        }
                    }
                    transform(m_x.data() + (i * m_hops + k) * k_bins, segment);
                }
            }
        }

        /// Every hop of the output of a stage that ran `h` alone, interleaved.
        std::vector<T> output(const matrix<T>& h, bool newest_first = false) const {
            std::vector<T>                y(m_hops * Hop * m_out, T{});
            std::vector<std::vector<bin>> table;
            for (const std::vector<T>& taps : h) {
                table.push_back(spectra(taps));
            }
            const bin zero{};
            for (std::size_t o = 0; o < m_out; ++o) {
                for (std::size_t k = 0; k < m_hops; ++k) {
                    std::vector<bin> sum(k_bins);
                    bool             any = false;
                    for (std::size_t i = 0; i < m_in; ++i) {
                        const std::vector<bin>& t     = table[i * m_out + o];
                        const std::size_t       count = t.size() / k_bins;
                        for (std::size_t q = 0; q < count; ++q) {
                            const std::size_t p = newest_first ? q : count - 1 - q;
                            const bin* const  x =
                                k >= 3 * p ? m_x.data() + (i * m_hops + k - 3 * p) * k_bins
                                            : nullptr;
                            for (std::size_t b = 0; b < k_bins; ++b) {
                                const bin v  = x != nullptr ? x[b] : zero;
                                const bin w  = t[p * k_bins + b];
                                const T   re = v.re * w.re - v.im * w.im;
                                const T   im = v.re * w.im + v.im * w.re;
                                sum[b] = any ? bin{sum[b].re + re, sum[b].im + im} : bin{re, im};
                            }
                            any = true;
                        }
                    }
                    if (any) {
                        constexpr auto plan = catenae::fft_plan<T>::template of<4 * Hop>();
                        static_cast<void>(
                            plan.inverse(catenae::span<bin, k_bins>(sum.data(), k_bins)));
                        for (std::size_t n = 0; n < Hop; ++n) {
                            const bin v                  = sum[(3 * Hop + n) / 2];
                            y[(k * Hop + n) * m_out + o] = n % 2 == 0 ? v.re : v.im;
                        }
                    }
                }
            }
            return y;
        }

        /// A response's spectra: 3 Hop taps and Hop zeros each, over 2 Hop.
        static std::vector<bin> spectra(const std::vector<T>& taps) {
            const std::size_t count = (taps.size() + 3 * Hop - 1) / (3 * Hop);
            std::vector<bin>  t(count * k_bins);
            for (std::size_t p = 0; p < count; ++p) {
                std::vector<T> segment(4 * Hop, T{});
                for (std::size_t n = 0; n < 3 * Hop && p * 3 * Hop + n < taps.size(); ++n) {
                    segment[n] = taps[p * 3 * Hop + n];
                }
                bin* const f = t.data() + p * k_bins;
                transform(f, segment);
                for (std::size_t b = 0; b < k_bins; ++b) {
                    f[b] =
                        bin{f[b].re / static_cast<T>(2 * Hop), f[b].im / static_cast<T>(2 * Hop)};
                }
            }
            return t;
        }

      private:
        static void transform(bin* f, const std::vector<T>& segment) {
            for (std::size_t n = 0; n < 2 * Hop; ++n) {
                f[n] = bin{segment[2 * n], segment[2 * n + 1]};
            }
            f[2 * Hop]          = bin{};
            constexpr auto plan = catenae::fft_plan<T>::template of<4 * Hop>();
            plan.forward(catenae::span<bin, k_bins>(f, k_bins));
        }

        std::size_t      m_in;
        std::size_t      m_out;
        std::size_t      m_hops;
        std::vector<bin> m_x;
    };

} // namespace model

#endif // CATENAE_DOCS_SKETCHES_PARTITIONED_FIR_FOURTH_MODEL4_H
