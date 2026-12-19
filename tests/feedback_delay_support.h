/// @file feedback_delay_support.h
/// @brief What the feedback delay's two batteries share: noise, a runner that holds a stage, its
/// state, its workspace and its line, and TapTools' delay as a model in `double`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_FEEDBACK_DELAY_SUPPORT_H
#define CATENAE_TESTS_FEEDBACK_DELAY_SUPPORT_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include "catenae/feedback_delay.h"

namespace feedback_delay_support {

    /// A value on [-1, 1) from a linear congruential sequence held in `seed`.
    inline double noise(std::uint32_t& seed) {
        seed = (seed * 1664525u) + 1013904223u;
        return (static_cast<double>(seed >> 8) / 8388608.0) - 1.0;
    }

    /// Whether two buffers are the same bits: the battery compares no float with ==.
    template <typename S>
    bool same_bits(const std::vector<S>& a, const std::vector<S>& b) {
        return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(S)) == 0;
    }

    /// A stage, its state and workspace on the heap, and its line, reset at construction: a call
    /// is the stage's own `run`, with a control where it takes one.
    template <typename Stage>
    struct runner {
        using value = typename Stage::backing_value;

        Stage                                      stage;
        std::unique_ptr<typename Stage::state>     st = std::make_unique<typename Stage::state>();
        std::unique_ptr<typename Stage::workspace> ws = std::make_unique<typename Stage::workspace>();
        std::vector<value>                         line;

        explicit runner(const Stage& s, std::size_t extra = 0)
        : stage(s)
        , line(s.backing_size() + extra) {
            reset();
        }

        void reset() {
            stage.reset(*st, catenae::span<value>(line.data(), stage.backing_size()));
        }

        void run(const value* in, value* out, std::size_t frames, std::size_t ch) {
            static_cast<void>(stage.run(*st, *ws, catenae::span<const value>(in, frames * ch),
                                        catenae::span<value>(out, frames * ch)));
        }

        void run(const value* in, value* out, const typename Stage::control_type* time, std::size_t frames,
                 std::size_t ch) {
            static_cast<void>(stage.run(*st, *ws, catenae::span<const value>(in, frames * ch),
                                        catenae::span<value>(out, frames * ch),
                                        catenae::span<const typename Stage::control_type>(time, frames)));
        }

        void run_held(const value* in, value* out, std::size_t frames, std::size_t ch) {
            static_cast<void>(stage.run_held(*st, *ws, catenae::span<const value>(in, frames * ch),
                                             catenae::span<value>(out, frames * ch)));
        }

        /// The read point, in frames.
        long double position() const {
            return static_cast<long double>(st->position) / 4294967296.0L;
        }
    };

    /// TapTools' delay as the trial carried it (`trial/taptools/delay_line.h` and `ramp.h` at
    /// c3590f8, from `include/taptools/delay.h` at a2b2260; NOTICE.md), its arithmetic in
    /// `double` unchanged: each channel's line of `most + 4` values, read by `read_hermite()` or
    /// truncated, its loop's DC blocker, its flush of values under 1e-15, and its mix by cos and sin
    /// with the dry signal alone at 0 and the read alone at 1. Its time is given in frames, as the
    /// trial computed it from milliseconds and a rate; its feedback and mix do not move.
    class taptools_delay {
      public:
        taptools_delay(std::size_t channels, std::size_t most, bool hermite, double feedback, double mix)
        : m_channels(channels)
        , m_most(most)
        , m_hermite(hermite)
        , m_feedback(feedback)
        , m_mix(mix * 100.0)
        , m_lines(channels, line{std::vector<double>(most + 4, 0.0), 0, 0.0, 0.0}) {}

        /// `frames` frames of `in` to `out`, each read at `time[f]` frames, or at `fixed` where
        /// `time` is null.
        void run(const double* in, double* out, std::size_t frames, const double* time, double fixed) {
            for (std::size_t f = 0; f < frames; ++f) {
                const double d = time != nullptr ? time[f] : fixed;
                for (std::size_t c = 0; c < m_channels; ++c) {
                    out[(f * m_channels) + c] = tick(m_lines[c], in[(f * m_channels) + c], d);
                }
            }
        }

      private:
        struct line {
            std::vector<double> buffer;
            std::uint32_t       write;
            double              dc_x1;
            double              dc_y1;
        };

        static constexpr double k_pi      = 3.14159265358979323846;
        static constexpr double k_dc_r    = 0.999;
        static constexpr double k_dc_norm = (1.0 + 0.999) * 0.5;

        static double flush_small(double x) {
            return (x < 1e-15 && x > -1e-15) ? 0.0 : x;
        }

        template <typename T>
        static T held(T value, T low, T high) {
            return value < low ? low : (value > high ? high : value);
        }

        std::size_t wrap(long i) const {
            const auto n = static_cast<long>(m_most + 4);
            return static_cast<std::size_t>(((i % n) + n) % n);
        }

        double read_hermite(const line& l, double d) const {
            const double pos  = static_cast<double>(l.write) - d;
            const double fpos = std::floor(pos);
            const double frac = pos - fpos;
            const auto   base = static_cast<long>(fpos);
            const double xm1  = l.buffer[wrap(base - 1)];
            const double x0   = l.buffer[wrap(base)];
            const double x1   = l.buffer[wrap(base + 1)];
            const double x2   = l.buffer[wrap(base + 2)];
            const double c    = (x1 - xm1) * 0.5;
            const double v    = x0 - x1;
            const double w    = c + v;
            const double a    = w + v + ((x2 - x0) * 0.5);
            const double b    = w + a;
            return ((((a * frac) - b) * frac + c) * frac) + x0;
        }

        double tick(line& l, double in, double d_samples) const {
            const auto most    = static_cast<double>(m_most);
            double     delayed = 0.0;
            if (m_hermite) {
                delayed = read_hermite(l, held(d_samples, 2.5, most));
            }
            else {
                const long d = held(static_cast<long>(d_samples), 1L, static_cast<long>(m_most));
                delayed      = l.buffer[wrap(static_cast<long>(l.write) - d)];
            }
            const double dc_out = (k_dc_norm * (delayed - l.dc_x1)) + (k_dc_r * l.dc_y1);
            l.dc_x1             = delayed;
            l.dc_y1             = flush_small(dc_out);
            l.buffer[l.write]   = flush_small(in + (m_feedback * dc_out));
            if (++l.write >= m_most + 4) {
                l.write = 0;
            }
            if (m_mix <= 0.0) {
                return in;
            }
            if (m_mix >= 100.0) {
                return delayed;
            }
            const double theta = m_mix * 0.01 * (k_pi * 0.5);
            return (std::cos(theta) * in) + (std::sin(theta) * delayed);
        }

        std::size_t       m_channels;
        std::size_t       m_most;
        bool              m_hermite;
        double            m_feedback;
        double            m_mix;
        std::vector<line> m_lines;
    };

} // namespace feedback_delay_support

#endif // CATENAE_TESTS_FEEDBACK_DELAY_SUPPORT_H
