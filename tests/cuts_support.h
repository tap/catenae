/// @file cuts_support.h
/// @brief What the cuts' battery shares: a Butterworth's formula, the corners a format takes, signals in
/// any format, a mono stage run over them with its design changed part way, and what an output holds of
/// a tone.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_CUTS_SUPPORT_H
#define CATENAE_TESTS_CUTS_SUPPORT_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/response.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace cuts_support {

    inline constexpr double k_pi = 3.141592653589793238462643383279502884;

    /// A rate to name corners at, in hertz.
    inline constexpr double k_rate = 48000.0;

    /// The squared magnitude at f of a Butterworth of order `order` with its corner at `corner`, by the
    /// bilinear transform: 1 / (1 + (tan / tan)^(2 N)), the ratio turned over for a high-pass.
    inline double butterworth_power(std::size_t order, bool highpass, double corner, double f) {
        if (f <= 0.0 || f >= 0.5) {
            return (f <= 0.0) != highpass ? 1.0 : 0.0;
        }
        const double ratio = std::tan(k_pi * f) / std::tan(k_pi * corner);
        return 1.0 / (1.0 + std::pow(highpass ? 1.0 / ratio : ratio, 2.0 * static_cast<double>(order)));
    }

    inline double decibels(double magnitude) {
        return magnitude > 0.0 ? 20.0 * std::log10(magnitude) : -999.0;
    }

    /// A reading of a design and the frequency it is of.
    struct reading {
        double most = 0.0;
        double at   = 0.0;
    };

    /// How far a cut's magnitude, read from the words it holds, stands from the formula's, the largest gain 1:
    /// the most over frequencies placed by the corner's tangent, from DC to Nyquist, and where.
    template <typename Design>
    reading from_the_formula(const Design& design, std::size_t order, bool highpass, double corner) {
        reading      r;
        const double t = std::tan(k_pi * corner);
        for (const double ratio : {0.0, 0.01, 0.02, 0.1,  0.25, 0.5, 0.7, 0.8,  0.9,   0.95,
                                   1.0, 1.05, 1.1,  1.25, 1.4,  2.0, 4.0, 10.0, 100.0, 1e300}) {
            const double f    = ratio > 1e299 ? 0.5 : std::atan(ratio * t) / k_pi;
            const auto   h    = catenae::response_at(design, f);
            const double want = std::sqrt(cuts_support::butterworth_power(order, highpass, corner, f));
            const double off  = std::fabs(std::hypot(h.re, h.im) - want);
            if (off > r.most) {
                r = {off, f};
            }
        }
        return r;
    }

    /// How far a design's gain stands from another's over a cut's passband, its corner in it: the most, in dB, and
    /// where. `steps` frequencies evenly spaced in the tangent.
    template <typename Design, typename Other>
    reading decibels_between(const Design& design, const Other& other, bool highpass, double corner, int steps) {
        reading      r;
        const double t = std::tan(k_pi * corner);
        for (int i = 0; i <= steps; ++i) {
            const double ratio = static_cast<double>(i) / static_cast<double>(steps);
            const double f     = !highpass ? std::atan(ratio * t) / k_pi : i == 0 ? 0.5 : std::atan(t / ratio) / k_pi;
            const auto   a     = catenae::response_at(design, f);
            const auto   b     = catenae::response_at(other, f);
            const double off   = std::fabs(cuts_support::decibels(std::hypot(a.re, a.im) / std::hypot(b.re, b.im)));
            if (off > r.most) {
                r = {off, f};
            }
        }
        return r;
    }

    /// Corners drawn from a seed, log-evenly from `lowest` to a quarter of the rate, every other one within an octave
    /// of `lowest`, where the words of a format round the most, and each half the time mirrored toward Nyquist.
    class corner_source {
      public:
        corner_source(double lowest, std::uint64_t seed)
        : m_lowest(lowest)
        , m_state(seed) {}

        double next() {
            m_near         = !m_near;
            const double c = m_lowest * std::exp(uniform() * std::log(m_near ? 2.0 : 0.25 / m_lowest));
            return uniform() < 0.5 ? c : 0.5 - c;
        }

      private:
        /// splitmix64: the same draws on every target.
        double uniform() {
            m_state += 0x9e3779b97f4a7c15ull;
            std::uint64_t z = m_state;
            z               = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
            z               = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
            return static_cast<double>((z ^ (z >> 31)) >> 11) * 0x1p-53;
        }

        double        m_lowest;
        std::uint64_t m_state;
        bool          m_near = false;
    };

    /// `count` corners from a format's lowest to 1/2 less it: evenly spaced in the log of the tangent, so
    /// that they mirror about a quarter of the rate.
    inline std::vector<double> corners(double lowest, std::size_t count) {
        std::vector<double> at;
        const double        reach = std::log(std::tan(k_pi * lowest));
        for (std::size_t i = 0; i < count; ++i) {
            const double turn = static_cast<double>(2 * i) / static_cast<double>(count - 1) - 1.0;
            at.push_back(std::min(0.5 - lowest, std::max(lowest, std::atan(std::exp(-reach * turn)) / k_pi)));
        }
        return at;
    }

    /// Calls `f` with each of the constants 1 to `Count`.
    template <typename F, std::size_t... I>
    void each_of(const F& f, std::index_sequence<I...>) {
        (f(std::integral_constant<std::size_t, I + 1>{}), ...);
    }

    template <std::size_t Count, typename F>
    void each_order(const F& f) {
        cuts_support::each_of(f, std::make_index_sequence<Count>{});
    }

    /// 1.0 in S's words.
    template <typename S>
    double one_of() {
        return catenae::format_traits<S>::is_fixed_point ? std::ldexp(1.0, catenae::format_traits<S>::fraction_bits)
                                                         : 1.0;
    }

    /// A value in full scales as a word of S, rounded and held to it.
    template <typename S>
    catenae::storage_t<S> word_of(double x) {
        using word = catenae::storage_t<S>;
        if constexpr (std::is_floating_point<word>::value) {
            return static_cast<word>(x);
        }
        else {
            const double most = static_cast<double>(std::numeric_limits<word>::max());
            const double v    = std::nearbyint(x * one_of<S>());
            return static_cast<word>(std::min(most, std::max(-most - 1.0, v)));
        }
    }

    /// White noise between -`level` and `level`, the same sequence in every format.
    template <typename S>
    std::vector<catenae::storage_t<S>> noise(std::size_t frames, double level, std::uint32_t seed) {
        std::vector<catenae::storage_t<S>> v(frames);
        std::uint32_t                      r = seed;
        for (auto& x : v) {
            r ^= r << 13U;
            r ^= r >> 17U;
            r ^= r << 5U;
            x = word_of<S>(level * (static_cast<double>(r) / 2147483648.0 - 1.0));
        }
        return v;
    }

    /// Frame n of a tone at f cycles per sample, `turn` radians into it.
    inline double tone_at(double f, std::size_t n, double turn = 0.0) {
        return std::sin(2.0 * k_pi * f * static_cast<double>(n) + turn);
    }

    /// A tone of `level`, or at 0 cycles per sample and a quarter turn a constant.
    template <typename S>
    std::vector<catenae::storage_t<S>> tone(std::size_t frames, double level, double f, double turn = 0.0) {
        std::vector<catenae::storage_t<S>> v(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            v[n] = word_of<S>(level * cuts_support::tone_at(f, n, turn));
        }
        return v;
    }

    template <typename S>
    std::vector<catenae::storage_t<S>> constant(std::size_t frames, double level) {
        return std::vector<catenae::storage_t<S>>(frames, word_of<S>(level));
    }

    /// A mono stage from a reset state, run on over a signal a part at a time.
    template <typename Stage>
    class runner {
      public:
        using word = typename Stage::input_port::value_type;

        explicit runner(const Stage& stage)
        : m_stage(stage) {
            catenae::stage_traits<Stage>::reset(m_stage, m_state);
        }

        void set_design(const typename Stage::design_type& design) {
            m_stage.set_design(design);
        }

        /// Frames `from` to `to` of `in`, into the same of `out`.
        void run(const std::vector<word>& in, std::vector<word>& out, std::size_t from, std::size_t to) {
            static_cast<void>(m_stage.run(m_state, m_workspace, catenae::span<const word>(in.data() + from, to - from),
                                          catenae::span<word>(out.data() + from, to - from)));
        }

      private:
        Stage                     m_stage;
        typename Stage::state     m_state{};
        typename Stage::workspace m_workspace{};
    };

    /// A stage's output over `in`.
    template <typename Stage>
    std::vector<typename Stage::input_port::value_type>
    through(const Stage& stage, const std::vector<typename Stage::input_port::value_type>& in) {
        std::vector<typename Stage::input_port::value_type> out(in.size());
        runner<Stage>                                       run(stage);
        run.run(in, out, 0, in.size());
        return out;
    }

    /// What a stage makes of a settled tone of half scale: the tone's own part of the output, fitted to
    /// `window` frames after `settle`, and the largest value of those, each over the input's amplitude.
    struct settled {
        double gain;
        double largest;
    };

    /// The same, a buffer at a time, so that a low corner's long run is in no memory.
    template <typename S, typename Stage>
    settled settled_tone(const Stage& stage, double f, std::size_t settle, std::size_t window) {
        constexpr std::size_t                               buffer = 256;
        constexpr double                                    level  = 0.5;
        runner<Stage>                                       run(stage);
        std::vector<typename Stage::input_port::value_type> in(buffer);
        std::vector<typename Stage::input_port::value_type> out(buffer);
        double                                              ss   = 0.0; // the normal equations of a sin + b cos
        double                                              sc   = 0.0;
        double                                              cc   = 0.0;
        double                                              ys   = 0.0;
        double                                              yc   = 0.0;
        double                                              most = 0.0;
        for (std::size_t n = 0; n < settle + window; n += buffer) {
            const std::size_t frames = std::min(buffer, settle + window - n);
            for (std::size_t i = 0; i < frames; ++i) {
                in[i] = word_of<S>(level * cuts_support::tone_at(f, n + i));
            }
            run.run(in, out, 0, frames);
            for (std::size_t i = n < settle ? std::min(frames, settle - n) : 0; i < frames; ++i) {
                const double y = static_cast<double>(out[i]) / one_of<S>();
                const double s = cuts_support::tone_at(f, n + i);
                const double c = cuts_support::tone_at(f, n + i, 0.5 * k_pi);
                ss += s * s;
                sc += s * c;
                cc += c * c;
                ys += y * s;
                yc += y * c;
                most = std::max(most, std::fabs(y));
            }
        }
        const double over = ss * cc - sc * sc;
        return {std::hypot((ys * cc - yc * sc) / over, (yc * ss - ys * sc) / over) / level, most / level};
    }

    /// The largest magnitude of some frames of an output, in full scales.
    template <typename S>
    double loudest(const std::vector<catenae::storage_t<S>>& v, std::size_t from, std::size_t to) {
        double most = 0.0;
        for (std::size_t n = from; n < to; ++n) {
            most = std::max(most, std::fabs(static_cast<double>(v[n])) / one_of<S>());
        }
        return most;
    }

    /// How a second output compares with a first: the frames whose values differ, those where the first's -0
    /// is the second's +0, and those where its +0 is the second's -0.
    struct difference {
        std::size_t values  = 0;
        std::size_t cleared = 0;
        std::size_t set     = 0;
    };

    template <typename Word>
    difference between(const std::vector<Word>& a, const std::vector<Word>& b) {
        difference d;
        for (std::size_t n = 0; n < a.size(); ++n) {
            if (!(a[n] <= b[n] && a[n] >= b[n])) { // one that is not a number differs, from itself too
                ++d.values;
            }
            else if (std::memcmp(&a[n], &b[n], sizeof(Word)) != 0) {
                ++(std::signbit(static_cast<double>(a[n])) ? d.cleared : d.set);
            }
        }
        return d;
    }

} // namespace cuts_support

#endif // CATENAE_TESTS_CUTS_SUPPORT_H
