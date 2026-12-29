// Copyright 2026 Timothy Place

/// @file crossover_support.h
/// @brief What the crossover's tests share: printing that every target's printf reads, bit
/// comparisons, the model's layouts of crossovers, and a tone's gain by a least-squares fit.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_CROSSOVER_SUPPORT_H
#define SKETCH_CROSSOVER_SUPPORT_H

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "catenae/stage_traits.h"
#include "sketch/crossover.h"

namespace crossover_test {

    constexpr double k_pi   = 3.141592653589793238462643383279502884;
    constexpr double k_rate = 48000.0;

    /// A count as printf takes it on every target: newlib's does not read `%zu`.
    inline unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    template <typename T>
    const char* name_of() {
        return sizeof(T) == 4 ? "float" : "double";
    }

    /// Which form a crossover is.
    template <typename Crossover>
    struct form_of;
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, sketch::redesign Form>
    struct form_of<sketch::crossover<S, Ch, Bands, Order, Form>> {
        static constexpr sketch::redesign value = Form;
    };

    /// A crossover of either form from a spec, one that jumps where it is the moving form, whose length
    /// is always written; or the designer's status.
    template <typename Stage>
    catenae::expected<Stage, catenae::status> one_of(const typename Stage::spec_type& spec) {
        if constexpr (form_of<Stage>::value == sketch::redesign::ramps) {
            return Stage::from_spec(spec, 0);
        }
        else {
            return Stage::from_spec(spec);
        }
    }

    /// A value's bits.
    template <typename T>
    std::uint64_t bits_of(T x) {
        std::uint64_t out = 0;
        std::memcpy(&out, &x, sizeof(T));
        return out;
    }

    /// How many values of two runs differ in a bit.
    template <typename T>
    std::size_t differing(const T* a, const T* b, std::size_t n) {
        std::size_t out = 0;
        for (std::size_t i = 0; i < n; ++i) {
            out += bits_of(a[i]) != bits_of(b[i]) ? std::size_t{1} : std::size_t{0};
        }
        return out;
    }

    template <typename T>
    std::size_t differing(const std::vector<T>& a, const std::vector<T>& b) {
        return a.size() == b.size() ? differing(a.data(), b.data(), a.size()) : a.size() + b.size() + 1;
    }

    /// How many bytes of two objects differ: a state against a state.
    template <typename A>
    std::size_t differing_bytes(const A& a, const A& b) {
        const auto* const x   = reinterpret_cast<const unsigned char*>(&a);
        const auto* const y   = reinterpret_cast<const unsigned char*>(&b);
        std::size_t       out = 0;
        for (std::size_t i = 0; i < sizeof(A); ++i) {
            out += x[i] != y[i] ? std::size_t{1} : std::size_t{0};
        }
        return out;
    }

    /// A noise of the test's own, the same on every target: a 32-bit xorshift in [-1, 1).
    class noise {
      public:
        explicit noise(std::uint32_t seed) noexcept
        : m_state(seed == 0 ? 0x9E3779B9u : seed) {}

        double next() noexcept {
            m_state ^= m_state << 13;
            m_state ^= m_state >> 17;
            m_state ^= m_state << 5;
            return static_cast<double>(m_state) / 2147483648.0 - 1.0;
        }

      private:
        std::uint32_t m_state;
    };

    template <typename S>
    std::vector<S> noise_of(std::size_t values, std::uint32_t seed, double peak = 0.5) {
        noise          source(seed);
        std::vector<S> out(values);
        for (S& v : out) {
            v = static_cast<S>(peak * source.next());
        }
        return out;
    }

    /// The model's layouts of the n - 1 crossovers of n bands, in hertz (model/q2_tree.py): 'octave',
    /// between the n lowest IEC octave centres from 31.6 Hz; 'third', a third of an octave apart about
    /// 1 kHz; 'low third', a third of an octave apart from 22.4 Hz, the lowest third-octave bands'
    /// upper edges; 'wide', evenly in the logarithm from 40 Hz to 12 kHz, or their mean for one. And one
    /// that is not the model's: 'threes', from 20 Hz each three times the one below (8 bands at most).
    enum class layout { octave, third, low_third, wide, threes };

    inline const char* name_of(layout which) {
        switch (which) {
        case layout::octave:
            return "octave";
        case layout::third:
            return "third";
        case layout::low_third:
            return "low third";
        case layout::wide:
            return "wide";
        case layout::threes:
            return "threes";
        }
        return "?";
    }

    inline std::vector<double> layout_hertz(layout which, std::size_t bands) {
        std::vector<double> out(bands - 1);
        for (std::size_t i = 0; i + 1 < bands; ++i) {
            const double at = static_cast<double>(i);
            switch (which) {
            case layout::octave:
                out[i] = 1000.0 * std::pow(10.0, 0.3 * (at - 5.0) + 0.15);
                break;
            case layout::third:
                out[i] = 1000.0 * std::pow(10.0, 0.1 * (at - (static_cast<double>(bands) - 2.0) / 2.0));
                break;
            case layout::low_third:
                out[i] = 1000.0 * std::pow(10.0, 0.1 * (at - 17.0) + 0.05);
                break;
            case layout::wide:
                out[i] = bands == 2 ? std::sqrt(40.0 * 12000.0)
                                    : 40.0 * std::pow(300.0, at / (static_cast<double>(bands) - 2.0));
                break;
            case layout::threes:
                out[i] = 20.0 * std::pow(3.0, at);
                break;
            }
        }
        return out;
    }

    /// A spec of crossovers in hertz at 48 kHz.
    template <typename S, std::size_t Bands>
    sketch::crossover_spec<S, Bands> spec_of(const std::vector<double>& hertz) {
        sketch::crossover_spec<S, Bands> spec{};
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            spec.frequency[i] = static_cast<S>(hertz[i] / k_rate);
        }
        return spec;
    }

    template <typename S, std::size_t Bands>
    sketch::crossover_spec<S, Bands> spec_of(layout which) {
        return spec_of<S, Bands>(layout_hertz(which, Bands));
    }

    /// The gains of a static crossover's bands and of their plain sum at one tone, as the model
    /// measures them (model/common.py's `tones`): a tone of peak 0.5 at `nu` cycles per sample,
    /// `settle` frames run and then `measure` frames fitted, in double, with a sine and a cosine by
    /// least squares; the input is fitted as the outputs are, and a gain is the quotient of two fits.
    /// Channel 0 of each band is read. `gains[b]` is band b's and `gains[Bands]` the sum's.
    template <typename S, std::size_t Bands, std::size_t Order>
    std::array<std::complex<double>, Bands + 1> tone_gains(const sketch::crossover_design<S, Bands, Order>& design,
                                                           double nu, std::size_t settle, std::size_t measure) {
        constexpr std::size_t                                                          buffer = 1024;
        const sketch::crossover<S, 1, Bands, Order, sketch::redesign::steps>           stage(design);
        typename sketch::crossover<S, 1, Bands, Order, sketch::redesign::steps>::state st{};
        catenae::no_workspace                                                          ws{};
        std::array<S, buffer>                                                          in{};
        std::array<S, buffer * Bands>                                                  out{};
        std::array<double, buffer>                                                     sine{};
        std::array<double, buffer>                                                     cosine{};
        std::array<double, Bands + 2>                                                  ys{};
        std::array<double, Bands + 2>                                                  yc{};
        double                                                                         ss    = 0.0;
        double                                                                         cc    = 0.0;
        double                                                                         sc    = 0.0;
        const std::size_t                                                              total = settle + measure;
        for (std::size_t at = 0; at < total; at += buffer) {
            const std::size_t n = buffer < total - at ? buffer : total - at;
            for (std::size_t i = 0; i < n; ++i) {
                const double turns = nu * static_cast<double>(at + i);
                const double phase = 2.0 * k_pi * (turns - std::floor(turns));
                sine[i]            = std::sin(phase);
                cosine[i]          = std::cos(phase);
                in[i]              = static_cast<S>(0.5 * sine[i]);
            }
            static_cast<void>(
                stage.run(st, ws, catenae::span<const S>(in.data(), n), catenae::span<S>(out.data(), n * Bands)));
            for (std::size_t i = at < settle ? settle - at : 0; i < n; ++i) {
                S sum = out[i * Bands];
                for (std::size_t b = 1; b < Bands; ++b) {
                    sum += out[i * Bands + b];
                }
                for (std::size_t b = 0; b < Bands; ++b) {
                    ys[b] += static_cast<double>(out[i * Bands + b]) * sine[i];
                    yc[b] += static_cast<double>(out[i * Bands + b]) * cosine[i];
                }
                ys[Bands] += static_cast<double>(sum) * sine[i];
                yc[Bands] += static_cast<double>(sum) * cosine[i];
                ys[Bands + 1] += static_cast<double>(in[i]) * sine[i];
                yc[Bands + 1] += static_cast<double>(in[i]) * cosine[i];
                ss += sine[i] * sine[i];
                cc += cosine[i] * cosine[i];
                sc += sine[i] * cosine[i];
            }
        }
        const double det = ss * cc - sc * sc;
        // A fitted a sin + b cos as the complex a + j b: a quotient of two is the gain between them.
        const auto fitted = [&](std::size_t j) {
            return std::complex<double>((ys[j] * cc - yc[j] * sc) / det, (yc[j] * ss - ys[j] * sc) / det);
        };
        std::array<std::complex<double>, Bands + 1> gains{};
        const std::complex<double>                  input = fitted(Bands + 1);
        for (std::size_t j = 0; j <= Bands; ++j) {
            // sin(x + p) = cos p sin x + sin p cos x: the phase advance is the angle of a + j b.
            gains[j] = fitted(j) / input;
        }
        return gains;
    }

    /// The response the bands of a crossover have in exact arithmetic, worked here from the
    /// definitions: the tree's shape, the Butterworth polynomials and the bilinear transform. A
    /// crossover whose `g` is `g[s]` is, at a tone of `nu` cycles per sample, the analogue prototype
    /// at s = j tan(pi nu) / g[s]. A split of even order 2n is the Butterworth of order n twice, the
    /// high side inverted where n is odd; one of odd order N the Butterworth of order N once. A band
    /// that does not pass a split passes the sum of its two sides.
    class closed_form {
      public:
        closed_form(std::vector<double> g, std::size_t order)
        : m_g(std::move(g))
        , m_order(order) {}

        /// Every band's response at `nu`.
        std::vector<std::complex<double>> bands(double nu) const {
            std::vector<std::complex<double>> out(m_g.size());
            out.emplace_back();
            walk(0, m_g.size(), {1.0, 0.0}, std::tan(k_pi * nu), out);
            return out;
        }

      private:
        struct sides {
            std::complex<double> low;
            std::complex<double> high;
        };

        static std::complex<double> butterworth(std::size_t n, std::complex<double> s) {
            std::complex<double> d = n % 2 != 0 ? s + 1.0 : std::complex<double>(1.0, 0.0);
            for (std::size_t i = 0; i < n / 2; ++i) {
                const double k = 2.0 * std::sin(k_pi * static_cast<double>(2 * i + 1) / static_cast<double>(2 * n));
                d *= s * s + k * s + 1.0;
            }
            return d;
        }

        sides split(std::size_t at, double t) const {
            const std::complex<double> s(0.0, t / m_g[at]);
            if (m_order % 2 == 0) {
                const std::size_t          n    = m_order / 2;
                const std::complex<double> d    = butterworth(n, s);
                const std::complex<double> low  = 1.0 / (d * d);
                const std::complex<double> high = std::pow(s, static_cast<int>(m_order)) / (d * d);
                return {low, n % 2 != 0 ? -high : high};
            }
            const std::complex<double> d = butterworth(m_order, s);
            return {1.0 / d, std::pow(s, static_cast<int>(m_order)) / d};
        }

        void walk(std::size_t lo, std::size_t hi, std::complex<double> x, double t,
                  std::vector<std::complex<double>>& out) const {
            if (lo == hi) {
                out[lo] = x;
                return;
            }
            const std::size_t    mid  = lo + (hi - lo - 1) / 2;
            const sides          here = split(mid, t);
            std::complex<double> low  = x * here.low;
            std::complex<double> high = x * here.high;
            for (std::size_t s = mid + 1; s < hi; ++s) {
                const sides other = split(s, t);
                low *= other.low + other.high;
            }
            for (std::size_t s = lo; s < mid; ++s) {
                const sides other = split(s, t);
                high *= other.low + other.high;
            }
            walk(lo, mid, low, t, out);
            walk(mid + 1, hi, high, t, out);
        }

        std::vector<double> m_g;
        std::size_t         m_order;
    };

    /// The group delay in frames of the sum of a crossover's bands at tan(w / 2) = t, worked from the
    /// Butterworth poles and from nothing of the sketch's: a split's two sides sum to
    /// (1 + s^N) / B_N(s) at an odd order N, and to (1 + (-1)^n s^(2n)) / B_n(s)^2 at an even one 2n,
    /// at s = j t / g, and the delay is that quotient's phase's derivative.
    inline double sum_delay_from_poles(const std::vector<double>& g, std::size_t order, double t) {
        const std::size_t n     = order % 2 != 0 ? order : order / 2;
        const double      twice = order % 2 != 0 ? 1.0 : 2.0;
        const double      sign  = order % 2 != 0 || n % 2 == 0 ? 1.0 : -1.0;
        const double      power = static_cast<double>(order);
        double            out   = 0.0;
        for (const double corner : g) {
            const double               x = t / corner;
            const std::complex<double> s(0.0, x);
            std::complex<double>       slope(0.0, 0.0); // the numerator's derivative over it, less the poles'
            if (x > 1.0) {
                slope = power / s / (1.0 + sign * std::pow(s, -static_cast<int>(order)));
            }
            else {
                slope = power * sign * std::pow(s, static_cast<int>(order) - 1)
                        / (1.0 + sign * std::pow(s, static_cast<int>(order)));
            }
            for (std::size_t i = 0; i < n; ++i) {
                const double angle = k_pi * static_cast<double>(2 * i + n + 1) / static_cast<double>(2 * n);
                slope -= twice / (s - std::complex<double>(std::cos(angle), std::sin(angle)));
            }
            out -= slope.real() * (1.0 + corner * corner * x * x) / (2.0 * corner);
        }
        return out;
    }

    /// A design's `g` words as doubles.
    template <typename Design>
    std::vector<double> g_of(const Design& design) {
        const auto          g = design.g();
        std::vector<double> out;
        for (const auto v : g) {
            out.push_back(static_cast<double>(v));
        }
        return out;
    }

    /// A crossover with its state, run a buffer at a time.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, sketch::redesign Form>
    struct rig {
        using stage_type = sketch::crossover<S, Ch, Bands, Order, Form>;

        explicit rig(const stage_type& made) noexcept
        : stage(made) {
            catenae::stage_traits<stage_type>::reset(stage, st);
        }

        void run(const S* in, std::size_t frames, S* out) noexcept {
            catenae::no_workspace ws{};
            static_cast<void>(
                stage.run(st, ws, catenae::span<const S>(in, frames * Ch), catenae::span<S>(out, frames * Bands * Ch)));
        }

        std::vector<S> run(const std::vector<S>& in) {
            std::vector<S> out(in.size() * Bands);
            run(in.data(), in.size() / Ch, out.data());
            return out;
        }

        stage_type                 stage;
        typename stage_type::state st{};
    };

    inline double decibels(double ratio) {
        return 20.0 * std::log10(ratio);
    }

} // namespace crossover_test

#endif // SKETCH_CROSSOVER_SUPPORT_H
