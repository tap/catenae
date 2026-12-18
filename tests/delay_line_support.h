/// @file delay_line_support.h
/// @brief What the delay line's two batteries share: noise, a model in long double over the whole
/// input and no ring, and a driver that sets designs at stated frames under any split.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_DELAY_LINE_SUPPORT_H
#define CATENAE_TESTS_DELAY_LINE_SUPPORT_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/chain.h"
#include "catenae/delay_line.h"

namespace delay_line_support {

    using catenae::delay_read;

    /// `n` values on [-0.5, 0.5) from a linear congruential sequence of `seed`.
    template <typename S>
    std::vector<S> noise(std::size_t n, std::uint32_t seed) {
        std::vector<S> out(n);
        for (S& v : out) {
            seed = (seed * 1664525u) + 1013904223u;
            v    = static_cast<S>((static_cast<double>(seed >> 8) / 8388608.0) - 1.0) * S(0.5);
        }
        return out;
    }

    /// Whether two buffers are the same bits: the battery compares no float with ==.
    template <typename S>
    bool same_bits(const std::vector<S>& a, const std::vector<S>& b) {
        return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(S)) == 0;
    }

    /// Keys' cubic convolution kernel at a = -1/2, at a distance `s` frames: 1.5x^3 - 2.5x^2 + 1
    /// to 1 and -0.5x^3 + 2.5x^2 - 4x + 2 to 2, factored at their roots so that where long double
    /// is no wider than double the reference still holds its last bits near them.
    inline long double keys(long double s) {
        const long double x = s < 0.0L ? -s : s;
        if (x <= 1.0L) {
            return (x - 1.0L) * ((1.5L * x * x) - x - 1.0L);
        }
        if (x < 2.0L) {
            return -0.5L * (x - 1.0L) * (x - 2.0L) * (x - 2.0L);
        }
        return 0.0L;
    }

    /// One design set before the frame `at`: a time, its fraction and a fade.
    struct step {
        std::size_t   at;
        std::uint32_t frames;
        double        fraction;
        std::uint32_t fade;
    };

    /// The delay as its definition says, in long double, over every frame it was given: a read
    /// is its definition at its time, and the phases are the stage's, each frame's gain k / L.
    class model {
      public:
        model(delay_read read, std::size_t ch, const step& first)
        : m_read(read)
        , m_ch(ch)
        , m_reads{{first.frames, first.fraction}, {}, {}} {}

        /// The frames of `in`, the design `next` in force from the first.
        void run(const step& next, const std::vector<long double>& in, std::vector<long double>& out) {
            take(next);
            const std::size_t frames = in.size() / m_ch;
            for (std::size_t f = 0; f < frames; ++f) {
                const std::size_t n = m_x.size() / m_ch;
                for (std::size_t c = 0; c < m_ch; ++c) {
                    m_x.push_back(in[(f * m_ch) + c]);
                }
                long double g = 0.0L;
                if (m_phase != 0) {
                    m_done += 1;
                    g = static_cast<long double>(m_done) / static_cast<long double>(m_fade);
                }
                for (std::size_t c = 0; c < m_ch; ++c) {
                    const long double a = value(m_reads[0], n, c);
                    long double       y = a;
                    if (m_phase == 1) {
                        y = a + (g * (value(m_reads[1], n, c) - a));
                    }
                    else if (m_phase == 2) {
                        const long double blend = a + (m_held * (value(m_reads[1], n, c) - a));
                        y                       = blend + (g * (value(m_reads[2], n, c) - blend));
                    }
                    out.push_back(y);
                }
                if (m_phase != 0 && m_done == m_fade) {
                    m_reads[0] = m_reads[m_phase];
                    m_phase    = 0;
                    take(next); // a design that waited starts on this frame
                }
            }
        }

      private:
        struct timed {
            std::uint32_t frames;
            double        fraction;
        };

        static bool same(const timed& a, const timed& b) {
            return a.frames == b.frames && std::memcmp(&a.fraction, &b.fraction, sizeof(double)) == 0;
        }

        /// The input `back` frames before frame `n`, 0 before the first.
        long double at(std::size_t n, long double back, std::size_t c) const {
            const long double i = static_cast<long double>(n) - back;
            return i < 0.0L ? 0.0L : m_x[(static_cast<std::size_t>(i) * m_ch) + c];
        }

        long double value(const timed& r, std::size_t n, std::size_t c) const {
            const long double d = r.frames;
            const auto        f = static_cast<long double>(r.fraction);
            if (m_read == delay_read::truncated) {
                return at(n, d, c);
            }
            if (m_read == delay_read::linear) {
                return ((1.0L - f) * at(n, d, c)) + (f * at(n, d + 1.0L, c));
            }
            long double y = 0.0L;
            for (long double k = d - 1.0L; k <= d + 2.0L; k += 1.0L) {
                y += keys((k - d) - f) * at(n, k, c); // k - d first: exact, so no bit of f is lost
            }
            return y;
        }

        void take(const step& s) {
            const timed next{s.frames, s.fraction};
            if (m_phase == 0) {
                if (same(m_reads[0], next)) {
                    return;
                }
                if (s.fade == 0) {
                    m_reads[0] = next;
                    return;
                }
                m_reads[1] = next;
                m_phase    = 1;
            }
            else if (m_phase == 1) {
                if (same(m_reads[1], next)) {
                    return;
                }
                if (s.fade == 0) {
                    m_reads[0] = next;
                    m_phase    = 0;
                    return;
                }
                m_held     = static_cast<long double>(m_done) / static_cast<long double>(m_fade);
                m_reads[2] = next;
                m_phase    = 2;
            }
            else {
                return;
            }
            m_done = 0;
            m_fade = s.fade;
        }

        delay_read               m_read;
        std::size_t              m_ch;
        timed                    m_reads[3];
        std::vector<long double> m_x;
        int                      m_phase = 0;
        std::uint32_t            m_done  = 0;
        std::uint32_t            m_fade  = 0;
        long double              m_held  = 0.0L;
    };


    /// A fraction on [0, 1) as a fixed-point design's Q0.32 word, its bits below 2^-32 dropped.
    inline std::uint32_t word_of(double fraction) {
        return static_cast<std::uint32_t>(std::ldexp(fraction, 32));
    }


    /// The design of `s` at `longest`, its fraction a word in fixed point; the battery asks only
    /// for designs that can be made.
    template <typename Design>
    Design design_of(const step& s, std::uint32_t longest) {
        using fraction = typename Design::fraction_type;
        if constexpr (std::is_integral<fraction>::value) {
            return *Design::from_spec({s.frames, word_of(s.fraction), longest, s.fade});
        }
        else {
            return *Design::from_spec({s.frames, static_cast<fraction>(s.fraction), longest, s.fade});
        }
    }


    /// `in` through `chain`, whose delay line is `Line`, reset over a backing of its size filled
    /// with 99s, each step's design set before its frame, the frames cut into calls of `cut(i)`
    /// frames (0 included) and also where a design is set.
    template <typename Line, typename Chain, typename Cut>
    std::vector<typename Line::input_port::value_type>
    through(const Chain& chain0, const std::vector<step>& steps, std::uint32_t longest,
            const std::vector<typename Line::input_port::value_type>& in, Cut cut) {
        using sample             = typename Line::input_port::value_type;
        constexpr std::size_t ch = Line::input_port::channels;
        auto                  c  = chain0;
        auto                  m  = std::make_unique<catenae::memory_of<decltype(c)>>();
        std::vector<sample>   line(c.backing_sizes()[0], sample(99));
        c.reset(*m, catenae::backing<Line>(line));
        std::vector<sample> out(in.size());
        const std::size_t   frames = in.size() / ch;
        std::size_t         at     = 0;
        std::size_t         next   = 1;
        std::size_t         call   = 0;
        while (at < frames) {
            if (next < steps.size() && steps[next].at == at) {
                catenae::apply_design<Line>(c, design_of<typename Line::design_type>(steps[next], longest));
                ++next;
            }
            const std::size_t stop = next < steps.size() ? steps[next].at : frames;
            const std::size_t n    = std::min(cut(call++), stop - at);
            static_cast<void>(c.process(*m, catenae::span<const sample>(in.data() + (at * ch), n * ch),
                                        catenae::span<sample>(out.data() + (at * ch), n * ch)));
            at += n;
        }
        return out;
    }


    /// The model's output for `in`, the steps' designs at their frames.
    template <typename S>
    std::vector<long double> modelled(delay_read read, std::size_t ch, const std::vector<step>& steps,
                                      const std::vector<S>& in) {
        model                    m(read, ch, steps[0]);
        std::vector<long double> out;
        const std::size_t        frames = in.size() / ch;
        std::size_t              at     = 0;
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const std::size_t        stop = i + 1 < steps.size() ? steps[i + 1].at : frames;
            std::vector<long double> part;
            for (std::size_t k = at * ch; k < stop * ch; ++k) {
                part.push_back(static_cast<long double>(in[k]));
            }
            m.run(steps[i], part, out);
            at = stop;
        }
        return out;
    }


    /// The largest difference between the stage's output and the model's.
    template <typename S>
    long double largest_difference(const std::vector<S>& got, const std::vector<long double>& want) {
        long double most = 0.0L;
        for (std::size_t i = 0; i < got.size(); ++i) {
            const long double d = static_cast<long double>(got[i]) - want[i];
            most                = std::max(most, d < 0.0L ? -d : d);
        }
        return most;
    }

} // namespace delay_line_support

#endif // CATENAE_TESTS_DELAY_LINE_SUPPORT_H
