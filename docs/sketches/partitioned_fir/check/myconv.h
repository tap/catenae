// Copyright 2026 Timothy Place
//
// An independent checker's reference for the revised partitioned convolution: a second
// partitioned convolver written apart from the sketch (every partition in storage of its own,
// every spectrum of the input kept in a list that only grows, no ring, no packed table, no
// cursor), and the linear convolution in long double. It shares with the sketch only catenae's
// public transform, fft_plan<T>.

#ifndef VERIFY_MYCONV_H
#define VERIFY_MYCONV_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "catenae/fft.h"

namespace mine {

    template <typename T>
    using bin = catenae::complex<T>;

    template <typename T, std::size_t In, std::size_t Out>
    using taps_of = std::array<std::vector<T>, In * Out>; // path (i, o) at i Out + o

    // y = h x, or y += h x: each product rounded, then each sum (the program is compiled with
    // contraction off).
    template <typename T>
    void product(std::vector<bin<T>>& y, const std::vector<bin<T>>& h, const std::vector<bin<T>>& x, bool first) {
        for (std::size_t k = 0; k < y.size(); ++k) {
            const T a  = x[k].re;
            const T b  = x[k].im;
            const T c  = h[k].re;
            const T d  = h[k].im;
            const T re = a * c - b * d;
            const T im = a * d + b * c;
            if (first) {
                y[k] = bin<T>{re, im};
            }
            else {
                y[k] = bin<T>{y[k].re + re, y[k].im + im};
            }
        }
    }

    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop>
    struct design {
        std::array<std::vector<std::vector<bin<T>>>, In * Out> parts; // [path][partition]: Hop + 1 bins
    };

    // The design of taps: each partition's Hop taps, 2n in bin n's real part and 2n + 1 in its
    // imaginary part, through the forward transform and over Hop; in T, or in double and rounded.
    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop>
    design<T, In, Out, Hop> design_of(const taps_of<T, In, Out>& taps, bool in_double) {
        design<T, In, Out, Hop> d;
        for (std::size_t path = 0; path < In * Out; ++path) {
            const std::vector<T>& h     = taps[path];
            const std::size_t     count = (h.size() + Hop - 1) / Hop;
            for (std::size_t p = 0; p < count; ++p) {
                std::vector<bin<T>> part(Hop + 1, bin<T>{T{}, T{}});
                if (in_double) {
                    std::vector<bin<double>> f(Hop + 1, bin<double>{0.0, 0.0});
                    for (std::size_t k = 0; k < Hop && p * Hop + k < h.size(); ++k) {
                        (k % 2 == 0 ? f[k / 2].re : f[k / 2].im) = static_cast<double>(h[p * Hop + k]);
                    }
                    constexpr auto plan = catenae::fft_plan<double>::of<2 * Hop>();
                    plan.forward(catenae::span<bin<double>, Hop + 1>(f.data(), Hop + 1));
                    for (std::size_t k = 0; k <= Hop; ++k) {
                        part[k] = bin<T>{static_cast<T>(f[k].re / static_cast<double>(Hop)),
                                         static_cast<T>(f[k].im / static_cast<double>(Hop))};
                    }
                }
                else {
                    for (std::size_t k = 0; k < Hop && p * Hop + k < h.size(); ++k) {
                        (k % 2 == 0 ? part[k / 2].re : part[k / 2].im) = h[p * Hop + k];
                    }
                    constexpr auto plan = catenae::fft_plan<T>::template of<2 * Hop>();
                    plan.forward(catenae::span<bin<T>, Hop + 1>(part.data(), Hop + 1));
                    for (std::size_t k = 0; k <= Hop; ++k) {
                        part[k] = bin<T>{part[k].re / static_cast<T>(Hop), part[k].im / static_cast<T>(Hop)};
                    }
                }
                d.parts[path].push_back(part);
            }
        }
        return d;
    }

    // The input's history, hop by hop, and a hop's sum of a design over it.
    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop>
    struct convolver {
        std::array<std::vector<T>, In>                   before;  // the hop before, by channel
        std::array<std::vector<std::vector<bin<T>>>, In> spectra; // every hop's spectrum
        std::size_t                                      bound = 0; // the partitions a path is held to

        explicit convolver(std::size_t most) : bound(most) {
            for (std::vector<T>& b : before) {
                b.assign(Hop, T{});
            }
        }

        // A hop of input, interleaved: each channel's segment (the hop before, then this one)
        // transformed and kept.
        void push(const T* in) {
            constexpr auto plan = catenae::fft_plan<T>::template of<2 * Hop>();
            for (std::size_t i = 0; i < In; ++i) {
                std::vector<bin<T>> f(Hop + 1, bin<T>{T{}, T{}});
                for (std::size_t n = 0; n < Hop / 2; ++n) {
                    f[n]           = bin<T>{before[i][2 * n], before[i][2 * n + 1]};
                    f[Hop / 2 + n] = bin<T>{in[(2 * n) * In + i], in[(2 * n + 1) * In + i]};
                }
                for (std::size_t n = 0; n < Hop; ++n) {
                    before[i][n] = in[n * In + i];
                }
                plan.forward(catenae::span<bin<T>, Hop + 1>(f.data(), Hop + 1));
                spectra[i].push_back(f);
            }
        }

        // The newest hop's output of `d`, interleaved, Hop frames: for each output, every path's
        // partitions past its first, the inputs ascending and each path from its last partition
        // down to 1, then each path's first; the first term written and the rest added.
        void sum(const design<T, In, Out, Hop>& d, T* out) const {
            constexpr auto            plan = catenae::fft_plan<T>::template of<2 * Hop>();
            const std::size_t         k    = spectra[0].size() - 1;
            const std::vector<bin<T>> zero(Hop + 1, bin<T>{T{}, T{}});
            for (std::size_t o = 0; o < Out; ++o) {
                std::vector<bin<T>> y(Hop + 1, bin<T>{T{}, T{}});
                bool                first = true;
                for (std::size_t i = 0; i < In; ++i) {
                    const std::size_t n = std::min(d.parts[i * Out + o].size(), bound);
                    for (std::size_t p = n; p > 1; --p) {
                        product(y, d.parts[i * Out + o][p - 1], k >= p - 1 ? spectra[i][k - (p - 1)] : zero, first);
                        first = false;
                    }
                }
                for (std::size_t i = 0; i < In; ++i) {
                    if (std::min(d.parts[i * Out + o].size(), bound) >= 1) {
                        product(y, d.parts[i * Out + o][0], spectra[i][k], first);
                        first = false;
                    }
                }
                if (first) {
                    for (std::size_t n = 0; n < Hop; ++n) {
                        out[n * Out + o] = T{};
                    }
                }
                else {
                    static_cast<void>(plan.inverse(catenae::span<bin<T>, Hop + 1>(y.data(), Hop + 1)));
                    for (std::size_t n = 0; n < Hop / 2; ++n) {
                        out[(2 * n) * Out + o]     = y[Hop / 2 + n].re;
                        out[(2 * n + 1) * Out + o] = y[Hop / 2 + n].im;
                    }
                }
            }
        }
    };

    // to = was + (now - was) (n + 1) / Hop, the difference, the product and the sum each rounded.
    template <typename T>
    void fade(T* to, const T* now, std::size_t hop, std::size_t channels) {
        for (std::size_t n = 0; n < hop; ++n) {
            const T w = static_cast<T>(n + 1) / static_cast<T>(hop);
            for (std::size_t c = 0; c < channels; ++c) {
                const T was       = to[n * channels + c];
                const T d         = now[n * channels + c] - was;
                const T m         = d * w;
                to[n * channels + c] = was + m;
            }
        }
    }

    // The linear convolution in long double: output o's frame n over `frames` frames of input
    // from silence, each path held to `bound` partitions of Hop taps.
    template <typename T, std::size_t In, std::size_t Out>
    std::vector<long double> linear(const taps_of<T, In, Out>& taps, const std::vector<T>& in, std::size_t frames,
                                    std::size_t most_taps, std::size_t from = 0) {
        std::vector<long double> out((frames - from) * Out, 0.0L);
        for (std::size_t o = 0; o < Out; ++o) {
            for (std::size_t i = 0; i < In; ++i) {
                const std::vector<T>& h = taps[i * Out + o];
                const std::size_t     m = std::min(h.size(), most_taps);
                for (std::size_t n = from; n < frames; ++n) {
                    long double       acc = 0.0L;
                    const std::size_t top = std::min(m, n + 1);
                    for (std::size_t k = 0; k < top; ++k) {
                        acc += static_cast<long double>(h[k]) * static_cast<long double>(in[(n - k) * In + i]);
                    }
                    out[(n - from) * Out + o] += acc;
                }
            }
        }
        return out;
    }

    // xorshift64*, and a value in [-1, 1).
    struct numbers {
        std::uint64_t s;
        explicit numbers(std::uint64_t seed) : s(seed * 0x9E3779B97F4A7C15ull + 0x1234567ull) {
            if (s == 0) {
                s = 1;
            }
        }
        std::uint64_t next() {
            s ^= s >> 12;
            s ^= s << 25;
            s ^= s >> 27;
            return s * 0x2545F4914F6CDD1Dull;
        }
        std::size_t below(std::size_t n) {
            return static_cast<std::size_t>(next() % n);
        }
        double sample() {
            return static_cast<double>(static_cast<std::int64_t>(next() >> 11)) / 4503599627370496.0 - 1.0;
        }
    };

    template <typename T>
    bool same_bits(T a, T b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

} // namespace mine

#endif // VERIFY_MYCONV_H
