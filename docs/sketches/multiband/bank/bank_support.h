// Copyright 2026 Timothy Place

/// @file bank_support.h
/// @brief What the bank's two test files share: the band lists they design from, a bank made
/// whichever way its design is held, the closed form of a Butterworth band-pass in long double and
/// a band's response measured on the stage.
///
/// Throwaway (docs/sketches/multiband).

#ifndef SKETCH_BANK_BANK_SUPPORT_H
#define SKETCH_BANK_BANK_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "sketch/band_meter.h"
#include "sketch/bands.h"
#include "sketch/filter_bank.h"

namespace bank_test {

    constexpr long double k_pi = 3.141592653589793238462643383279502884L;

    /// A count and a long double as printf takes them on every target: newlib's does not read
    /// `%zu` or `%Lf`.
    inline unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    inline double plain(long double x) {
        return static_cast<double>(x);
    }

    template <typename T>
    const char* name_of() {
        return sizeof(T) == 4 ? "float" : "double";
    }

    /// 20 log10 of a ratio of amplitudes, and 10 log10 of one of powers.
    inline long double db(long double amplitude) {
        return 20.0L * std::log10(amplitude);
    }

    inline long double power_db(long double power) {
        return 10.0L * std::log10(power);
    }

    /// A value's bits.
    template <typename T>
    std::uint64_t bits_of(T x) {
        std::uint64_t out = 0;
        std::memcpy(&out, &x, sizeof(T));
        return out;
    }


    /// A value in long double, said aloud: no warning set reads a widening as a slip.
    template <typename T>
    constexpr long double wide(T x) {
        return static_cast<long double>(x);
    }

    /// A stated residue as a number, read from its bits: a subnormal one is not converted by the
    /// floating-point unit, to which it is zero on a thread that flushes to zero.
    inline long double residue_of(float residue) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &residue, sizeof(bits));
        const std::uint32_t exponent = (bits >> 23u) & 0xFFu;
        const std::uint32_t fraction = bits & 0x7FFFFFu;
        if (exponent == 0) {
            return std::ldexp(static_cast<long double>(fraction), -149);
        }
        return std::ldexp(static_cast<long double>(fraction | 0x800000u), static_cast<int>(exponent) - 150);
    }

    /// How many frames of two runs are the same bits, are zeros of two signs, and differ.
    struct tally {
        std::size_t same      = 0;
        std::size_t zero_sign = 0;
        std::size_t differs   = 0;

        template <typename T>
        void add(T a, T b) {
            if (bits_of(a) == bits_of(b)) {
                ++same;
                return;
            }
            const std::uint64_t sign = std::uint64_t{1} << (8 * sizeof(T) - 1);
            if (((bits_of(a) | bits_of(b)) & ~sign) == 0) {
                ++zero_sign;
            }
            else {
                ++differs;
            }
        }
    };

    /// A deterministic signal in [-1, 1): xorshift32.
    template <typename T>
    std::vector<T> noise(std::size_t values, std::uint32_t seed) {
        std::vector<T> out(values);
        std::uint32_t  x = seed * 2654435761u + 1u;
        for (T& v : out) {
            x ^= x << 13u;
            x ^= x >> 17u;
            x ^= x << 5u;
            v = static_cast<T>(static_cast<double>(x) / 2147483648.0 - 1.0);
        }
        return out;
    }

    // --- The lists ----------------------------------------------------------------------------------

    /// The ten octave bands of a graphic equaliser, 31.5 Hz to 16 kHz, at `rate`.
    template <typename S>
    sketch::normalized_bands<S, 10> octaves(S rate) {
        const auto list = sketch::standard_bands<10>(S(31.5), S(16000));
        EXPECT_TRUE(list.has_value());
        const auto at = sketch::at_rate<S>(*list, rate);
        EXPECT_TRUE(at.has_value());
        return *at;
    }

    /// The 31 third-octave bands, 20 Hz to 20 kHz, at `rate`.
    template <typename S>
    sketch::normalized_bands<S, 31> third_octaves(S rate) {
        const auto list = sketch::standard_bands<31>(S(20), S(20000));
        EXPECT_TRUE(list.has_value());
        const auto at = sketch::at_rate<S>(*list, rate);
        EXPECT_TRUE(at.has_value());
        return *at;
    }

    /// The 31 third-octave bands at 40.5 kHz, read by their edges: the top band's centre, 19.95 kHz, is
    /// under Nyquist, where the seam takes the list, and past 0.49 of the rate, where the designer
    /// refuses it, after the thirty before it.
    template <typename S>
    sketch::filter_bank_spec<S, 31> refused_at_the_top() {
        return {third_octaves<S>(S(40500)), sketch::band_fit::edges};
    }

    /// A vocoder's 24 bands, log-even from 50 Hz to 12 kHz, each of Q 20, at `rate`.
    template <typename S>
    sketch::normalized_bands<S, 24> vocoder_bands(S rate) {
        const auto list = sketch::spaced_bands<24>(S(50), S(12000));
        EXPECT_TRUE(list.has_value());
        const auto at = sketch::at_rate<S>(list->with_q(S(20)), rate);
        EXPECT_TRUE(at.has_value());
        return *at;
    }

    /// The storage a design that views is made into.
    template <typename S, std::size_t Bands, std::size_t Sections>
    using rows_of = std::array<sketch::band_section<S>, Bands * Sections>;

    /// A bank, or a meter, of `spec`, whichever way its design is held: by value, or viewing `rows`.
    template <typename Made, typename Spec, typename Rows>
    catenae::expected<Made, catenae::status> made_of(const Spec& spec, Rows& rows) {
        if constexpr (Made::design_type::holds_by_value) {
            static_cast<void>(rows);
            return Made::from_spec(spec);
        }
        else {
            return Made::from_spec(spec, rows);
        }
    }

    // --- The closed form ----------------------------------------------------------------------------

    /// The two edges of a band read by `band_fit::edges`, in cycles per sample: an upper edge past
    /// 0.49 of the rate stands there, as the designer holds it.
    template <typename R>
    std::array<long double, 2> edges_of(R centre, R q) {
        const long double c    = static_cast<long double>(centre);
        const long double h    = 1.0L / (2.0L * static_cast<long double>(q));
        const long double root = std::sqrt(1.0L + h * h);
        const long double held = static_cast<long double>(sketch::filter_bank_highest_edge<R>);
        return {c * (root - h), std::min(c * (root + h), held)};
    }

    /// Whether the designer holds a band's upper edge.
    template <typename R>
    bool is_held(R centre, R q) {
        const long double h = 1.0L / (2.0L * static_cast<long double>(q));
        return static_cast<long double>(centre) * (std::sqrt(1.0L + h * h) + h)
               > static_cast<long double>(sketch::filter_bank_highest_edge<R>);
    }

    /// A band of a spec, in long double: its warped centre `g0` and its warped width `width`, as the
    /// header words the two fits.
    struct band_form {
        long double g0;
        long double width;
    };

    template <typename R>
    band_form form_of(R centre, R q, sketch::band_fit fit) {
        if (fit == sketch::band_fit::centre) {
            const long double g0 = std::tan(k_pi * static_cast<long double>(centre));
            return {g0, g0 / static_cast<long double>(q)};
        }
        const auto        edges = edges_of(centre, q);
        const long double t1    = std::tan(k_pi * edges[0]);
        const long double t2    = std::tan(k_pi * edges[1]);
        return {std::sqrt(t1 * t2), t2 - t1};
    }

    /// The gain of the Butterworth band-pass of order `2 * sections` at `f` cycles per sample: the
    /// low-pass prototype's `1 / sqrt(1 + w^(2 sections))` at `w = (W^2 - g0^2) / (width W)`,
    /// W the tangent of pi f.
    inline long double butterworth_gain(const band_form& band, std::size_t sections, long double f) {
        const long double w     = std::tan(k_pi * f);
        const long double proto = (w * w - band.g0 * band.g0) / (band.width * w);
        return 1.0L / std::sqrt(1.0L + std::pow(proto * proto, static_cast<long double>(sections)));
    }

    /// The response of a band's words at `f` cycles per sample: each section's band node, the bilinear
    /// map of `m1 (s / g) / ((s / g)^2 + k (s / g) + 1)`.
    template <typename S>
    std::complex<long double> words_response(const sketch::band_section<S>* words, std::size_t sections,
                                             long double f) {
        std::complex<long double> h(1.0L, 0.0L);
        const long double         w = std::tan(k_pi * f);
        for (std::size_t s = 0; s < sections; ++s) {
            const long double               x = w / static_cast<long double>(words[s].g);
            const std::complex<long double> jx(0.0L, x);
            h *= static_cast<long double>(words[s].m1) * jx
                 / (std::complex<long double>(1.0L - x * x, 0.0L) + static_cast<long double>(words[s].k) * jx);
        }
        return h;
    }

    // --- Measured on the stage ----------------------------------------------------------------------

    /// The bank's response to one frame of 1 on channel 0, `frames` frames of every output channel.
    template <typename Bank>
    std::vector<typename Bank::input_port::value_type> impulse_response(const Bank& bank, std::size_t frames) {
        using S                   = typename Bank::input_port::value_type;
        const std::size_t ch      = Bank::input_port::channels;
        const std::size_t outputs = Bank::output_port::channels;
        std::vector<S>    in(frames * ch, S{0});
        if (!in.empty()) {
            in.front() = S{1};
        }
        std::vector<S>        out(frames * outputs, S{0});
        typename Bank::state  st{};
        catenae::no_workspace ws{};
        EXPECT_EQ(bank.run(st, ws, in, out), frames);
        return out;
    }

    /// One output channel's transform at `f` cycles per sample, and its transform weighted by the
    /// frame's index, whose quotient's real part is the group delay there.
    struct transform {
        std::complex<long double> h;
        std::complex<long double> weighted;

        long double gain() const {
            return std::abs(h);
        }

        long double delay() const {
            return (weighted / h).real();
        }
    };

    template <typename S>
    transform transform_at(const std::vector<S>& out, std::size_t outputs, std::size_t channel, long double f) {
        const std::size_t               frames = out.size() / outputs;
        const std::complex<long double> turn(std::cos(2.0L * k_pi * f), -std::sin(2.0L * k_pi * f));
        std::complex<long double>       at(1.0L, 0.0L);
        transform                       t{};
        for (std::size_t n = 0; n < frames; ++n) {
            const long double v = static_cast<long double>(out[n * outputs + channel]);
            t.h += v * at;
            t.weighted += (v * static_cast<long double>(n)) * at;
            at *= turn;
            if ((n & 4095u) == 4095u) {
                // The rotation again from its angle, so its error does not gather.
                const long double angle = 2.0L * k_pi * std::fmod(f * static_cast<long double>(n + 1), 1.0L);
                at                      = {std::cos(angle), -std::sin(angle)};
            }
        }
        return t;
    }

} // namespace bank_test

#endif // SKETCH_BANK_BANK_SUPPORT_H
